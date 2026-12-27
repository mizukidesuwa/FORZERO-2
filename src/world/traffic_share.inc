#include "world/work_barrier.hpp"
#include <bit>

namespace forzero {
namespace shared_traffic {
// Self-contained frames. No mesh, route or gameplay data comes from the
// network. The room supplies an identical seed, start, clock and map.
constexpr std::size_t max_bytes=256*1024;
constexpr int hz=TrafficResponses::hz, max_seconds=7*24*3600;
constexpr int end_id=65535;
struct Output {
    std::string bytes;
    void byte(int v) { bytes.push_back(static_cast<char>(v)); }
    void word(int v) { byte(v); byte(v>>8); }
    void number(std::uint32_t n) { word(n&65535); word(n>>16); }
    void real(double x) { number(std::bit_cast<std::uint32_t>(float(x))); }
    void clock(double time) { real(std::isfinite(time)?time:-1e6); }
    void vec(Vec3 v) { real(v.x); real(v.y); real(v.z); }
    void body(const rigid::Body& b) {
        vec(b.center); vec(b.velocity); vec(b.momentum);
        vec(b.frame.x); vec(b.frame.y); vec(b.frame.z);
        real(b.quiet); byte(b.sleeping);
    }
};
struct Invalid {};
void require(bool valid) { if (!valid) throw Invalid{}; }
struct Input {
    std::string_view bytes;
    int byte() {
        require(!bytes.empty());
        int b=static_cast<unsigned char>(bytes.front());
        bytes.remove_prefix(1);
        return b;
    }
    int word() { int lo=byte(); return lo+256*byte(); }
    std::uint32_t number() { unsigned lo=word(); return lo+65536u*word(); }
    int integer(int lo,int hi) {
        int n=std::bit_cast<std::int32_t>(number());
        require(lo<=n && n<=hi);
        return n;
    }
    double real(double bound) {
        double x=std::bit_cast<float>(number());
        require(std::abs(x)<=bound);
        return x;
    }
    bool flag() { int n=byte(); require(n<=1); return n!=0; }
    double clock() { double t=real(1e6); return t==-1e6?-INFINITY:t; }
    Vec3 vec(double bound) { return {real(bound),real(bound),real(bound)}; }
    rigid::Body body() {
        using namespace rigid;
        Body b{};
        b.center=vec(1e6); b.velocity=vec(500); b.momentum=vec(5000);
        auto& f=b.frame;
        f.x=vec(1.001); f.y=vec(1.001); f.z=vec(1.001);
        require(std::abs(norm2(f.x)-1)<.001 && std::abs(norm2(f.y)-1)<.001 &&
                std::abs(norm2(f.z)-1)<.001 && std::abs(dot(f.x,f.y))<.001 &&
                norm2(cross(f.x,f.y)-f.z)<1e-6);
        b.quiet=real(10); b.sleeping=flag();
        return b;
    }
};

// The newest clock segment determines route position. Keep the segment
// containing the current departure too, for the timetable and entry grace.
// TrafficMotion::global uses the key strictly preceding a phase.
const TrafficMotion::Key* departure(const TrafficActor& a,double time) {
    auto& m=*a.motion;
    if (m.changes.size()<2 || a.speed<=0 || (!(a.grace && a.fade>0) && a.departure_band<0)) return nullptr;
    double local=m.local(time),age;
    if (a.schedule) {
        double t=wrap(a.start+a.direction*local,a.schedule->period);
        age=a.direction>0?t:a.schedule->duration()-t;
    } else {
        const double d=traffic_distance(a,time);
        age=(a.direction>0?d:a.path->length-d)/a.speed;
    }
    if (age<0 || (age>=6 && a.departure_band<0)) return nullptr;
    double phase=(local-age)*TrafficMotion::hz*100;
    auto it=std::lower_bound(m.changes.begin(),m.changes.end(),phase,
                             [](auto& k,double v){return k.phase<v;});
    if (it==m.changes.begin() || it==m.changes.end()) return nullptr;
    return &*--it;
}

void publish_objects(TrafficResponses& tracks,const std::vector<TrafficActor>& fleet,
                     TrafficContact& contact,double time) {
    int tick=int(std::lround(time*hz));
    tracks.record(time,contact);
    // The live replica never rewinds. Discard unconfirmed local predictions,
    // including a guessed wake or break which the host did not observe.
    for (auto& track:tracks.objects) {
        track.poses.clear();
        if (auto obj=contact.objects.find(track.id)) {
            auto& b=obj->body;
            using namespace rigid;
            track.poses.push_back({tick,obj->cycle,b.center-b.frame.y*light::marker().height,
                                  b.frame,b.sleeping,obj->hidden});
            track.last=tick;
        }
    }
    for (auto& track:tracks.works) {
        track.poses.clear();
        auto& a=fleet[track.id];
        const int cycle=works::cycle(a,time);
        auto& state=contact.work;
        bool hidden=std::find(state.suppressed.begin(),state.suppressed.end(),std::pair{a.index,cycle})!=state.suppressed.end();
        for (auto& g:state.groups) if (g.id==a.index) {
            TrafficResponses::WorkPose p{tick,g.cycle,{},{},false,true,g.broken};
            for (int i:{0,1}) {
                auto b=works::piece(g,i,works::preset(track.type(g.cycle)));
                p.centers[i]=b.center;
                p.axes[i]=b.frame;
                p.sleeping=p.sleeping && b.sleeping;
            }
            track.poses.push_back(p);
        }
        if (hidden) track.poses.push_back({tick,cycle,{},{},true,true,false});
        if (!track.poses.empty()) track.last=tick;
    }
}
} // namespace shared_traffic

std::string TrafficSystem::free_snapshot(const Rider& rider,double seconds) const {
    using namespace shared_traffic;
    if (!free_ || !(seconds>=0 && seconds<=max_seconds) || actors_.size()>=end_id) return {};
    Output out;
    out.bytes.reserve(256);
    out.byte(2);
    out.number(free_->decisions.revision);
    out.number(free_->decisions.seed);
    out.byte(density_);
    out.word(int(actors_.size()));
    out.number(std::lround(seconds*hz));
    out.byte(calendar_->truncated);
    out.word(int(calendar_->changes.size()));
    for (auto& c:calendar_->changes) {
        out.number(std::lround(c.seconds*hz));
        out.word(int(c.minute)); // all commute band boundaries are whole minutes
    }
    for (std::size_t i=0;i<calendar_->sites.size();++i) if (auto v=calendar_->sites[i].retained(seconds)) {
        out.word(int(i));
        out.number(v->cycle);
    }
    out.word(end_id);
    for (auto& a:actors_) if (a.motion) {
        auto& m=*a.motion;
        auto& steer=m.steering;
        bool turning=!steer.empty() && (m.shift(seconds)!=0 || m.shift(seconds-.2)!=0 || steer.back().to!=0);
        if (!turning && m.changes.empty()) continue;
        out.word(a.index);
        auto key=[&](auto& k){out.number(k.tick);out.number(k.phase);out.byte(k.rate);};
        // Brake lights compare the current speed against 300 ms ago.
        // At 5 Hz this requires at most two changes and their predecessor.
        std::size_t first=m.changes.size();
        while (first && m.changes[--first].tick>(seconds-.30)*TrafficMotion::hz) {}
        auto recent=std::span(m.changes).subspan(first);
        auto prior=departure(a,seconds);
        if (prior && prior->tick>=recent.front().tick) prior=nullptr;
        out.byte(int(recent.size())+int(bool(prior)));
        if (prior) key(*prior);
        for (auto& k:recent) key(k);
        int n=turning?int(std::min<std::size_t>(steer.size(),2)):0;
        out.byte(n);
        for (auto& k:std::span(steer).last(n)) {out.number(k.tick);out.real(k.from);out.real(k.to);}
    }
    out.word(end_id);
    const TrafficContact empty{};
    auto& s=rider.traffic.generation==generation_ ? rider.traffic : empty;
    out.byte(s.active);
    for (int i=0;i<s.active;++i) {
        auto& b=s.bodies[i];
        out.word(b.id);
        for (double x:{b.offset.x,b.offset.z,b.velocity.x,b.velocity.z,b.yaw,b.spin}) out.real(x);
        for (double t:{b.last_contact,b.last_reaction,b.brake_until}) out.clock(t);
        for (auto t:b.cooldown) out.byte(t);
    }
    out.byte(int(s.objects.slots.size()));
    for (auto& obj:s.objects.slots) {
        out.word(obj.id); out.number(obj.cycle); out.byte(obj.hidden); out.clock(obj.last); out.body(obj.body);
    }
    out.byte(int(s.work.groups.size()));
    for (auto& g:s.work.groups) {
        out.word(g.id); out.number(g.cycle); out.byte(g.broken);
        for (int i=0;i<=int(g.broken);++i) {out.clock(g.last[i]);out.body(g.bodies[i]);}
    }
    out.word(int(s.work.suppressed.size()));
    for (auto [id,cycle]:s.work.suppressed) {out.word(id);out.number(cycle);}
    return out.bytes.size()>max_bytes ? std::string{} : std::move(out.bytes);
}

bool TrafficSystem::apply_free_snapshot(Rider& rider,double seconds,std::string_view data) try {
    using namespace shared_traffic;
    if (!free_ || !(seconds>=0 && seconds<=max_seconds) ||
        data.size()>max_bytes || seconds<free_->last_snapshot) return false;
    Input in{data};
    const int tick=int(std::lround(seconds*hz)),decision=int(std::floor(seconds*TrafficMotion::hz+1e-6));
    require(in.byte()==2 && in.number()==free_->decisions.revision && in.number()==free_->decisions.seed &&
            in.byte()==density_ && in.word()==int(actors_.size()) && in.integer(0,max_seconds*hz)==tick);
    bool truncated=in.flag();
    int n=in.word();
    require(n>=1 && n<=4096);
    std::vector<world_events::Clock> changes;
    changes.reserve(n);
    for (int i=0;i<n;++i) {
        double at=double(in.integer(0,tick))/hz;
        int minute=in.word();
        require(minute<1440 && (changes.empty() || changes.back().seconds<at));
        changes.push_back({at,double(minute),0});
    }
    std::vector<std::pair<int,int>> visits;
    for (int i=in.word();i!=end_id;i=in.word()) {
        require(i<int(calendar_->sites.size()) && calendar_->sites[i].works &&
                (visits.empty() || visits.back().first<i));
        visits.emplace_back(i,in.integer(-1,max_seconds));
    }
    struct Control {
        int id,keys,turns;
        TrafficMotion::Key changes[4];
        TrafficMotion::Steering steering[2];
    };
    std::vector<Control> controls;
    for (int i=in.word();i!=end_id;i=in.word()) {
        require(i<int(actors_.size()) && actors_[i].motion && (controls.empty() || controls.back().id<i));
        auto& c=controls.emplace_back();
        c.id=i;
        c.keys=in.byte();
        require(c.keys<=4);
        for (int j=0;j<c.keys;++j) {
            auto& k=c.changes[j];
            k.tick=in.integer(0,decision);
            k.phase=in.integer(0,k.tick*100);
            k.rate=in.byte();
            require(k.rate<=100 && (!j || (k.tick>c.changes[j-1].tick && k.phase>=c.changes[j-1].phase)));
        }
        c.turns=in.byte();
        require(c.turns<=2 && (c.turns || c.keys));
        for (int j=0;j<c.turns;++j) {
            auto& k=c.steering[j];
            k.tick=in.integer(0,decision);
            k.from=in.real(100);
            k.to=in.real(100);
            require(!j || k.tick>c.steering[0].tick);
        }
    }
    TrafficContact next{};
    next.active=in.byte();
    require(next.active<=int(next.bodies.size()));
    for (int i=0;i<next.active;++i) {
        auto& b=next.bodies[i];
        b.id=in.word();
        require(b.id<int(actors_.size()) && actors_[b.id].motion);
        for (int j=0;j<i;++j) require(next.bodies[j].id!=b.id);
        b.offset={in.real(1e5),in.real(1e5)};
        b.velocity={in.real(500),in.real(500)};
        b.yaw=in.real(3.15); b.spin=in.real(500);
        b.last_contact=in.clock(); b.last_reaction=in.clock(); b.brake_until=in.clock();
        for (auto& t:b.cooldown) t=static_cast<unsigned char>(in.byte());
    }
    auto object=[&](bool barrier) {
        int id=in.word();
        require(id<int(actors_.size()) && actors_[id].role==TrafficActor::Cone && (!barrier || actors_[id].barrier));
        return id;
    };
    n=in.byte();
    require(n<=light::State::capacity);
    for (int i=0;i<n;++i) {
        int id=object(false),cycle=in.integer(-1,max_seconds);
        require(!next.objects.find(id));
        bool hidden=in.flag();
        double last=in.clock();
        auto& obj=*next.objects.add(id,cycle,in.body());
        obj.hidden=hidden;
        obj.last=last;
    }
    n=in.byte();
    require(n<=WorkState::capacity);
    for (int i=0;i<n;++i) {
        WorkAssembly g{object(true),in.integer(-1,max_seconds)};
        g.broken=in.flag();
        for (int j=0;j<=int(g.broken);++j) {g.last[j]=in.clock();g.bodies[j]=in.body();}
        next.work.groups.push_back(g);
    }
    n=in.word();
    require(!n || (responses_ && n<=int(responses_->works.size())));
    for (int i=0;i<n;++i) {
        int id=object(true),cycle=in.integer(-1,max_seconds);
        require(next.work.groups.empty() || next.work.groups.front().id!=id);
        for (auto& previous:next.work.suppressed) require(previous.first!=id);
        next.work.suppressed.emplace_back(id,cycle);
    }
    require(in.bytes.empty());

    // Everything above is staged. Reject malformed or stale frames without
    // changing live inputs, camera, rider motion or the last usable world.
    free_->replica=true;
    free_->last_snapshot=seconds;
    free_->guests.clear();
    calendar_->changes=std::move(changes);
    calendar_->truncated=truncated;
    for (auto& site:calendar_->sites) site.visits.clear();
    for (auto [i,cycle]:visits) calendar_->sites[i].visits.push_back({seconds,INFINITY,cycle});
    for (auto& site:calendar_->sites) site.lease=site.sample(seconds);
    for (auto& a:actors_) if (a.motion) {
        a.motion->changes.clear();
        a.motion->steering.clear();
    }
    for (auto& c:controls) {
        auto& m=*actors_[c.id].motion;
        m.changes.assign(c.changes,c.changes+c.keys);
        m.steering.assign(c.steering,c.steering+c.turns);
    }
    auto& s=rider.traffic;
    s.bind(generation_);
    s.region.since=-INFINITY;
    s.active=next.active;
    s.bodies=next.bodies;
    s.objects.slots=std::move(next.objects.slots);
    s.work.groups=std::move(next.work.groups);
    s.work.suppressed=std::move(next.work.suppressed);
    if (responses_) publish_objects(*responses_,actors_,s,seconds);
    return true;
} catch (const shared_traffic::Invalid&) {
    return false;
}
} // namespace forzero
