#pragma once
#include "world/traffic.hpp"
#include "sim/world_query.hpp"
#include "sim/light_terrain.hpp"

namespace forzero {
// Active bodies carry a world-space height. Authored route offsets on
// inactive objects are road-relative and cannot select a flyover layer.
struct LightGround {
    WorldQuery& world;
    void resolve(rigid::Body& b,const light::Shape& s,const rigid::Body& previous,double dt) const {
        const auto p=b.center;
        auto plane=traffic_ground(world,p);
        auto floor=[&](Vec3 q,double low){
            if(auto d=world.flyover_at(q.x,q.z);d && *d<=previous.center.y)
                low=std::max(low,*d-kCityAsphalt+kRoadY);
            return low;
        };
        if(double y=floor(p,plane.point.y);y>plane.point.y) {
            plane.point.y=y;
            plane.normal=rigid::unit({-world.rider_grade(plane.point,0),1,-world.cross_grade(plane.point,0)});
        }
        light::support_terrain(b,s,previous,dt,plane,[&](Vec3 q){
            return floor(q,world.ride_elevation(q.x,q.z)+kRoadY);
        });
    }
};
}
