#pragma once
#include "sim/rider.hpp"
#include "world/work_barrier.hpp"
#include "world/map_world_query.hpp"
#include <stdexcept>

namespace forzero {
// Test-only start, derived from an actual work site. No actor or map edits.
inline int work_start(TrafficSystem& traffic,MapWorldQuery& world,Rider& rider,const SimParams& params,
                      const std::string& mode,WorkType type=WorkType::Panel) {
    traffic.reset("sparse",{},false,0,"course",3,1234,3);
    for (const auto& a:traffic.actors()) {
        if (a.role!=TrafficActor::Cone) continue;
        if (mode=="empty") throw std::runtime_error("Unexpected work site");
        const double t=a.advance+.2-a.start;
        const auto& last=traffic.actors().at(a.index+3);
        const auto head=traffic_position(a,t),tail=traffic_position(last,t);
        if (!head || !tail || last.role!=TrafficActor::Cone) throw std::runtime_error("Invalid array");
        if (mode.starts_with("barrier")) {
            // Select the event preset before the first step. Keep both clocks,
            // geometry, traffic and inputs identical for paired trials.
            if (type!=WorkType::Panel)
                for (auto& tr:last.responses->works) if (tr.id==last.index) tr.first=type;
            auto site=works::anchor(last,*tail);
            double sign=last.offset<0?-1:1;
            auto f=site.forward;
            double shift=mode=="barrier-pass"?2.2:mode=="barrier-graze"?1.19:0;
            double speed=(mode=="barrier-push" || mode=="barrier-hold")?3.4:mode=="barrier-graze"?6.:
                         rider.vehicle==VehicleId::Trail?22.:11.;
            double dist=mode=="barrier-rewind"?speed*1.13+1:4;
            double x=site.point.x-dist*f.x+shift*sign*f.z;
            double z=site.point.z-dist*f.z-shift*sign*f.x;
            relocate_rider(rider,{x,world.ride_elevation(x,z)+kRoadY,z},std::atan2(f.z,f.x),params);
            rider.speed=speed;
            return int(std::lround(t/params.clock.physics_step));
        }
        const double turn=a.offset<0 ? -1 : 1;
        double heading=std::atan2(head->point.z-tail->point.z,head->point.x-tail->point.x);
        if (mode=="single" || mode=="graze") heading+=turn*.5;
        const double offset=mode=="graze" ? turn*.5 : 0;
        const double x=tail->point.x-4*std::cos(heading)-offset*std::sin(heading);
        const double z=tail->point.z-4*std::sin(heading)+offset*std::cos(heading);
        relocate_rider(rider,{x,world.ride_elevation(x,z)+kRoadY,z},heading,params);
        rider.speed=rider.vehicle==VehicleId::Trail ? 28 : 11;
        return int(std::lround(t/params.clock.physics_step));
    }
    if (mode!="empty") throw std::runtime_error("No work site");
    return 0;
}
} // namespace forzero
