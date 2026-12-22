#pragma once
#include "app/verify_ride_ui.hpp"
#include "world/traffic.hpp"

namespace forzero {

// Exercise the real throttle, HUD and phone while a scheduled shuttle dwells.
struct StoppedTrafficCheck : RideUiCheck {
    int start=0,stage=0;
    void setup(TrafficSystem& traffic,MapWorldQuery& world,Rider& rider,const SimParams& params,int& ticks) {
        traffic.reset("sparse",{},false,0,"course",3,1234,3);
        for (const auto& a:traffic.actors()) {
            if (a.kind!="shuttle" || a.role!=TrafficActor::None) continue;
            for(double t=0;t<600;t+=.5) {
                const auto p=traffic_position(a,t), next=traffic_position(a,t+3);
                if (!p || !next || p->entering || p->opacity<1 ||
                    p->point.x!=next->point.x || p->point.z!=next->point.z) continue;
                const double dx=p->forward.x*a.direction,dz=p->forward.z*a.direction;
                const double gap=a.half_l+(rider.vehicle==VehicleId::Bike?.46:.52);
                const double x=p->point.x-gap*dx,z=p->point.z-gap*dz;
                relocate_rider(rider,{x,world.ride_elevation(x,z)+kRoadY,z},std::atan2(dz,dx),params);
                start=ticks=int(std::lround(t/params.clock.physics_step));
                return;
            }
        }
        throw std::runtime_error("No stationary shuttle");
    }

    void advance(const Rider& rider,int ticks,bool phone,const std::string& dir,double elapsed) {
        if (elapsed>12000) throw std::runtime_error("Stationary contact timeout");
        capture.clear();
        if (!stage) { key(SDL_SCANCODE_W,true);stage=1;return; }
        if (ticks-start<240) return;
        if (rider.throttle<=0 || std::abs(rider.speed)*3.6>=.05 || std::abs(rider.travel)>.001)
            throw std::runtime_error("False speed or distance while holding throttle");
        if (stage==1) {
            if(!dir.empty())capture=(std::filesystem::path(dir)/"blocked.bmp").string();
        } else if (stage==2) key(SDL_SCANCODE_I);
        else if (stage==3) {
            if (!phone) throw std::runtime_error("Phone did not open");
            if(!dir.empty())capture=(std::filesystem::path(dir)/"phone.bmp").string();
        } else passed=true;
        ++stage;
    }
};
} // namespace forzero
