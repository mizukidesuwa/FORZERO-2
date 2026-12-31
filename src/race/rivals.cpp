#include "race/rivals.hpp"
#include "race/workshop_network.hpp"

#include <array>
#include <bit>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace forzero {
namespace {

// FORZERO 6 src/data/race.js, traffic.js and race/rival-pace.js.
constexpr double run_up = 5.2, merge_length = 34, protection = 3;
struct Driver {
    const char *name, *paint;
    double lane, target, apex, defend, affinity;
};
constexpr Driver drivers[] = {
    {"王牌","red",0,1,.85,.75,1},
    {"直道尾流","shared",1.26,1.03,.58,.42,1.08},
    {"稳健学长","bay",-1.26,1.06,.68,.25,.92}
};
struct Body { double front, rear, width, mass; };
Body body(VehicleId v) {
    return v == VehicleId::Trail ? Body{1.07,1,.32,1.6} : Body{1,.97,.27,1};
}
Vec3 offset(Vec3 p, Vec3 dir, double d) { return {p.x + dir.x*d, p.y, p.z + dir.z*d}; }
Vec3 diff(Vec3 a, Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec3 forward(double heading) { return {std::cos(heading),0,std::sin(heading)}; }
Vec3 side(Vec3 f) { return {-f.z,0,f.x}; }
double dot(Vec3 a, Vec3 b) { return a.x*b.x + a.z*b.z; }
double radius(Vec3 p) { return std::hypot(p.x,p.z); }

struct Reader {
    std::span<const char> bytes;
    std::span<const char> take(std::size_t n) {
        if (n > bytes.size()) throw std::runtime_error("Incomplete rival course");
        const auto data = bytes.first(n);
        bytes = bytes.subspan(n);
        return data;
    }
    std::string string() {
        const auto n = std::find(bytes.begin(),bytes.end(),'\0')-bytes.begin();
        return std::string(take(n+1).data(),n);
    }
    template<class T> T read() {
        static_assert(std::endian::native == std::endian::little);
        T value;
        std::memcpy(&value,take(sizeof(T)).data(),sizeof(T));
        return value;
    }
    unsigned count() {
        const auto n = read<std::uint32_t>();
        if (n > 1000000) throw std::runtime_error("Invalid rival course size");
        return n;
    }
    double number() {
        const double v = read<double>();
        if (!std::isfinite(v)) throw std::runtime_error("Invalid rival course coordinate");
        return v;
    }
};

struct Course {
    std::vector<double> gates, distances;
    std::vector<Vec3> path;
    std::vector<bool> climb;
    std::vector<std::array<double,3>> room;
    RunRecord run;
    double width = 0, gold = 0;
    bool deck = false;
};

std::optional<Course> network_course(const CustomRoute& route, VehicleId vehicle, MapWorldQuery& world) {
    if (!route.package_distances.empty()) {
        Course c;
        c.width=3.52;
        c.deck=route.package_deck;
        c.path=route.preview;
        c.distances=route.package_distances;
        c.gates=route.package_gates;
        c.run.vehicle=vehicle;
        c.run.campus=route.campus;
        c.run.map_revision=route.map_revision;
        c.run.route_id=route.id;
        return c;
    }
    if (route.waypoints.size()<2 || route.gates.size()<2 || route.laps<1 || route.laps>3) return {};
    WorkshopRoute layout;
    try {
        const WorkshopNetwork network(parse_json_file("assets/maps/"+world.campus()+"/workshop.json"));
        layout=network.build(route.waypoints);
    } catch (const std::runtime_error&) { return {}; }
    if (layout.status!=WorkshopRoute::Status::Ready || layout.code!=route.route_code ||
        (!layout.loop && route.laps!=1)) return {};
    Course c;
    c.width=3.52; // geometry.js travelTable default used by joinTrack
    c.deck=layout.flyover;
    const auto& stations=route.reversed?layout.reverse_gates:layout.gates;
    if ((stations.size()-1)*route.laps+1!=route.gates.size()) return {};
    const double lap_length=layout.path.back().distance;
    for (int lap=0;lap<route.laps;lap++) {
        for (std::size_t i=lap?1:0;i<layout.path.size();i++) {
            const auto p=layout.path[route.reversed?layout.path.size()-1-i:i].p;
            c.distances.push_back(c.path.empty()?0:c.distances.back()+radius(diff(p,c.path.back())));
            c.path.push_back(p);
        }
        for (std::size_t i=lap?1:0;i<stations.size();i++) c.gates.push_back(stations[i].distance+lap*lap_length);
    }
    for (double& d:c.gates) d*=c.distances.back()/(lap_length*route.laps);
    c.gates.back()=c.distances.back();
    c.run.vehicle=vehicle;
    c.run.campus=route.campus;
    c.run.route_id=route.id;
    return c;
}

std::optional<Course> load(const CustomRoute& route, VehicleId vehicle) {
    if (!route.official || route.campus.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos)
        return {};
    std::ifstream input("assets/maps/"+route.campus+"/rivals.fzrv", std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    if (length < 6 || length > 128*1024*1024) return {};
    std::vector<char> data(static_cast<std::size_t>(length));
    input.seekg(0);
    if (!input.read(data.data(),length)) return {};
    Reader map{data};
    try {
        if (map.string() != "FZRV1"+route.map_revision) return {};
        while (!map.bytes.empty()) {
            Reader r{map.take(map.read<std::uint32_t>())};
            if (r.string()!=route.route_code) continue;
            Course c;
            c.width=r.number();
            c.deck=r.read<std::uint8_t>()!=0;
            const auto gates=r.count();
            if (gates<2 || gates!=route.gates.size()) return {};
            for (unsigned i=0;i<gates;i++) c.gates.push_back(r.number());
            const auto rows=r.count();
            if (rows<2 || c.width<=0) return {};
            for (unsigned i=0;i<rows;i++) {
                c.path.push_back({r.number(),kRoadY,r.number()});
                c.distances.push_back(r.number());
            }
            if (std::abs(c.distances.back()-route.length_m)>.001 ||
                !std::is_sorted(c.distances.begin(),c.distances.end()) || !std::is_sorted(c.gates.begin(),c.gates.end())) return {};
            if (vehicle==VehicleId::Trail) {
                r.take(16+8*gates);
                r.take(27*r.count());
                r.take(6*r.count());
            }
            auto& run=c.run;
            run.campus=route.campus;
            run.vehicle=vehicle;
            run.route_id=route.id;
            c.gold=r.number();
            run.time_ms=r.number();
            for (unsigned i=0;i<gates;i++) run.splits_ms.push_back(r.number());
            const auto n=r.count();
            if (n<2 || run.time_ms<=0 || c.gold<=0) return {};
            run.samples.reserve(n);
            for (unsigned i=0;i<n;i++) {
                GhostSample s{r.read<std::uint32_t>()/1000.,r.read<std::int32_t>()/1000.,
                    r.read<std::int32_t>()/1000.,r.read<std::int32_t>()/1000.,
                    r.read<std::int16_t>()/10000.,r.read<std::int16_t>()/1000.,
                    r.read<std::uint32_t>()/1000.,r.read<std::int16_t>()/1000.};
                if (i && s.t_ms<=run.samples.back().t_ms) return {};
                run.samples.push_back(s);
                c.climb.push_back(r.read<std::uint8_t>()!=0);
            }
            const auto count=r.count();
            for (unsigned i=0;i<count;i++) c.room.push_back({r.read<float>(),r.read<std::uint8_t>()*.25,r.read<std::uint8_t>()*.25});
            return c;
        }
    } catch (const std::runtime_error&) { return {}; }
    return {};
}

void pace(const Course& c, int index, int difficulty, double goal, std::vector<GhostSample>& samples,
          std::vector<std::pair<double,double>>& bursts) {
    const double target=goal*drivers[index].target-(.16+.08*index)*1000;
    const bool strong=difficulty!=0;
    samples=c.run.samples;
    double clock=0, launch=0;
    for (std::size_t i=1;i<samples.size();i++) {
        auto& s=samples[i];
        const double dt=s.t_ms-c.run.samples[i-1].t_ms;
        if (s.travel<=24) {
            s.t_ms=launch=clock+=dt;
            continue;
        }
        const double progress=s.travel-run_up;
        const double window=std::fmod(progress,90.);
        const bool curve=std::abs(s.steering)>=.17;
        const bool skill=s.speed>=3.5 && progress>merge_length && ((!curve && window<23) || (c.climb[i] && window<17));
        const bool mistake=curve && (i+index*5)%(strong?23:13)==0;
        const double corner=curve?(strong?.955:.90)*(mistake?(strong?.975:.92):1.):1.;
        const double rate=skill && progress>merge_length+(strong?.5:3.) ? (c.run.vehicle==VehicleId::Trail?1.11:1.15) : 1.;
        s.t_ms=clock+=dt/rate/corner;
        if (skill) {
            if (!bursts.empty() && bursts.back().second==samples[i-1].t_ms) bursts.back().second=clock;
            else bursts.emplace_back(samples[i-1].t_ms,clock);
        }
    }
    const double post=std::max(1.,clock-launch), scale=std::max(post*.65,target-launch)/post;
    const auto remap=[&](double t){return t<=launch?t:launch+(t-launch)*scale;};
    for (auto& s:samples) s.t_ms=remap(s.t_ms);
    for (auto& [from,to]:bursts) {from=remap(from); to=remap(to);}
}

GhostSample replay(const std::vector<GhostSample>& samples, double ms) {
    const auto it=std::upper_bound(samples.begin()+1,samples.end()-1,ms,
        [](double t,const GhostSample& s){return t<s.t_ms;});
    const auto& a=*(it-1);
    const auto& b=*it;
    const double t=clamp((ms-a.t_ms)/std::max(.00001,b.t_ms-a.t_ms),0,1);
    return {ms,0,0,0,a.heading+wrap_angle(b.heading-a.heading)*t,mix(a.speed,b.speed,t),
        mix(a.travel,b.travel,t),mix(a.steering,b.steering,t)};
}
} // namespace

RivalPace rival_pace(double gold_ms,int difficulty,double best_ms) {
    constexpr double rates[]={1.04,.965,.9,.9};
    const double goal=gold_ms*rates[std::clamp(difficulty,0,3)];
    if (difficulty==3 && best_ms>0 && best_ms<goal) return {best_ms,true};
    return {goal,false};
}

std::optional<RunRecord> rival_benchmark(const CustomRoute& route, VehicleId vehicle) {
    auto c=load(route,vehicle);
    if (!c) return {};
    return std::move(c->run);
}

std::optional<RunRecord> package_benchmark(const CustomRoute& route, MapWorldQuery& world, VehicleId vehicle) {
    if(route.package_distances.empty()) return {};
    auto c=network_course(route,vehicle,world);
    RivalRace race;
    race.deck_=c->deck;
    race.start_=route.gates.front();
    race.start_.pos.y=kRoadY;
    race.path_=std::move(c->path);
    race.distances_=std::move(c->distances);
    race.gates_=std::move(c->gates);
    if(!race.build_benchmark(world,vehicle,c->run,c->gold,c->climb)) return {};
    return std::move(c->run);
}

std::optional<double> workshop_gold_ms(const CustomRoute& route, MapWorldQuery& world, VehicleId vehicle) {
    if (route.campus!=world.campus() || route.map_revision!=world.map_revision()) return {};
    auto c=network_course(route,vehicle,world);
    if (!c) return {};
    RivalRace race;
    race.deck_=c->deck;
    race.start_=route.gates.front();
    race.start_.pos.y=kRoadY;
    race.path_=std::move(c->path);
    race.distances_=std::move(c->distances);
    race.gates_=std::move(c->gates);
    if (!race.build_benchmark(world,vehicle,c->run,c->gold,c->climb,true)) return {};
    return c->gold;
}

DraftEffect step_draft(RivalDraft& state, const GhostPose& rider, std::span<const RivalPose> peers,
                       double dt, bool eligible, int self) {
    const auto previous=state;
    state={};
    state.burst=std::max(0.,previous.burst-dt);
    if (!eligible) return {};
    const bool trail=rider.vehicle==VehicleId::Trail;
    if (state.burst<=0 && rider.speed>=4.5) {
        double best=std::numeric_limits<double>::infinity();
        for (int i=0;i<int(peers.size());i++) {
            const auto& p=peers[i];
            if (i==self || p.pose_age_ms>650 || p.finished_ms>0 || p.speed<3) continue;
            const auto d=diff(p.position,rider.position);
            if (std::abs(d.y)>1.5) continue;
            const auto f=forward(p.heading);
            const double gap=dot(d,f), across=std::abs(dot(d,side(f))), heading=std::cos(rider.heading-p.heading);
            const bool tracked=i==previous.leader;
            if (gap<2 || gap>12 || across>1.45+(tracked?.85:0.) || heading<(tracked?.78:.88)) continue;
            if (across>1.45 || heading<=.88) {
                if (!tracked) continue;
                state={};
                if (previous.charge==1 && across>1.45 && across>previous.side+.008) state.burst=1.5;
                break;
            }
            if (!tracked && gap>=best) continue;
            best=gap;
            state.leader=i;
            state.side=across;
            state.charge=clamp((tracked?previous.charge:0.)+dt/1.5,0,1);
            if (state.charge>1-8*std::numeric_limits<double>::epsilon()) state.charge=1;
            state.rear=offset(p.position,f,-.63);
            state.rear.y+=.47;
            if (tracked) break;
        }
    }
    if (state.burst>0) return {trail?1.06:1.08,1,trail?1.10:1.30};
    if (state.leader>=0) return {trail?1.027:1.045,trail?.86:.76,0};
    return {};
}

DraftEffect RivalRace::player_draft(Rider& rider, double dt, bool eligible) {
    const GhostPose p{rider.position,rider.heading,rider.speed,rider.travel,rider.steering,rider.vehicle};
    const auto effect=step_draft(draft_,p,poses_,dt,eligible);
    rider.drafting=draft_.leader>=0;
    rider.draft_charge=draft_.charge;
    rider.draft_burst=draft_.burst;
    return effect;
}

RivalRace::Frame RivalRace::frame(double distance) const {
    if (distance<0) return {offset(start_.pos,start_.forward,distance),start_.forward,start_.side};
    const auto along=[&](double at) {
        at=clamp(at,0,distances_.back());
        const auto i=std::lower_bound(distances_.begin()+1,distances_.end(),at)-distances_.begin();
        const auto a=path_[i-1], b=path_[i];
        const double t=(at-distances_[i-1])/std::max(.0001,distances_[i]-distances_[i-1]);
        return Vec3{mix(a.x,b.x,t),kRoadY,mix(a.z,b.z,t)};
    };
    const auto d=diff(along(distance+.67),along(distance-.67));
    const auto f=offset({},d,1/std::max(1e-8,radius(d)));
    return {along(distance),f,side(f)};
}

// Dynamic R1 workshop courses use geometry.js coursePlan and course-benchmarks.js makeBenchmark.
// The original fixed courses use the unmodified vehicleBenchmark samples instead.
bool RivalRace::build_benchmark(MapWorldQuery& world, VehicleId vehicle, RunRecord& run,
                                double& gold, std::vector<bool>& climb, bool pace_only) {
    const double length=distances_.back();
    if (!(length>0)) return false;
    const bool bike=vehicle==VehicleId::Bike;
    constexpr double dt=.034, brake=6.85;
    const double top=bike?11.55:76/3.6*.96, grass=bike?7.15:46/3.6;
    const double gravel=bike?8.778:std::min(76/3.6,grass*1.18);
    const double accel=bike?4.86:4.34*1.46, corner=bike?1:std::sqrt(13.65/11.15);
    const int count=int(std::ceil(length/2.35))+1;
    const double spacing=length/(count-1);
    std::vector<double> plan(count);
    for (int i=0;i<count;i++) {
        const double at=clamp(i*spacing,2.45,length-2.45);
        const auto a=frame(at-2.4).f, b=frame(at+2.4).f;
        const double curve=std::acos(clamp(dot(a,b),-1,1))/4.8;
        const double raw=clamp(std::sqrt(7.9/std::max(.001,curve)),5.35,14.9);
        plan[i]=bike?raw:std::min(top,raw*.96*corner+.22);
    }
    const double decel=bike?4.65:brake*.86;
    for (int i=count-2;i>=0;i--) plan[i]=std::min(plan[i],std::sqrt(plan[i+1]*plan[i+1]+2*decel*spacing));

    auto ground=[&](Vec3 p, Vec3 f) {
        const double h=world.ride_elevation(p.x,p.z);
        const auto deck=deck_?world.course_deck_at(p.x,p.z,f):std::nullopt;
        p.y=kRoadY+std::max(h,deck.value_or(h+kCityAsphalt)-kCityAsphalt);
        return p;
    };
    auto record=[&](double distance,double speed,double ms) {
        if (pace_only) return;
        const double at=std::max(0.,distance);
        const auto line=frame(at);
        const auto next=frame(at+5).f;
        // Preserve the JS cross-product sign when both look-ahead samples clamp to the finish.
        const double turn=std::atan2(line.f.z*next.x-line.f.x*next.z,
            line.f.x*next.x+line.f.y*next.y+line.f.z*next.z);
        const auto p=ground(offset(frame(distance).p,line.side,.92),line.f);
        const auto q=[](double n){return std::floor(n*1000+.5)/1000;};
        GhostSample sample{q(ms),q(p.x),q(p.y-world.ride_elevation(p.x,p.z)),q(p.z),
            std::floor(std::atan2(line.f.z,line.f.x)*10000+.5)/10000,q(speed),q(distance+run_up),
            q(clamp(-turn*2.2,-.86,.86))};
        climb.push_back(world.rider_grade({sample.x,sample.y_rel,sample.z},sample.heading)>.022);
        run.samples.push_back(sample);
    };
    double distance=-run_up, speed=0, ms=0, last=0;
    record(distance,speed,ms);
    while (distance<length) {
        const double at=distance+1.2;
        const auto line=frame(std::max(0.,at));
        const auto p=line.p,f=line.f;
        const double grade=deck_?world.rider_grade(ground(p,f),std::atan2(f.z,f.x)):
            world.ride_elevation(p.x+f.x*.5,p.z+f.z*.5)-world.ride_elevation(p.x-f.x*.5,p.z-f.z*.5);
        const auto surface=world.surface_kind_at(p.x,p.z,false,deck_ && world.course_deck_at(p.x,p.z,f));
        const double surface_top=surface=="paved"?top:surface=="gravel"?gravel:grass;
        const double ix=clamp(at/spacing,0,count-1);
        const double cap=bike?mix(plan[int(ix)],plan[int(std::ceil(ix))],ix-std::floor(ix))*.96+.22:
            plan[int(std::floor(ix+.5))];
        const double target=std::min(surface_top*(1-clamp(grade*1.45,0,.23)),cap);
        speed+=clamp(target-speed,-brake*dt,(accel-9.81*grade)*dt);
        const double next=distance+speed*dt;
        while (run.splits_ms.size()<gates_.size() && gates_[run.splits_ms.size()]<=next) {
            const double t=clamp((gates_[run.splits_ms.size()]-distance)/std::max(.00001,next-distance),0,1);
            run.splits_ms.push_back(ms+t*dt*1000);
        }
        distance=next;
        ms+=dt*1000;
        if (ms-last>=112 && distance<length) {
            record(distance,speed,ms);
            last=ms;
        }
        if (speed<=0 || !std::isfinite(distance)) return false;
    }
    if(run.splits_ms.empty() || run.splits_ms.size()!=gates_.size()) return false;
    run.time_ms=run.splits_ms.back();
    record(length,0,run.time_ms);
    gold=std::round(run.time_ms*(bike?(world.features().sprint_gold()?.93:.965):.985)/10)*10;
    if (pace_only) return true;
    if (world.features().sample_clearance()) {
        const double edge=body(vehicle).width+.16;
        for (int i=0;i<=int(std::ceil(length*2));i++) {
            const double d=i*.5;
            const auto line=frame(d);
            const auto turn=diff(frame(std::max(0.,d-2)).f,frame(d+2).f);
            const auto room=[&](double sign) {
                int k=1;
                for (;k<=12;k++) {
                    const auto p=offset(line.p,line.side,sign*k*.25);
                    if (!world.rival_paved(p.x,p.z,edge) || world.is_tree_blocked(p.x,p.z,edge) ||
                        world.is_camera_blocked(p.x,p.z,edge,world.ride_elevation(p.x,p.z))) break;
                }
                return (k-1)*.25;
            };
            room_.push_back({float(std::min(1.,radius(turn))),room(-1),room(1)});
        }
    }
    return true;
}


bool RivalRace::start(const CustomRoute& route, MapWorldQuery& world, VehicleId vehicle, int count,
                      int difficulty, double best_ms, bool rain) {
    clear();
    if (count<=0 || route.campus!=world.campus() || route.map_revision!=world.map_revision()) return false;
    const bool baked=route.official && route.package_distances.empty();
    auto c=baked?load(route,vehicle):network_course(route,vehicle,world);
    if (!c) return false;
    count=std::min(count,3);
    rain_=rain;
    difficulty_=std::clamp(difficulty,0,3);
    deck_=c->deck;
    width_=c->width;
    max_lane_=clamp(width_-1.35,0,1.25);
    start_=route.gates.front();
    start_.pos.y=kRoadY;
    gates_=std::move(c->gates);
    path_=std::move(c->path);
    distances_=std::move(c->distances);
    for (auto [turn,left,right]:c->room) room_.push_back({turn,left,right});
    if (!baked && !build_benchmark(world,vehicle,c->run,c->gold,c->climb)) {
        clear();
        return false;
    }
    for (int i=0;;i++) {
        const double at=std::min(i*6.2,distances_.back());
        const auto line=frame(at);
        const auto deck=deck_?world.course_deck_at(line.p.x,line.p.z,line.f):std::nullopt;
        const double rise=deck?std::max(0.,*deck-world.ride_elevation(line.p.x,line.p.z)-kCityAsphalt):0.;
        markers_.push_back({line.p,at,rise});
        if (at>=distances_.back()) break;
    }

    // Reserve the player's slot, then probe center, front and rear at both edges.
    const auto dims=body(vehicle);
    const double edge=dims.width+.12, limit=std::min(width_,start_.half_width)-edge;
    struct Slot { double lead, lane; };
    std::vector<Slot> slots{{0,0}}, candidates;
    if (limit>=1.45) {
        const double lane=std::min(1.8,limit);
        candidates={{3.2,-lane},{2.8,lane},{0,lane},{0,-lane}};
    }
    for (int row:{1,-1,-2,-3,2,3,4}) candidates.push_back({2.8*row,0});
    auto gap=[&](Slot slot) {
        for (auto other:slots) if (std::abs(slot.lead-other.lead)+1e-6<2.8 && std::abs(slot.lane-other.lane)<1.45) return false;
        return true;
    };
    auto fits=[&](Slot slot,bool paved) {
        const double progress=slot.lead-run_up;
        if (progress+dims.front>=distances_.back()) return false;
        const auto line=frame(progress);
        const auto center=offset(line.p,line.side,slot.lane);
        const bool on_deck=deck_ && world.course_deck_at(center.x,center.z,line.f);
        for (double d:{0.,dims.front,-dims.rear}) for (double s:{-edge,0.,edge}) {
            const auto p=offset(offset(center,line.f,d),line.side,s);
            if (on_deck?!world.flyover_at(p.x,p.z):!world.safe_to_ride(p.x,p.z,false,false)) return false;
            if (paved && world.surface_kind_at(p.x,p.z,false,on_deck)=="grass") return false;
        }
        return true;
    };
    for (bool paved:{true,false}) for (auto slot:candidates) {
        if (int(slots.size())>count) break;
        if (gap(slot) && fits(slot,paved)) slots.push_back(slot);
    }
    for (auto slot:candidates) {
        if (int(slots.size())>count) break;
        if (!slot.lane && slot.lead>0 && gap(slot)) slots.push_back(slot);
    }
    if (int(slots.size())<=count) { clear(); return false; }
    std::stable_sort(slots.begin()+1,slots.end(),[](Slot a,Slot b){return a.lead>b.lead;});
    gate_ranks_.resize(route.gates.size());
    basis_=rival_pace(c->gold,difficulty_,best_ms);
    actors_.resize(count);
    poses_.resize(count);
    for (int i=0;i<count;i++) {
        auto& a=actors_[i];
        a.lead=slots[i+1].lead;
        a.grid_lane=slots[i+1].lane;
        a.lane=clamp(drivers[i].lane,-max_lane_,max_lane_);
        pace(*c,i,difficulty_,basis_.ms,a.samples,a.bursts);
        auto& p=poses_[i];
        p.name=drivers[i].name;
        p.paint=drivers[i].paint;
        p.vehicle=vehicle;
        update_pose(i,world,0);
    }
    return true;
}

void RivalRace::update_pose(int i, MapWorldQuery& world, double dt) {
    auto& p=poses_[i];
    const auto& a=actors_[i];
    const auto sample=replay(a.samples,a.clock);
    const double merge=clamp(sample.travel/merge_length,0,1);
    const double progress=sample.travel-run_up+a.lead*(1-merge);
    const auto line=frame(progress);
    const double bias=(difficulty_?-.10:.24)*(i%2?-1:1)+(difficulty_?.08:.16)*clamp(sample.steering,-1,1)+a.apex;
    auto limit=[&](double requested) {
        if (room_.empty() || progress<0 || requested==0) return requested;
        const auto dims=body(p.vehicle);
        const double wet=rain_?1:0;
        const int begin=std::max(0,int(std::floor((progress-dims.rear-2)*2)));
        const int end=std::min(int(room_.size())-1,int(std::ceil((progress+dims.front+5+wet*2)*2)));
        double space=3,bend=0;
        for (int j=begin;j<=end;j++) {
            const double d=j*.5-progress, gap=std::max({0.,d-dims.front,-d-dims.rear});
            space=std::min(space,(requested<0?room_[j].left:room_[j].right)+gap*(d>0?.3-.1*wet:.5));
            bend=std::max(bend,room_[j].turn-gap/(d>0?5+wet*2:2));
        }
        const double swing=1-bend*(.16+.2*dims.width+.16*wet);
        return signum(requested)*std::min(std::abs(requested)*swing,std::max(0.,space-.18*wet));
    };
    const double requested=mix(a.grid_lane,a.lane+bias,merge), lane=limit(requested);
    const double shove=a.shove && !room_.empty()?limit(requested+a.shove)-lane:a.shove;
    const bool follows=deck_ && world.course_deck_at(line.p.x,line.p.z,line.f);
    const auto safe=[&](Vec3 at) {
        return follows?world.flyover_at(at.x,at.z).has_value():world.safe_to_ride(at.x,at.z,false,false);
    };
    const auto base=offset(line.p,line.side,lane);
    Vec3 position=offset(base,line.side,shove);
    if (!safe(position)) {
        position=safe(base)?base:line.p;
        if (shove) {
            double near=0,far=1;
            for (int n=0;n<6;n++) {
                const double mid=(near+far)*.5;
                const auto probe=offset(base,line.side,shove*mid);
                if (safe(probe)) {near=mid; position=probe;}
                else far=mid;
            }
        }
    }
    const double ground=world.ride_elevation(position.x,position.z);
    const auto deck=deck_?world.course_deck_at(position.x,position.z,line.f):std::nullopt;
    position.y=kRoadY+std::max(ground,deck.value_or(ground+kCityAsphalt)-kCityAsphalt);
    p.speed=0;
    p.drift={};
    if (dt>0 && a.clock<a.samples.back().t_ms) {
        p.speed=std::max(0.,(progress-p.progress)/dt);
        if (seconds_>=protection)
            p.drift=offset({},line.side,clamp(dot(diff(position,p.position),line.side)/dt,-6.2,6.2));
    }
    p.progress=progress;
    p.position=position;
    p.heading=progress<0?std::atan2(line.f.z,line.f.x):sample.heading;
    p.steering=sample.steering;
    p.motion.lean=p.steering*clamp(std::abs(p.speed)*.026,0,.216);
    p.motion.pitch=std::atan(world.rider_grade(p.position,p.heading));
    p.travel=sample.travel-a.lead*merge;
    p.side=line.side;
    p.contact_shake=a.shake;
    const bool skill=a.boost>1 || std::any_of(a.bursts.begin(),a.bursts.end(),[&](auto b){
        return a.clock>=b.first && a.clock<b.second;
    });
    p.skill=skill?(p.vehicle==VehicleId::Trail?"降档增压":"冲刺"):"";
    if (a.clock>=a.samples.back().t_ms) p.finished_ms=elapsed_ms_+dt*1000;
}

namespace {
struct Contact { Vec3 normal; double penetration; };
struct Hit { Vec3 impulse; double first_loss, second_loss, strength; };

std::optional<Contact> chassis_overlap(const RivalPose& a, const RivalPose& b, Vec3 at) {
    const auto dims=body(a.vehicle);
    const double center=(dims.front-dims.rear)*.5;
    const auto f=forward(a.heading), g=forward(b.heading);
    const auto other=body(b.vehicle);
    const auto d=diff(offset(at,f,center),offset(b.position,g,(other.front-other.rear)*.5));
    if (std::abs(d.y)>1.55 || std::abs(d.x)>3.6 || std::abs(d.z)>3.6) return {};
    Contact result{{},std::numeric_limits<double>::infinity()};
    for (auto axis:{f,side(f),g,side(g)}) {
        const auto extent=[&](Vec3 v,Body dim) {
            return (dim.front+dim.rear)*.5*std::abs(dot(axis,v))+dim.width*std::abs(dot(axis,side(v)));
        };
        const double projection=dot(d,axis), depth=extent(f,dims)+extent(g,other)-std::abs(projection);
        if (depth<=0) return {};
        if (depth<result.penetration) result={offset({},axis,projection<0?-1:1),depth};
    }
    return result;
}

std::optional<Contact> overlap(const RivalPose& a,const RivalPose& b,Vec3 at) {
    auto hit=chassis_overlap(a,b,at);
    if ((std::abs(a.motion.lean)<.01 && std::abs(b.motion.lean)<.01) ||
        radius(diff(at,b.position))>3.6) return hit;
    auto sections=[](const RivalPose& p) {
        return rider_sections(p.vehicle,p.heading,p.motion.lean,p.motion.stand,p.motion.tuck,p.motion.pitch);
    };
    const auto first=sections(a), second=sections(b);
    for (const auto& u:first) for (const auto& v:second) {
        const auto d=diff(diff(at,b.position),diff(v.offset,u.offset));
        const double reach=u.radius+v.radius;
        if (std::abs(d.y)>=reach) continue;
        const double dist=radius(d);
        const double depth=std::sqrt(reach*reach-d.y*d.y)-dist;
        if (dist>1e-8 && depth>0 && (!hit || depth>hit->penetration))
            hit=Contact{{d.x/dist,0,d.z/dist},depth};
    }
    return hit;
}

std::optional<Hit> impact(const RivalPose& a, const RivalPose& b, Vec3 normal) {
    if (radius(diff(a.position,b.position))<=.20) return {};
    const double af=dot(forward(a.heading),normal), bf=dot(forward(b.heading),normal);
    const double closing=-(a.speed*af+dot(a.drift,normal)), other=b.speed*bf+dot(b.drift,normal);
    const double approach=closing+other;
    if (approach<.45) return {};
    const double strength=clamp(approach/3,0,1), flank=1-std::max(af*af,bf*bf);
    const double initiative=clamp((closing-other)/approach,-1,1), mass=body(a.vehicle).mass;
    // All opponents in this race use the same vehicle as the player.
    const double pulse=std::min(6.2,1.18*approach/(2/mass)+3.8*flank*strength);
    const double base=.05*strength, lateral=.28*strength*flank*.5;
    return Hit{offset({},normal,pulse/mass),base+lateral*(1-initiative),base+lateral*(1+initiative),strength};
}
} // namespace

DraftEffect PeerRide::player_draft(Rider& rider,double dt,bool eligible) {
    draft.leader=-1;
    for (size_t i=0;i<poses.size();++i)
        if (leader_seat>=0 && poses[i].seat==leader_seat) draft.leader=int(i);
    GhostPose self{rider.position,rider.heading,rider.speed,rider.travel,rider.steering,rider.vehicle};
    const auto effect=step_draft(draft,self,poses,dt,eligible && !chasing);
    rider.drafting=draft.leader>=0;
    leader_seat=rider.drafting?poses[draft.leader].seat:-1;
    rider.draft_charge=draft.charge;
    rider.draft_burst=draft.burst;
    return effect;
}

// FORZERO-6 ride/rider-contact.js. Each rider responds once per pair and
// cooldown, regardless of whether local or incoming contact arrives first.
bool PeerRide::impulse(Rider& r,int seat,Vec3 dv,double now) {
    const auto strength=radius(dv);
    if (seat<0 || seat>=int(until.size()) || now<until[seat] ||
        !(strength>0 && strength<=6+8*std::numeric_limits<double>::epsilon())) return false;
    until[seat]=now+700;
    const auto f=forward(r.heading);
    const double along=dot(f,dv);
    r.speed=clamp(r.speed+along,-30,30);
    auto& drift=r.rival_drift;
    drift=offset(offset(drift,dv,1),f,-along);
    if (radius(drift)>6) drift=offset({},drift,6/radius(drift));
    ++r.rival_impacts;
    return true;
}
void PeerRide::resolve(Rider& r,double& x,double& z,double now,
                       const std::function<bool(double,double)>& may_ride) {
    RivalPose self;
    self.position=r.position;
    self.heading=r.heading;
    self.motion=ghost_motion(r);
    self.vehicle=r.vehicle;
    auto center=[](const RivalPose& p){
        const auto dim=body(p.vehicle);
        return offset(p.position,forward(p.heading),(dim.front-dim.rear)*.5);
    };
    for (auto& peer:poses) {
        if (peer.pose_age_ms>650 || peer.finished_ms || peer.seat<0 || peer.seat>=4) continue;
        const auto contact=overlap(self,peer,{x,r.position.y,z});
        if (!contact) continue;
        auto n=contact->normal;
        const auto impacts=r.rival_impacts;
        if (radius(diff(center(self),center(peer)))>.20) {
            const auto velocity=offset(offset(r.rival_drift,forward(r.heading),r.speed),forward(peer.heading),-peer.speed);
            const auto approach=-dot(velocity,n);
            if (approach>=.45) {
                const auto m=body(r.vehicle).mass, other=body(peer.vehicle).mass;
                const auto pulse=std::min(6.,1.22*approach/(1/m+1/other));
                if (impulse(r,peer.seat,offset({},n,pulse/m),now)) {
                    r.rival_approach=approach;
                    if (send) send(peer.seat,-n.x*pulse/other,-n.z*pulse/other);
                }
            }
        }
        if (overlap(self,peer,r.position)) continue;
        const bool inward=r.rival_impacts==impacts && r.speed*dot(forward(r.heading),n)<0;
        auto clear=offset({x,0,z},n,contact->penetration+(inward?1e-9:.025));
        auto out=may_ride(clear.x,clear.z)?clear:r.position;
        x=out.x;
        z=out.z;
    }
}

void RivalRace::apply_hit(int i, Vec3 impulse, double loss, double strength) {
    const auto& p=poses_[i];
    auto& a=actors_[i];
    a.lateral=clamp(a.lateral+dot(impulse,p.side),-6.2,6.2);
    a.loss=clamp((1+a.loss+dot(impulse,forward(p.heading))/std::max(3.,p.speed))*(1-loss)-1,-.48,.16);
    a.shake=std::max(a.shake,strength);
    a.cooldown=seconds_*1000+750;
}

void RivalRace::resolve(Rider& rider, double& x, double& z, double time_ms,
                        const std::function<bool(double,double)>& may_ride) {
    if (seconds_<protection) return;
    RivalPose p;
    p.vehicle=rider.vehicle;
    p.position=rider.position;
    p.heading=rider.heading;
    p.speed=rider.speed;
    p.drift=rider.rival_drift;
    p.motion=ghost_motion(rider);
    for (int i=0;i<int(poses_.size());i++) {
        const auto& peer=poses_[i];
        if (peer.finished_ms) continue;
        const auto contact=overlap(p,peer,{x,p.position.y,z});
        if (!contact) continue;
        const auto hit=impact(p,peer,contact->normal);
        const bool apply=hit && time_ms>=actors_[i].player_cooldown;
        if (apply) {
            const auto f=forward(p.heading);
            const double along=dot(f,hit->impulse);
            rider.speed=clamp(rider.speed+along,-30,30)*(1-hit->first_loss);
            auto& drift=rider.rival_drift;
            drift=offset(offset(drift,hit->impulse,1),f,-along);
            if (radius(drift)>6) drift=offset({},drift,6/radius(drift));
            rider.contact_impulse=std::max(rider.contact_impulse,hit->strength);
            rider.rival_approach=-dot(diff(offset(p.drift,forward(p.heading),p.speed),
                                               offset(peer.drift,forward(peer.heading),peer.speed)),contact->normal);
            rider.rival_impacts++;
            actors_[i].player_cooldown=time_ms+700;
            apply_hit(i,offset({},hit->impulse,-1),hit->second_loss,hit->strength);
        }
        if (!overlap(p,peer,p.position)) {
            const bool inward=!apply && p.speed*dot(forward(p.heading),contact->normal)<0;
            const auto clear=offset({x,0,z},contact->normal,contact->penetration+(inward?1e-9:.025));
            const auto out=may_ride(clear.x,clear.z)?clear:p.position;
            x=out.x;
            z=out.z;
            return;
        }
        if (apply) return;
    }
}

void RivalRace::step(const Rider& rider, MapWorldQuery& world, double dt, int next_gate,
                     const TrafficSystem* traffic, bool collision) {
    if (actors_.empty() || dt<=0) return;
    if (next_gate>0 && next_gate<int(gates_.size())) {
        if (next_gate!=player_gate_) anchor_=gates_[next_gate-1];
        player_gate_=next_gate;
        if (deck_) player_rise_=rider.position.y-world.ride_elevation(rider.position.x,rider.position.z)-kRoadY;
        anchor_=progress(rider,next_gate,player_rise_);
    }
    seconds_+=dt;
    const bool contact=collision && seconds_>=protection;
    const int count=int(poses_.size());
    // Snapshot first. The last actor reads the same positions as the first.
    std::array<RivalPose,4> peers;
    peers[0].position=rider.position;
    peers[0].heading=rider.heading;
    peers[0].speed=rider.speed;
    std::copy(poses_.begin(),poses_.end(),peers.begin()+1);
    for (int i=0;i<count;i++) {
        const auto& p=peers[i+1];
        if (p.finished_ms) continue;
        auto& a=actors_[i];
        const auto& driver=drivers[i];
        const double active=clamp(seconds_-(.16+.08*i),0,dt);
        a.lateral+=(-10*a.shove-4.4*a.lateral)*dt;
        a.shove=clamp(a.shove+a.lateral*dt,-2.4,2.4);
        a.loss=mix(a.loss,0,blend_rate(1.8,dt));
        a.shake=std::max(0.,a.shake-4.5*dt);
        const double turn=std::min(1.,std::abs(p.steering)), apex_limit=std::min(.65,max_lane_*.65);
        const double future=replay(a.samples,std::min(a.samples.back().t_ms,a.clock+950)).steering;
        const double apex=turn>=.07?clamp(p.steering*1.25*driver.apex,-apex_limit,apex_limit):
            std::abs(future)>=.14?-signum(future)*.32*driver.apex:0;
        a.apex=mix(a.apex,apex,blend_rate(4.2,dt));
        bool crowded=false;
        for (int j=0;j<count;j++) if (j!=i && std::abs(peers[j+1].progress-p.progress)<2.2 &&
            radius(diff(peers[j+1].position,p.position))<1.15) crowded=true;

        const auto d=diff(rider.position,p.position), f=forward(p.heading);
        const double gap=dot(d,f), across=dot(d,p.side);
        const bool aligned=std::abs(d.y)<=1.5 && std::cos(p.heading-rider.heading)>=.8;
        const bool ahead=aligned && !(next_gate==0 && p.progress>30) && gap>=-.15 && gap<3.5 && std::abs(across)<1.18;
        const bool behind=aligned && -gap>.2 && -gap<=9.5 && std::abs(across)<=1.35;
        const auto draft=step_draft(a.draft,p,{peers.data(),std::size_t(count+1)},active,true,i+1);
        const double direction=i%2?-1:1;
        double pass=crowded?direction*.45:0;
        if (behind && -gap<3.5) pass=across>=0?-.38:.38;
        if (behind && difficulty_ && width_>=3.4 && -gap>=3.5 && driver.defend>.35 && across!=0)
            pass=clamp(across,-1,1)*driver.defend*.32;
        if (a.draft.charge==1 || a.draft.burst>0) pass=direction*.85;
        if (ahead) pass=(across>=0?-1:1)*std::min(1.5,max_lane_);
        const bool press=contact && i==0 && p.travel>=merge_length && seconds_*1000>=a.cooldown &&
            turn<=.14 && width_>=2.5 && std::min(p.speed,rider.speed)>=4 && aligned &&
            std::abs(gap)<=1.25 && std::abs(across)<=1.65;
        const double lane=clamp(driver.lane,-max_lane_,max_lane_);
        if (collision && traffic && !traffic->actors().empty() && seconds_>=a.avoid_until) {
            a.avoid_until=seconds_+.15;
            a.avoid_shift=0;
            a.avoid_rate=1;
            double nearest=32;
            for (const auto& van:traffic->actors()) {
                const auto pose=traffic_position(van,seconds_);
                if (!pose || pose->entering || pose->opacity<van.collision_opacity) continue;
                const auto delta=diff(pose->point,p.position);
                const double range=dot(delta,f), lateral=dot(delta,side(f));
                if (range<0 || range>nearest || std::abs(lateral)>van.half_w+1.45 ||
                    std::abs(traffic_elevation(world,*pose)-p.position.y)>1.5) continue;
                nearest=range;
                const double target=a.lane+(lateral>=0?-1:1)*(van.half_w+1.45-std::abs(lateral));
                if (std::abs(target)<=max_lane_) a.avoid_shift=target-lane;
                else a.avoid_rate=clamp((range-van.half_l)/32,.25,1);
            }
        }
        const double desired=clamp(press?a.lane+across:lane+(a.avoid_shift?a.avoid_shift:pass),-max_lane_,max_lane_)*(1-turn*.35);
        a.lane=mix(a.lane,desired,blend_rate(3.4,dt));

        const bool corner=turn>=.17;
        if (elapsed_ms_>=a.skill_ready && seconds_>5 && p.progress>merge_length) {
            const bool sprint=distances_.back()-p.progress<=180;
            const bool counter=difficulty_ && ahead && !a.ahead && driver.affinity>=.95;
            if (sprint || counter || (a.corner && !corner && driver.affinity>=1)) {
                a.boost=sprint?1.045:counter?1.03:1.035;
                a.boost_until=elapsed_ms_+(sprint || counter?1400:1100);
                a.skill_ready=elapsed_ms_+11000;
            }
        }
        a.ahead=ahead;
        a.corner=corner;
        if (elapsed_ms_>=a.boost_until) a.boost=1;
        const double raw=draft.limit*a.boost;
        const double boost=a.clock>elapsed_ms_+250?1+(raw-1)*.25:raw;
        double rate=boost*std::max(.55,1+a.loss);
        const double follow=std::max(0.,rider.speed)+std::max(0.,gap-1.1)*(difficulty_?1.6:1.15);
        if (ahead) rate=std::min(rate,follow/std::max(1.,p.speed));
        a.clock=std::min(a.samples.back().t_ms,a.clock+active*1000*rate*a.avoid_rate);
        update_pose(i,world,dt);
    }
    if (contact) for (int i=0;i<count;i++) {
        if (poses_[i].finished_ms || seconds_*1000<actors_[i].cooldown) continue;
        for (int j=i+1;j<count;j++) {
            if (poses_[j].finished_ms || seconds_*1000<actors_[j].cooldown) continue;
            const auto touch=overlap(poses_[i],poses_[j],poses_[i].position);
            if (!touch) continue;
            const auto hit=impact(poses_[i],poses_[j],touch->normal);
            if (!hit) continue;
            apply_hit(i,hit->impulse,hit->first_loss,hit->strength);
            apply_hit(j,offset({},hit->impulse,-1),hit->second_loss,hit->strength);
            break;
        }
    }
    elapsed_ms_+=dt*1000;
}

// records.js guideProgressAt: a missed gate cannot be skipped by crossing a later lap or bridge.
double RivalRace::progress(const Rider& rider, int next_gate, double rise) const {
    if (next_gate<=0 || next_gate>=int(gates_.size())) return -run_up;
    const double from=gates_[next_gate-1], to=gates_[next_gate];
    if (next_gate!=player_gate_) return from;
    double best=std::numeric_limits<double>::infinity(), result=anchor_;
    const auto heading=forward(rider.heading);
    const auto begin=std::lower_bound(markers_.begin()+1,markers_.end(),from,
        [](const Marker& marker,double distance){return marker.distance<distance;});
    for (auto it=begin;it!=markers_.end() && (it-1)->distance<=to;++it) {
        const auto& a=*(it-1);
        const auto& b=*it;
        const auto d=diff(b.position,a.position), delta=diff(rider.position,a.position);
        const double length=dot(d,d), span=b.distance-a.distance;
        if (length<=0) continue;
        const double t=clamp(dot(delta,d)/length,std::max(0.,(from-a.distance)/span),std::min(1.,(to-a.distance)/span));
        const auto gap=offset(delta,d,-t);
        if (dot(gap,gap)>8.5*8.5 || (deck_ && std::abs(rise-mix(a.rise,b.rise,t))>1.25)) continue;
        const double at=mix(a.distance,b.distance,t), change=(at-anchor_)/12;
        const double score=dot(gap,gap)+17*(1-dot(heading,d)/std::sqrt(length))+std::min(28.,change*change);
        if (score<best) {best=score;result=at;}
    }
    return result;
}

void RivalRace::record_gate(int gate,const Rider& rider,bool finished,double elapsed_ms) {
    if (gate<0 || gate>=int(gate_ranks_.size()) || gate_ranks_[gate]) return;
    gate_ranks_[gate]=rank(rider,gate+1,finished,elapsed_ms);
}

int RivalRace::rank(const Rider& rider, int next_gate, bool finished, double elapsed_ms) const {
    if (poses_.empty()) return 0;
    const double at=finished?0:progress(rider,next_gate,player_rise_);
    int result=1;
    for (const auto& p:poses_) {
        if (p.finished_ms?(!finished || p.finished_ms<elapsed_ms):(!finished && p.progress>at)) result++;
    }
    return result;
}

} // namespace forzero
