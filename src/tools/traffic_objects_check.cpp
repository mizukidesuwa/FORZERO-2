#include "world/light_ground.hpp"
#include "tools/traffic_chain_fixture.hpp"
#include "world/traffic_near.hpp"
#include "world/traffic_flow.hpp"
#include "race/practice_session.hpp"
#include "render/traffic.hpp"
#include <iostream>
#include <stdexcept>

using namespace forzero;
using namespace forzero::rigid;
static void check(bool ok,const char* what) { if (!ok) throw std::runtime_error(what); }

static void same(const Rider& a,const Rider& b) {
    const auto& x=a.traffic.objects;
    const auto& y=b.traffic.objects;
    check(norm2(a.position-b.position)<1e-18 && std::abs(a.speed-b.speed)<1e-9,"rider drift");
    check(x.strikes==y.strikes && x.slots.size()==y.slots.size(),"takeover count");
    for (std::size_t k=0;k<x.slots.size();++k) {
        auto& i=x.slots[k];auto& j=y.slots[k];
        auto& m=i.body;auto& n=j.body;
        check(i.id==j.id && i.cycle==j.cycle && i.hidden==j.hidden && m.sleeping==n.sleeping &&
              norm2(m.center-n.center)+norm2(m.velocity-n.velocity)+norm2(m.momentum-n.momentum)
              +norm2(m.frame.x-n.frame.x)+norm2(m.frame.y-n.frame.y)+norm2(m.frame.z-n.frame.z)<1e-18,
              "body replay mismatch");
    }
}

// Compare the same scheduled stop with and without a rear impact. Use the
// real vehicle box for the last approach step, then wait beside the site.
static void stop_checks(const SimParams& params,VehicleId vehicle) {
    MapWorldQuery world("assets/maps/whut/world.fzwq",params.flyover_clearance);
    for (bool impact:{false,true}) {
        TrafficSystem t;
        t.load("assets/traffic","whut");
        auto r=make_vehicle_rider(vehicle,build_vehicle_tuning(vehicle,{}),params,world);
        const double start=work_start(t,world,r,params,"array")*params.clock.physics_step;
        auto& cone=t.actors().at(t.actors().front().responses->objects.front().id);
        auto& car=t.actors().at(cone.index-1);
        const auto stop=traffic_position(car,start).value();
        check(car.role==TrafficActor::Pilot && car.kind=="service","expected service vehicle");
        auto rear=stop.point-stop.forward*(car.half_l+r.traffic_radius()+.04);
        relocate_rider(r,traffic_ground(world,rear).point,std::atan2(stop.forward.z,stop.forward.x),params);
        r.speed=impact?11:0;
        auto to=rear+stop.forward*(r.speed*params.clock.physics_step);
        t.resolve(r,to.x,to.z,start,world,params,[](double,double){return true;});
        check(impact ? r.traffic.constraint.id==car.index && r.traffic.constraint.impulse>0
                     : !r.traffic.contacts,"wrong service contact");
        const double end=cone.schedule->duration()-cone.start;
        for (double time:{end-.3,end+.1,end+4,end+35}) {
            t.step_objects(r,r.position.x,r.position.z,time,world,params,false);
            for (int i=0;i<4;++i) {
                auto p=traffic_position(t.actors().at(cone.index+i),time);
                check(p && p->opacity==1 && !p->entering,"parked site faded or expired");
            }
        }
        check(traffic_distance(car,end+4)>car.at+1 && std::isfinite(traffic_distance(car,end+4)),
              "service did not leave its stop");
        r.position.x+=1000;
        t.step_objects(r,r.position.x,r.position.z,end+36,world,params,false);
        check(!traffic_position(cone,end+36),"vacated site retained");
        r.position=rear;
        t.step_objects(r,rear.x,rear.z,end+37,world,params,false);
        check(!traffic_position(cone,end+37),"unscheduled site on return");
        auto retry=t;
        retry.fork_contacts();
        r.traffic.replaying=true;
        retry.step_objects(r,rear.x,rear.z,end+34,world,params,false);
        auto& replay=retry.actors()[cone.index];
        check(traffic_position(replay,end+34) && !traffic_position(replay,end+37),"lead-in rewrote departure");
        r.traffic.replaying=false;
        retry.step_objects(r,rear.x,rear.z,end+35,world,params,false);
        retry.step_objects(r,rear.x,rear.z,end+37,world,params,false);
        check(traffic_position(replay,end+37) && !traffic_position(cone,end+37),"branch departure leaked");

        // A shared fixed clock must not retain scenery for just one rider.
        const int id=cone.index;
        t.reset("sparse",{},false,0,"course",3,1234,3,"day",0,{},false);
        auto& remote=t.actors().at(id);
        t.step_objects(r,rear.x,rear.z,start,world,params,false);
        t.step_objects(r,rear.x,rear.z,end+.1,world,params,false);
        check(traffic_position(remote,start) && !traffic_position(remote,end+.1),"remote event extended");
    }
}

static void trial(const std::string& id,VehicleId vehicle,const SimParams& params) {
    TrafficSystem traffic;
    traffic.load("assets/traffic",id);
    MapWorldQuery world("assets/maps/"+id+"/world.fzwq",params.flyover_clearance);
    auto r=make_vehicle_rider(vehicle,build_tuned_vehicle(vehicle,{},{},params.cornering.landing_stability_cap),params,world);
    int start=work_start(traffic,world,r,params,"array");
    auto initial=r;
    auto clock=[&](int k){return (start+k)*params.clock.physics_step;};
    const auto& day=params.weather_for("day");
    PracticeSession practice;
    practice.set_traffic(&traffic);
    DriveInput in;
    in.gas=true;
    auto step=[&](Rider& rider,int k,const TrafficSystem* t) {
        move_cyclist(rider,in,params.clock.physics_step,false,clock(k),clock(k)*1000,day,
                     RideMode::Standard,true,world,params,t,clock(k+1));
    };
    std::vector<Rider> states;
    auto& state=r.traffic.objects;
    double max_height=0, min_up=1,drive=0,impact=0;
    for (int k=0;k<457;++k) {
        practice.record_pre_step(k,clock(k),clock(k)*1000,r,in,id,{},clock(k));
        states.push_back(r);
        const auto count=state.strikes;
        auto free=r;
        if (!count) step(free,k,nullptr);
        step(r,k,&traffic);
        if (!count && state.strikes) {
            drive=free.speed-states.back().speed;
            impact=r.speed-free.speed;
            check(impact<0 && !r.traffic.contacts && !r.traffic.landing && r.traffic.vehicle_until.empty(),
                  "missing speed cost or duplicate legacy hit");
        }
        for (const auto& item:state.slots) {
            const auto& b=item.body;
            const auto plane=traffic_ground(world,b.center);
            max_height=std::max(max_height,b.center.y-plane.point.y);
            min_up=std::min(min_up,b.frame.y.y);
            for (auto v:light::marker().vertices)
                check(dot(b.center+b.frame.world(v)-plane.point,plane.normal)>-.001,"ground penetration");
            auto pose=traffic_position(traffic.actors()[item.id],clock(k+1));
            check(pose && pose->orientation && norm2(pose->point+b.frame.y*light::marker().height-b.center)<1e-18,
                  "draw history diverged");
        }
    }
    std::cout<<id<<" "<<vehicle_id_name(vehicle)<<" peak="<<state.peak<<" maxY="<<max_height
             <<" minUp="<<min_up<<" drive_dv="<<drive<<" contact_dv="<<impact<<std::endl;
    check(state.peak==4 && max_height<2 && state.rejected==0,"array");
    {
        auto drill=practice;
        auto attempt=r;
        auto branch=traffic;
        drill.set_traffic(&branch);
        check(drill.select_section(197,456,attempt,world,day,RideMode::Standard,params),"select section");
        for (int pass=0;pass<2;++pass) {
            if (pass) check(drill.restart_section(attempt,world,day,RideMode::Standard,params),"restart section");
            while (drill.phase()==PracticePhase::LeadInReplay) {
                same(attempt,states.at(drill.recorded_tick_at_cursor()->sim_tick));
                drill.step_lead_in(attempt,world,day,RideMode::Standard,params);
            }
            check(drill.traffic_time(0)==clock(197) && !attempt.traffic.objects.slots.empty(),"section clock");
            same(attempt,states[197]);
            branch.fork_contacts();
            step(attempt,197,&branch);
            same(attempt,states[198]);
        }
    }
    check(practice.start_quick_rewind(3,.8,r,world,day,RideMode::Standard,params),"start rewind");
    int steps=0;
    while (practice.phase()==PracticePhase::LeadInReplay) {
        int k=practice.recorded_tick_at_cursor()->sim_tick;
        same(r,states[k]);
        practice.step_lead_in(r,world,day,RideMode::Standard,params);
        ++steps;
    }
    same(r,states[96]);
    check(steps==96 && practice.history_ticks()==96,"rewind duration");
    auto original=traffic;
    auto avoided=traffic;
    avoided.fork_contacts();
    auto untouched=states.front();
    step(untouched,0,&avoided);
    for (auto& track:avoided.actors().front().responses->objects)
        check(!track.poses.capacity(),"abandoned future retained");
    traffic.fork_contacts();
    step(r,96,&traffic);
    same(r,states[97]);
    const int first=state.slots.front().id;
    auto& a=traffic.actors()[first];
    auto count=[&](const TrafficSystem& t){
        for (auto& tr:t.actors()[first].responses->objects) if (tr.id==first) return tr.poses.back().tick;
        return 0;
    };
    check(count(original)>count(traffic) && count(traffic)==start+97,"branch did not truncate");
    for (int k=97;k<1080;++k) {
        step(r,k,&traffic);
        if (k<456) same(r,states[k+1]);
    }
    check(state.awake()==0,"failed to sleep");
    auto home=traffic_route_pose(a,clock(1080))->point;
    auto pos=traffic_position(a,clock(1080))->point;
    check(norm2(pos-home)>1,"no displacement");
    CameraFrame camera;
    camera.eye=pos;
    auto draws=prepare_traffic(traffic,clock(1080),world,camera,r,false);
    int matches=0;
    for (auto& draw:draws) if (draw.mesh==std::size_t(a.model)) {
        auto origin=mat4_transform_point(draw.model,{});
        check(std::hypot(origin.x-home.x,origin.z-home.z)>.01,"ghost draw");
        if (norm2(origin-pos)<1e-7) {
            ++matches;
            auto tip=mat4_transform_point(draw.model,{0,.86,0});
            check(norm2(tip-pos-state.find(first)->body.frame.y*.86)<1e-7,"wrong model axes");
        }
    }
    check(matches==1,"duplicate or missing instance");
    auto visit=[&](Vec3 p,int tick) {
        relocate_rider(r,{p.x-1.5,world.ride_elevation(p.x,p.z)+kRoadY,p.z},0,params);
        r.speed=6;
        traffic.resolve(r,p.x,p.z,clock(tick),world,params,[](double,double){return true;});
        check(r.traffic.vehicle_until.empty(),"legacy cone response");
    };
    int hits=state.strikes;
    visit(home+Vec3{300,0,0},1081);
    visit(home,1082);
    check(state.strikes==hits && norm2(traffic_position(a,clock(1082))->point-pos)<1e-18,"old position blocked");
    auto fallen=std::find_if(state.slots.begin(),state.slots.end(),[](const auto& item){
        return item.body.frame.y.y<.2;
    });
    check(fallen!=state.slots.end(),"no fallen body for recontact");
    const int fallen_id=fallen->id;
    const auto fallen_center=fallen->body.center;
    const double end=a.schedule->duration()-a.start;
    const double period=a.schedule->period;
    {
        // Seed one already displaced marker outside the range of the original
        // site. The rider follows that marker, keeping the whole site alive.
        auto away=traffic;
        away.fork_contacts();
        auto follow=r;
        auto& body=follow.traffic.objects.find(first)->body;
        follow.position=traffic_ground(world,home+Vec3{500,0,0}).point;
        body=light::place(light::marker(),traffic_ground(world,follow.position),{1,0,0});
        body.sleeping=false;
        for (double time:{end-1,end+1}) {
            away.step_objects(follow,follow.position.x,follow.position.z,time,world,params,false);
            auto p=traffic_position(away.actors()[first],time);
            check(p && norm2(p->point-follow.position)<1 && follow.traffic.objects.slots.size()==4,
                  "lost displaced marker or its site");
        }
    }
    for (double time:{end-.1,end+.1,end+40,period-a.start+.1,period+clock(0)}) {
        traffic.step_objects(r,r.position.x,r.position.z,time,world,params,false);
        auto p=traffic_position(a,time);
        check(p && p->opacity==1 && !p->entering && p->orientation && norm2(p->point-pos)<1e-18 &&
              state.slots.size()==4 && !state.awake(),"sleeping marker changed on expiry or next cycle");
    }
    const int later=int(std::lround(period/params.clock.physics_step))+1;
    visit(fallen_center,later);
    check(!state.find(fallen_id)->body.sleeping,"fallen marker did not wake");
    check(state.wakes>0 && state.strikes>hits,"failed recontact");
    r.position=home+Vec3{1000,0,0};
    traffic.step_objects(r,r.position.x,r.position.z,end+period+.1,world,params,false);
    check(!traffic_position(a,end+period+.1) && state.slots.empty() && state.retired==4,"event not retired");
    auto again=traffic_position(a,clock(0)+2*period);
    check(again && !again->orientation && norm2(again->point-home)<1e-16,"stale next cycle");
    relocate_rider(r,traffic_ground(world,home).point,0,params);
    traffic.step_objects(r,home.x,home.z,2*period-a.start+.01,world,params,true);
    check(!traffic_position(a,clock(0)+2*period),"spawn under wheel");
    traffic.reset("off",{},false);
    step(r,0,&traffic);
    check(state.slots.empty() && traffic.actors().empty(),"off");
    traffic.reset_race(2,{},0,"course","forward:1:day:none",1234);
    for (auto& car:traffic.actors()) check(car.role!=TrafficActor::Cone,"race work site");
    r=make_vehicle_rider(vehicle,build_tuned_vehicle(vehicle,{},{},params.cornering.landing_stability_cap),params,world);
    check(work_start(traffic,world,r,params,"array")==start && norm2(initial.position-r.position)<1e-18,"retry");
    for (int k=0;k<96;++k) step(r,k,&traffic);
    same(r,states[96]);
    check(state.awake()>0,"missing bodies before map switch");
    traffic.load("assets/traffic","tai-tam-tuk");
    step(r,0,&traffic);
    check(state.slots.empty(),"map change");
    std::cout<<"96 lead-in + 360 takeover steps, draw, wake, cycle, off and retry passed\n";
}

static void support_edges() {
    struct Profile : MapWorldQuery {
        using MapWorldQuery::MapWorldQuery;
        double curb=0,edge=-INFINITY;
        double ride_elevation(double x,double) override {return x>0?curb:0;}
        std::optional<double> flyover_at(double x,double) override {
            return x<=edge?std::optional<double>{4.5}:std::nullopt;
        }
        double rider_grade(const Vec3& p,double a) override {
            return (ride_elevation(p.x+std::cos(a),0)-ride_elevation(p.x-std::cos(a),0))*.5;
        }
    } world("assets/maps/whut/world.fzwq");
    const auto& s=light::marker();
    for(double curb:{.12,.30,-.12,-.30,0.}) for(bool top:{false,true}) {
        if(curb && top) continue;
        world.curb=curb;
        world.edge=curb?-INFINITY:20.;
        auto plane=traffic_ground(world,{-1.1,0,0});
        if(top) plane.point.y=4.5-kCityAsphalt+kRoadY;
        auto b=light::place(s,plane,{1,0,0});
        b.sleeping=false;
        b.velocity={8,0,0};
        auto step=[&]{
            light::integrate(b,s,1./120.,9.81,LightGround{world});
            light::project(b,s,{},1.,LightGround{world},false);
        };
        for(int i=0;i<240;++i) {
            auto y=b.center.y;
            step();
            check(b.center.y-y<.05,"riser teleported body");
            for(auto v:s.vertices) {
                auto q=b.center+b.frame.world(v);
                check(q.y+.002>=(top?plane.point.y:world.ride_elevation(q.x,q.z)+kRoadY),"ground penetration");
            }
        }
        if(!top) check(b.center.y<1,"underpass lifted onto deck");
        else {
            world.edge=b.center.x+1;
            b.sleeping=false;b.quiet=0;b.velocity={8,0,0};
            for(int i=0;i<360;++i) step();
            check(b.center.x>world.edge && b.center.y<1,"object did not leave deck");
        }
    }
}

static void chain_checks(const SimParams& params) {
    struct Deck : MapWorldQuery {
        using MapWorldQuery::MapWorldQuery;
        double ride_elevation(double,double z) override { return z<0?0:4.5; }
    } deck("assets/maps/whut/world.fzwq");
    // Two overlapping plan views on different roads, then the same geometry
    // on one road. The ninth vehicle must never take half an impulse.
    TrafficActor a,b;
    a.kind=b.kind="bike";
    a.index=0;
    b.index=1;
    a.half_l=b.half_l=1;
    a.half_w=b.half_w=.45;
    auto path=std::make_shared<TrafficPath>();
    path->rows={{0,{-20,0,0}},{40,{20,0,0}}};
    path->length=40;
    a.path=b.path=path;
    a.start=19.01;
    b.start=21;
    a.speed=5;
    for (int mode=0;mode<3;++mode) {
        TrafficContact s;
        if (mode==1) {
            s.active=8;
            s.bodies[0].velocity={5,0};
            s.bodies[0].id=0;
        }
        NearTraffic local{s,deck,0,1./120,87};
        local.add(a,{{-.99,0,-.05},{1,0,0}},mode==1?&s.bodies[0]:nullptr);
        local.add(b,{{1,0,mode==0?.05:-.05},{1,0,0}},nullptr);
        local.resolve();
        if (mode==0) check(!s.active && !s.exchanges && !s.pair_peak,"deck collision");
        if (mode==1) check(s.active==8 && s.saturated==1 && !s.exchanges &&
                           s.bodies[0].velocity.x==5 && !s.bodies[0].offset.x,"half impulse");
        if (mode==2) check(s.active==2 && s.exchanges==1 &&
                           std::abs(s.bodies[0].velocity.x+s.bodies[1].velocity.x-5)<1e-9,"same layer");
    }
    // An approaching driver brakes for the occupied lane. The obstacle
    // moves laterally out of the lane and the driver catches up gradually.
    {
        MapWorldQuery world("assets/maps/whut/world.fzwq",params.flyover_clearance);
        TrafficSystem t;
        t.load("assets/traffic","whut");
        auto r=make_cyclist(params,world);
        const auto dt=params.clock.physics_step;
        const double start=fixture::traffic_start(t,world,r,params,"chain")*dt;
        auto& fleet=const_cast<std::vector<TrafficActor>&>(t.actors());
        TrafficActor *car=nullptr,*lead=nullptr;
        for (auto& actor:fleet) {
            if (actor.role==TrafficActor::None && !actor.speed && actor.half_w<=.52 && !actor.schedule) {
                if (!car) { car=&actor; continue; }
                if (!lead) { lead=&actor; continue; }
            }
            actor.reveal=INFINITY;
        }
        check(car && lead,"brake fixture");
        car->speed=4;
        car->start-=start*car->speed;
        lead->start=car->start+start*car->speed+car->half_l+lead->half_l+2.;
        lead->offset=car->offset;
        auto& s=r.traffic;
        auto p=*traffic_route_pose(*lead,start);
        s.active=1;
        auto& live=s.bodies[0];
        live.id=lead->index;
        live.last_contact=start;
        live.velocity={-p.forward.z*6,p.forward.x*6};
        double low=4,lag=0;
        for (int k=1;k<=960;++k) {
            double x=r.position.x,z=r.position.z;
            t.resolve(r,x,z,start+k*dt,world,params,[](double,double){return true;});
            for (int i=0;i<s.active;++i) if (s.bodies[i].id==car->index) {
                auto& b=s.bodies[i];
                low=std::min(low,std::hypot(b.velocity.x,b.velocity.z));
                double d=std::hypot(b.offset.x,b.offset.z);
                check(d>=lag-.012,"route snapped");
                lag=d;
            }
        }
        std::cout<<"braking v_min="<<low<<" lag="<<lag<<" retired="<<s.retired<<std::endl;
        check(!s.contacts && !s.exchanges && low<3.9 && lag<.001 && s.retired>=2,"brake and rejoin");
    }
    for (auto id:{"whut","gdut"}) {
        MapWorldQuery world("assets/maps/"+std::string(id)+"/world.fzwq",params.flyover_clearance);
        for (std::string mode:{"auto","chain","full","markers","panel","weighted"}) {
            TrafficSystem t;
            t.load("assets/traffic",id);
            auto r=make_cyclist(params,world);
            const int start=fixture::traffic_start(t,world,r,params,mode);
            auto copy=r;
            auto branch=t;
            branch.fork_contacts();
            auto& s=r.traffic;
            const auto dt=params.clock.physics_step;
            int first=-1,second=-1,third=-1;
            bool counter=false,spin=false;
            const int steps=mode=="markers" || mode=="weighted" || mode=="panel"?144:120;
            for (int k=1;k<=steps;++k) {
                auto step=[&](Rider& p,TrafficSystem& sys) {
                    const double time=(start+k)*dt;
                    move_cyclist(p,{},dt,false,time-dt,(time-dt)*1000,params.weather_for("day"),
                                 RideMode::Standard,true,world,params,&sys,time);
                };
                step(r,t);
                step(copy,branch);
                const auto& other=copy.traffic;
                check(s.active==other.active && s.exchanges==other.exchanges &&
                      s.object_hits==other.object_hits && s.saturated==other.saturated &&
                      s.work.breaks==other.work.breaks && r.speed==copy.speed,"branch counts");
                for (int i=0;i<s.active;++i) {
                    auto& x=s.bodies[i];
                    auto& y=other.bodies[i];
                    check(x.id==y.id && x.velocity.x==y.velocity.x && x.velocity.z==y.velocity.z &&
                          x.offset.x==y.offset.x && x.offset.z==y.offset.z && x.spin==y.spin &&
                          x.yaw==y.yaw && x.cooldown==y.cooldown,"branch drift");
                    if (std::abs(x.spin)>.02) spin=true;
                    if (s.object_hits && std::hypot(x.velocity.x,x.velocity.z)<15.999) counter=true;
                }
                if (s.contacts && first<0) first=k;
                if (s.exchanges && second<0) second=k;
                if (s.exchanges>=2 && s.active>=3 && third<0) third=k;
            }
            std::cout<<id<<" "<<mode<<" rider="<<first<<" pair="<<second<<" third="<<third
                     <<" peak="<<s.peak<<" rejected="<<s.saturated<<" objects="<<s.object_hits
                     <<" broken="<<s.work.breaks<<std::endl;
            if (mode=="chain" || mode=="auto") {
                check(second>0 && third>second && spin,"missing eccentric transfer");
                check(mode=="chain" ? first>0 && first<second : first<0,"rider contact order");
            } else if (mode=="full") check(s.saturated && s.peak==8,"saturation");
            else {
                check(counter && !s.work.strikes && !s.objects.strikes && first<0,"vehicle reaction");
                if (mode!="markers") check(!s.work.groups.empty() && (mode!="panel" || s.work.breaks),"assembly");
                check(!s.objects.slots.empty(),"secondary marker");
            }
            r.position={10000,0,10000};
            double x=r.position.x,z=r.position.z;
            t.resolve(r,x,z,(start+steps+1)*dt,world,params,[](double,double){return true;});
            check(!s.active && s.retired>=s.peak,"out of range retirement");
        }
    }
}

int main() try {
    support_edges();
    auto params=load_sim_params("baselines/hk-dam-r5/params.json");
    chain_checks(params);
    for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) stop_checks(params,vehicle);
    for (auto id:{"whut","gdut","bloomsbury","zzu"})
        for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) trial(id,vehicle,params);
} catch (const std::exception& e) {
    std::cerr<<e.what()<<std::endl;
    return 1;
}
