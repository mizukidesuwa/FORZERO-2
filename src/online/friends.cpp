#include "online/friends_transport.hpp"
#include "online/friends.hpp"
#include "online/friends_setup.hpp"

#include <array>
#include <charconv>
#include <deque>
#include <iomanip>
#include <limits>
#include <random>
#include <sstream>

namespace forzero {
namespace {
using namespace lan;
using namespace std::chrono_literals;
using std::string;
using std::to_string;
using namespace room_rules;
constexpr double pose_period=1000./15;
constexpr auto grace=15s; // FORZERO-6 server/server.mjs RECONNECT
bool read_budget(string text,State& room) {
    auto amount=[](std::string_view s,int& n) {
        if (s.empty() || s.front()=='-') return false;
        const auto [p,ec]=std::from_chars(s.data(),s.data()+s.size(),n);
        return ec==std::errc{} && p==s.data()+s.size() && n>=0;
    };
    const auto left=text.find_first_not_of(" \t\r\n"),right=text.find_last_not_of(" \t\r\n");
    if (left==string::npos || right-left>=21) return false;
    text=text.substr(left,right-left+1);
    const auto pos=text.find('-');
    int lo,hi;
    if (!amount(text.substr(0,pos),lo)) return false;
    if (pos==string::npos) {
        room.custom=lo;
        room.random_budget=false;
    } else {
        if (!amount(text.substr(pos+1),hi) || hi<lo) return false;
        room.minimum=lo;
        room.maximum=hi;
        room.custom=-1;
        room.random_budget=true;
    }
    room.budget=BudgetClass::Open;
    return true;
}
constexpr const char* densities[]={"关闭","稀疏","标准","高峰"};
constexpr const char* modes[]={"自选","标准","进阶","专业"};
constexpr const char* paints[]={"bay","red","shared","amethyst"};
string name(int id) { return id==0 ? "房主" : "骑手 "+to_string(id+1); }
string seconds(int duration) {
    std::ostringstream s;
    s<<std::fixed<<std::setprecision(3)<<duration/1000.<<" 秒";
    return s.str();
}
string room_code() {
    static constexpr char alphabet[]="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::random_device random;
    string code;
    for (int i=0;i<8;++i) code+=alphabet[random()%32];
    return code;
}
bool end(std::istringstream& input) {
    return input && (input>>std::ws).eof();
}

struct Track {
    struct Sample { Time at; RivalPose pose; };
    std::deque<Sample> samples;
    void push(const RivalPose& p,Time now) {
        if (!samples.empty()) {
            auto& last=samples.back();
            if (ms(now,last.at)>2000 || std::hypot(p.position.x-last.pose.position.x,p.position.z-last.pose.position.z)>12)
                samples.clear();
            else if (last.at==now) samples.pop_back();
        }
        samples.push_back({now,p});
        if (samples.size()>12) samples.pop_front();
    }
    bool visible(Time now) const {
        return !samples.empty() && ms(now,samples.back().at)<=2000;
    }
    // Match src/online/room-session.js onlineRiderPoses.
    RivalPose sample(Time now) const {
        const auto target=now-125ms;
        const auto& last=samples.back();
        if (target>=last.at) {
            auto out=last.pose;
            const double distance=out.speed*std::min(.16,ms(target,last.at)/1000);
            out.position.x+=std::cos(out.heading)*distance;
            out.position.z+=std::sin(out.heading)*distance;
            out.travel+=distance;
            return out;
        }
        const auto it=std::find_if(samples.begin(),samples.end(),[&](auto& s){return s.at>=target;});
        if (it==samples.begin()) return it->pose;
        const auto& previous=(it-1)->pose;
        const auto& current=it->pose;
        const double t=ms(target,(it-1)->at)/ms(it->at,(it-1)->at);
        auto out=current;
        out.position.x=mix(previous.position.x,current.position.x,t);
        out.position.y=mix(previous.position.y,current.position.y,t);
        out.position.z=mix(previous.position.z,current.position.z,t);
        out.heading=previous.heading+t*wrap_angle(current.heading-previous.heading);
        out.side={-std::sin(out.heading),0,std::cos(out.heading)};
        out.speed=mix(previous.speed,current.speed,t);
        out.progress=mix(previous.progress,current.progress,t);
        out.travel=mix(previous.travel,current.travel,t);
        out.steering=mix(previous.steering,current.steering,t);
        out.motion=mix_motion(previous.motion,current.motion,t);
        return out;
    }
};

int limit_ms(const CustomRoute& route) {
    if (route.route_code.find(".n.")==string::npos) return 20*60000;
    const auto metres=clamp(std::round(route.length_m*1000)/1000,0,60000);
    return std::max(60,int(std::ceil(metres*60/18000)))*60000;
}

} // namespace

struct FriendsRoom::Impl {
    Socket listener;
    std::vector<std::unique_ptr<Link>> links,closing;
    std::vector<string> addresses{"127.0.0.1"};
    int address=0, me=-1, accepted_version=0;
    Endpoint endpoint;
    State room;
    string notice;
    Maps maps;
    string destination,revision;
    bool loading=false;
    std::array<string,capacity> tickets{};
    std::array<Time,capacity> expires{};
    Time retry_until{},next_retry{};
    int pending_result=0;
    bool reconnecting() const { return retry_until!=Time{}; }
    void close_room(const string& why) {
        for (auto& peer:links) if (peer->seat>=0) {
            peer->queue(host()?"CLOSE":"LEAVE");
            peer->last=Clock::now();
            if(!peer->drain(peer->last) && closing.size()<8) closing.push_back(std::move(peer));
        }
        fail(why);
    }
    bool accepts_map(const MapWorldQuery& world) const {
        return !loading || (destination==world.campus() && (revision.empty() || revision==world.map_revision()));
    }
    void request_map(Link& peer) {
        peer.waiting_map=true;
        peer.queue("MAP "+route.campus+" "+route.map_revision);
    }
    void loaded(const BudgetContext& ctx) {
        if (!loading) return;
        bool success=accepts_map(ctx.world);
        loading=false;
        destination.clear();
        revision.clear();
        dirty=true;
        if (!success) {
            if (host()) notice="换图失败，已保留原赛道";
            else close_room("无法加载房主的地图，请确认地图版本一致");
            return;
        }
        tracks={};
        poses.clear();
        radar.clear();
        if (host()) {
            if (ctx.courses.empty() || !set_course(ctx,ctx.courses.front().route.route_code)) {
                close_room("目标地图缺少可用赛道");
                return;
            }
            if (room.format==Blind) draw_route(ctx);
            room.reset_ready();
            for (auto& peer:links) if (peer->seat>=0) request_map(*peer);
            publish();
        } else {
            route={};
            if (!links.empty()) links.front()->queue("ARRIVED "+ctx.world.campus()+" "+ctx.world.map_revision());
        }
    }
    CustomRoute route;
    std::optional<FriendsLaunch> launch;
    BikeParts parts;
    DrivingTuning setup;
    std::array<Player,capacity> raced;
    Time sky_origin{};
    bool unchanged(const BudgetContext& ctx) const { return ctx.parts==parts && ctx.tuning==setup; }
    VehicleId local_vehicle=VehicleId::Bike;
    Time go{},sent{},heartbeat{};
    bool dirty=false, broadcast=false, reported=false;
    std::array<Track,capacity> tracks{};
    std::vector<RivalPose> poses,district_replay;
    std::vector<Vec3> radar;
    SkinPtr skin;
    std::array<SkinPtr,capacity> skins{};
    std::array<std::array<string,capacity>,capacity> sent_skins{};
    std::vector<std::pair<int,Vec3>> impulses;
    std::array<std::optional<Vec3>,capacity> pings{};
    int last_ping=-4000, clock_label=-1;
    ChaseLock lock;
    Time deadline{};
    int elapsed(Time now) const { return int(ms(now,go)); }
    bool chasing() const { return room.phase==Race && room.tag(); }
    const DistrictScene* scene() const { return district_scene(route.campus,route.map_revision); }
    string district_result() const {
        const auto& d=room.district;
        if (d.winner<0 || d.runner<0 || room.hunter<0) return {};
        if (room.players[room.hunter].result<0 || room.players[d.runner].result<0) return name(d.winner)+" 对手退赛";
        if (d.exit>=0) return name(d.winner)+" 从 "+scene()->zones[d.exit].name+" 撤离";
        return name(d.winner)+(room.players[d.runner].result>=district_limit?" 守住出口":" 抓获跑者");
    }
    bool locked() const {
        return chasing() && (reported || room.players[me].result ||
            (room.hunter==me && elapsed(Clock::now())<room.lead()));
    }
    void draw_route(const BudgetContext& ctx) {
        std::vector<const OfficialCourse*> choices;
        for (auto& c:ctx.courses) if (c.awards_medals() && c.route.official) choices.push_back(&c);
        if (!choices.empty()) set_course(ctx,choices[std::uniform_int_distribution<size_t>(
            0,choices.size()-1)(random)]->route.route_code);
    }
    std::mt19937 random{std::random_device{}()};

    bool host() const { return listener.fd!=invalid; }
    bool active() const { return host() || reconnecting() || !links.empty(); }
    void publish() { dirty=broadcast=true; }
    void fail(string why) {
        listener.reset();
        links.clear();
        room={};
        destination.clear(); revision.clear(); maps.clear(); loading=false;
        tickets={}; expires={}; retry_until={}; pending_result=0; route={};
        poses.clear();
        radar.clear(); impulses.clear(); skins={}; sent_skins={};
        tracks={};
        me=-1;
        accepted_version=0;
        launch.reset();
        dirty=true;
        broadcast=false;
        notice=std::move(why);
    }
    bool set_course(const BudgetContext& ctx,const string& code) {
        auto built=resolve_career_route(code,ctx.world,ctx.courses);
        if (!built || built->gates.size()<2 || route_variant_code(*built)!=code) return false;
        built->route_code=code;
        if (!built->official && ctx.selected && route_variant_code(*ctx.selected)==code && !ctx.selected->name.empty())
            built->name=ctx.selected->name;
        route=std::move(*built);
        return true;
    }
    bool eligible(const BudgetContext& ctx) const {
        return ctx.vehicle==room.vehicle && room.accepts(ctx.parts,ctx.tuning);
    }
    void open(const BudgetContext& ctx) {
        if ((!ctx.selected || !set_course(ctx,route_variant_code(*ctx.selected))) &&
            (ctx.courses.empty() || !set_course(ctx,ctx.courses.front().route.route_code))) {
            notice="本地图缺少可用赛道";
            return;
        }
        if (!endpoint.set(addresses[address],0) || !listener.listen_at(endpoint)) {
            fail("无法创建房间，请检查所选地址");
            return;
        }
        endpoint.code=room_code();
        me=0;
        room.players[me].here=true;
        room.traffic=ctx.traffic;
        room.sky=ctx.sky;
        room.sky.wind_clock=0;
        if(ctx.rain && room.sky.mode==SkyMode::Clear) room.sky.mode=SkyMode::Showers;
        sky_origin=Clock::now();
        room.vehicle=ctx.vehicle;
        publish();
    }
    void join(const BudgetContext& ctx,string message) {
        if (!endpoint.parse(std::move(message))) {
            notice="请先复制房主发来的完整二代邀请";
            return;
        }
        if (!dial(ctx)) fail("连接失败，请检查地址和房间码");
    }
    bool dial(const BudgetContext& ctx) {
        auto peer=std::make_unique<Link>();
        if (!peer->dial(endpoint)) return false;
        peer->queue("HELLO4 "+endpoint.code+" "+ctx.world.campus()+" "+ctx.world.map_revision()+" "+
            (me<0?"-":tickets[me]));
        links.push_back(std::move(peer));
        return true;
    }
    void accept_one() {
        if (links.size()>=8) return;
        sockaddr_in addr{};
        socklen_t len=sizeof(addr);
        auto fd=accept(listener.fd,reinterpret_cast<sockaddr*>(&addr),&len);
        if (fd==invalid) return;
        if (!local(addr.sin_addr)) { close_socket(fd); return; }
        auto peer=std::make_unique<Link>();
        if (peer->open(fd)) links.push_back(std::move(peer));
    }
    void snapshot(Time now) {
        std::ostringstream out;
        out<<" "<<room.version<<" "<<room.phase<<" "<<room.format<<" "<<room.round<<" "
           <<room.traffic;
        write_sky(out,room.sky);
        out<<" "<<std::max(0.,ms(now,sky_origin))<<" "<<int(room.budget)<<" "<<int(room.vehicle)<<" "<<room.mode
           <<" "<<room.collision<<" "<<room.illegal<<" "<<room.random_budget<<" "<<room.tuning<<" "<<room.cap<<" "<<room.hunter<<" "<<room.minimum<<" "<<room.maximum<<" "<<room.custom
           <<" "<<int(room.phase==Tuning?clamp(ms(deadline,now),0,180000):clamp(ms(go,now),0,5000))<<" "<<route.route_code;
        if (room.format==District) {
            auto& d=room.district;
            out<<" "<<d.runner<<" "<<d.trigger<<" "<<d.at<<" "<<d.exit<<" "<<d.winner;
        }
        for (auto& p:room.players) {
            out<<" "<<p.here<<" "<<p.ready<<" "<<p.result<<" "<<p.wins<<" "<<p.points<<" "<<p.finishes<<" "<<p.total<<" "<<p.stock<<" "<<p.cloak_start<<" "<<p.offline;
            if (p.ready) write_build(out,p.parts,p.tuning);
        }
        const auto data=out.str();
        for (auto& link:links) if (link->seat>=0 && !link->waiting_map) {
            link->queue("STATE "+to_string(link->seat)+data);
            // Warm peer caches during setup so large models do not delay countdown.
            if (room.phase!=Race) send_skins(*link);
        }
        broadcast=false;
    }

    void kickoff(const BudgetContext& ctx,int delay) {
        raced=room.players;
        auto budget=room.illegal?BudgetClass::Party:room.random_budget?BudgetClass::Open:room.budget;
        parts=raced[me].parts;
        setup=raced[me].tuning;
        radar.clear(); impulses.clear(); pings={}; lock={}; last_ping=-4000;
        // Keep the clock, gates and route identity identical. Stagger only the
        // start positions across the first gate if the road has enough space.
        auto grid=route;
        const auto& gate=grid.gates.front();
        int index=0;
        for (int i=0;i<me;++i) index+=room.players[i].here;
        const double lane=(index-(room.count()-1)*.5)*1.45;
        const auto x=grid.start_pos.x+gate.side.x*lane,z=grid.start_pos.z+gate.side.z*lane;
        if (room.format==District) {
            auto& d=*scene();
            grid.start_pos={d.x,ctx.world.ride_elevation(d.x,d.z)+.041,d.z};
            grid.start_heading=d.heading;
        } else if (std::abs(lane)+.7<=gate.half_width && ctx.world.safe_to_ride(x,z,false,false)) {
            grid.start_pos.y+=ctx.world.ride_elevation(x,z)-ctx.world.ride_elevation(grid.start_pos.x,grid.start_pos.z);
            grid.start_pos.x=x;
            grid.start_pos.z=z;
        }
        launch=FriendsLaunch{{std::move(grid),room.vehicle,parts,room.sky.at_start().sample().wet>=.32f,room.traffic,budget,setup},
            std::max(1,int(std::round(delay*.12))),room.mode?std::optional{RideMode(room.mode-1)}:std::nullopt};
        reported=false;
        pending_result=0;
        tracks={};
        poses.clear();
        dirty=true;
    }
    bool receive_state(Link& link,std::istringstream& in,const BudgetContext& ctx,Time now) {
        State next;
        int id,budget,vehicle,delay;
        string code;
        double elapsed_sky;
        if (!(in>>id>>next.version>>next.phase>>next.format>>next.round>>next.traffic) ||
            !read_sky(in,next.sky) || !(in>>elapsed_sky) || !(elapsed_sky>=0 && elapsed_sky<=1e12) ||
            !(in>>budget>>vehicle>>next.mode>>next.collision>>next.illegal>>next.random_budget>>next.tuning
                >>next.cap>>next.hunter>>next.minimum>>next.maximum>>next.custom>>delay>>code) || next.mode<0 || next.mode>3 ||
            id<1 || id>=capacity || (me>=0 && me!=id) || next.version<room.version || next.version>1000000000 ||
            next.phase<Lobby || next.phase>Tuning || next.format<Single || next.format>District ||
            next.hunter<-1 || next.hunter>=capacity || (next.tag() && next.phase==Race && next.hunter<0) ||
            next.tuning<0 || next.tuning>180 || next.cap<0 || !next.valid_limits() ||
            next.round<0 || next.round>rounds[next.format] || next.traffic<0 || next.traffic>3 ||
            budget<0 || budget>int(BudgetClass::Open) || vehicle<0 || vehicle>1 || delay<0 || delay>(next.phase==Tuning?180000:5000)) return false;
        next.budget=BudgetClass(budget);
        next.vehicle=VehicleId(vehicle);
        if (next.format==District) {
            auto& d=next.district;
            const auto* scene=district_scene(ctx.world.campus(),ctx.world.map_revision());
            auto course=scene?find_official_course(ctx.courses,scene->course,false,1):nullptr;
            if (!course || code!=course->route.route_code || next.vehicle!=VehicleId::Bike ||
                next.traffic || next.collision || next.tuning || next.random_budget || next.illegal ||
                next.limit()>=0 || next.phase==Tuning ||
                !(in>>d.runner>>d.trigger>>d.at>>d.exit>>d.winner) ||
                d.runner<-1 || d.runner>=capacity || d.trigger<-1 || d.trigger>1 ||
                d.at<0 || d.at>=district_limit || (d.exit!=-1 && d.exit!=2 && d.exit!=3) ||
                d.winner<-1 || d.winner>=capacity ||
                (next.phase!=Lobby && (d.runner<0 || next.hunter<0 || d.runner==next.hunter))) return false;
        }
        for (auto& p:next.players) {
            if (!(in>>p.here>>p.ready>>p.result>>p.wins>>p.points>>p.finishes>>p.total>>p.stock>>p.cloak_start>>p.offline) ||
                p.cloak_start< -1 || p.cloak_start>duration_ms ||
                p.result<-1 || p.result>12120000 || p.wins<0 || p.points<0 || p.finishes<0 || p.total<0) return false;
            if (p.ready && (!p.here || !read_build(in,next,p.parts,p.tuning))) return false;
        }
        if (!end(in) || !next.players[id].here || !next.players[0].here || tickets[id].empty()) return false;
        if (next.format==District && next.count()>2) return false;
        if (me<0 && next.phase!=Lobby) return false;
        const bool starting=next.phase==Race && room.phase!=Race;
        const bool tuning=next.phase==Tuning && room.phase!=Tuning;
        if (starting || tuning) {
            if (me<0 || next.version!=room.version+1 || next.round!=room.round+int(starting) ||
                next.vehicle!=room.vehicle || next.budget!=room.budget || next.traffic!=room.traffic ||
                next.sky!=room.sky || next.format!=room.format || next.mode!=room.mode ||
                next.collision!=room.collision || next.illegal!=room.illegal || next.tuning!=room.tuning ||
                next.minimum!=room.minimum || next.maximum!=room.maximum || next.custom!=room.custom ||
                next.random_budget!=room.random_budget || code!=route.route_code || ctx.vehicle!=room.vehicle ||
                tuning!=room.before_tuning()) return false;
            if (room.phase!=Tuning && ((!room.startable() && !reconnecting()) || accepted_version!=room.version)) return false;
            if (starting) {
                const auto& racer=next.players[id];
                if (!racer.ready || next.cap!=room.cap) return false;
                if (racer.stock) {
                    if (room.phase!=Tuning || racer.parts!=BikeParts{} || racer.tuning!=DrivingTuning{}) return false;
                } else if (accepted_version!=room.version || !eligible(ctx) || !unchanged(ctx) || racer.parts!=parts || racer.tuning!=setup) return false;
            }
            if (tuning) deadline=now+std::chrono::milliseconds(delay);
        }
        if (me<0 || code!=route.route_code) {
            if ((next.phase!=Lobby && !(next.phase==Between && next.format==Blind)) || !set_course(ctx,code)) return false;
        }
        if (room.phase==Race && next.phase==Race && (next.version!=room.version || code!=route.route_code ||
            next.vehicle!=room.vehicle || next.format!=room.format || next.round!=room.round ||
            next.hunter!=room.hunter || next.sky!=room.sky || next.players[id].parts!=parts || next.players[id].tuning!=setup)) return false;
        if ((room.phase==Race)!=(next.phase==Race)) tracks={};
        for(int i=0;i<capacity;++i)
            if (!next.players[i].here || next.players[i].offline) tracks[i]={};
        sky_origin=now-std::chrono::milliseconds(std::int64_t(elapsed_sky));
        room=next;
        me=link.seat=id;
        if (reconnecting()) {
            retry_until={};
            if (room.phase==Race && !starting && pending_result && !room.players[id].result)
                link.queue("RESULT "+to_string(room.version)+" "+to_string(pending_result));
            if (room.phase!=Race && room.phase!=Done && accepted_version==room.version && !room.players[id].ready
                && eligible(ctx) && unchanged(ctx)) ready(ctx,true);
        }
        dirty=true;
        notice.clear();
        if (starting) {
            go=now+std::chrono::milliseconds(delay);
            kickoff(ctx,delay);
        }
        return true;
    }
    void ready(const BudgetContext& ctx,bool enable) {
        accepted_version=enable?room.version:0;
        if (enable) {
            parts=ctx.parts;
            setup=ctx.tuning;
            skins[me]=skin;
            if (!host()) send_skin(*links.front(),me);
        }
        if (host()) {
            room.players[me].ready=enable;
            room.players[me].parts=parts;
            room.players[me].tuning=setup;
            publish();
        } else {
            std::ostringstream out;
            out<<"READY "<<room.version<<" "<<enable;
            if (enable) write_build(out,parts,setup);
            links.front()->queue(out.str());
        }
    }
    void send_skin(Link& link,int id) {
        auto& cached=sent_skins[host()?link.seat:0][id];
        const string hash=skins[id]?skins[id]->hash:"";
        if (hash==cached) return;
        cached=hash;
        link.queue("SKIN "+to_string(id)+" "+(skins[id]?skins[id]->json:"-"));
    }
    void send_skins(Link& link) {
        for (int i=0;i<capacity;++i)
            if (room.players[i].here && i!=link.seat) send_skin(link,i);
    }
    void start(const BudgetContext& ctx, Time now) {
        room.begin_round();
        for (auto& peer:links) if (peer->seat>=0) send_skins(*peer);
        go=now+5s;
        kickoff(ctx,5000);
        publish();
    }
    void finish(int result) {
        if (reported || room.phase!=Race || room.players[me].result) return;
        reported=true;
        if (host()) { room.players[me].result=result; publish(); }
        else {
            pending_result=result;
            if (!reconnecting()) links.front()->queue("RESULT "+to_string(room.version)+" "+to_string(result));
        }
    }

    void cloak(int id,Time now) {
        int t=elapsed(now);
        auto& p=room.players[id];
        if (!chasing() || room.format==District || id==room.hunter || p.result || t<0 || t>=duration_ms ||
            (p.cloak_start>=0 && t-p.cloak_start<cooldown_ms)) return;
        p.cloak_start=t;
        publish();
    }
    // The TCP relay binds each impulse to its sender and to the current round.
    // Timestamps use the shared start clock, independent of device wall time.
    void contact(int from,int to,double at,double x,double z,Time now) {
        if (from<0 || from>=capacity || to<0 || to>=capacity || from==to ||
            !room.collision || room.phase!=Race || !room.players[from].here || !room.players[to].here ||
            room.players[from].result || room.players[to].result || at<0 ||
            !(std::abs(elapsed(now)-at)<=650 && std::hypot(x,z)<=6+8*std::numeric_limits<double>::epsilon()) ||
            (!x && !z)) return;
        if (to==me) {
            if (impulses.size()<capacity) impulses.emplace_back(from,Vec3{x,0,z});
        } else {
            std::ostringstream out;
            out<<std::setprecision(17)<<"HIT "<<room.version<<" "<<from<<" "<<to<<" "<<at<<" "<<x<<" "<<z;
            for (auto& peer:links) if (peer->seat==to || !host()) peer->queue(out.str());
        }
    }
    bool command(Link& peer,std::istringstream& in,const string& op,Time now) {
        if (peer.seat<0) {
            string key,map,rev,ticket;
            if (op!="HELLO4" || !(in>>key>>map>>rev>>ticket) || !end(in) || key!=endpoint.code) return false;
            auto reject=[&](const string& reason) {
                peer.queue(reason);
                peer.flush();
                return false;
            };
            if (ticket=="-") {
                if (room.phase!=Lobby) return reject("BUSY");
                if (room.count()==(room.format==District?2:capacity)) return reject(room.format==District?"DUEL":"FULL");
                for (int i=1;i<capacity;++i) if (!room.players[i].here) {
                    peer.seat=i;
                    tickets[i]=room_code()+room_code()+room_code()+room_code();
                    break;
                }
            } else {
                for (int i=1;i<capacity;++i) if (tickets[i]==ticket && room.players[i].here &&
                    (!room.players[i].offline || now<expires[i])) {
                    // A peer may reconnect before the old half-open socket times out.
                    for (auto& old:links) if (old->seat==i) { old->seat=-1; old->reset(); }
                    peer.seat=i;
                    break;
                }
                if (peer.seat<0) return reject("EXPIRED");
            }
            const int id=peer.seat;
            room.players[id].here=true;
            room.players[id].offline=false;
            expires[id]={};
            peer.queue("TICKET "+to_string(id)+" "+tickets[id]);
            if (map!=route.campus || rev!=route.map_revision) request_map(peer);
            publish();
            return true;
        }
        if (op=="LEAVE" && end(in)) {
            disconnect(std::exchange(peer.seat,-1));
            return false;
        }
        if (op=="ARRIVED") {
            string map,rev;
            if (!(in>>map>>rev) || !end(in) || !peer.waiting_map || map!=route.campus || rev!=route.map_revision) return false;
            peer.waiting_map=false;
            publish();
            return true;
        }
        int version;
        if (!(in>>version)) return false;
        if (version!=room.version || peer.waiting_map) return true;
        auto& p=room.players[peer.seat];
        if (op=="CLOAK" && end(in)) { cloak(peer.seat,now); return true; }
        if (op=="READY" && (room.phase==Lobby || room.phase==Between || room.phase==Tuning)) {
            if (room.phase==Tuning && now>=deadline) return true;
            bool enable;
            if (!(in>>enable)) return false;
            if (enable && !read_build(in,room,p.parts,p.tuning)) return false;
            if (!end(in)) return false;
            p.ready=enable;
            publish();
            return true;
        }
        if (op=="RESULT" && room.phase==Race) {
            int duration;
            if (!(in>>duration) || !end(in)) return false;
            if (p.result) return true;
            if (duration!=-1 && (chasing() || duration<1 || duration>limit_ms(route)+120000 || now<go || ms(now,go)>=limit_ms(route))) return false;
            p.result=duration;
            publish();
            return true;
        }
        return false;
    }

    bool receive(Link& peer,const string& line,const BudgetContext& ctx,Time now) {
        if (line=="PING") return peer.seat>=0;
        std::istringstream in(line);
        string op;
        if (!(in>>op)) return false;
        if (op=="SKIN" && peer.seat>=0) {
            int id;
            if (!(in>>id) || id<0 || id>=capacity || id==me || (host() && id!=peer.seat) || in.get()!=' ') return false;
            if (room.phase==Race) return true;
            string json;
            if (!std::getline(in,json)) return false;
            try {
                if (json=="-") skins[id].reset();
                else if (!skins[id] || skins[id]->json!=json) skins[id]=parse_skin(json);
            } catch (const std::exception&) { skins[id].reset(); }
            if (host()) for (auto& other:links)
                if (other->seat>=0 && other->seat!=id && !other->waiting_map) send_skin(*other,id);
            return true;
        }
        if (op=="HIT" && peer.seat>=0) {
            int version,from,to;
            double at,x,z;
            if (line.size()>200 || !(in>>version>>from>>to>>at>>x>>z) || !end(in) ||
                (host()?from!=peer.seat:to!=me)) return false;
            if (version==room.version) contact(from,to,at,x,z,now);
            return true;
        }
        if ((op=="POSE" || op=="RIDE") && peer.seat>=0) {
            int version,id;
            if (!(in>>version>>id) || id<0 || id>=capacity || id==me || (host() && id!=peer.seat)) return false;
            const bool cruising=op=="RIDE";
            if (peer.waiting_map || !destination.empty() || route.campus.empty() || version!=room.version ||
                cruising!=(room.phase!=Race) || !room.players[id].here || room.players[id].offline ||
                (!cruising && room.players[id].result)) return true;
            int vehicle=int(room.vehicle);
            if (cruising && (!(in>>vehicle) || vehicle<0 || vehicle>1)) return false;
            RivalPose p;
            auto& a=p.position;
            if (!(in>>a.x>>a.y>>a.z>>p.heading>>p.speed>>p.travel>>p.steering>>p.progress) || !read_motion(in,p.motion) ||
                !(std::abs(a.x)<100000 && std::abs(a.y)<100000 && std::abs(a.z)<100000 &&
                  std::abs(p.heading)<1e6 && std::abs(p.speed)<1000 && std::abs(p.travel)<1e7 &&
                  std::abs(p.steering)<100 && p.progress>=0 && p.progress<=route.gates.size())) return false;
            p.vehicle=VehicleId(vehicle);
            p.seat=id;
            p.skin=skins[id];
            p.name=name(id);
            p.paint=paints[id];
            p.side={-std::sin(p.heading),0,std::cos(p.heading)};
            tracks[id].push(p,now);
            if (host()) for (auto& other:links)
                if (other->seat>=0 && other->seat!=id && !other->waiting_map) other->queue(line,true);
            return true;
        }
        if (host()) return command(peer,in,op,now);
        if (op=="TICKET") {
            int id;
            string ticket;
            if (peer.seat>=0 || !(in>>id>>ticket) || !end(in) || id<1 || id>=capacity ||
                ticket.size()!=32 || (me>=0 && (me!=id || tickets[id]!=ticket))) return false;
            tickets[id]=ticket;
            peer.seat=id;
            return true;
        }
        if (op=="STATE") return receive_state(peer,in,ctx,now);
        if (op=="CLOSE") notice="房主已解散房间";
        if (op=="EXPIRED") notice="重连已超时，席位已释放";
        if (op=="DUEL") notice="街区捉人仅限两人";
        if (op=="FULL") notice="房间已有四人";
        if (op=="BUSY") notice="比赛已经开始，请等待房主重开";
        if (op=="MAP") {
            string map,rev;
            if (peer.seat<0 || room.phase!=Lobby || !(in>>map>>rev) || !end(in) || map.size()>24 ||
                map.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=string::npos || rev.size()>64) return false;
            if (map==ctx.world.campus()) {
                notice="与房主的地图版本不一致";
                return false;
            }
            destination=map;
            revision=rev;
            dirty=true;
            return true;
        }
        return false;
    }
    void send_pose(const Rider& rider,int gate) {
        auto& p=rider.position;
        const auto m=ghost_motion(rider);
        std::ostringstream wire;
        wire<<std::setprecision(10)<<(room.phase==Race?"POSE ":"RIDE ")<<room.version<<" "<<me<<" ";
        if (room.phase!=Race) wire<<int(local_vehicle)<<" ";
        wire<<p.x<<" "<<p.y<<" "<<p.z<<" "
            <<rider.heading<<" "<<rider.speed<<" "<<rider.travel<<" "<<rider.steering<<" "<<gate
            <<" "<<m.lean<<" "<<m.pitch<<" "<<m.stand<<" "<<m.tuck<<" "<<m.pedal<<" "<<m.front<<" "<<m.rear<<" "<<m.foot;
        for (auto& other:links) if (other->seat>=0 && !other->waiting_map) other->queue(wire.str(),true);
    }
    void disconnect(int id) {
        if (id<0) return;
        auto& p=room.players[id];
        skins[id].reset();
        tickets[id].clear();
        expires[id]={};
        tracks[id]={};
        p.offline=false;
        sent_skins[id]={};
        if (room.phase==Lobby) p={};
        else {
            p.here=p.ready=false;
            if (!p.result) p.result=-1;
            if ((room.phase==Between || room.phase==Tuning) && room.count()<2) room.phase=Done;
        }
        notice=name(id)+" 已离开";
        publish();
    }
    void chase_step(MapWorldQuery& world,const Rider& rider,Time now) {
        const int t=elapsed(now);
        const int hunter=room.hunter;
        auto position=[&](int id)->std::optional<Vec3> {
            if (id==me) return rider.position;
            const auto& samples=tracks[id].samples;
            if (samples.empty() || ms(now,samples.back().at)>fresh_ms) return {};
            return samples.back().pose.position;
        };
        const bool district=room.format==District;
        if (district && t>=0 && t<district_limit) {
            auto& d=room.district;
            if (const auto runner=position(d.runner); runner && d.sample(*scene(),runner->x,runner->z,t))
                publish();
            if (d.exit>=0) return;
        }
        const auto origin=position(hunter);
        if (!origin || t<room.lead() || t>=room.duration() || room.players[hunter].result) return;
        int target=-1;
        double nearest=std::numeric_limits<double>::infinity();
        for (int i=0;i<capacity;++i) {
            const auto& p=room.players[i];
            if (i==hunter || !p.here || p.result) continue;
            if (const auto runner=position(i)) {
                double d=std::hypot(runner->x-origin->x,runner->z-origin->z);
                if (d<nearest && clear_sight(world,*origin,*runner,d,district?catch_distance:3.5)) { nearest=d; target=i; }
            }
        }
        if (lock.step(target,nearest,t)) {
            room.players[target].result=t;
            lock={};
            publish();
        }
    }
    // Browsing a room is also a free ride. The race's checkpoints, impulses,
    // visibility rules and results have no effect outside an active round.
    void cruise(const Rider& rider,Time now) {
        if (reconnecting()) return;
        if (skins[me]!=skin) {
            skins[me]=skin;
            if (host()) {
                for (auto& link:links)
                    if (link->seat>=0 && !link->waiting_map) send_skin(*link,me);
            } else send_skin(*links.front(),me);
        }
        if (room.count()>1 && ms(now,sent)>=pose_period) {
            sent=now;
            send_pose(rider,0);
        }
        for(int i=0;i<capacity;++i) {
            const auto& p=room.players[i];
            if(i==me || !p.here || p.offline || !tracks[i].visible(now)) continue;
            auto pose=tracks[i].sample(now);
            pose.pose_age_ms=ms(now,tracks[i].samples.back().at);
            radar.push_back(pose.position);
            poses.push_back(std::move(pose));
        }
    }
    void sample_peers(MapWorldQuery& world,const Rider& rider,Time now) {
        const int t=elapsed(now);
        if (room.format==District) {
            const auto& d=room.district;
            auto mark=[&](int index) {
                const auto& zone=scene()->zones[index];
                radar.push_back({zone.x,0,zone.z});
            };
            if (me==d.runner) {
                const int first=d.trigger<0?0:2;
                mark(first); mark(first+1);
            } else if (d.trigger>=0 && t-d.at<clue_ms) mark(d.trigger);
        }
        const bool ping=chasing() && t-last_ping>=4000;
        if (ping) { pings={}; last_ping=t; }
        for (int i=0;i<capacity;++i) {
            auto& p=room.players[i];
            if (i==me || !p.here || p.offline || p.result || !tracks[i].visible(now)) continue;
            auto pose=tracks[i].sample(now);
            pose.pose_age_ms=ms(now,tracks[i].samples.back().at);
            if (room.format==District) {
                // The hunter cannot see the runner during the lead. Keep the
                // same received samples for the post-round replay only.
                if (pose.pose_age_ms<=fresh_ms) district_replay.push_back(pose);
                const auto& a=rider.position;
                const auto& b=pose.position;
                if (t<0 || locked() || pose.pose_age_ms>fresh_ms ||
                    !clear_sight(world,a,b,std::hypot(a.x-b.x,a.z-b.z),reveal_distance)) continue;
            } else if (!chasing()) radar.push_back(pose.position);
            else {
                if (pose.pose_age_ms>fresh_ms) continue;
                const bool hunter=me==room.hunter;
                if (hunter || i==room.hunter) {
                    const double d=std::hypot(pose.position.x-rider.position.x,pose.position.z-rider.position.z);
                    const bool cloaked=p.cloak_start>=0 && t<p.cloak_start+cloak_ms;
                    if (ping && !cloaked) pings[i]=pose.position;
                    if (d<=(hunter?55:85)) radar.push_back(pose.position);
                    else {
                        if (!cloaked && pings[i]) radar.push_back(*pings[i]);
                        if (hunter || !room.players[me].result) continue;
                    }
                    if (!hunter) pose.name="捉人者";
                }
            }
            poses.push_back(std::move(pose));
        }
    }
    void update(const BudgetContext& ctx,const Rider& rider,const TimeTrialSession& trial) {
        if(!closing.empty()) {
            auto t=Clock::now();
            std::erase_if(closing,[&](auto& link){return link->drain(t);});
        }
        if (!active()) return;
        local_vehicle=ctx.vehicle;
        auto now=Clock::now();
        if (me>=0 && !route.campus.empty() && (ctx.world.campus()!=route.campus || ctx.world.map_revision()!=route.map_revision)) {
            fail("地图已切换，已离开房间");
            return;
        }
        if (host()) {
            for (int i=1;i<capacity;++i)
                if (room.players[i].offline && now>=expires[i]) disconnect(i);
            accept_one();
        }
        if (reconnecting()) {
            if (now>=retry_until) { fail("重连超时，请重新加入房间"); return; }
            if (links.empty() && now>=next_retry) {
                next_retry=now+500ms;
                dial(ctx);
            }
        }
        for (auto it=links.begin();it!=links.end();) {
            auto& link=**it;
            bool rejected=false;
            if (link.pump(now,[&](const string& line){
                rejected=!receive(link,line,ctx,now);
                return !rejected;
            })) { ++it; continue; }
            if (!host()) {
                if (me<0 || rejected || loading) {
                    close_room(!notice.empty()?notice:me<0?"未能加入，请检查邀请和游戏版本":"与房主的房间状态不一致");
                    return;
                }
                if (!reconnecting()) {
                    retry_until=now+grace;
                    next_retry=now+250ms;
                    dirty=true;
                    tracks={}; impulses.clear(); pings={};
                }
            } else if (link.seat>=0) {
                const int id=link.seat;
                if (rejected) disconnect(id);
                else {
                    room.players[id].offline=true;
                    expires[id]=now+grace;
                    tracks[id]={}; pings[id].reset();
                    publish();
                }
            }
            it=links.erase(it);
        }
        if (ms(now,heartbeat)>2000) {
            heartbeat=now;
            for (auto& peer:links) if (peer->seat>=0) peer->queue("PING");
        }
        if (me<0 || !destination.empty() || route.campus.empty()) {
            if (host() && broadcast) snapshot(now);
            for (auto& peer:links) peer->flush();
            return;
        }
        auto& local=room.players[me];
        district_replay.clear();
        poses.clear();
        radar.clear();
        if (room.phase==Race) {
            if (!launch && !reported && !local.result) {
                if (!trial.isolated() || trial.active_route().route_code!=route.route_code ||
                    (trial.phase()!=TrialPhase::Countdown && trial.phase()!=TrialPhase::Racing &&
                     trial.phase()!=TrialPhase::Finished)) finish(-1);
                else if (!chasing() && trial.phase()==TrialPhase::Finished && now>=go)
                    finish(std::max(1,int(std::round(trial.last_finish_ms()))));
                else if (!reconnecting() && ms(now,sent)>=pose_period) { sent=now; send_pose(rider,trial.next_gate()); }
            }
            if (host()) {
                if (chasing()) chase_step(ctx.world,rider,now);
                else if (ms(now,go)>=limit_ms(route))
                    for (auto& p:room.players) if (p.here && !p.result) p.result=-1;
                if (room.settle(elapsed(now))) {
                    tracks={};
                    if (room.phase==Between && room.format==Blind) draw_route(ctx);
                    launch.reset();
                    publish();
                }
            }
            if (room.phase==Race) sample_peers(ctx.world,rider,now);
            if (chasing() && int(std::floor(ms(now,go)/1000))!=clock_label) {
                clock_label=int(std::floor(ms(now,go)/1000));
                dirty=true;
            }
        } else {
            cruise(rider,now);
            if (!reconnecting() && local.ready && accepted_version==room.version && (!eligible(ctx) || !unchanged(ctx))) ready(ctx,false);
            if (room.phase==Tuning) {
                auto left=int(std::ceil(ms(deadline,now)/1000));
                if (clock_label!=left) { clock_label=left; dirty=true; }
                if (host() && room.online() && (now>=deadline || room.startable())) start(ctx,now);
            }
        }
        if (host() && broadcast) snapshot(now);
        for (auto& link:links) link->flush();
    }

    void select(const string& id,const BudgetContext& ctx,string clipboard) {
        dirty=true;
        notice.clear();
        if (!active()) {
            if (id=="address") {
                addresses=interfaces();
                address=(address+1)%int(addresses.size());
                if (addresses.size()==1) notice="当前只找到本机地址";
            } else if (id=="host") open(ctx);
            else if (id=="join") join(ctx,std::move(clipboard));
            return;
        }
        if (id=="leave") { close_room("已离开房间"); return; }
        if (me<0 || reconnecting() || !destination.empty() || route.campus.empty()) return;
        if (!maps.empty()) {
            for (const auto& [map,title]:maps) if (id=="map:"+map && map!=ctx.world.campus() &&
                host() && room.phase==Lobby) destination=map;
            maps.clear();
            return;
        }
        if (id=="cloak" && chasing() && room.format==Chase) {
            if (host()) cloak(me,Clock::now());
            else links.front()->queue("CLOAK "+to_string(room.version));
            return;
        }
        if (id=="retire") { finish(-1); return; }
        if (id=="copy") { notice="邀请已复制"; return; }
        if (room.phase==Race) return;
        if (room.phase==Tuning && Clock::now()>=deadline) return;
        if (id=="ready" && room.phase!=Done && (room.players[me].ready || eligible(ctx))) {
            ready(ctx,!room.players[me].ready);
            return;
        }
        if (!host()) return;
        if (id=="start" && room.phase!=Tuning && room.startable() && eligible(ctx) && unchanged(ctx)) {
            if (room.before_tuning()) {
                room.cap=room.random_budget?std::uniform_int_distribution<int>(room.minimum,room.maximum)(random):0;
                deadline=Clock::now()+std::chrono::seconds(room.seconds());
                room.phase=Tuning;
                room.reset_ready();
            } else start(ctx,Clock::now());
        } else if (id=="again" && room.phase==Done) {
            room.phase=Lobby;
            room.round=0;
            room.hunter=-1;
            room.district={};
            room.cap=0;
            if (room.format==Blind) draw_route(ctx);
            for (auto& p:room.players) { bool offline=p.offline; p={p.here}; p.offline=offline; }
            room.reset_ready();
        } else if (room.phase==Lobby) {
            if (id=="format") {
                room.format=(room.format+1)%(District+1);
                if (room.format==District) {
                    const auto* d=scene();
                    const auto* c=d?find_official_course(ctx.courses,d->course,false,1):nullptr;
                    if (!c || room.count()>2 || !set_course(ctx,c->route.route_code)) {
                        room.format=Single;
                        notice="街区捉人需两人和支持的地图，已返回单场";
                    } else {
                        room.vehicle=VehicleId::Bike;
                        room.traffic=room.tuning=0;
                        room.collision=room.random_budget=room.illegal=false;
                        room.custom=-1;
                        room.budget=BudgetClass::Open;
                    }
                } else if (room.format==Single) room.vehicle=ctx.vehicle;
                if (room.format==Blind) draw_route(ctx);
                else if (room.format==Chase && ctx.selected) set_course(ctx,route_variant_code(*ctx.selected));
            }
            else if (room.format==District && id!="weather" && id!="mode") return;
            else if (id=="collision") room.collision=!room.collision;
            else if (id=="illegal") room.illegal=!room.illegal;
            else if (id=="random") {
                room.random_budget=!room.random_budget;
                room.minimum=300;
                room.maximum=room.budget==BudgetClass::Cap400?400:700;
                room.custom=-1;
            }
            else if (id=="custom") {
                if (!read_budget(std::move(clipboard),room)) {
                    notice="请复制整数或范围，如 550 或 0-300";
                    return;
                }
            }
            else if (id=="tuning") room.tuning=(room.seconds()+30)%210;
            else if (id=="mode") room.mode=(room.mode+1)%4;
            else if (id=="traffic") room.traffic=(room.traffic+1)%4;
            else if (id=="weather") {
                room.sky.mode=room.sky.sample().wet>=.32f?SkyMode::Clear:SkyMode::Showers;
                room.sky.phase=0;
            } else if(id=="sky") {
                room.sky=ctx.sky;
                room.sky.wind_clock=0;
                sky_origin=Clock::now();
            }
            else if (id=="budget") {
                room.custom=-1;
                if (room.random_budget) {
                    room.minimum=room.maximum==300?300:0;
                    room.maximum=room.minimum==0?300:700;
                } else room.budget=BudgetClass((int(room.budget)+1)%3);
            }
            else if (id=="route" && room.format!=Blind) {
                if (!ctx.selected || !set_course(ctx,route_variant_code(*ctx.selected))) {
                    notice="请先按 L 选择一条内置或工坊赛道";
                    return;
                }
            } else if (id=="import" && room.format!=Blind) {
                const auto last=clipboard.find_last_not_of(" \n\r\t");
                if (last==string::npos || last>=12000 || !set_course(ctx,clipboard.substr(0,last+1))) {
                    notice="请复制本图可用的完整 R1 路线码";
                    return;
                }
            } else return;
            room.cap=0;
            room.reset_ready();
            if (notice.empty()) notice="规则已更新，请全员重新准备";
        } else return;
        publish();
    }

    string conditions() const {
        const auto& s=room.sky;
        const auto weather=s.mode==SkyMode::Showers?"雨天（小雨）":s.mode==SkyMode::Rain?"雨天（大雨）":sky_label(s.mode);
        return s.time_label()+" "+weather+(s.wind.speed?
            " "+std::string(s.wind.label())+std::to_string(s.wind.speed)+"m/s"+(s.wind.gusts?"阵风":""):"");
    }
    string tuning_hud() const {
        const int left=std::max(0,int(std::ceil(ms(deadline,Clock::now())/1000)));
        return "限时改车  "+to_string(left)+" 秒  "+cap_label();
    }
    string cap_label() const {
        if (room.random_budget && room.before_tuning())
            return "随机 ¥"+to_string(room.minimum)+" 至 "+to_string(room.maximum);
        if (room.random_budget || room.custom>=0) return "预算 ¥"+to_string(room.limit());
        return budget_class_label(room.budget);
    }
    JourneyPage page(const BudgetContext& ctx) const {
        JourneyPage page{"好友联机","二至四人局域网同游与竞速",notice};
        auto add=[&](string title,string detail,string id,bool enabled=true) {
            page.rows.push_back({std::move(title),std::move(detail),std::move(id),enabled});
        };
        if (!active()) {
            if (page.body.empty()) page.body="加入时自动切换地图。跨设备建房请选局域网地址。";
            add("创建房间","进房即可同游，随时选择路线发车","host");
            add("加入房间","从剪贴板读取好友发来的完整邀请","join");
            add("房主地址  "+addresses[address],address?"点击切换本机网卡":"仅本机，点击切换局域网地址","address");
            return page;
        }
        if (!maps.empty()) {
            page.title="更换房间地图";
            page.body="换图后全员需要重新准备，可按 L 重新选线";
            for (auto& [map,title]:maps) add(title,"切换到此地图","map:"+map,map!=ctx.world.campus());
            add("取消","","cancel");
            return page;
        }
        if (me<0 || !destination.empty() || route.campus.empty() || reconnecting()) {
            page.body=!destination.empty()?"正在加载房间地图  "+destination:
                reconnecting()?"正在重新连接房主，比赛继续计时":"正在连接房主";
            add("取消连接","","leave");
            return page;
        }
        auto& p=room.players[me];
        page.title=room.phase==Tuning?tuning_hud():room.phase==Done?"比赛结束":room.phase==Between?"本轮成绩":room.phase==Race?"比赛进行中":"好友房间";
        page.subtitle=route.name+"  "+formats[room.format]+"  "+to_string(room.count())+" 人";
        if (!route.official) page.subtitle+=string(route.reversed?"  反向":"  正向")+"  "+to_string(route.laps)+" 圈";
        if (!page.body.empty()) page.body+="\n";
        const string cap=cap_label();
        page.body+=string(room.vehicle==VehicleId::Bike?"自行车":"摩托车")+"  "+cap
            +"  "+conditions()+"  车流"+densities[room.traffic]+"  驾驶"+modes[room.mode];
        if (room.collision) page.body+="  允许碰撞";
        if (room.illegal) page.body+="  允许魔改";
        if (room.before_tuning()) page.body+="  改车 "+to_string(room.seconds())+" 秒";
        if (room.phase==Tuning) {
            const int cost=build_cost(ctx.vehicle,ctx.parts,BudgetClass::Open,ctx.tuning).total_price;
            page.body+="\n已用 ¥"+to_string(cost)+"  超时未准备将使用原厂车";
        }
        if (room.round && room.phase!=Tuning) page.body+="  第 "+to_string(room.round)+" 轮";
        if (room.format==District) {
            if (room.phase==Between || room.phase==Done) page.body+="\n"+district_result();
            if (room.phase!=Done) {
                const auto& zones=scene()->zones;
                page.body+="\n"+name(chasing()?room.hunter:room.next_hunter())+" 捉人，跑者先行 4 秒，85 秒内撤离";
                page.body+="\n经过 "+string(zones[0].name)+" 或 "+zones[1].name+"，再从 "+zones[2].name+" 或 "+zones[3].name+" 撤离";
            }
        } else if (room.format==Chase && room.phase!=Done) {
            const int next=chasing()?room.hunter:room.next_hunter();
            page.body+=string(room.phase==Between?"\n下轮由":"\n由")+name(next)+" 捉人，其他人先走 6 秒，逃脱 120 秒获胜";
        }
        std::vector<int> order;
        for (int i=0;i<capacity;++i) if (room.players[i].here || room.players[i].result) order.push_back(i);
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return room.score(a)>room.score(b);});
        for (int id:order) {
            auto& player=room.players[id];
            page.body+="\n"+name(id)+(me==id?"（我）":"  ");
            if (!player.here) page.body+="已离开  ";
            else if (player.offline) page.body+="重连中  ";
            if (room.round && room.phase!=Tuning) {
                if (player.result<0) page.body+="退赛";
                else if (!room.tag()) page.body+=player.result>0 ? seconds(player.result) : "骑行中";
                else if (room.format==District && !chasing()) page.body+=seconds(player.result);
                else if (room.hunter==id) page.body+=chasing()?"捉人中":player.result>0?"全部抓获":"未抓全";
                else page.body+=player.result==duration_ms?"逃脱":player.result>0?seconds(player.result)+"被抓":"逃跑中";
                page.body+="  "+to_string(player.wins)+" 胜  "+to_string(player.points)+" 分";
                if (room.phase==Done && (player.finishes || player.points) && room.score(id)==room.score(order.front())) page.body+="  冠军";
            }
            if (player.here && (room.phase==Lobby || room.phase==Between || room.phase==Tuning)) page.body+=player.ready?"  已准备":"  未准备";
        }
        if (room.phase!=Race && room.phase!=Tuning) {
            add("自由同游","骑行中按 F4 或点好友返回房间","cruise");
            if(!host()) add("跟上房主","在房主附近安全的路面集合","meet");
        }
        if (room.phase==Race) {
            if (chasing() && room.format==Chase && room.hunter!=me && !reported && !p.result) {
                const int t=elapsed(Clock::now());
                const bool ready=t>=0 && (p.cloak_start<0 || t-p.cloak_start>=cooldown_ms);
                add("静默滑行","隐藏远处雷达信号 4.5 秒，冷却 22 秒","cloak",ready);
            }
            if (!reported && !p.result) add("退出本轮","等待其他骑手完赛","retire");
        } else if (room.phase==Done) {
            if (host()) add("再来一场","保留房间和赛道，重新计分","again");
        } else {
            const bool ok=eligible(ctx);
            if (ctx.vehicle!=room.vehicle)
                add(room.vehicle==VehicleId::Bike?"切换到自行车":"切换到摩托车","车型与房主一致后可以准备","vehicle");
            add(p.ready?"取消准备":"准备",!ok?"请按房间要求调整车型或预算":room.before_tuning()?"同意进入限时改车，超时未准备使用原厂车":
                p.ready?"已锁定配装":room.phase==Tuning?"全员准备后立即发车":"使用当前配装参赛","ready",p.ready || ok);
            if (host() && room.phase!=Tuning) add(room.before_tuning()?"开始改车":room.phase==Between?"开始下一轮":"开始比赛",
                room.before_tuning()?"至少两人，全员准备后开始倒计时":"至少两人，全员准备后五秒发车","start",room.startable());
            if (host() && room.phase==Lobby) add("复制邀请",endpoint.text(),"copy");
            add("前往车库","调整配装后按 F4 返回房间","garage",!p.ready);
            if (host() && room.phase==Lobby) {
                add("赛制  "+string(formats[room.format]),room.format==Blind?"三轮积分，每轮从本图内置赛道抽签":
                    room.format==Chase?"三轮捉人，靠近并保持视线即可抓获":
                    room.format==District?"两人换位各跑一轮，使用自行车，无车流和碰撞":"点击切换赛制","format");
                add("驾驶模式  "+string(modes[room.mode]),"点击切换，比赛结束后恢复个人设置","mode");
                add("天气  "+conditions(),"点击切换晴天和小雨","weather");
                if(room.format!=District) add("使用个人骑行环境","同步个人时刻、天气和风况","sky");
            }
            if (host() && room.phase==Lobby && room.format!=District) {
                add("预算  "+cap,room.random_budget?"切换 0-300 或 300-700":"点击切换预算上限","budget");
                add("自定义预算","复制固定金额或随机范围，如 550 或 150-650，再点此处","custom");
                add(room.random_budget?"随机预算  开":"随机预算  关","每轮抽取额度，至少留 30 秒改车","random");
                add("限时改车  "+(room.seconds()?to_string(room.seconds())+" 秒":string("关闭")),
                    "点击切换时长，最长 180 秒","tuning");
                add(room.illegal?"魔改件  允许":"魔改件  禁用","点击切换，预算限制仍然生效","illegal");
                add(room.collision?"骑手碰撞  开":"骑手碰撞  关","点击切换骑手之间的碰撞","collision");
                add("车流  "+string(densities[room.traffic]),"点击切换密度","traffic");
                if (room.format!=Blind) {
                    add("更换赛道","按 L 选线后返回此处确认","route",ctx.selected && !ctx.selected->route_code.empty());
                    add("导入路线码","复制当前地图的 R1 路线码后点击","import");
                }
                add("更换房间地图","好友将自动跟随，换图后需重新准备","maps",
                    std::none_of(links.begin(),links.end(),[](auto& link){return link->waiting_map;}));
            }
        }
        add(host()?"解散房间":"离开房间",host()?"本场联机将结束":"退出当前房间","leave");
        return page;
    }
};

FriendsRoom::FriendsRoom():impl_(std::make_unique<Impl>()) {}
FriendsRoom::~FriendsRoom()=default;
void FriendsRoom::show_maps(Maps maps) {
    if (impl_->host() && impl_->room.phase==Lobby && impl_->destination.empty()) {
        impl_->maps=std::move(maps);
        impl_->dirty=true;
    }
}
std::string FriendsRoom::begin_map_load() {
    auto& s=*impl_;
    if (s.loading || s.destination.empty()) return {};
    s.loading=true;
    return s.destination;
}
bool FriendsRoom::loading_map() const { return impl_->loading; }
bool FriendsRoom::accept_map(const MapWorldQuery& world) const { return impl_->accepts_map(world); }
void FriendsRoom::map_loaded(const BudgetContext& ctx) { impl_->loaded(ctx); }
void FriendsRoom::reconnect() {
    if (impl_->me>0 && !impl_->links.empty()) impl_->links.front()->reset();
}
bool FriendsRoom::reconnecting() const { return impl_->reconnecting(); }
FriendsRoom::ChaseResult FriendsRoom::chase_result() const {
    ChaseResult result;
    const auto& r=impl_->room;
    if (r.tag() && (r.phase==Between || r.phase==Done)) {
        if (r.format==District) result.caption=impl_->district_result();
        result.round=r.round;
        result.hunter=r.hunter;
        result.me=impl_->me;
        for (int i=0;i<capacity;++i) result.results[i]=r.players[i].result;
    }
    return result;
}
JourneyPage FriendsRoom::page(const BudgetContext& ctx) const { return impl_->page(ctx); }
void FriendsRoom::select(const string& id,const BudgetContext& ctx,string text) { impl_->select(id,ctx,std::move(text)); }
string FriendsRoom::invite() const { return impl_->host()?impl_->endpoint.text():string{}; }
void FriendsRoom::update(const BudgetContext& ctx,const Rider& r,const TimeTrialSession& tt) { impl_->update(ctx,r,tt); }
std::optional<FriendsLaunch> FriendsRoom::take_launch() { return std::exchange(impl_->launch,{}); }
bool FriendsRoom::active() const { return impl_->active(); }
bool FriendsRoom::needs_update() const { return active() || !impl_->closing.empty(); }
bool FriendsRoom::racing() const { return impl_->room.phase==Race; }
bool FriendsRoom::changed() { return std::exchange(impl_->dirty,false); }
Vec3 FriendsRoom::traffic_spawn() const { return impl_->route.start_pos; }
void FriendsRoom::set_skin(SkinPtr skin) { impl_->skin=std::move(skin); }
int FriendsRoom::seat() const { return impl_->me; }
int FriendsRoom::cap() const {
    auto& r=impl_->room;
    if (!active() || r.before_tuning() || r.phase==Done) return -1;
    return r.limit();
}
bool FriendsRoom::collision() const { return impl_->room.collision; }
bool FriendsRoom::chasing() const { return impl_->chasing(); }
bool FriendsRoom::district() const { return impl_->room.format==District; }
bool FriendsRoom::locked() const { return impl_->locked(); }
const std::vector<Vec3>& FriendsRoom::radar() const { return impl_->radar; }
void FriendsRoom::send_contact(int seat,double x,double z) {
    if (!racing() || reconnecting()) return;
    auto now=Clock::now();
    impl_->contact(impl_->me,seat,impl_->elapsed(now),x,z,now);
}
std::vector<std::pair<int,Vec3>> FriendsRoom::take_contacts() { return std::exchange(impl_->impulses,{}); }
std::optional<FriendsRoom::Equipment> FriendsRoom::rival() const {
    const auto& s=*impl_;
    if (s.me<0 || s.local_vehicle!=s.room.vehicle) return {};
    int fastest=-1,ready=-1;
    for (int i=0;i<capacity;++i) {
        if (i==s.me) continue;
        const auto& p=s.room.players[i];
        if (!s.room.tag() && p.result>0 && (fastest<0 || p.result<s.room.players[fastest].result)) fastest=i;
        if (p.here && p.ready && p.result>=0 && ready<0) ready=i;
    }
    if (fastest<0 && ready<0) return {};
    const auto& p=fastest>=0?s.raced[fastest]:s.room.players[ready];
    return Equipment{p.parts,p.tuning};
}
std::optional<BikeParts> FriendsRoom::rival_parts() const {
    if(const auto r=rival()) return r->parts;
    return {};
}
RideSky FriendsRoom::environment() const {
    if(racing()) return impl_->room.sky.at_start();
    auto sky=impl_->room.sky;
    if(impl_->me>=0) sky.advance(std::max(0.,ms(Clock::now(),impl_->sky_origin))/1000.);
    return sky;
}
void FriendsRoom::retire() { impl_->finish(-1); }
void FriendsRoom::leave() { impl_->close_room("已离开房间"); }
const std::vector<RivalPose>& FriendsRoom::poses() const { return impl_->poses; }
const std::vector<RivalPose>& FriendsRoom::replay_poses() const {
    return racing() && impl_->room.format==District?impl_->district_replay:impl_->poses;
}
string FriendsRoom::hud() const {
    if (!active()) return {};
    auto& r=impl_->room;
    if (reconnecting()) return "正在重连  比赛继续计时";
    if (!impl_->destination.empty()) return "正在加载房间地图";
    if (impl_->me<0) return "正在连接房主";
    if (r.phase==Tuning) return impl_->tuning_hud()+"  F4 返回";
    if (!racing()) return "好友同游  "+to_string(r.count())+" 人  F4 返回";
    string label="第 "+to_string(r.round)+" 轮  "+name(impl_->me);
    int left=0;
    for (auto& p:r.players) left+=p.here && !p.result;
    if (chasing()) {
        const int t=std::max(0,impl_->elapsed(Clock::now()));
        const auto& p=r.players[impl_->me];
        if (r.format==District && !impl_->reported && !p.result) {
            const auto& zones=impl_->scene()->zones;
            const auto& d=r.district;
            const string clock=to_string(std::max(0,(district_limit-t+999)/1000))+" 秒  ";
            if (impl_->me==r.hunter) {
                if (t<district_lead) return "捉人者  再等 "+to_string((district_lead-t+999)/1000)+" 秒";
                if (d.trigger>=0 && t-d.at<clue_ms) return clock+"跑者经过 "+zones[d.trigger].name;
                return clock+"拦截跑者，守住出口";
            }
            const int first=d.trigger<0?0:2;
            return clock+(first?"撤离  ":"经过  ")+zones[first].name+" 或 "+zones[first+1].name;
        }
        if (p.result || impl_->reported) return p.result>0?"已被抓获，等待本轮结束":"已退赛，等待本轮结束";
        const string clock=to_string(std::max(0,(duration_ms-t+999)/1000))+" 秒";
        if (r.hunter==impl_->me) return t<head_start_ms?
            "捉人者  再等 "+to_string((head_start_ms-t+999)/1000)+" 秒":"捉人者  还剩 "+to_string(left-1)+" 人  "+clock;
        const int age=t-p.cloak_start;
        return "逃跑者  "+clock+(p.cloak_start<0 || age>=cooldown_ms?"  F4 静默":age<cloak_ms?"  静默中":"  冷却 "+to_string((cooldown_ms-age+999)/1000)+" 秒");
    }
    if (r.players[impl_->me].stock) label+="  原厂车";
    if (impl_->reported) label+="  等待 "+to_string(left)+" 人完赛";
    else label+="  "+to_string(left)+" 人骑行中";
    return label;
}
} // namespace forzero
