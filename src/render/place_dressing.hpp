#pragma once

#include "render/traffic.hpp"
#include "world/bus_ride.hpp"
#include "world/map_world_query.hpp"
#include "world/roadside.hpp"
#include "race/venues.hpp"

namespace forzero {

enum class PlaceModel { Rack, Entry, Seat, BusySeat };
std::size_t append_place_meshes(MeshPack&);

struct PlaceDressing {
    struct Instance { PlaceModel model; Vec3 position; double heading; world_events::Point source; };
    std::vector<Instance> instances;
    bool prepared=false;

    void prepare(MapWorldQuery& world,const BusRide& bus,std::span<const Venue> venues,
                 std::span<const RoadsideLandmark> delivery) {
        using namespace world_events;
        prepared=true;
        instances.clear();
        enum Type : unsigned { Parking=1, Entrance=2, Waiting=4 };
        struct Site { unsigned type; Point p; double radius; };
        std::vector<Site> sites;
        for (const auto& v:venues)
            sites.push_back({v.category=="图书馆" || v.category=="校园生活" ? Parking : Entrance,{v.x,v.z},v.radius});
        for (const auto& stop:bus.stops()) sites.push_back({Waiting,{stop.position.x,stop.position.z},5.5});
        for (const auto& d:delivery) sites.push_back({Entrance,{d.x,d.z},8});
        if (sites.empty()) return;
        std::vector<Footprint> occupied;
        for (const auto& s:world.spawns()) occupied.push_back({{s.x,s.z},4});
        std::vector<Corridor> views;
        struct Front { Site site; Point along,curb; };
        std::vector<Front> fronts;
        for (auto site:sites) {
            const auto p=site.p;
            occupied.push_back({p,site.radius});
            double best=20;
            Front front{site,{},{}};
            for (const auto& r:world.nearby_roads(p.x,p.z,20)) {
                double dx=r.end_x-r.x,dz=r.end_z-r.z,len=std::hypot(dx,dz);
                if (len<.01) continue;
                dx/=len; dz/=len;
                double u=clamp((p.x-r.x)*dx+(p.z-r.z)*dz,0,len);
                Point q{r.x+dx*u,r.z+dz*u};
                double d=std::hypot(p.x-q.x,p.z-q.z);
                if (d<best) { best=d; front.along={dx,dz}; front.curb=q; }
            }
            if (best>=20) continue;
            for (double d:{-14.,0.,14.})
                views.push_back({{front.curb.x+d*front.along.x,front.curb.z+d*front.along.z},p,1.4});
            fronts.push_back(front);
        }
        for (const auto& [site,f,curb]:fronts) {
            // A kerbside entrance must not advertise the opposite side of the
            // street. Only centre-line anchors can use either shoulder.
            const double offset=(site.p.z-curb.z)*f.x-(site.p.x-curb.x)*f.z;
            auto visible=[&](Point p,double y) {
                const double eye=world.ride_elevation(curb.x,curb.z)+1.45;
                for (int step=1;step<36;++step) {
                    const double t=step/36.;
                    const double x=mix(curb.x,p.x,t),z=mix(curb.z,p.z,t);
                    const double h=mix(eye,y+.95,t);
                    if (world.is_camera_blocked(x,z,.2,h) || world.is_tree_blocked(x,z,.4) ||
                        world.ride_elevation(x,z)>h-.2) return false;
                }
                return true;
            };
            const auto place=[&](unsigned type,PlaceModel model,double radius,double height) {
                if (!(type&site.type)) return;
                for (double along:{0.,7.,-7.,10.,-10.,13.,-13.}) for (double side:{1.,-1.})
                    for (double out:{6.,8.,10.,12.,15.}) {
                        if (side*offset<-.5) continue;
                        Point p{curb.x+along*f.x-side*out*f.z,curb.z+along*f.z+side*out*f.x};
                        if (std::hypot(p.x-site.p.x,p.z-site.p.z)>18 || !world.in_bounds(p.x,p.z) ||
                            !world.clear_of_roads(p.x,p.z,radius+1.3) || world.is_tree_blocked(p.x,p.z,radius+.45)) continue;
                        const double y=world.ride_elevation(p.x,p.z);
                        Candidate choice{type,{p,radius},height,3,0,.045,true};
                        for (int k=0;k<8;++k) {
                            double x=p.x+radius*std::cos(k*kPi/4),z=p.z+radius*std::sin(k*kPi/4);
                            if (!world.safe_to_ride(x,z,true,false) || world.flyover_at(x,z)) { choice.supported=false; break; }
                            choice.slope=std::max(choice.slope,std::abs(world.ride_elevation(x,z)-y)/radius);
                        }
                        if (!world.safe_to_ride(p.x,p.z,true,false) || world.flyover_at(p.x,p.z) ||
                            world.is_camera_blocked(p.x,p.z,radius+.2,y+.4) ||
                            world.is_camera_blocked(p.x,p.z,radius+.2,y+height)) choice.headroom=0;
                        if (select(1,site.type,choice,occupied,views)!=Selection::Accepted || !visible(p,y)) continue;
                        occupied.push_back(choice.bounds);
                        instances.push_back({model,{p.x,kRoadY+y,p.z},std::atan2(f.z,f.x)+(side>0?kPi:0.),site.p});
                        return;
                    }
            };
            place(Parking,PlaceModel::Rack,1.65,1.85);
            place(Entrance,PlaceModel::Entry,1.32,1.35);
            place(Waiting,PlaceModel::Seat,1.55,1.95);
        }
    }

    void append(std::vector<TrafficDraw>& draws,std::size_t base,const CameraFrame& camera,
                const TrafficSystem* traffic,double seconds) const {
        const int band=traffic ? traffic->commute_band(seconds) : -1;
        for (const auto& i:instances) {
            const double d=std::hypot(camera.eye.x-i.position.x,camera.eye.z-i.position.z);
            if (d>=115) continue;
            auto model=i.model;
            if (model==PlaceModel::Seat && (band==1 || band==3 || band==5)) model=PlaceModel::BusySeat;
            draws.push_back({base+std::size_t(model),mat4_placement(i.position,0,-i.heading),
                float(std::min(1.,(115-d)/20))});
        }
    }
};
} // namespace forzero
