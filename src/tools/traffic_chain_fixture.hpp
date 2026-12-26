#pragma once
#include "tools/light_fixture.hpp"

namespace forzero::fixture {
// Only starting data. Reuse a real straight work approach, existing meshes,
// event clocks and a rider-owned snapshot. The next tick is normal physics.
inline int traffic_start(TrafficSystem& traffic,MapWorldQuery& world,Rider& rider,const SimParams& params,
                         const std::string& mode) {
    const bool work=mode=="panel" || mode=="weighted" || mode=="markers";
    const bool pressure=mode=="full";
    const bool player=mode=="chain" || mode=="branch";
    const int tick=work_start(traffic,world,rider,params,"barrier",
                              mode=="weighted"?WorkType::Ballast:WorkType::Panel);
    const double t=tick*params.clock.physics_step;
    auto& fleet=const_cast<std::vector<TrafficActor>&>(traffic.actors());
    auto last=std::find_if(fleet.begin(),fleet.end(),[](auto& a){return a.barrier;});
    if (last==fleet.end()) throw std::runtime_error("missing work anchor");
    const auto& tail=*last;
    auto site=works::anchor(tail,*traffic_route_pose(tail,t));
    auto f=site.forward;
    const double sign=tail.offset<0?-1:1;
    const double lane=tail.offset-(work?0:sign*2.65);
    const double start=tail.at-10+(work?(mode=="markers"?4:-7):-4);
    int n=0;
    double at=start;
    rider.traffic.bind(traffic.generation());
    for (auto& a:fleet) {
        if (a.role!=TrafficActor::None || (work?a.kind!="car":a.half_w>.52)) continue;
        a.path=tail.path;
        a.schedule.reset();
        a.speed=!n && !player?(work?16.:10.):0.;
        a.direction=1;
        a.start=at-a.speed*t;
        a.offset=lane+(n==1?(pressure?.14:.33)*sign:0.);
        a.fade=0;
        a.reveal=-INFINITY;
        a.grace=false;
        a.reentry=60;
        a.loop=false;
        if (pressure && n!=2 && n<9) {
            auto& b=rider.traffic.bodies[rider.traffic.active++];
            b.id=a.index;
            b.velocity={a.speed*f.x,a.speed*f.z};
            b.last_contact=t;
            rider.traffic.peak=rider.traffic.active;
        }
        at+=2*a.half_l+(n==0 && !player?1.4:pressure?.09:.35);
        if (++n==(pressure?10:work?1:3)) break;
    }
    if (n!=(pressure?10:work?1:3)) throw std::runtime_error("insufficient fixture vehicles");
    auto p=tail.path->along(start+(player?-5:work?6:3));
    const double cam=lane-(player?0:sign*(work?4.8:4.2));
    double x=p.x-f.z*cam,z=p.z+f.x*cam;
    auto snapshot=rider.traffic;
    relocate_rider(rider,{x,world.ride_elevation(x,z)+kRoadY,z},
                   std::atan2(f.z,f.x)+(player?0:sign*1.34),params);
    rider.traffic=snapshot;
    rider.speed=player?15:0;
    return tick;
}
} // namespace forzero::fixture
