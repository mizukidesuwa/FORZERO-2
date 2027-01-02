#include "core/json.hpp"
#include "race/venues.hpp"
#include "sim/bike_build.hpp"
#include "sim/rider.hpp"
#include "app/exploration_map.hpp"
#include "render/hud_overlay.hpp"
#include "world/city_map.hpp"
#if __has_include(<SDL3/SDL.h>)
#include "world/city_map_input.hpp"
#endif

#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
using namespace forzero;
std::string context;
int samples=0, trips=0, viewpoints=0;
double peak=0;
void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(context + " " + message);
}

void compare(std::optional<BusPose> pose, const JsonValue& row, int offset=0) {
    check(pose.has_value(), "missing pose");
    const auto& r=row.as_array();
    double error=std::max({std::abs(pose->position.x-r.at(offset).as_number()),
        std::abs(pose->position.y-r.at(offset+1).as_number()),
        std::abs(pose->position.z-r.at(offset+2).as_number()),
        std::abs(wrap_angle(pose->heading-r.at(offset+3).as_number()))});
    peak=std::max(peak,error);
    if (!(error<1e-8)) {
        std::cerr << "First divergence at sample " << samples << " error " << error
                  << " actual " << pose->position.x << ' ' << pose->position.y << ' ' << pose->position.z
                  << ' ' << pose->heading << " expected " << to_json_string(row) << '\n';
        check(false,"pose mismatch");
    }
    ++samples;
}

void test_bus(MapWorldQuery& world, BusRide& b) {
    const auto& id=world.campus();
    b.reset(world);
    if (id=="bloomsbury") {
        check(b.stops().size()==3 && b.model && b.half_length>0,"390 model and stops");
        const Vec3 opposite[]={{.74,0,-271.61},{429.84,0,-526.74},{582.38,0,-624.36}};
        for (int i=0;i<3;++i) for (int j=0;j<3;++j) if (i!=j) {
            auto p=opposite[i];
            check(b.nearby(b.stops()[i].position)==i && b.nearby(p)==i,"both sides of 390");
            check(b.command(BusRide::Action,p) && !b.command(BusRide::Select+i,p),"390 selection");
            check(b.command(BusRide::Select+j,p) && b.onboard() && b.vehicle(),"390 depart");
            const auto start=b.vehicle()->position;
            b.tick(3);
            check(b.vehicle() && std::hypot(start.x-b.vehicle()->position.x,start.z-b.vehicle()->position.z)>1,"390 movement");
            b.tick(b.seconds_left()+.001);
            const auto drop=b.take_pose();
            check(!b.active() && drop && b.nearby(drop->position)==j &&
                  world.safe_to_ride(drop->position.x,drop->position.z,true,false),"390 safe arrival");
            ++trips;
        }
        return;
    }
    if (id!="whut" && id!="yuehai") {
        check(!b.active() && !b.choosing() && !b.vehicle() && b.stops().empty(), "old network retained");
        return;
    }
    const auto ref=parse_json_file("build/city-map/"+id+".json");
    check(ref.as_array().size()==(id=="whut"?12:42), "trip count");
    for (const auto& trip:ref.as_array()) {
        const int start=trip.at("start").as_int(), end=trip.at("end").as_int();
        const auto p=b.stops().at(start).position;
        const double wait=trip.at("wait").as_number();
        context=id+" "+std::to_string(start)+"->"+std::to_string(end);
        auto start_trip=[&] {
            check(b.nearby(p)==start && b.command(BusRide::Action,p) && b.choosing(), "start");
            check(!b.command(BusRide::Select+start,p), "same stop");
            check(b.command(BusRide::Select+end,p) && b.active(), "choose");
            if (wait) {
                check(b.waiting() && !b.onboard() && !b.command(BusRide::Action,p), "early boarding");
                const auto& refs=trip.at("approach").as_array();
                for(size_t i=0;i<refs.size();++i) {
                    if (i) b.tick(wait/4);
                    compare(b.vehicle(),refs[i]);
                }
                check(b.command(BusRide::Action,p),"board");
            }
            check(b.onboard(),"not aboard");
        };
        start_trip();
        double last=0;
        for (const auto& sample : trip.at("samples").as_array()) {
            double t=sample.as_array()[0].as_number();
            b.tick(t-last);
            last=t;
            if (&sample==&trip.at("samples").as_array().back()) {
                if (b.active()) b.tick(1e-10);
                check(!b.active() && !b.vehicle(), "arrival");
                compare(b.take_pose(),trip.at("drop"));
            } else {
                compare(b.take_pose(),sample,1);
                compare(b.vehicle(),sample,1);
                check(!b.hint().empty(),"missing live hint");
            }
        }
        start_trip();
        check(b.command(BusRide::Action,p) && !b.active(), "skip");
        compare(b.take_pose(),trip.at("drop"));
        for (const auto& stop:trip.at("stops").as_array()) {
            start_trip();
            b.tick(stop.as_array().front().as_number());
            check(b.primary()=="下车" && b.command(BusRide::Action,p), "intermediate alighting");
            compare(b.take_pose(),stop,1);
        }
        start_trip();
        check(b.command(BusRide::Cancel,p) && !b.active() && !b.vehicle(), "cancel");
        auto pose=b.take_pose();
        check(pose && b.nearby(pose->position)==start,"cancellation drop");
        ++trips;
    }
}

void test_pin(MapWorldQuery& world,int w,int h) {
    CityMap map;
    map.open(world,{});
    const auto scale=hud_scale(w,h);
    auto view=map.canvas_view(w/scale,h/scale);
    HudState state;
    state.ride.world=&world;
    state.events.city_map=&map;
    state.events.can_navigate=true;
    state.input.touch_ui=w<900;
    build_game_hud(state,w,h);
    // Only captions which survived the renderer's overlap checks are clickable.
    if (!map.captions.empty()) {
        auto box=map.captions.back();
        map.tap(view,{box.x,box.y},12,10);
        check(map.selected==box.label && map.can_route() && !map.ready_to_navigate(500000000),"caption hit");
        map.command(CityMap::Navigate,&world);
        check(map.destination && map.destination_name==map.labels[box.label].name,"caption navigation");
        map.clear_destination();
#if __has_include(<SDL3/SDL.h>)
        auto click_name=[&](Uint64 held){
            SDL_Event e{};
            e.type=SDL_EVENT_FINGER_DOWN;
            e.tfinger.fingerID=7;
            e.tfinger.timestamp=900000000;
            e.tfinger.x=box.x/view.w;
            e.tfinger.y=box.y/view.h;
            city_map_event(map,e,w,h);
            e.type=SDL_EVENT_FINGER_UP;
            e.tfinger.timestamp+=held;
            city_map_event(map,e,w,h);
        };
        map.command(CityMap::Overview);
        build_game_hud(state,w,h);
        click_name(500000000);
        check(map.selected==box.label && !map.ready_to_navigate(2000000000),"long press should only show details");
        click_name(50000000);
        check(map.selected==box.label && map.ready_to_navigate(2000000000),"tap label should navigate");
#endif
    }
    map.command(CityMap::Overview);
    build_game_hud(state,w,h);
    CityMap::Point pixel{};
    for (float x=-.4f;x<.4f && !map.pin;x+=.1f)
        for (float y=-.4f;y<.4f && !map.pin;y+=.1f) {
            pixel=view.pixel({map.center.x+x*(map.hi.x-map.lo.x),map.center.y+y*(map.hi.y-map.lo.y)});
            map.last_tap_ns=0;
            map.tap(view,pixel,22,100);
        }
    check(map.pin && map.selected<0 && map.can_route(),"empty map pick");
    const auto point=view.unproject(pixel);
    check(!map.ready_to_navigate(100+CityMap::double_tap_ns-1),"single tap too early");
    check(map.ready_to_navigate(100+CityMap::double_tap_ns) && !map.ready_to_navigate(900000000),"single tap not consumed");
    map.command(CityMap::Navigate,&world);
    check(map.destination && map.destination_index==-1 && map.destination->x==point.x && map.destination->z==point.y &&
          std::abs(map.destination->y-world.ride_elevation(point.x,point.y)-kRoadY)<1e-6,"unprojection and height");
    auto goal=*map.destination;
    check(map.arrived(world,goal,1.15) && !map.arrived(world,goal,1.16),"coordinate arrival");
    map.open(world,{});
    check(map.cancel_selected() && map.destination->x==point.x,"resume map pin");
    map.tap(view,pixel,22,100);
    check(!map.cancel_selected(),"new coordinate cancels old goal");
    map.tap(view,pixel,22,200);
    check(!map.pin && map.zoom==2 && !map.ready_to_navigate(500000000),"double tap started navigation");
    map.command(CityMap::Navigate,&world);
    check(!map.destination,"coordinate navigation cancel");
#if __has_include(<SDL3/SDL.h>)
    map.command(CityMap::Overview);
    auto touch=[&](Uint32 type,SDL_FingerID id,float dx) {
        SDL_Event e{};
        e.type=type;
        e.tfinger.timestamp=100;
        e.tfinger.fingerID=id;
        e.tfinger.x=(pixel.x+dx)/view.w;
        e.tfinger.y=pixel.y/view.h;
        city_map_event(map,e,w,h);
    };
    touch(SDL_EVENT_FINGER_DOWN,1,0);
    touch(SDL_EVENT_FINGER_MOTION,1,20);
    touch(SDL_EVENT_FINGER_UP,1,0);
    check(!map.pin && !map.ready_to_navigate(500000000),"drag created a pin");
    touch(SDL_EVENT_FINGER_DOWN,1,0);
    touch(SDL_EVENT_FINGER_DOWN,2,24);
    touch(SDL_EVENT_FINGER_MOTION,2,48);
    touch(SDL_EVENT_FINGER_UP,2,48);
    touch(SDL_EVENT_FINGER_UP,1,0);
    check(map.zoom>1 && !map.pin && !map.ready_to_navigate(500000000),"pinch created a pin");
    map.command(CityMap::Overview);
    touch(SDL_EVENT_FINGER_DOWN,1,0);
    touch(SDL_EVENT_FINGER_CANCELED,1,0);
    check(!map.pin,"canceled touch created a pin");
    touch(SDL_EVENT_FINGER_DOWN,1,0);
    touch(SDL_EVENT_FINGER_UP,1,0);
    check(map.ready_to_navigate(500000000),"touch release did not navigate");
    touch(SDL_EVENT_FINGER_DOWN,1,0);
    touch(SDL_EVENT_FINGER_UP,1,0);
    SDL_Event lost{};
    lost.type=SDL_EVENT_WINDOW_FOCUS_LOST;
    city_map_event(map,lost,w,h);
    check(!map.ready_to_navigate(500000000) && !map.pin && map.fingers.empty(),"stale destination after focus loss");
#endif
}

// Find a short straight approach starting on an actual road. Drive the
// same stock vehicle and collision solver as free ride, then brake to rest.
int checked_stops=0,checked_lots=0,nearby_traffic=0,missed=0;

// Independently check the advertised point against the actual scheduled
// footprints. A successful approach at a lucky instant is insufficient.
int occupied_stops(MapWorldQuery& world,const CityMap& map,TrafficSystem traffic,unsigned seed,int minute) {
    traffic.reset("rush",world.default_start().spawn,false,0,"course",3,seed,-1,"day",0,minute);
    std::vector<const CityLabel*> stops;
    for (const auto& l:map.labels) if (l.has_stop()) stops.push_back(&l);
    std::set<const CityLabel*> blocked;
    for (int sample=0;sample<1200;++sample) {
        const double time=30+sample*.1;
        for (const auto& car:traffic.actors()) {
            const auto p=traffic_position(car,time);
            if (!p || p->opacity<std::max(.7,car.collision_opacity)) continue;
            const auto& f=p->forward;
            for (const auto* l:stops) {
                const double x=l->stop_x-p->point.x, z=l->stop_z-p->point.z;
                if (x*x+z*z>100) continue;
                const double reach=std::max(0.,std::abs(f.x*x+f.z*z)-car.half_l);
                const double side=std::max(0.,std::abs(f.x*z-f.z*x)-car.half_w);
                if (reach*reach+side*side<.52*.52 && std::abs(l->y-traffic_elevation(world,*p))<1.05 &&
                    blocked.insert(l).second)
                    std::cerr<<world.campus()<<" occupied "<<l->name<<" by "<<car.kind<<" at minute "<<minute
                             <<" at "<<time<<"s gap="<<std::hypot(reach,side)<<'\n';
            }
        }
    }
    return int(blocked.size());
}

bool ride_to_stop(MapWorldQuery& world,const CityMap& map,VehicleId vehicle,TrafficSystem* traffic=nullptr) {
    static const auto params=load_sim_params("assets/physics/ride.json");
    const auto& p=*map.destination;
    struct Run { double distance, x, z; };
    std::vector<Run> runs;
    for (const auto& road:map.roads) {
        const double u=road.end_x-road.x, v=road.end_z-road.z;
        const double span=std::hypot(u,v);
        if (span<1) continue;
        const double t=clamp(((p.x-road.x)*u+(p.z-road.z)*v)/span,0.,span);
        const double x=road.x+t*u/span,z=road.z+t*v/span;
        if (std::hypot(x-p.x,z-p.z)>24) continue;
        for (double d : {-12.,12.,-8.,8.,0.}) {
            const double along=clamp(t+d,0.,span);
            const double a=road.x+along*u/span,b=road.z+along*v/span;
            const double distance=std::hypot(a-p.x,b-p.z);
            // A rider already on the shoulder can continue parallel to
            // the road instead of cutting diagonally across a moving lane.
            if (std::abs(along-t)>=7 && std::hypot(x-p.x,z-p.z)<10)
                runs.push_back({std::abs(along-t),a+p.x-x,b+p.z-z});
            if (distance>=7. && distance<=26.) runs.push_back({distance,a,b});
        }
    }
    std::sort(runs.begin(),runs.end(),[](auto a,auto b){return std::abs(a.distance-12)<std::abs(b.distance-12);});
    const auto& weather=params.weather_for("day");
    std::string collision;
    for (const auto& run:runs) {
        const Vec3 from{run.x,world.ride_elevation(run.x,run.z)+kRoadY,run.z};
        if (std::abs(from.y-p.y)>.5 || world.surface_kind_at(run.x,run.z,true,false)!="paved" ||
            !world.safe_to_ride(run.x,run.z,true,false) || world.flyover_at(run.x,run.z)) continue;
        const double angle=std::atan2(p.z-run.z,p.x-run.x);
        auto rider=make_vehicle_rider(vehicle,build_vehicle_tuning(vehicle,{}),world);
        relocate_rider(rider,from,angle,params);
        if (traffic) {
            traffic->reset("rush",from,false,angle,"course",3,1234,3,"day",0,720);
            check(traffic->density()==3 && !traffic->actors().empty(),"missing approach traffic");
        }
        bool braking=false;
        int stopped=0;
        for (int tick=0;tick*params.clock.physics_step<10;++tick) {
            const auto before=rider.position;
            const double dist=std::hypot(before.x-p.x,before.z-p.z);
            braking|=dist<1.75;
            DriveInput input;
            input.gas=!braking && rider.speed<3.4;
            input.brake=braking;
            // Test normal traffic after its spawn grace. Do not remove
            // vehicles, skip collisions or accept a shove as an arrival.
            const double time=(traffic?30.:0.)+tick*params.clock.physics_step;
            move_cyclist(rider,input,params.clock.physics_step,false,time,time*1000,weather,
                         RideMode::Standard,true,world,params,traffic);
            if (rider.traffic.touched() || rider.traffic.constraint.id>=0) {
                const int id=rider.traffic.constraint.id;
                collision=" at "+std::to_string(time)+"s, "+std::to_string(dist)+"m from stop, "+
                          ((id>=0 && id<int(traffic->actors().size())) ? traffic->actors()[id].kind : "obstruction");
                break;
            }
            if (std::hypot(rider.position.x-before.x,rider.position.z-before.z)>.5) break;
            if (braking && std::abs(rider.speed)<.08 && map.arrived(world,rider.position,rider.speed)) {
                if (!traffic) return true;
                if (++stopped*params.clock.physics_step<2) continue;
                for (const auto& actor:traffic->actors()) {
                    const auto pose=traffic_position(actor,time,&rider.position);
                    if (pose && pose->opacity>.7 && actor.role!=TrafficActor::Cone &&
                        std::hypot(pose->point.x-rider.position.x,pose->point.z-rider.position.z)<30) {
                        ++nearby_traffic;
                        break;
                    }
                }
                return true;
            }
            if (stopped || (tick*params.clock.physics_step>2 && std::abs(rider.speed)<.04)) break;
        }
    }
    if (!collision.empty()) std::cerr<<collision;
    return false;
}

void test_stops(MapWorldQuery& world) {
    CityMap map;
    map.open(world,{});
    TrafficSystem traffic;
    int lots=0,stops=0,services=0,rides=0,live=0;
    bool tested_wall=false;
    for (const auto& label : map.labels) {
        if (label.category!="建筑") continue;
        if (!lots) traffic.load("assets/traffic",world.campus());
        const auto name=std::string(label.name);
        ++lots;
        check(label.kind==CityLabel::Place && label.access!=CityLabel::Direct,"missing stop metadata "+name);
        map.selected=int(&label-map.labels.data());
        if (label.access==CityLabel::NoStop) {
            check(!map.can_route(),"routable lot without an approach "+name);
            map.command(CityMap::Navigate,&world);
            check(!map.destination,"navigation inside an unverified lot "+name);
            continue;
        }
        map.command(CityMap::Navigate,&world);
        check(map.destination && map.destination_name==name && map.destination_radius>0 &&
              map.destination_radius<=3.2,"invalid outdoor destination "+name);
        const auto p=*map.destination;
        check(p.x==label.stop_x && p.z==label.stop_z && world.safe_to_ride(p.x,p.z,true,false) &&
              !world.is_tree_blocked(p.x,p.z,.42) && !world.is_camera_blocked(p.x,p.z,.42,p.y+.45) &&
              std::abs(p.y-world.ride_elevation(p.x,p.z)-kRoadY)<1e-6,"blocked stopping place "+name);
        check(map.arrived(world,p,1.15) && !map.arrived(world,p,1.16) &&
              !map.arrived(world,{p.x,p.y+1.06,p.z},0) && !map.arrived(world,{p.x,p.y-1.06,p.z},0) &&
              !map.arrived(world,{p.x+map.destination_radius+.001,p.y,p.z},0),"outdoor arrival limits "+name);
        if (label.access==CityLabel::Service) {
            const auto* v=nearby_venue(world,p,0);
            check(v && v->name==label.name && v->radius>=map.destination_radius,"wrong venue "+name);
            ++services;
        } else {
            check(world.surface_kind_at(p.x,p.z,true,false)=="paved" && !world.flyover_at(p.x,p.z),
                  "expected ground-level pavement "+name);
        }
        const Vec3 opposite{p.x+2,p.y,p.z};
        if (!tested_wall && map.arrived(world,opposite,0)) {
            world.add_obstacle_footprint(p.x+1,p.z,.09,4,0,p.y+2);
            check(!map.arrived(world,opposite,0),"arrival through barrier "+name);
            world.clear_dynamic_obstacles();
            check(map.arrived(world,opposite,0),"barrier persisted "+name);
            tested_wall=true;
        }
        for (const auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
            if (ride_to_stop(world,map,vehicle)) ++rides;
            else std::cerr<<context<<" no straight approach "<<name<<" "<<vehicle_id_name(vehicle)<<'\n';
            if (ride_to_stop(world,map,vehicle,&traffic)) ++live;
            else std::cerr<<" "<<context<<" no clear stop in traffic "<<name<<" "<<vehicle_id_name(vehicle)<<'\n';
        }
        map.clear_destination();
        ++stops;
    }
    if (!lots) return;
    checked_stops+=stops;
    checked_lots+=lots;
    check(tested_wall,"no barrier test");
    std::cout<<context<<" outdoor stops "<<stops<<"/"<<lots<<", services "<<services
             <<", traffic off "<<rides<<", rush "<<live<<'\n';
    missed+=stops*4-rides-live;
    for (auto [seed,minute]:{std::pair{1234u,720},std::pair{83u,475},std::pair{979u,1050}})
        missed+=occupied_stops(world,map,traffic,seed,minute);
}

void test_map(MapWorldQuery& world, int& landmarks, int& venues, int& stations, int& roads) {
    CityMap map;
    map.open(world,{});
    check(!map.labels.empty() && !map.roads.empty(),"no labels or roads");
    if (world.campus()=="bloomsbury") {
        for (std::string_view name : {"UCL Main Quad", "Wilkins Building", "Church of Christ the King",
                "UCL IOE 20 Bedford Way", "IOE Level 4", "26 Bedford Way", "IALS", "SOAS", "Birkbeck",
                "Torrington Square", "Student Central", "Warburg Institute", "Stewart House",
                "Darwin Building", "UCL Physics", "UCL Engineering", "Student Centre", "Senate House",
                "Cruciform Building", "Lewis Building", "Philips Building", "Slade Research Centre",
                "UCL School of Pharmacy", "Dilke House", "Passfield Hall", "Ian Baker House", "Ramsay Hall"}) {
            const auto label=std::find_if(map.labels.begin(),map.labels.end(),[&](const CityLabel& l) {
                return l.kind==CityLabel::Place && l.name==name;
            });
            check(label!=map.labels.end() && world.safe_to_ride(label->x,label->z,true,true) &&
                  !world.is_tree_blocked(label->x,label->z,.4),"unreachable entrance "+std::string(name));
            map.selected=int(label-map.labels.begin());
            map.command(CityMap::Navigate,&world);
            check(map.destination && map.destination_name==name &&
                  std::abs(map.destination->y-world.ride_elevation(label->x,label->z)-kRoadY)<1e-6,
                  "campus navigation "+std::string(name));
            map.command(CityMap::Navigate);
        }
        map.selected=-1;
    }
    std::set<std::string_view> names;
    for (const auto& l : map.labels) {
        check(!l.name.empty() && std::isfinite(l.x) && std::isfinite(l.z),"invalid label");
        if (l.has_pin()) {
            map.selected = int(&l - map.labels.data());
            check(map.can_route(),"missing entrance");
            map.command(CityMap::Navigate);
            check(map.destination && map.destination_name == l.name,"destination");
            auto p = *map.destination;
            check(std::abs(p.y-world.ride_elevation(p.x,p.z)-kRoadY)<1e-6 || l.kind==CityLabel::Landmark,
                  "entrance elevation");
            check(map.arrived(world,p,1.15) && !map.arrived(world,p,1.16),"stop speed "+std::string(l.name));
            if (l.kind==CityLabel::Venue || l.kind==CityLabel::Viewpoint) {
                check(map.guiding_stop() && !map.arrived(world,{p.x,p.y+1.1,p.z},0),
                      "stop on another level "+std::string(l.name));
                map.complete_destination();
                check(map.last_stop==map.selected && map.at_stop(world,map.last_stop,p,0),
                      "stop lost after arrival "+std::string(l.name));
                if(l.kind==CityLabel::Venue) {
                    VenueSession visit;
                    check(!visit.enter(world,p,1.16) && !visit.enter(world,{p.x,p.y+1.1,p.z},0) &&
                          visit.enter(world,p,0) && visit.id()==l.id,
                          "wrong outdoor service at "+std::string(l.name));
                }
                map.command(CityMap::Navigate);
            }
            if (l.kind==CityLabel::Viewpoint) {
                ++viewpoints;
                check(!l.category.empty() && !l.id.empty() && !map.visible(l),"scenic overview");
                check(world.safe_to_ride(l.x,l.z,true,true) && !world.is_tree_blocked(l.x,l.z,.4) &&
                      world.surface_kind_at(l.x,l.z,true,false)=="paved","scenic approach "+std::string(l.name));
                world.add_obstacle_footprint(p.x+1,p.z,.09,4,0,p.y+2);
                check(!map.arrived(world,{p.x+2,p.y,p.z},0) &&
                      !map.at_stop(world,map.selected,{p.x+2,p.y,p.z},0),"viewpoint through a wall");
                world.clear_dynamic_obstacles();
                check(map.arrived(world,p,0),"lost viewpoint after clearing scenery");
            }
            p.x += l.radius+.001;
            check(!map.arrived(world,p,0),"outside radius");
            map.command(CityMap::Navigate);
            check(!map.destination && map.destination_name.empty(),"cancel destination");
        }
        if (l.kind==CityLabel::Venue) ++venues;
        if (l.kind==CityLabel::Station) ++stations;
        if (l.kind==CityLabel::Landmark) ++landmarks;
        if (l.kind==CityLabel::Road) names.insert(l.name);
    }
    roads+=int(names.size());
    auto view=map.canvas_view(1280,720);
    auto pivot=view.pixel(map.center);
    pivot.x+=11;
    auto anchor=map.center;
    anchor.x+=11/view.scale;
    map.move_view(view,pivot,pivot,2);
    check(std::abs(map.canvas_view(1280,720).pixel(anchor).x-pivot.x)<.001f,"zoom pivot");
    for (int i=0;i<9;++i) map.command(CityMap::ZoomIn);
    check(map.zoom==12,"zoom cap");
    map.command(CityMap::Overview);
    check(map.zoom==1 && map.selected==-1,"overview");
    map.command(CityMap::Next);
    check(map.selected>=0 && map.zoom==4,"cycle");
    map.command(CityMap::Navigate);
    const auto selected=map.selected;
    map.open(world,{});
    check(map.destination && map.selected==selected,"resume navigation");
    map.clear_destination();
    map.command(CityMap::Focus);
    view=map.canvas_view(1280,720);
    map.tap(view,view.mid(),12,100);
    check(map.selected>=0,"tap");
    map.tap(view,view.mid(),12,200);
    check(map.zoom==8,"double tap");
    for(int i=0;i<CityLabel::KindCount+1;++i) {
        map.command(CityMap::Filter);
        map.command(CityMap::Next);
        check(map.selected>=0 && map.visible(map.labels[map.selected]),"category");
    }
    map.open(world,{});
    const int scenery=CityLabel::Viewpoint+1;
    map.set_filter(scenery);
    if(map.has_filter(scenery)) {
        check(map.filter==scenery && map.selected>=0 && !map.destination && !map.ready_to_navigate(500000000),
              "preview changed navigation");
        int first=map.selected;
        std::set<std::string_view> seen;
        do {
            const auto& view=map.labels[map.selected];
            check(view.kind==CityLabel::Viewpoint && seen.insert(view.id).second,"cycle of viewpoints");
            const auto v=map.canvas_view(1280,720);
            const auto choice=map.selected;
            map.selected=-1;
            map.tap(v,v.mid(),13,100);
            check(map.selected==choice && !map.pin,"tap viewpoint");
            map.command(CityMap::Next);
        } while(map.selected!=first);
        check(std::count_if(map.labels.begin(),map.labels.end(),[](const CityLabel& l) {
            return l.kind==CityLabel::Viewpoint;
        })==int(seen.size()),"unreachable viewpoint");
    } else check(!map.filter && map.selected==-1,"unavailable scenery filter");
    map.open(world,{});
    HudState h;
    h.ride.world=&world;
    h.ride.map_label=world.campus();
    map.command(CityMap::Next);
    for (auto size : {std::pair{390,844},std::pair{1600,900},std::pair{844,390}}) {
        test_pin(world,size.first,size.second);
        h.input.touch_ui=size.first<900;
        for (bool big : {false,true}) {
            h.events.city_map=big ? &map : nullptr;
            h.events.can_navigate = true;
            std::vector<UiButton> buttons;
            auto mesh=build_game_hud(h,size.first,size.second,&buttons);
            check(!mesh.empty(),"empty map HUD");
            for (auto& v:mesh) check(std::isfinite(v.x) && std::isfinite(v.y),"invalid HUD vertex");
            check(std::any_of(buttons.begin(),buttons.end(),[&](const auto& button){
                return button.action==(big?UiAction::CityMapCommand:UiAction::CityMapOpen);
            }),"missing map control");
            if (big) for (auto& button:buttons)
                check(button.x>=0 && button.y>=0 && button.x+button.w<=1.001 && button.y+button.h<=1.001,
                      "map control outside viewport");
            if (big) {
                auto nav=[](const auto& b) { return b.action==UiAction::CityMapCommand && b.index==CityMap::Navigate; };
                check(std::any_of(buttons.begin(),buttons.end(),nav),"missing navigation control");
                h.events.can_navigate=false;
                buttons.clear();
                build_game_hud(h,size.first,size.second,&buttons);
                check(std::none_of(buttons.begin(),buttons.end(),nav),"event navigation leaked");
                map.popup=CityMap::Popup::Categories;
                build_game_hud(h,size.first,size.second,&buttons);
                for(const auto& button:buttons) if(button.action==UiAction::CityFilterPick)
                    check(button.y>=0 && button.y+button.h<=1.001 && map.has_filter(button.index),
                          "category outside viewport");
                map.popup=CityMap::Popup::None;
            }
        }
    }
}

void check_wall(CityMap& map, MapWorldQuery& world) {
    const Vec3 stop=*map.destination, road=*map.building_approach;
    const double t=std::min(5.,map.destination_radius*.9)/std::hypot(stop.x-road.x,stop.z-road.z);
    Vec3 before{stop.x+(road.x-stop.x)*t,0,stop.z+(road.z-stop.z)*t};
    before.y=world.ride_elevation(before.x,before.z)+kRoadY;
    check(map.arrived(before,0,world),"unobstructed arrival rejected");
    // Both positions stay safe. A thin wall between them must still block arrival.
    world.add_obstacle_footprint((before.x+stop.x)/2,(before.z+stop.z)/2,.08,4,
                                 std::atan2(stop.z-before.z,before.x-stop.x),stop.y+4);
    check(world.safe_to_ride(before.x,before.z,true,false) && world.safe_to_ride(stop.x,stop.z,true,false) &&
          !map.arrived(before,0,world),"arrival across a wall");
    world.clear_dynamic_obstacles();
    check(map.arrived(before,0,world) && !map.refresh_building(world),"removed obstacle still blocked arrival");
    auto obstructed=map;
    world.add_obstacle_footprint(stop.x,stop.z,3,3,0,stop.y+5);
    check(obstructed.refresh_building(world),"scene blocked a stop without invalidating guidance");
    if (obstructed.destination) {
        check(obstructed.destination_index==map.destination_index && obstructed.building_approach &&
              obstructed.arrived(*obstructed.destination,0,world) && !obstructed.refresh_building(world),
              "unusable alternate stop");
        const auto actual=*obstructed.destination;
        const int lot=obstructed.destination_index;
        obstructed.complete_destination();
        obstructed.open(world,actual);
        check(obstructed.last_stop==lot && obstructed.at_stop(world,lot,actual,0) &&
              obstructed.stop_target(lot).x==actual.x && obstructed.stop_target(lot).z==actual.z,
              "lost the alternate entrance after arrival");
        check(!obstructed.at_stop(world,lot,actual,1.16) &&
              !obstructed.at_stop(world,lot,{actual.x,actual.y+1.1,actual.z},0) &&
              !obstructed.at_stop(world,lot,stop,0),"invalid departure at alternate entrance");
        obstructed.open(world,{actual.x+20,actual.y,actual.z});
        check(obstructed.last_stop<0 && obstructed.stop_target(lot).x==stop.x &&
              obstructed.stop_target(lot).z==stop.z,"alternate entrance leaked to another stop");
    }
    world.clear_dynamic_obstacles();
    obstructed=map;
    const auto& label=map.labels[map.destination_index];
    world.add_obstacle_footprint(label.x,label.z,350,350,0,stop.y+300);
    check(obstructed.refresh_building(world) && !obstructed.destination && !obstructed.building_approach &&
          obstructed.unavailable_building==map.destination_index,"no available stop retained a stale route");
    world.clear_dynamic_obstacles();
}

void test_switches(const CityMap& source, MapWorldQuery& world, const WorkshopNetwork& network,
                   const Rider& rider, ActivitySession& navigation) {
    CityMap map=source;
    // Switching to a normal pin at the *same* goal must also invalidate the cached approach.
    ActivitySession plain;
    plain.guide_to(rider,world,&network,*map.destination);
    navigation.guide_to(rider,world,&network,*map.destination);
    check(plain.guide().distance==navigation.guide().distance &&
          plain.guide().line.size()==navigation.guide().line.size(),"stale building route to plain pin");
    for (int i=0;i<int(map.labels.size());++i) {
        const auto& l=map.labels[i];
        if (!l.has_pin()) continue;
        map=source;
        map.selected=i;
        map.command(CityMap::Navigate,&world);
        check(map.destination && !map.building_approach && map.unavailable_building<0 &&
              map.destination->x==l.x && map.destination->z==l.z && map.destination_name==l.name,
              "building route leaked into a fixed location");
    }
    map=source;
    Exploration roads;
    roads.prepare(world,&network,{});
    check(!roads.sections().empty(),"missing sections");
    SectionGuide guide;
    guide.start(map,0,roads.sections().front(),world);
    check(map.entry_target && !map.building_approach && map.unavailable_building<0 &&
          map.destination_index<0 && map.destination_radius==5,"old approach on exploration route");
}

int test_buildings(MapWorldQuery& world, bool report, CityMap& previous) {
    previous.open(world,{});
    check(!previous.destination && !previous.building_approach && previous.unavailable_building<0,
          "building navigation survived a map change");
    CityMap map;
    map.open(world,{});
    int total=0,resolved=0;
    bool tested_wall=false;
    std::optional<WorkshopNetwork> network;
    Rider rider;
    rider.position=world.default_start().spawn;
    ActivitySession nav;
    for (int i=0;i<int(map.labels.size());++i) {
        const auto& l=map.labels[i];
        if (!l.building()) continue;
        ++total;
        context=world.campus()+" "+std::string(l.name);
        map.clear_destination();
        map.selected=i;
        map.command(CityMap::Focus);
        const auto caption=map.center;
        map.command(CityMap::Navigate,&world);
        check(map.center.x==caption.x && map.center.y==caption.y &&
              caption.x==float(l.x) && caption.y==float(l.z),"caption moved");
        if (report) std::cout<<world.campus()<<'\t'<<i<<'\t'<<l.name<<'\t'<<l.x<<'\t'<<l.z<<'\t';
        if (!map.destination) {
            check(map.unavailable_building==i && !map.building_approach,"missing fallback");
            if (report) std::cout<<"manual\t\t\t\t\t\n";
            // Retry with an active manual destination. Failure cannot clear or replace it.
            map.selected=-1;
            map.pin=CityMap::Point{float(rider.position.x),float(rider.position.z)};
            map.command(CityMap::Navigate,&world);
            check(map.destination && map.destination_index==-1 && map.unavailable_building<0,"manual pin blocked");
            const auto manual=*map.destination;
            map.selected=i;
            map.command(CityMap::Navigate,&world);
            check(map.unavailable_building==i && map.destination_index==-1 && map.destination &&
                  map.destination->x==manual.x && map.destination->z==manual.z,"failed route overwrote pin");
            continue;
        }
        ++resolved;
        check(map.destination_index==i && map.building_approach && map.unavailable_building<0 &&
              map.destination_radius==(l.has_stop()?l.radius:7.8) && !map.entry_target,"invalid building route");
        const auto p=*map.destination,a=*map.building_approach;
        const double distance=std::hypot(a.x-p.x,a.z-p.z);
        if (report) std::cout<<"stop\t"<<p.x<<'\t'<<p.y<<'\t'<<p.z<<'\t'<<a.x<<'\t'<<a.z<<'\n';
        check(map.arrived(p,1.15,world) && !map.arrived(p,1.16,world) &&
              !map.arrived({p.x,p.y+1.1,p.z},0,world) && !map.arrived({p.x,p.y-1.1,p.z},0,world) &&
              !map.arrived({p.x+7.81,p.y,p.z},0,world),"speed, height or radius");
        if (!network) network.emplace(parse_json_file("assets/maps/"+world.campus()+"/workshop.json"));
        nav.guide_to(rider,world,&*network,p,a);
        const auto& line=nav.guide().line;
        check(line.size()>=2 && std::hypot(line.back().x-p.x,line.back().z-p.z)<.01,"missing route");
        const auto q=line[line.size()-2];
        check(std::hypot(q.x-a.x,q.z-a.z)<1,"last leg used a different road");
        const int steps=std::max(1,int(std::ceil(distance/.25)));
        for (int j=0;j<=steps;++j) {
            const double t=double(j)/steps;
            const auto x=p.x+(q.x-p.x)*t,z=p.z+(q.z-p.z)*t;
            check(world.safe_to_ride(x,z,true,false) && !world.is_tree_blocked(x,z,.4),"blocked final leg "+std::to_string(distance)+" at "+std::to_string(j)+"/"+std::to_string(steps));
        }
        if (distance>10) {
            Rider on_leg;
            on_leg.position=a;
            nav.guide_to(on_leg,world,&*network,p,a);
            on_leg.position={(p.x+a.x)/2,0,(p.z+a.z)/2};
            on_leg.position.y=world.ride_elevation(on_leg.position.x,on_leg.position.z)+kRoadY;
            nav.guide_to(on_leg,world,&*network,p,a);
            check(std::abs(nav.guide().distance-distance/2)<.1,"replan sent rider back to road");
        }
        if (!tested_wall && distance>map.destination_radius) {
            map.open(world,rider.position);
            check(map.cancel_selected() && map.building_approach,"route lost on reopening map");
            check_wall(map,world);
            test_switches(map,world,*network,rider,nav);
            previous=map;
            tested_wall=true;
        }
        map.command(CityMap::Navigate,&world);
        check(!map.destination && !map.building_approach,"stale approach after cancel");
    }
    check(!total || (tested_wall && resolved>0),"no accessible building");
    if (!report) std::cout<<"[BUILDINGS] "<<world.campus()<<" stops="<<resolved<<" manual="<<total-resolved<<" total="<<total<<'\n';
    return total;
}

CityLabel venue_label(MapWorldQuery& world,std::string_view id) {
    for(const auto& p:city_labels(world)) if(p.kind==CityLabel::Venue && p.id==id) return p;
    throw std::runtime_error("Missing venue "+std::string(id));
}

// At the dining hall the footpath and the lakeside road pass within the
// same entrance circle, but their next junctions are far apart.
void test_roadside_choice() {
    context="outdoor navigation at adjacent roads";
    MapWorldQuery world("assets/maps/yuehai/world.fzwq");
    WorkshopNetwork graph(parse_json_file("assets/maps/yuehai/workshop.json"));
    const auto dining=venue_label(world,"wenshan-dining"), hill=venue_label(world,"hill");
    Rider departing;
    departing.position=dining.target();
    ActivitySession departure;
    departure.guide_to(departing,world,&graph,hill.target(),{},hill.radius);
    const auto side=departure.guide().line.at(1), pin=dining.target();
    const double gap=std::hypot(side.x-pin.x,side.z-pin.z);
    check(gap>3 && gap<=dining.radius,"unverified roadside connector");
    for (auto [from,to]:{std::pair{hill,dining},std::pair{dining,hill}}) {
        Rider rider;
        rider.position=from.target();
        ActivitySession session,plain;
        plain.guide_to(rider,world,&graph,to.target());
        session.guide_to(rider,world,&graph,to.target());
        session.guide_to(rider,world,&graph,to.target(),{},to.radius);
        const auto& guide=session.guide();
        std::cout<<"[STOP] "<<from.id<<" to "<<to.id<<" "<<guide.distance<<" m\n";
        check(guide.line.size()>2 && std::abs(guide.distance-186)<186*.02,
              "detour past a usable entrance");
        if (to.id==dining.id) {
            const auto entry=guide.line[guide.line.size()-2];
            const double last=std::hypot(entry.x-pin.x,entry.z-pin.z);
            check(last>dining.radius && last<=20,"missed the clear final approach");
            world.add_obstacle_footprint((entry.x+pin.x)/2,(entry.z+pin.z)/2,.55,.55,0,pin.y+4);
            ActivitySession detour;
            detour.guide_to(rider,world,&graph,to.target(),{},to.radius);
            const auto& line=detour.guide().line;
            check(line.size()>2 && detour.guide().distance>guide.distance &&
                  std::hypot(line[line.size()-2].x-side.x,line[line.size()-2].z-side.z)<.1,
                  "cut across an obstructed final approach");
            world.clear_dynamic_obstacles();
        }
        // The short connection crosses a few metres of paved shoulder.
        // Blocking it must restore the original road in both directions.
        world.add_obstacle_footprint((side.x+pin.x)/2,(side.z+pin.z)/2,.55,.55,0,pin.y+4);
        ActivitySession blocked;
        blocked.guide_to(rider,world,&graph,to.target(),{},to.radius);
        const auto& fallback=blocked.guide().line;
        const auto& original=plain.guide().line;
        // The road must match the ordinary route up to the last shoulder.
        // At the far end a clear approach may replace its right-angle turn.
        auto same=[](Vec3 a,Vec3 b) { return a.x==b.x && a.z==b.z; };
        check(blocked.guide().distance>600 && fallback.size()>2 &&
              (fallback.size()==original.size() || fallback.size()+1==original.size()) &&
              std::equal(fallback.begin(),fallback.end()-1,original.begin(),same) &&
              same(fallback.back(),original.back()),"shortcut through a placed wall");
        world.clear_dynamic_obstacles();
        session.guide_to(rider,world,&graph,to.target());
        check(guide.distance==plain.guide().distance && guide.line.size()==plain.guide().line.size(),
              "stop projection leaked to ordinary navigation");
    }
}

void test_grass_entrance() {
    context="outdoor navigation at the pavement edge";
    MapWorldQuery world("assets/maps/whut/world.fzwq");
    WorkshopNetwork graph(parse_json_file("assets/maps/whut/workshop.json"));
    auto approach=[&](const CityLabel& stop,double degrees,bool paved_boundary) {
        const auto goal=stop.target(&world);
        const double yaw=degrees*kPi/180;
        auto at=[&](double gap) {
            const auto x=goal.x-gap*std::cos(yaw),z=goal.z-gap*std::sin(yaw);
            return Vec3{x,world.ride_elevation(x,z)+kRoadY,z};
        };
        Rider rider;
        rider.position=at(16);
        const auto edge=at(stop.radius);
        check(world.surface_kind_at(goal.x,goal.z,false,false)=="grass" &&
              world.surface_kind_at(rider.position.x,rider.position.z,false,false)=="paved" &&
              world.surface_kind_at(edge.x,edge.z,false,false)==(paved_boundary ? "paved" : "grass"),
              "changed canteen fixture");
        ActivitySession session;
        auto direct=[&](double radius) {
            session.guide_to(rider,world,&graph,goal,{},radius);
            const auto& g=session.guide();
            return g.line.size()==2 && std::abs(g.distance-16)<.01;
        };
        check(direct(stop.radius)==paved_boundary,"ignored edge of the arrival circle");
        if(!paved_boundary) return;
        check(!direct(0) && !direct(2),"ordinary pin or small stop crossed the verge");
        check(direct(stop.radius),"failed to restore a clear approach");
        const auto wall=at(3);
        world.add_obstacle_footprint(wall.x,wall.z,.65,.65,0,goal.y+4);
        check(!direct(stop.radius),"direct route through an obstacle inside the circle");
        world.clear_dynamic_obstacles();
        check(direct(stop.radius),"approach still blocked after removing obstacle");
    };
    approach(venue_label(world,"zhiyuan-canteen"),249,true);
    approach(venue_label(world,"huiyuan-canteen"),108,false);
}

void test_player_deck(const std::string& path) {
    MapWorldQuery world(path);
    CityMap map;
    map.open(world,{});
    check(world.preview() && map.labels.empty(),"official labels leaked onto player preview");
    const auto deck=world.flyover_at(0,0);
    const double ground=world.ride_elevation(0,0)+kRoadY;
    check(deck && *deck>ground+2 && world.safe_to_ride(0,0,true,false),"need a rideable underpass");
    // Probe an ambiguous caption without changing the authored map or its metadata.
    const CityLabel crossing[]{ {CityLabel::Place,"","Crossing",0,0,0,0,"建筑"} };
    map.labels=crossing;
    map.selected=0;
    map.command(CityMap::Navigate,&world);
    check(!map.destination && map.unavailable_building==0,"deck crossing assumed a ground entrance");
    map.destination={0,*deck,0};
    map.building_approach=map.destination;
    map.destination_radius=7.8;
    map.destination_index=0;
    check(!map.arrived({0,ground,0},0,world),"underpass rider reached upper storey");
    std::cout<<"[PASS] Player map, ambiguous crossing and underpass\n";
}
} // namespace

int main(int argc,char** argv) try {
    if (argc==3 && std::string_view(argv[1])=="--deck-world") {
        test_player_deck(argv[2]);
        return 0;
    }
    const bool report=argc==2 && std::string_view(argv[1])=="--buildings";
    check(report || argc==1,"Use --buildings or --deck-world <world.fzwq>");
    if (report) std::cout<<"map\tindex\tname\tlabel_x\tlabel_z\tstatus\tstop_x\tstop_y\tstop_z\troad_x\troad_z\n";
    int landmarks=0,venues=0,stations=0,roads=0,buildings=0;
    BusRide bus;
    CityMap previous;
    for (std::string id : {"whut","yuehai","bloomsbury","shunde","shunde2","gdut","zzu","tai-tam-tuk"}) {
        context=id;
        MapWorldQuery world("assets/maps/"+id+"/world.fzwq");
        test_map(world,landmarks,venues,stations,roads);
        test_stops(world);
        test_bus(world,bus);
        buildings+=test_buildings(world,report,previous);
    }
    if(!report) {
        test_roadside_choice();
        test_grass_entrance();
    }
    check(buildings==414,"building coverage");
    check(landmarks==101 && venues==50 && stations==24+3 && roads==766,"label coverage");
    check(checked_lots==414 && checked_stops==391 && nearby_traffic>0,"missing outdoor destination coverage");
    check(!missed,"outdoor stop approach coverage");
    std::cout<<"[PASS] traffic within 30 m at "<<nearby_traffic<<" stops across both vehicles\n";
    check(trips==54+6,"trip coverage");
    check(viewpoints>=8,"viewpoint coverage");
    if (report) return 0;
    std::cout<<"8 maps, 3 viewport sizes, "<<viewpoints<<" viewpoints, "<<landmarks<<" landmarks, "<<venues<<" venues, "<<stations
             <<" stations, "<<roads<<" road names, "<<trips<<" trips, "<<samples<<" pose checks, max error "<<peak<<'\n';
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
