#include "tools/light_fixture.hpp"
#include "race/practice_session.hpp"
#include "render/traffic.hpp"
#include "render/mesh_pack.hpp"
#include <iostream>

using namespace forzero;
using namespace forzero::rigid;
static void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}

static void same(const Rider& a,const Rider& b) {
    auto& x=a.traffic.work;
    auto& y=b.traffic.work;
    require(norm2(a.position-b.position)<1e-18 && std::abs(a.speed-b.speed)<1e-9 &&
            x.strikes==y.strikes && x.breaks==y.breaks && x.groups.size()==y.groups.size(),"branch drift");
    if (x.groups.empty()) return;
    auto& g=x.groups.front();
    auto& h=y.groups.front();
    require(g.id==h.id && g.cycle==h.cycle && g.broken==h.broken,"wrong connection");
    for (int i=0;i<=int(g.broken);++i) {
        auto& u=g.bodies[i];
        auto& v=h.bodies[i];
        require(u.sleeping==v.sleeping && u.quiet==v.quiet && g.last[i]==h.last[i] &&
            norm2(u.center-v.center)+norm2(u.velocity-v.velocity)+norm2(u.momentum-v.momentum)
            +norm2(u.frame.x-v.frame.x)+norm2(u.frame.y-v.frame.y)+norm2(u.frame.z-v.frame.z)<1e-18,"fragment drift");
    }
}

static void run(std::string id,VehicleId vehicle,const SimParams& params) {
    TrafficSystem t;
    t.load("assets/traffic",id);
    MapWorldQuery world("assets/maps/"+id+"/world.fzwq",params.flyover_clearance);
    Rider r=make_vehicle_rider(vehicle,build_tuned_vehicle(vehicle,{},{},params.cornering.landing_stability_cap), world);
    int start=work_start(t,world,r,params,"barrier-rewind");
    auto& w=r.traffic.work;
    auto clock=[&](int k){return (start+k)*params.clock.physics_step;};
    auto& weather=params.weather_for("day");
    PracticeSession practice;
    practice.set_traffic(&t);
    DriveInput in;
    in.gas=true;
    auto step=[&](Rider& rider,int k,const TrafficSystem* traffic){
        move_cyclist(rider,in,params.clock.physics_step,false,clock(k),clock(k)*1000,weather,
                     RideMode::Standard,true,world,params,traffic,clock(k+1));
    };
    auto& a=t.actors().at(t.actors().front().responses->works.front().id);
    auto home=works::anchor(a,*traffic_route_pose(a,clock(0)));
    std::vector<Rider> states;
    int first=0;
    bool indirect=false;
    double cost=0,high=0;
    std::cout<<id<<" "<<vehicle_id_name(vehicle)<<" offset="<<a.offset<<std::flush;
    for (int k=0;k<457;++k) {
        states.push_back(r);
        practice.record_pre_step(k,clock(k),clock(k)*1000,r,in,id,{},clock(k));
        step(r,k,&t);
        if (w.strikes && !first) {
            first=k+1;
            auto free=states.back();
            step(free,k,nullptr);
            cost=free.speed-r.speed;
        }
        for (auto& marker:r.traffic.objects.slots)
            if (!marker.hidden && !std::isfinite(marker.last) && !marker.body.sleeping) indirect=true;
        if (w.groups.empty()) continue;
        auto& g=w.groups.front();
        auto pose=works::sample(a,clock(k+1));
        require(pose && pose->broken==g.broken && !pose->hidden,"history");
        for (int i:{0,1}) {
            auto b=works::piece(g,i,works::preset(WorkType::Panel));
            require(norm2(b.center-pose->centers[i])<1e-18,"draw pose");
            auto floor=traffic_ground(world,b.center);
            high=std::max(high,b.center.y-floor.point.y);
            for (auto v:works::preset(WorkType::Panel).part[i].vertices)
                require(dot(b.center+b.frame.world(v)-floor.point,floor.normal)>-.002,"penetration");
        }
    }
    std::cout<<" first="<<first<<" dv="<<cost<<" maxY="<<high<<" load="<<w.load<<" hits="<<w.strikes
             <<" indirect="<<indirect<<" breaks="<<w.breaks<<" peak="<<w.peak<<std::endl;
    require(indirect && cost>0 && first>96 && w.breaks==1 && w.peak==2 && high<3,"break");
    require(practice.start_quick_rewind(3,.8,r,world,weather,RideMode::Standard,params),"rewind");
    while (practice.phase()==PracticePhase::LeadInReplay) {
        same(r,states.at(practice.recorded_tick_at_cursor()->sim_tick));
        practice.step_lead_in(r,world,weather,RideMode::Standard,params);
    }
    same(r,states[96]);
    require(w.groups.empty() && practice.history_ticks()==96,"takeover");
    auto saved=t;
    t.fork_contacts();
    for (int k=96;k<1080;++k) {
        step(r,k,&t);
        if (k==96) require(!works::sample(a,clock(456)) && works::sample(saved.actors()[a.index],clock(456)),"future");
        if (k<456) same(r,states[k+1]);
    }
    CameraFrame cam;
    cam.eye=home.point;
    MeshPack pack;
    auto base=append_barrier_meshes(pack);
    require(pack.submeshes.size()==4,"meshes");
    base=100000;
    auto draws=prepare_traffic(t,clock(1080),world,cam,r,false,nullptr,0,base);
    auto& g=w.groups.at(0);
    for (int i:{0,1}) {
        auto& b=g.bodies[i];
        std::cout<<" part="<<i<<" sleeping="<<b.sleeping<<" up="<<b.frame.y.y<<" distance="
                 <<std::hypot(b.center.x-home.point.x,b.center.z-home.point.z)<<std::endl;
        require(b.sleeping,"sleep");
        int n=0;
        for (auto& draw:draws) if (draw.mesh==base+i) {
            ++n;
            require(norm2(mat4_transform_point(draw.model,{})-b.center)<1e-7 &&
                    norm2(mat4_transform_point(draw.model,{0,1,0})-b.center-b.frame.y)<1e-7,"matrix");
        }
        require(n==1,"ghost");
    }
    auto visit=[&](Vec3 p,double time){
        relocate_rider(r,traffic_ground(world,{p.x-2,0,p.z}).point,0,params);
        r.speed=6;
        t.step_objects(r,p.x,p.z,time,world,params,true);
    };
    int hits=w.strikes;
    visit(home.point+Vec3{300,0,0},clock(1081));
    visit(home.point,clock(1082));
    require(w.strikes==hits,"home blocked");
    const double end=a.schedule->duration()-a.start;
    const double period=a.schedule->period;
    const double next=clock(0)+period;
    const auto saved_group=w.groups.at(0);
    for (double time:{end-.25,end+.25,end+40,period-a.start+.1,next}) {
        t.step_objects(r,r.position.x,r.position.z,time,world,params,false);
        auto pieces=works::sample(a,time);
        require(pieces && pieces->broken && pieces->sleeping && !pieces->hidden &&
                w.groups.size()==1 && w.groups.front().cycle==saved_group.cycle,"lost sleeping fragments");
        auto visible=prepare_traffic(t,time,world,cam,r,false,nullptr,0,base);
        int counts[2]{};
        for (auto& draw:visible) if (draw.mesh>=base) {
            require(draw.mesh<base+2,"premature ballast preset");
            auto index=draw.mesh-base;
            auto& b=saved_group.bodies[index];
            require(norm2(pieces->centers[index]-b.center)<1e-18 &&
                    norm2(mat4_transform_point(draw.model,{})-b.center)<1e-7 &&
                    norm2(mat4_transform_point(draw.model,{0,1,0})-b.center-b.frame.y)<1e-7,
                    "fragment transform changed on expiry or next cycle");
            ++counts[index];
        }
        require(counts[0]==1 && counts[1]==1,"missing or duplicate retained fragments");
    }
    visit(saved_group.bodies[1].center,next+params.clock.physics_step);
    require(w.strikes>hits && w.wakes && w.breaks==1,"wake");
    r.position=home.point+Vec3{1000,0,0};
    t.step_objects(r,r.position.x,r.position.z,next+1,world,params,false);
    require(w.groups.empty() && w.retired==1 && !works::sample(a,next+1),"vacated fragment retirement");
    relocate_rider(r,traffic_ground(world,home.point).point,0,params);
    t.step_objects(r,home.point.x,home.point.z,next+2,world,params,false);
    auto current=prepare_traffic(t,next+2,world,cam,r,false,nullptr,0,base);
    require(std::count_if(current.begin(),current.end(),[&](auto& d){
        return d.mesh==base+2 || d.mesh==base+3;
    })==2,"current preset missing on re-entry");
    r.position.x+=1000;
    t.step_objects(r,r.position.x,r.position.z,end+period+1,world,params,false);
    relocate_rider(r,traffic_ground(world,home.point).point,0,params);
    t.step_objects(r,home.point.x,home.point.z,2*period-a.start+.01,world,params,true);
    auto pose=works::sample(a,clock(0)+2*period);
    require(pose && pose->hidden,"spawn protection");
    t.load("assets/traffic","tai-tam-tuk");
    step(r,0,&t);
    require(!w.strikes && w.groups.empty() && w.suppressed.empty(),"map reset");
    t.load("assets/traffic",id);
    t.reset_race(2,{},0,"course","forward:1:day:none",1234);
    for (auto& actor:t.actors()) require(!actor.barrier,"race");
    t.reset("off",{},false);
    require(t.actors().empty(),"off");
    std::cout<<"rewind, fork, sleep, draw, recontact, cycle, map, race and off passed"<<std::endl;
}
// Drive the real schedule through two periods, without the paired
// fixture override. A single identical wheel sweep isolates the impulse.
static void cycles(std::string id,VehicleId vehicle,const SimParams& params) {
    TrafficSystem t;
    t.load("assets/traffic",id);
    MapWorldQuery world("assets/maps/"+id+"/world.fzwq",params.flyover_clearance);
    auto r=make_vehicle_rider(vehicle,build_tuned_vehicle(vehicle,{},{},params.cornering.landing_stability_cap), world);
    int start=work_start(t,world,r,params,"barrier");
    auto& a=t.actors().at(t.actors().front().responses->works.front().id);
    auto& state=r.traffic.work;
    double dv[2]{};
    for (int k:{0,1}) {
        double time=start*params.clock.physics_step+k*a.schedule->period;
        auto site=works::anchor(a,*traffic_route_pose(a,time));
        auto type=works::track_for(a).type(works::cycle(a,time));
        require(type==(k?WorkType::Ballast:WorkType::Panel),"cycle type");
        const auto& shape=works::preset(type);
        auto startBody=works::placed(site,world,shape);
        auto from=site.point-site.forward*1.11;
        auto to=from+site.forward*(11*params.clock.physics_step);
        relocate_rider(r,traffic_ground(world,from).point,std::atan2(site.forward.z,site.forward.x),params);
        r.speed=11;
        r.lateral_speed=r.yaw_rate=0;
        t.step_objects(r,to.x,to.z,time,world,params,true);
        require(state.groups.size()==1 && state.groups.front().cycle==k,"cycle activation");
        dv[k]=11-r.speed;
        for (int j=1;j<=1080;++j)
            t.step_objects(r,from.x,from.z,time+j*params.clock.physics_step,world,params,false);
        auto& g=state.groups.front();
        auto pose=works::sample(a,time+9);
        require(pose && pose->sleeping && !pose->hidden,"cycle sleep");
        CameraFrame cam;
        cam.eye=site.point;
        auto draws=prepare_traffic(t,time+9,world,cam,r,false,nullptr,0,100000);
        int count=0;
        for (auto& draw:draws) if (draw.mesh>=100000) {
            auto index=int(draw.mesh-100000)-2*k;
            require(index>=0 && index<2 && norm2(mat4_transform_point(draw.model,{})-
                    works::piece(g,index,shape).center)<1e-7,"cycle mesh");
            ++count;
        }
        require(count==2,"cycle render count");
        std::cout<<id<<" "<<vehicle_id_name(vehicle)<<" type="<<int(type)<<" mass="<<shape.whole.material.mass
                 <<" com="<<shape.whole.height<<" dv="<<dv[k]<<" broken="<<g.broken
                 <<" travel="<<std::sqrt(norm2(g.bodies[0].center-startBody.center))
                 <<" up="<<g.bodies[0].frame.y.y<<std::endl;
        t.step_objects(r,from.x,from.z,time+13,world,params,false);
        require(state.groups.size()==1 && works::sample(a,time+13),"early cycle retirement");
        r.position.x+=1000;
        t.step_objects(r,r.position.x,r.position.z,time+14,world,params,false);
        require(state.groups.empty() && state.retired==k+1,"cycle retire");
    }
    require(dv[1]>dv[0] && dv[0]>0,"ballast response");
    t.reset("off",{},false);
    t.step_objects(r,0,0,0,world,params,true);
    require(!state.strikes && state.groups.empty(),"off state");
}

struct EdgeWorld final : MapWorldQuery {
    using MapWorldQuery::MapWorldQuery;
    double step=0,deckEnd=-100;
    double ride_elevation(double x,double) override {return x>0?step:0.;}
    double rider_grade(const Vec3& v,double a) override {
        return .5*(ride_elevation(v.x+std::cos(a),v.z)-ride_elevation(v.x-std::cos(a),v.z));
    }
    std::optional<double> flyover_at(double x,double) override {
        return x<=deckEnd?std::optional<double>(4.5):std::nullopt;
    }
};

// Inject an already active assembly into the normal traffic step. Space
// detached parts apart so the ground is the only possible source of work.
static void edges(const SimParams& params) {
    TrafficSystem traffic;
    traffic.load("assets/traffic","whut");
    EdgeWorld world("assets/maps/whut/world.fzwq",params.flyover_clearance);
    const double dt=params.clock.physics_step;
    for(auto type:{WorkType::Panel,WorkType::Ballast}) for(bool broken:{false,true})
    for(double h:{.12,.30,-.12,-.30,0.}) for(bool top:{false,true}) {
        if(top && h!=0) continue;
        world.step=h;
        world.deckEnd=h==0?1.:-100.;
        auto r=make_vehicle_rider(VehicleId::Bike, build_vehicle_tuning(VehicleId::Bike, {}), world);
        int start=work_start(traffic,world,r,params,"barrier",type);
        auto& a=traffic.actors().at(traffic.actors().front().responses->works.front().id);
        auto& state=r.traffic.work;
        traffic.step_objects(r,0,0,(start-1)*dt,world,params,false);
        auto& group=state.groups.emplace_back(WorkAssembly{a.index,works::cycle(a,start*dt)});
        group.broken=broken;
        const auto& preset=works::preset(type);
        auto shape=[&](int i)->const light::Shape& {return broken?preset.part[i]:preset.whole;};
        const double base=top?4.5-kCityAsphalt+kRoadY:kRoadY;
        for(int i=0;i<=int(broken);++i) {
            auto& b=group.bodies[i];
            b=light::place(shape(i),{{-1.6,base,i?3.:-3.},{0,1,0}},{1,0,0});
            b.sleeping=false;
            b.velocity={8,0,0};
        }
        for(int k=0;k<240;++k) {
            traffic.step_objects(r,0,0,(start+k)*dt,world,params,false);
            require(state.groups.size()==1,"terrain fixture inactive");
            for(int i=0;i<=int(broken);++i) {
                const auto& b=state.groups.front().bodies[i];
                if(!top) require(b.center.y<3,"lift onto overpass");
                for(auto v:shape(i).vertices) {
                    auto q=b.center+b.frame.world(v);
                    double floor=top && q.x<=world.deckEnd?base:world.ride_elevation(q.x,q.z)+kRoadY;
                    require(q.y>=floor-.002,"work piece through ground or deck");
                }
                if(k==239 && h<=0) require(b.center.x>1 && b.center.y<1,"work piece did not clear edge");
            }
        }
    }
    std::cout<<"work curb, deck and underpass passed"<<std::endl;
}


int main() {
    auto p=load_sim_params("assets/physics/ride.json");
    int failures=0;
    try { edges(p); } catch (const std::exception& e) {std::cerr<<e.what()<<std::endl;++failures;}
    for (auto map:{"whut","bloomsbury","gdut","zzu"}) for (auto v:{VehicleId::Bike,VehicleId::Trail})
        try { run(map,v,p); cycles(map,v,p); } catch (const std::exception& e) {std::cerr<<e.what()<<std::endl;++failures;}
    return failures;
}
