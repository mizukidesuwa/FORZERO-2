#pragma once
#include "sim/world_query.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace forzero {

// FORZERO 6.x: src/data/surfaces.js windPhysics, environment.js gustWind
// and shelteredWind. The fixed-step caller provides the time and seed.
struct RideWind {
    int speed=0, direction=0;
    bool gusts=false;
    bool operator==(const RideWind&) const = default;

    static double seed_phase(std::string_view seed) {
        std::uint32_t h=2166136261u;
        for(unsigned char c:seed) h=(h^c)*16777619u;
        return double(h)/4294967296.*(2*kPi);
    }

    const char* label() const {
        constexpr std::array names{"西风","西北风","北风","东北风","东风","东南风","南风","西南风"};
        return names[direction];
    }
    WindSample sample(double seconds, double phase) const {
        if(!speed) return {};
        double angle=direction*(kPi/4.), intensity=speed;
        if(gusts) {
            const double a=std::sin(seconds*.46+phase), b=std::sin(seconds*.93+phase*.71);
            angle+=(.73*b+.27*a)*kPi/15.;
            intensity*=1.+.145*a+.075*b;
        }
        return {std::cos(angle)*intensity,std::sin(angle)*intensity};
    }

    void load(double velocity, double bearing, bool variable) {
        speed=(velocity>=0 && velocity<=15) ? int(velocity) : 0;
        direction=(bearing>=0 && bearing<8) ? int(bearing) : 0;
        gusts=variable;
    }
};

struct WindResponse {
    double along=0, drive=0, top_speed=1, drag=1, lateral_grip=1;
};

inline WindResponse ride_wind(WorldQuery& world, const WindSample& wind, Vec3 p,
        double heading, double dt, double scale, bool sensitive, double& exposure) {
    if(wind.x==0 && wind.z==0) {
        exposure=1.;
        return {};
    }
    const double speed=std::hypot(wind.x,wind.z);
    const double dx=wind.x/speed, dz=wind.z/speed;
    const bool mountain=world.campus()=="shunde" || world.campus()=="shunde2";
    bool sheltered=false;
    for(double distance : {7.,16.}) {
        const double x=p.x-distance*dx,z=p.z-distance*dz;
        if(world.is_camera_blocked(x,z,0,p.y+2) ||
           (mountain && world.ride_elevation(x,z)>p.y+2.5)) {
            sheltered=true;
            break;
        }
    }
    exposure=mix(exposure,sheltered?.35:1.,1-std::exp(-5*dt));
    const double effective=speed*scale*exposure;
    const double hx=std::cos(heading),hz=std::sin(heading);
    const double along=hx*dx+hz*dz, drive=along*effective;
    const double loss=sensitive?clamp(std::abs(hz*dx-hx*dz)*effective*.025,0,.4):0;
    return {along,drive,clamp(1+drive*.014,.78,1.22),clamp(1-drive*.055,.52,1.85),1.-loss};
}

} // namespace forzero
