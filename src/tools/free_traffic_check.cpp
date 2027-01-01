#include "sim/rider.hpp"
#include "sim/bike_build.hpp"
#include "world/map_traffic.hpp"
#include "world/map_world_query.hpp"
#include "world/traffic_flow.hpp"
#include "world/work_barrier.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace forzero;
namespace {
constexpr int hz=120;
void require(bool ok,const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

struct Road final : WorldQuery {
    std::string id="straight";
    enum Shoulder { Clear, Wall, Drop } shoulder=Clear;
    const std::string& campus() const override {return id;}
    const std::string& map_revision() const override {return id;}
    Vec3 course_ground(bool,const Vec3& p) override {return p;}
    std::string course_surface_kind(bool,const Vec3&) override {return "paved";}
    std::optional<double> flyover_at(double,double) override {return {};}
    double ride_elevation(double,double) override {return 0;}
    double road_elevation(double,double z,Vec3) override {return shoulder==Drop && z<0?-4.5:0.;}
    std::string surface_kind_at(double,double,bool,bool) override {return "paved";}
    std::optional<std::string> detail_at(double,double,const std::string&,bool) override {return {};}
    double rider_grade(const Vec3&,double) override {return 0;}
    std::optional<double> terrain_mesh_height(double,double) override {return 0;}
    bool in_bounds(double,double) override {return true;}
    bool water_hazard_at(double,double,std::optional<double>) override {return false;}
    bool cliff_hazard_at(double,double,double,std::optional<double>) override {return false;}
    bool safe_to_ride(double,double z,bool,bool) override {return shoulder!=Wall || z>=0;}
    bool outside_carriageway(double x,double z) const override {return std::abs(z)>4 && std::abs(x-300)>5;}
};

struct Start {
    double x, speed, lane=0, half_w=.92;
};

// Feed an ordinary imported road to the game, then set only the initial
// fleet layout. All subsequent poses and speeds come from the live clock.
TrafficSystem fixture(double width,std::initializer_list<Start> starts,bool local=true,bool works=false) {
    auto road=std::make_shared<TrafficPath>();
    road->width=width;
    road->length=1800;
    road->rows={{0,{-900,0,0}},{1800,{900,0,0}}};
    MapTraffic map;
    map.identity="free-traffic-check";
    if (works) map.events=parse_json(R"({
        "sites":[{"via":"test","path":0,"fraction":0.5,"ballast":false,"allow":["works"]}],
        "gates":[],"cone":30,"bodies":[{"kind":"service","model":40,"lod":41,"pedal":-1,"signal":42}]
    })");
    auto& group=map.groups.emplace_back();
    for (auto s:starts) {
        auto& a=group.emplace_back();
        a.kind=s.half_w<.5?"bike":"car";
        a.direction=group.size()%2?1:-1;
        a.path=road;
        a.speed=std::abs(s.speed);
        a.reentry=60;
    }
    auto t=TrafficSystem::from_map(map);
    // A one-template group is one-way and can draw the other direction.
    const auto count=starts.size()+(works?5:0);
    for (int n=0;n<32 && t.actors().size()!=count;++n)
        t.reset("rush",{0,0,500},false,0,"course",3,n,3,"day",0,720,local);
    require(t.actors().size()==count,"incomplete fleet");
    auto& cars=const_cast<std::vector<TrafficActor>&>(t.actors());
    int i=0;
    for (auto s:starts) {
        auto& a=cars.at(i++);
        a.kind=s.half_w<.5?"bike":"car";
        a.direction=s.speed<0?-1:1;
        a.speed=std::abs(s.speed);
        a.half_w=s.half_w;
        a.half_l=s.half_w<.5?1:2;
        a.offset=s.lane;
        a.start=900+s.x;
    }
    return t;
}

void roadside_access(Road& road) {
    const auto params=load_sim_params("assets/physics/ride.json");
    const double dt=params.clock.physics_step;
    const auto& weather=params.weather_for("day");
    auto traffic=fixture(4,{{-400,5,-2}});
    const Vec3 start{0,kRoadY,5};
    require(traffic.following_roadside(start,0,road) &&
            traffic.following_roadside({0,kRoadY,-5},-kTau/2,road),"two-sided roadside");
    require(!traffic.following_roadside({300,kRoadY,5},0,road) &&
            !traffic.following_roadside({0,kRoadY,3.99},0,road) &&
            !traffic.following_roadside({0,kRoadY,12},0,road) &&
            !traffic.following_roadside({0,4,5},0,road) &&
            !traffic.following_roadside(start,kTau/4,road),"crossing, lane, courtyard or other level");
    auto off=traffic;
    off.reset("off",start,false);
    require(!off.following_roadside(start,0,road) &&
            !fixture(4,{{100,3,0,.3}}).following_roadside(start,0,road),"off or bicycle-only route");
    for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
        auto step=[&](Rider& rider,TrafficSystem& flow,int tick,DriveInput in) {
            move_cyclist(rider,in,dt,false,tick*dt,tick*dt*1000,weather,RideMode::Standard,true,road,params,&flow);
        };
        const auto bike=build_vehicle_tuning(vehicle,{});
        DriveInput gas;
        gas.gas=gas.sprint=true;
        // Approach at speed on the road and steer across the edge. Use
        // normal throttle and steering for the entire manoeuvre.
        for (bool weave:{false,true}) {
            const double initial=vehicle==VehicleId::Bike?12.:22.;
            auto fast=make_vehicle_rider(vehicle,bike,road,{{0,kRoadY,2.8},0,initial});
            auto flow=fixture(4,{{-400,5,-2}});
            int loaded=0,returns=0,entered=-1;
            double peak=0.,entry_speed=0.,last_walk_speed=0.;
            bool outside=false;
            for (int tick=0;tick<hz*10;++tick) {
                const double target=weave && tick>=hz*3 ? 4.4+.95*std::sin(tick*dt*3.) : 5.4;
                const double desired=std::clamp((target-fast.position.z)*1.8/std::max(4.,fast.speed),-.22,.22);
                auto in=gas;
                in.steering=std::clamp(3.8*(desired-fast.heading)-.55*fast.yaw_rate,-1.,1.);
                step(fast,flow,tick,in);
                require(!fast.traffic.touched() && std::isfinite(fast.speed),"unexpected roadside collision");
                peak=std::max(peak,fast.position.z);
                if (outside && fast.position.z<4.) ++returns;
                outside=fast.position.z>4.;
                if (outside && entered<0) { entered=tick; entry_speed=fast.speed; }
                if (fast.traffic.sidewalk_load) { ++loaded; last_walk_speed=fast.speed; }
            }
            std::cout<<"moving entry "<<initial<<" weave="<<weave<<" entry="<<entry_speed
                     <<" peak="<<peak<<" returns="<<returns<<" steps="<<loaded
                     <<" last="<<last_walk_speed<<" end="<<fast.speed<<'\n';
            require(entered>=0 && entered<hz*2 && entry_speed>initial*.8 && peak>5 && peak<7 &&
                    loaded>hz*3 && last_walk_speed<7 && (!weave || returns>=2),
                    "fast lane change or repeated footway crossing bypasses traffic");
        }
        for (double angle:{0.,-kTau/4}) {
            auto rider=make_vehicle_rider(vehicle,bike,road,{start,angle,8});
            auto reference=rider;
            for (int tick=0;tick<40;++tick) {
                step(rider,traffic,tick,gas);
                step(reference,off,tick,gas);
                require(rider.speed==reference.speed && rider.position.x==reference.position.x &&
                        rider.position.z==reference.position.z,"short dodge or crossing slowed down");
            }
        }
        auto rider=make_vehicle_rider(vehicle,bike,road,{start,0,2});
        auto ref=rider;
        for (int tick=0;tick<1200;++tick) {
            step(rider,traffic,tick,gas);
            step(ref,off,tick,gas);
        }
        require(rider.speed>3 && rider.speed<7 && ref.position.x>rider.position.x*1.5 &&
                rider.traffic.roadside_meters>7 && !rider.traffic.touched(),"sustained boosted sidewalk ride");
        // The first supported step back on the carriageway must get the
        // full response, even with a saturated sidewalk history.
        auto back=rider;
        back.position.z=3;
        auto back_ref=back;
        const double old_speed=back.speed;
        for (int tick=1200;tick<1440;++tick) {
            step(back,traffic,tick,gas);
            step(back_ref,off,tick,gas);
            require(back.speed==back_ref.speed,"drag carried onto road");
        }
        require(back.speed>old_speed+2 && back.traffic.roadside_meters==0,"failed to recover on road");
        DriveInput brake;
        brake.brake=true;
        for (int tick=1440;tick<1680;++tick) step(rider,traffic,tick,brake);
        require(std::abs(rider.speed)<.05,"cannot stop at sidewalk");
        relocate_rider(rider,start,0,params);
        require(rider.traffic.roadside_meters==0,"roadside history after relocation");
    }
    std::cout<<"[PASS] two vehicles, boosted footway, access, crossing, recovery and stop\n";
}

// Move one sleeping marker from the shoulder to the lane, beyond its
// original draw deadline. Compare the same footprint on an upper road.
void work_zone(Road& road) {
    for (bool upper:{false,true}) {
        auto t=fixture(5.5,{{-90,8}},true,true);
        auto& driver=const_cast<TrafficActor&>(t.actors().front());
        auto& marker=t.actors().at(driver.responses->objects.at(0).id);
        const int start=int(std::round((54-marker.start)*hz));
        const double now=double(start)/hz;
        driver.start-=now*driver.speed;
        Rider r;
        r.position={-60,kRoadY,12};
        r.traffic.bind(t.generation());
        auto body=light::place(light::marker(),{{-60,upper?4.5:kRoadY,0},{0,1,0}},{1,0,0});
        r.traffic.objects.add(marker.index,0,body);
        SimParams params{};
        for (double time:{now-45,now}) t.step_objects(r,r.position.x,r.position.z,time,road,params,false);
        auto pose=traffic_position(marker,now);
        require(pose && pose->orientation && std::abs(pose->point.x+60)<1e-6,"retained marker fixture");
        double low=INFINITY;
        for (int k=0;k<=9*hz;++k) {
            const double time=double(start+k)/hz;
            t.advance_free(time,r,road);
            low=std::min(low,traffic_speed(driver,time));
            auto p=traffic_position(driver,time).value().point;
            if (!upper)
                require(std::abs(p.x+60)>2.27 || std::abs(p.z)>.27+driver.half_w,"crossed retained marker");
        }
        std::cout<<"retained marker upper="<<upper<<" min_speed="<<low<<std::endl;
        require(upper ? low>7.9 : low<6,"displaced marker or height ignored");
    }
}

Vec3 at(const TrafficSystem& t,int i,double time) {
    auto pose=traffic_position(t.actors().at(i),time);
    require(pose && pose->opacity>.99,"vehicle vanished");
    return pose->point;
}

void following(Road& road) {
    auto t=fixture(1.6,{{-12,3},{-38,8}});
    Rider rider;
    rider.position.z=15;
    double gap=INFINITY,brake=0;
    for (int k=0;k<=12*hz;++k) {
        const double time=double(k)/hz;
        t.advance_free(time,rider,road);
        const double room=at(t,0,time).x-at(t,1,time).x-4;
        gap=std::min(gap,room);
        if (!brake && traffic_speed(t.actors()[1],time)<7.9) brake=room;
    }
    const double pace=traffic_speed(t.actors()[1],12);
    std::cout<<"following brake_room="<<brake<<" min_gap="<<gap<<" final_speed="<<pace<<std::endl;
    require(brake>6 && gap>.2 && std::abs(pace-3)<.6,"following speed or stopping margin");
}

void rider_policy(Road& road) {
    // Same car and clocks. Only steady occupancy directly ahead limits speed.
    for (int test=0;test<7;++test) {
        auto t=fixture(4,{{-15,8}});
        Rider r;
        r.position={0,kRoadY,0};
        if (test==1) r.heading=1.57;
        if (test==2) r.heading=3.14;
        if (test==3) r.position.z=1.15;
        if (test==4) r.speed=10;
        if (test==5) r.lateral_speed=2;
        for (int k=0;k<=hz;++k) {
            if (test==6) r.position.z=k==48?2:0;
            const double time=double(k)/hz;
            t.advance_free(time,r,road);
            const auto& a=t.actors().front();
            require(a.motion->shift(time)==0,"steered for rider");
            if (test || k<72) require(std::abs(at(t,0,time).x+15-8*time)<1e-7 &&
                traffic_speed(a,time)>7.99,"yielded to passing, crossing or transient rider");
            else require(traffic_speed(a,time)<7.99,"did not follow sustained leader");
        }
        if (test) continue;
        for (bool stay:{true,false}) {
            auto branch=t;
            branch.fork_contacts();
            for (int k=37;k<=hz;++k) {
                r.position.z=!stay && k==48?2:0;
                const double time=double(k)/hz;
                branch.advance_free(time,r,road);
                if (stay) require(at(t,0,time).x==at(branch,0,time).x,"lost leader on rewind");
                else require(traffic_speed(branch.actors().front(),time)>7.99,"stale leader on rewind");
            }
        }
    }
}

void queue(Road& road) {
    auto t=fixture(1.6,{{-30,8},{-54,8},{-78,8}});
    Rider rider;
    rider.position={0,kRoadY,0};
    double gap=INFINITY,brake=0;
    for (int k=0;k<=18*hz;++k) {
        const double time=double(k)/hz;
        t.advance_free(time,rider,road);
        double edge=-1.02;
        for (int i=0;i<3;++i) {
            auto p=at(t,i,time);
            gap=std::min(gap,edge-p.x-2);
            edge=p.x-2;
        }
        if (!brake && traffic_speed(t.actors()[0],time)<7.9) brake=-at(t,0,time).x-3.02;
    }
    std::cout<<"queue brake_room="<<brake<<" min_gap="<<gap<<" tail_x="<<at(t,2,18).x<<std::endl;
    require(gap>.1 && brake>6 && at(t,2,18).x>-30,"blocked queue overlapped or failed to form");
    for (auto& car:t.actors()) require(traffic_speed(car,18)<.2,"queue did not stop");

    // Rewind three seconds, then take over with the obstacle removed. The
    // live copy must retain the stopped queue and the shared earlier poses.
    auto branch=t;
    branch.fork_contacts();
    rider.position.z=15;
    std::array<double,3> moved{};
    for (int k=15*hz;k<=32*hz;++k) {
        const double time=double(k)/hz;
        branch.advance_free(time,rider,road);
        for (int i=0;i<3;++i) {
            double dx=at(branch,i,time).x-at(branch,i,time-1./hz).x;
            require(dx>=-1e-6 && dx<.08,"position jump on queue release");
            if (!moved[i] && traffic_speed(branch.actors()[i],time)>.4) moved[i]=time;
            if (i) require(at(branch,i-1,time).x-at(branch,i,time).x>4,"overlap after clearing");
        }
    }
    require(moved[0] && moved[0]<moved[1] && moved[1]<moved[2],"queue release order");
    require(at(t,0,18).x<0 && at(branch,0,18).x>at(t,0,18).x+1 &&
            at(t,0,14).x==at(branch,0,14).x,"rewind changed parent history");
    require(at(branch,2,32).x>10 && at(branch,0,32).x<8*32-30-40,"missing delay or deadlock");
    auto old=at(branch,0,32);
    for (int k=32*hz+1;k<=40*hz;++k) {
        rider.position.z=k<36*hz?500:15;
        const double time=double(k)/hz;
        branch.advance_free(time,rider,road);
        auto p=at(branch,0,time);
        require(p.x>=old.x && p.x-old.x<.08,"far to near snapped to schedule");
        old=p;
    }
    std::cout<<"release="<<moved[0]<<','<<moved[1]<<','<<moved[2]<<" leader_x="<<old.x<<std::endl;
}

void passing(Road& road,bool wide,bool oncoming) {
    // The right shoulder is closed. Only a two-wheeler fits to the left.
    Start driver{-30,7,.6,wide?.92:.34};
    auto t=oncoming?fixture(5.5,{driver,{14,-2.2,-.85,.34}},true,true):fixture(5.5,{driver},true,true);
    auto& cars=const_cast<std::vector<TrafficActor>&>(t.actors());
    const auto& marker=cars.at(cars.front().responses->objects.at(0).id);
    const double start=std::ceil(54-marker.start);
    // Narrow this stretch of road and place a displaced marker in the lane.
    auto narrow=std::make_shared<TrafficPath>(*cars.front().path);
    narrow->width=1.85;
    for (int i=0;i<(oncoming?2:1);++i) {
        cars[i].path=narrow;
        cars[i].start-=start*cars[i].speed*cars[i].direction;
    }
    Rider r;
    r.position={0,kRoadY,15};
    r.traffic.bind(t.generation());
    auto body=light::place(light::marker(),{{0,kRoadY,driver.lane},{0,1,0}},{1,0,0});
    r.traffic.objects.add(marker.index,0,body);
    for (double time:{start-45,start}) t.step_objects(r,0,15,time,road,SimParams{},false);
    double min_speed=INFINITY,shift=0;
    int turning=0;
    for (int k=0;k<=20*hz;++k) {
        const double time=start+double(k)/hz;
        t.advance_free(time,r,road);
        const auto p=at(t,0,time);
        const auto& a=t.actors().front();
        min_speed=std::min(min_speed,traffic_speed(a,time));
        shift=std::max(shift,std::abs(p.z-driver.lane));
        if (!turning && shift>.1) turning=k;
        require(std::abs(p.z)+a.half_w<narrow->width,"left roadway");
        require(std::abs(p.x)>a.half_l+.27 || std::abs(p.z-driver.lane)>.27+a.half_w,
                "overlapped work marker");
        if (k) require(std::abs(p.z-at(t,0,time-1./hz).z)<.02,"sideways jump");
        if (oncoming) {
            auto q=at(t,1,time);
            require(std::abs(p.x-q.x)>2 || std::abs(p.z-q.z)>.68,"overlapped oncoming vehicle");
            if (q.x>0) require(p.x<0,"did not yield to oncoming vehicle");
        }
    }
    const auto end=at(t,0,start+20);
    std::cout<<"width="<<driver.half_w*2<<" opposing="<<oncoming<<" shoulder="<<road.shoulder<<" min_speed="<<min_speed
             <<" max_shift="<<shift<<" end_x="<<end.x<<std::endl;
    if (wide || road.shoulder!=Road::Clear)
        require(end.x<0 && min_speed<.2 && shift<.01,"forced through unsafe gap");
    else {
        require(end.x>10 && shift>.85 && std::abs(end.z-driver.lane)<.1,"failed to pass or return");
        // Take over halfway between steering decisions. Identical inputs
        // must reconstruct the ongoing manoeuvre, including the merge.
        auto again=t;
        again.fork_contacts();
        for (int k=turning;k<=20*hz;++k) {
            const double time=start+double(k)/hz;
            again.advance_free(time,r,road);
            auto a=at(t,0,time),b=at(again,0,time);
            require(std::hypot(a.x-b.x,a.z-b.z)<1e-8,"pass drift on takeover");
        }
    }
}

void reentry(Road& road) {
    // The route starts at x=-900. The third vehicle is off the road and
    // due back at 13 s. The others queue five metres inside the entrance.
    auto t=fixture(1.6,{{-890,1},{-895,1},{908,4}});
    auto& incoming=t.actors()[2];
    Rider r;
    r.position={-886,kRoadY,0};
    for (int k=0;k<=18*hz;++k) {
        const double time=double(k)/hz;
        t.advance_free(time,r,road);
        require(!traffic_position(incoming,time),"entered occupied gate");
    }
    require(traffic_speed(t.actors()[1],18)<.1,"missing queue at entrance");
    r.position.z=120;
    double entered=0;
    for (int k=18*hz+1;k<=45*hz;++k) {
        const double time=double(k)/hz;
        t.advance_free(time,r,road);
        if (auto p=traffic_position(incoming,time)) {
            if (!entered) entered=time;
            require(at(t,1,time).x-p->point.x>4,"incoming car overlapped queue");
        }
    }
    require(entered>18 && at(t,2,45).x>-896,"departure never resumed");
    std::cout<<"entrance scheduled=13 actual="<<entered<<std::endl;
}

void isolation(Road& road) {
    for (bool local:{true,false}) {
        auto t=fixture(1.6,{{-30,8}},local);
        Rider r;
        r.position={0,local?4.5:kRoadY,0};
        for (int k=0;k<=8*hz;++k) t.advance_free(double(k)/hz,r,road);
        require(std::abs(at(t,0,8).x-34)<1e-6,"wrong-layer or remote braking");
        t.reset("off",{},false);
        t.advance_free(9,r,road);
        require(t.actors().empty(),"disabled flow");
    }
}

// Compare independent maps and independent riders, including the first
// packet after a gap. A guest must not inherit the host's rider state.
std::string transfer(const TrafficSystem& host,const Rider& owner,TrafficSystem& replica,Rider& guest,double t) {
    auto packet=host.free_snapshot(owner,t);
    const auto speed=guest.speed;
    const auto position=guest.position;
    require(!packet.empty() && replica.apply_free_snapshot(guest,t,packet),"shared traffic frame rejected");
    require(guest.speed==speed && guest.position.x==position.x && guest.position.z==position.z,
            "traffic frame overwrote rider");
    require(replica.free_snapshot(guest,t)==packet,"shared traffic frame did not round-trip");
    auto same=[](Vec3 p,Vec3 q){return std::hypot(p.x-q.x,p.y-q.y,p.z-q.z)<.001;};
    for (auto& a:host.actors()) {
        auto& b=replica.actors().at(a.index);
        auto x=traffic_position(a,t),y=traffic_position(b,t);
        require(bool(x)==bool(y),"shared traffic visibility mismatch");
        if (x) require(same(x->point,y->point) && same(x->forward,y->forward) && x->entering==y->entering &&
                       std::abs(x->opacity-y->opacity)<.001 && std::abs(traffic_speed(a,t)-traffic_speed(b,t))<.001,
                       "shared traffic motion mismatch");
        if (!a.barrier || !traffic_route_pose(a,t)) continue;
        auto m=works::sample(a,t),n=works::sample(b,t);
        require(bool(m)==bool(n),"shared barrier visibility mismatch");
        if (m) for (int i:{0,1})
            require(same(m->centers[i],n->centers[i]) && same(m->axes[i].x,n->axes[i].x) &&
                    m->broken==n->broken && m->hidden==n->hidden,"shared barrier motion mismatch");
    }
    return packet;
}

SimParams contact_params() {
    SimParams p{};
    p.bike_chassis.mass=80;
    p.trail_chassis.mass=150;
    p.terrain_contact.gravity=9.81;
    return p;
}

void shared_flow(Road& road) {
    auto fleet=[] {return fixture(1.6,{{-30,8},{-54,8}});};
    auto host=fleet(),guest=fleet(),late=fleet();
    Rider owner,remote;
    owner.position={0,kRoadY,600};
    remote.position={0,kRoadY,0};
    TrafficVisitor player{1,remote.position,0,0,false};
    host.share_riders({&player,1});
    for (int k=0;k<=10*hz;++k) {
        const double t=double(k)/hz;
        host.advance_free(t,owner,road);
        if (k%12==0) {
            transfer(host,owner,guest,remote,t);
            for (auto& a:host.actors())
                require(std::abs(traffic_speed(a,t-.30)-traffic_speed(guest.actors()[a.index],t-.30))<1e-6,
                        "sharing lost brake light history");
        }
        guest.advance_free(t,remote,road);
    }
    require(traffic_speed(host.actors()[0],10)<.2,"far guest failed to hold queue");
    auto packet=transfer(host,owner,late,remote,10);
    host.share_riders({});
    for (int k=10*hz+1;k<=16*hz;++k) host.advance_free(double(k)/hz,owner,road);
    require(at(host,0,16).x>15,"departed guest still in queue");
    auto resumed=transfer(host,owner,late,remote,16);
    require(!late.apply_free_snapshot(remote,10,packet),"out-of-order frame accepted");
    require(!late.apply_free_snapshot(remote,16,resumed+"x"),"extra frame bytes accepted");
    for (std::size_t n=0;n<resumed.size();++n)
        require(!late.apply_free_snapshot(remote,16,std::string_view(resumed).substr(0,n)),"incomplete frame accepted");
    require(late.free_snapshot(remote,16)==resumed,"rejected frame modified traffic");
    auto incompatible=fleet();
    incompatible.reset("rush",{},false,0,"course",3,91,3,"day",0,720,true);
    require(!incompatible.apply_free_snapshot(remote,16,resumed),"wrong fleet seed accepted");
    incompatible.reset("off",{},false);
    require(incompatible.free_snapshot(remote,16).empty() && !incompatible.apply_free_snapshot(remote,16,resumed),
            "disabled world shared traffic");
    // A one-way player route may not draw an actor this session, despite
    // a valid, enabled traffic definition.
    auto sparse=fixture(1.6,{{-3,4}}),other=fixture(1.6,{{-3,4}});
    for (int nonce=0;nonce<64 && !sparse.actors().empty();++nonce)
        for (auto t:{&sparse,&other}) t->reset("sparse",{},false,0,"course",3,nonce,3,"day",0,720,true);
    require(sparse.density()==1 && sparse.actors().empty(),"empty session fixture");
    auto empty=sparse.free_snapshot(owner,0);
    require(!empty.empty() && other.apply_free_snapshot(remote,0,empty),"enabled empty fleet rejected");
    std::cout<<"remote queue, late arrival and reconnect bytes="<<resumed.size()<<std::endl;
}

void banked_contact(Road& road) {
    auto params=contact_params();
    params.traction.collision_speed=11.7;
    params.traction.recovery=.5;
    params.clock.physics_step=1./hz;
    for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
        for (double lean:{-.4,0.,.4}) {
            auto traffic=fixture(1.6,{{-4,4}});
            Rider r;
            r.vehicle=vehicle;
            r.position={0,kRoadY,-1.52};
            r.lean=lean;
            r.speed=4;
            double x=0,z=r.position.z;
            traffic.resolve(r,x,z,1,road,params,[](double,double){return true;});
            require((r.traffic.contacts>0)==(lean>0) && !r.crash_time,"banked car clearance");
        }
        for (double speed:{6.,22.}) {
            auto traffic=fixture(1.6,{{-4,4}});
            Rider r;
            r.vehicle=vehicle;
            r.position={-2.55,kRoadY,0};
            r.speed=speed;
            double x=-2.43,z=0;
            traffic.resolve(r,x,z,1,road,params,[](double,double){return true;});
            require(r.traffic.contacts==1 && (r.crash_time>0)==(speed>20),"traffic impact severity");
        }
    }
}

void shared_impact(Road& road) {
    const auto params=contact_params();
    for (bool moto:{false,true}) {
        auto fleet=[] {return fixture(1.6,{{-4,4}});};
        auto host=fleet(),guest=fleet();
        Rider owner,remote;
        owner.position={0,kRoadY,600};
        TrafficVisitor player{2,{-2.55,kRoadY,0},0,16,moto};
        host.share_riders({&player,1});
        auto step=[&](double t) {
            auto p=owner.position;
            host.resolve(owner,p.x,p.z,t,road,params,[](double,double){return true;});
        };
        step(1);
        require(owner.traffic.active==1 && owner.traffic.bodies[0].velocity.x>4 && !owner.traffic.contacts &&
                !owner.traffic.impacts && !owner.speed,"visitor did not independently strike car");
        transfer(host,owner,guest,remote,1);
        player.position.z=10;
        host.share_riders({&player,1});
        for (int k=1;k<=24;++k) step(1+double(k)/hz);
        require(at(host,0,1.2).x>.8,"far visitor car response retired");
        transfer(host,owner,guest,remote,1.2);
        std::cout<<"remote strike moto="<<moto<<" car_x="<<at(host,0,1.2).x<<std::endl;
    }
}

// 15 Hz rider observations, 10 Hz world updates and a 120 Hz solver.
// A single strike can fall on either side of a packet boundary. Check
// every phase, including a post-impact observation arriving before the
// host has seen the contact. Extrapolation must never multiply the hit.
void packet_cadence(Road& road) {
    const auto params=contact_params();
    int cases=0;
    for (int lag:{0,2,4}) for (int phase=0;phase<8;++phase) for (bool moto:{false,true}) {
        auto fleet=[] {return fixture(1.6,{{0,4}});};
        auto host=fleet(),guest=fleet();
        Rider owner,r;
        owner.position={0,kRoadY,600};
        r.position={-8,kRoadY,0};
        r.speed=16;
        r.vehicle=moto?VehicleId::Trail:VehicleId::Bike;
        TrafficVisitor observed{2,r.position,0,r.speed,moto,1,0};
        auto pending=observed;
        double peak=0,local=0;
        for (int k=1;k<=hz;++k) {
            const double t=double(k)/hz;
            if ((k+phase)%8==0) pending={2,r.position,0,r.speed,moto,k+1,r.traffic.impacts};
            if ((k+phase)%8==lag) observed=pending;
            host.share_riders({&observed,1});
            auto p=owner.position;
            host.resolve(owner,p.x,p.z,t,road,params,[](double,double){return true;});
            if (owner.traffic.active) peak=std::max(peak,owner.traffic.bodies[0].velocity.x);
            double x=r.position.x+r.speed/hz,z=r.position.z;
            guest.resolve(r,x,z,t,road,params,[](double,double){return true;});
            r.position={x,kRoadY,z};
            if (!local && r.traffic.contacts && r.traffic.active) local=r.traffic.bodies[0].velocity.x;
            if (k%12==0) transfer(host,owner,guest,r,t);
            observed.position.x+=observed.speed/hz;
        }
        require(local>4 && std::abs(peak-local)<.001,"remote impact dropped or repeated");
        ++cases;
    }
    std::cout<<"visitor contact cadence cases="<<cases<<std::endl;
}

void shared_site(Road& road) {
    const auto params=contact_params();
    for (bool barrier:{false,true}) {
        auto fleet=[] {return fixture(5.5,{{-90,8}},true,true);};
        auto host=fleet(),guest=fleet();
        Rider owner,remote;
        owner.position={0,kRoadY,600};
        const auto& tracks=*host.actors()[0].responses;
        const auto& marker=host.actors()[barrier?tracks.works.front().id:tracks.objects.front().id];
        const double start=std::ceil(marker.advance+3-marker.start);
        auto target=traffic_route_pose(marker,start).value();
        if (barrier) target=works::anchor(marker,target);
        TrafficVisitor player{3,{target.point.x-2,kRoadY,target.point.z},0,13,false};
        auto step=[&](double t) {
            host.share_riders({&player,1});
            host.step_objects(owner,owner.position.x,owner.position.z,t,road,params,false);
        };
        for (int k=0;k<2*hz;++k) {
            const double t=start+double(k)/hz;
            step(t);
            player.position.x+=player.speed/hz;
            if (k%12==0) transfer(host,owner,guest,remote,t);
        }
        require(barrier?owner.traffic.work.strikes>0:owner.traffic.objects.strikes>0,
                "visitor missed works object");
        require(!owner.traffic.impacts && owner.speed==0,"visitor impact changed host rider");
        const double retained=std::ceil(marker.schedule->duration()-marker.start+10);
        step(retained);
        require(traffic_position(marker,retained).has_value(),"visitor did not retain far site");
        auto late=fleet();
        auto packet=transfer(host,owner,late,remote,retained);
        for (std::size_t n=0;n<packet.size();++n)
            require(!late.apply_free_snapshot(remote,retained,std::string_view(packet).substr(0,n)),
                    "incomplete works packet accepted");
        require(late.free_snapshot(remote,retained)==packet,"broken packet changed live site");
        player.position.z=500;
        step(retained+1);
        transfer(host,owner,late,remote,retained+1);
        require(!traffic_position(marker,retained+1),"departed visitor retained site");
        std::cout<<"remote site barrier="<<barrier<<" bytes="<<packet.size()<<std::endl;
    }
}

// Optional content check. Cross a commute band with three separate visitors.
void shared_map(const std::string& id) {
    auto params=load_sim_params("assets/physics/ride.json");
    MapWorldQuery world("assets/maps/"+id+"/world.fzwq",params.flyover_clearance);
    Rider r,guest;
    r.position=world.default_start().spawn;
    TrafficSystem source;
    source.load("assets/traffic",id);
    auto host=source,replica=source;
    for (auto t:{&host,&replica}) t->reset("rush",r.position,false,0,"course",3,736,-1,"day",0,802,true);
    if (!host.density()) {
        require(!replica.density() && host.actors().empty() && replica.actors().empty() &&
                host.free_snapshot(r,0).empty() && !replica.apply_free_snapshot(guest,0,{}),
                "empty map accepted shared traffic");
        std::cout<<id<<" no traffic data, empty fleet"<<std::endl;
        return;
    }
    require(!host.actors().empty(),"enabled traffic has no fleet");
    std::array<TrafficVisitor,3> visitors{};
    for (std::size_t i=0;i<visitors.size();++i) {
        auto& road=*host.actors()[i*host.actors().size()/visitors.size()].path;
        auto p=road.along(road.length*.5);
        p.y=world.ride_elevation(p.x,p.z)+kRoadY;
        visitors[i]={int(i+1),p,0,0,i==1};
    }
    host.share_riders(visitors);
    std::size_t peak=0;
    for (int k=1;k<=120*hz;++k) {
        const double time=double(k)/hz;
        host.sync_events(time,802+time*.2);
        host.advance_free(time-1./hz,r,world);
        auto p=r.position;
        host.resolve(r,p.x,p.z,time,world,params,[](double,double){return true;});
        if (k%12==0) {
            auto packet=transfer(host,r,replica,guest,time);
            peak=std::max(peak,packet.size());
            require(host.commute_band(time)==replica.commute_band(time),"commute band mismatch");
        }
    }
    std::cout<<id<<" fleet="<<host.actors().size()<<" frames=1200 peak_bytes="<<peak<<std::endl;
}
} // namespace

int main(int argc,char** argv) try {
    if (argc>=3 && std::string_view(argv[1])=="--shared-map") {
        for (int i=2;i<argc;++i) shared_map(argv[i]);
        return 0;
    }
    const bool braking=argc==2 && std::string_view(argv[1])=="--braking-only";
    require(argc==1 || braking,"expected --braking-only, --shared-map <map...> or no arguments");
    Road road;
    isolation(road);
    following(road);
    rider_policy(road);
    queue(road);
    work_zone(road);
    if (braking) return 0;
    roadside_access(road);
    shared_flow(road);
    banked_contact(road);
    shared_impact(road);
    packet_cadence(road);
    shared_site(road);
    passing(road,true,false);
    passing(road,false,false);
    passing(road,false,true);
    reentry(road);
    for (auto shoulder:{Road::Wall,Road::Drop}) {
        road.shoulder=shoulder;
        passing(road,false,false);
    }
} catch (const std::exception& e) {
    std::cerr<<e.what()<<std::endl;
    return 1;
}
