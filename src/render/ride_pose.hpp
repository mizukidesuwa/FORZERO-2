#pragma once

#include "sim/rider.hpp"

namespace forzero {

// Match FORZERO-6 time-trial.js interpolatedRiderPose. Keep the simulation,
// timer and recordings at the latest complete step, even on sub-step frames.
class RidePose {
    struct Sample {
        Vec3 p;
        double heading, lean, travel;
        std::optional<double> pitch;
        VehicleId vehicle;
    };
    std::optional<Sample> previous_;
    Rider shown_;
public:
    void reset() { previous_.reset(); }
    void before_step(const Rider& r) {
        previous_=Sample{r.position,r.heading,r.lean,r.travel,
            r.has_terrain_contact ? std::optional<double>{r.terrain_contact.pitch} : std::nullopt,r.vehicle};
    }
    const Rider& sample(const Rider& r,double fraction) {
        if (!previous_ || previous_->vehicle!=r.vehicle) return r;
        const auto& a=*previous_;
        const double dx=r.position.x-a.p.x, dz=r.position.z-a.p.z;
        const double t=clamp(fraction,0.,1.);
        if (dx*dx+dz*dz>=36. || t>=.999) return r;
        shown_=r;
        shown_.position={mix(a.p.x,r.position.x,t),mix(a.p.y,r.position.y,t),mix(a.p.z,r.position.z,t)};
        const double turn=r.heading-a.heading;
        shown_.heading=a.heading+std::atan2(std::sin(turn),std::cos(turn))*t;
        shown_.lean=mix(a.lean,r.lean,t);
        shown_.travel=mix(a.travel,r.travel,t);
        if (a.pitch && r.has_terrain_contact)
            shown_.terrain_contact.pitch=mix(*a.pitch,r.terrain_contact.pitch,t);
        return shown_;
    }
};

} // namespace forzero
