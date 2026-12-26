#pragma once
#include "platform/world_sound.hpp"
#include "race/rivals.hpp"
#include "render/traffic.hpp"
#include "sim/ride_sky.hpp"
#include "world/map_world_query.hpp"

namespace forzero {

// Map and vehicle interpretation stays on the game side. Reuse the already
// validated spatial query, including for local maps, without modifying it.
class AudioScene final: public TrafficObserver {
    using Type=WorldSound::Type;
    WorldSound scene_;
    Vec3 ear_,right_,anchor_,water_;
    const MapWorldQuery* map_=nullptr;
    float shore_=0, trees_=0, city_=0;
    std::uint64_t generation_=0;

    void inspect(MapWorldQuery& world) {
        if(map_==&world && std::hypot(anchor_.x-ear_.x,anchor_.z-ear_.z)<3 &&
           std::abs(anchor_.y-ear_.y)<2) return;
        map_=&world;
        anchor_=ear_;
        trees_=city_=shore_=0;
        water_={};
        if(!world.in_bounds(ear_.x,ear_.z)) return;
        const auto tree=world.tree_circle_at(ear_.x,ear_.z,1.,32);
        if(tree) trees_=float(1.-std::min(1.,std::hypot(ear_.x-tree->x,ear_.z-tree->z)/32.));
        // Probe in world space. Camera rotation changes the pan, not the source.
        constexpr double d=.70710678118;
        constexpr Vec2 directions[]={{1,0},{d,d},{0,1},{-d,d},{-1,0},{-d,-d},{0,-1},{d,-d}};
        for(auto v:directions) {
            for(double radius:{10.,24.,42.}) {
                const double x=ear_.x+v.x*radius,z=ear_.z+v.z*radius;
                if(!world.in_bounds(x,z)) continue;
                if(world.is_camera_blocked(x,z,1.5,ear_.y)) { city_+=.22f;break; }
                if(world.water_hazard_at(x,z,std::nullopt)) {
                    const float strength=float(1-radius/55.);
                    water_.x+=strength*v.x;
                    water_.z+=strength*v.z;
                    shore_=std::max(shore_,strength);
                    break;
                }
            }
        }
        city_=std::min(city_,1.f);
    }
    float pan(double x,double z) const {
        return float((x*right_.x+z*right_.z)/std::max(1.,std::hypot(x,z)));
    }
    void moving(std::uint64_t id,Type type,Vec3 pos,Vec3 forward,double speed,double opacity) {
        if(!std::isfinite(speed) || !std::isfinite(opacity)) return;
        const double dx=pos.x-ear_.x,dz=pos.z-ear_.z;
        const auto distance=std::hypot(dx,pos.y-ear_.y,dz);
        if(!(distance<55.)) return;
        const double approach=-(dx*forward.x+dz*forward.z)*speed/std::max(1.,distance);
        if(!std::isfinite(approach)) return;
        scene_.add({id,type,float(distance),pan(dx,dz),float(std::abs(speed)),float(approach),float(opacity)});
    }
public:
    const WorldSound& sound() const {return scene_;}
    void begin(MapWorldQuery& world,const CameraFrame& camera,const Rider& shown,const SkySample& sky,
               CameraView view,bool observer,std::uint64_t generation) {
        scene_={};
        generation_=generation;
        ear_=camera.eye;
        right_=camera.right;
        inspect(world);
        scene_.trees=trees_;
        scene_.city=city_;
        scene_.shore=shore_;
        scene_.shore_pan=pan(water_.x,water_.z);
        scene_.night=float(clamp((std::abs(sky.minute-720)-330)/80.,0,1));
        scene_.rain=sky.rain;
        scene_.wet=sky.wet;
        scene_.wind=float(std::min(1.,std::hypot(sky.wind.x,sky.wind.z)/9.));
        scene_.air_pan=pan(sky.wind.x,sky.wind.z)*scene_.wind;
        const auto p=shown.position;
        const auto focus=observer?ear_:p;
        const auto roof=world.flyover_at(focus.x,focus.z);
        if(roof && *roof>focus.y+1.4 && *roof<focus.y+14) scene_.cover=1;
        const auto x=p.x-ear_.x,z=p.z-ear_.z;
        const float distance=float(std::hypot(x,p.y-ear_.y,z));
        if(observer || view==CameraView::Side) {
            scene_.self=audio::spatial_gain(distance,pan(x,z),observer?4.f:8.f,75.f);
            scene_.self_wind=std::min(1.f,3.f/std::max(1.f,distance));
        } else if(view!=CameraView::First) {
            scene_.self=audio::spatial_gain(0,pan(x,z)*.2f)*.94f;
            scene_.self_wind=.87f;
        }
    }

    void observe(std::size_t index,const TrafficActor& a,Vec3 point,Vec3 forward,
                 double speed,double opacity) override {
        const auto type=a.kind=="bus" || a.kind=="shuttle" ? Type::Bus :
                        a.pedal>=0 || a.kind=="bike" || a.kind=="shared" || a.kind=="ebike" ?
                        Type::Bicycle:Type::Car;
        moving((generation_<<32)|index,type,point,forward,speed*a.direction,opacity);
    }
    void riders(std::span<const RivalPose> riders) {
        std::size_t index=0;
        for(const auto& r:riders) {
            moving((std::uint64_t(1)<<63)+(index++),r.vehicle==VehicleId::Trail?Type::Motorcycle:Type::Bicycle,
                   r.position,{std::cos(r.heading),0,std::sin(r.heading)},r.speed,1);
        }
    }
};
} // namespace forzero
