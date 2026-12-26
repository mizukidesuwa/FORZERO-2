#pragma once
#include "world/traffic.hpp"
#include "sim/swept_box.hpp"

namespace forzero {

// Scratch for one resolve call. Only TrafficContact survives the step.
// Vehicle, marker and assembly contacts all commit to the same slots.
struct NearTraffic {
    struct Car {
        const TrafficActor* actor;
        TrafficBody* live;
        Vec2 center,forward,travel;
        double left,right,top,bottom,ground;
        double elevation(WorldQuery&);
        contact::SweepBox box() const;
    };
    TrafficContact& state;
    WorldQuery& world;
    double time,dt,unit_mass;
    Car cars[48]{};
    int count=0;
    void add(const TrafficActor&,const TrafficPose&,TrafficBody*);
    void resolve();
    contact::Body mobile(Car&);
    void commit(Car&,const contact::Body&,Vec2 correction);
    bool available(int needed);
    // Object pose at the beginning of the step. Select the earliest
    // horizontal contact, leaving integration and terrain to the owner.
    bool test(Car&,const rigid::Body&,Vec3 half,contact::Patch&,double& height);
    bool strike(Car&,rigid::Body&,const rigid::Material&,const contact::Patch&,
                double height,double bounce,double friction);
};
} // namespace forzero
