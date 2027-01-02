#pragma once

#include "app/journey.hpp"
#include "app/ride_events.hpp"
#include "app/verify_ride_ui.hpp"
#include "core/json.hpp"
#include <iostream>

namespace forzero {

// Place the vehicle once, on a straight approach or at a route fixture.
// All selection, navigation, riding and stopping use the SDL event queue.
struct OutdoorCheck : RideUiCheck {
    int step=0, index=-1, next=-1, road=-1, discoveries=0;
    std::string_view venue;
    std::string estimate;
    bool gas=false, moving=false, braking=false, scenic=false, empty_fleet=false;
    bool verge=false, entered_grass=false;
    Vec3 start{}, target{}, parked{}, last{};
    double peak=0, traveled=0, route_length=0, initial_distance=0;
    int steering=0, progress=0;

    void setup(MapWorldQuery& world,Rider& rider,const SimParams& params,const std::string& source) {
        const auto route=source.starts_with('{') ? parse_json(source) : JsonValue{};
        const auto& name=route.is_null() ? source : route.at("name").as_string();
        const auto labels=city_labels(world);
        for (int i=0;i<int(labels.size());++i)
            if (labels[i].offers_stop() && labels[i].name==name) { index=i; break; }
        if (index<0) throw std::runtime_error("Missing outdoor check destination: "+name);
        scenic=labels[index].kind==CityLabel::Viewpoint;
        // Check the authored fleet independently of what the client loaded.
        // Missing or partial traffic data must never pass as an empty map.
        const auto fleet=parse_json_file("assets/traffic/"+world.campus()+".json");
        empty_fleet=fleet.at("templates").as_array().empty();
        if (fleet.at("id").as_string()!=world.campus() || empty_fleet!=fleet.at("paths").as_array().empty())
            throw std::runtime_error("Invalid outdoor traffic data");
        target=labels[index].target(&world);
        if (labels[index].access==CityLabel::Service || labels[index].kind==CityLabel::Venue) {
            const auto* service=nearby_venue(world,target,0);
            if (!service || service->name!=name) throw std::runtime_error("Wrong service at "+name);
            venue=service->id;
        }
        if (!route.is_null()) {
            if (const auto* entry=route.find("entry")) {
                if (entry->as_string()!="grass" || venue.empty() ||
                    world.surface_kind_at(target.x,target.z,false,false)!="grass")
                    throw std::runtime_error("Wrong entrance surface at "+name);
                verge=true;
            }
            const bool nearby=verge && !route.has("meters") && !route.has("x") && !route.has("z");
            const double yaw=route.at("heading").as_number();
            const double x=nearby ? target.x-16*std::cos(yaw) : route.at("x").as_number();
            const double z=nearby ? target.z-16*std::sin(yaw) : route.at("z").as_number();
            if (!nearby) route_length=route.at("meters").as_number();
            if ((!nearby && !(route_length>20 && route_length<=1000)) || !world.in_bounds(x,z) ||
                world.flyover_at(x,z) || world.surface_kind_at(x,z,false,false)!="paved" ||
                !world.safe_to_ride(x,z,false,false) || world.is_tree_blocked(x,z,.5))
                throw std::runtime_error("Invalid outdoor approach to "+name);
            last=start={x,world.ride_elevation(x,z)+kRoadY,z};
            relocate_rider(rider,start,yaw,params);
            return;
        }
        double best=INFINITY,yaw=0;
        for (auto line:world.road_overview()) {
            const double u=line.end_x-line.x,v=line.end_z-line.z,len=std::hypot(u,v);
            if (len<.1) continue;
            const double dx=u/len,dz=v/len;
            const double along=(target.x-line.x)*dx+(target.z-line.z)*dz;
            const double side=(target.z-line.z)*dx-(target.x-line.x)*dz;
            const double outside=std::abs(along-std::clamp(along,0.,len));
            if (std::hypot(outside,side)>18) continue;
            for (int direction:{1,-1}) {
                // Curves consist of several short segments. Prefer a
                // single full-length segment, but test all 16 m even
                // when the approach spans more than one segment.
                const double available=direction==1 ? along : len-along;
                const double cost=std::abs(side)+(direction*side<0?10.:0.)+
                                  outside+std::max(0.,16-available);
                if (cost>=best) continue;
                const double angle=std::atan2(direction*dz,direction*dx);
                bool safe=true;
                for (int n=0;n<=32;++n) {
                    const double x=target.x-direction*dx*n*.5,z=target.z-direction*dz*n*.5;
                    if (!world.safe_to_ride(x,z,false,false) || world.is_tree_blocked(x,z,.5) ||
                        world.flyover_at(x,z) || world.surface_kind_at(x,z,false,false)!="paved") safe=false;
                }
                if (!safe) continue;
                best=cost;
                yaw=angle;
            }
        }
        if (!std::isfinite(best)) throw std::runtime_error("No clear approach to "+name);
        start={target.x-16*std::cos(yaw),0,target.z-16*std::sin(yaw)};
        start.y=world.ride_elevation(start.x,start.z)+kRoadY;
        relocate_rider(rider,start,yaw,params);
        last=start;
    }

    // Steer only by the current navigation polyline, with the same keyboard
    // controls as the short test. The fixture supplies no intermediate path.
    void steer(const Rider& rider,const CourierGuide& guide,double gap) {
        int turn=0;
        if (gap>2) {
            const auto& aim=guide.line.at(1);
            const auto bearing=std::atan2(aim.z-rider.position.z,aim.x-rider.position.x);
            const auto angle=wrap_angle(bearing-rider.heading-.085*rider.yaw_rate);
            turn=angle<-.025 ? -1 : angle>.025 ? 1 : 0;
        }
        if(turn==steering) return;
        if(steering) key(steering<0 ? SDL_SCANCODE_A : SDL_SCANCODE_D);
        if(turn) key(turn<0 ? SDL_SCANCODE_A : SDL_SCANCODE_D,true);
        steering=turn;
    }

    void advance(MapWorldQuery& world,const RideNavigation& nav,const RideEvents& e,const Journey& journey,
                 const TrafficSystem& traffic,const Rider& rider,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        const auto& city=e.city;
        const auto& links=e.links;
        const auto& pos=rider.position;
        const double gap=std::hypot(pos.x-target.x,pos.z-target.z);
        auto expect=[&](bool ok,const char* reason) {
            if (!ok) throw std::runtime_error("Outdoor step "+std::to_string(step)+" "+reason+
                " selected="+std::to_string(city.selected)+" target="+std::to_string(index)+
                " planned="+std::to_string(initial_distance)+" traveled="+std::to_string(traveled)+
                " gap="+std::to_string(gap)+" speed="+std::to_string(rider.speed));
        };
        auto shot=[&](const char* title) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(title)+".bmp")).string();
        };
        capture.clear();
        expect(ms<35000+route_length*500,"timeout");
        if (empty_fleet) expect(traffic.density()==0 && traffic.actors().empty(),"unexpected traffic");
        else expect(traffic.density()==3 && !traffic.actors().empty(),"missing traffic");
        const auto stride=std::hypot(pos.x-last.x,pos.z-last.z);
        expect(!rider.traffic.touched() && stride<.65,"contact or jump");
        if(step==6) traveled+=stride;
        if(step>=7)expect(std::hypot(pos.x-parked.x,pos.z-parked.z)<.05 && e.discoveries==discoveries,
                          "menu moved the rider or granted a discovery");
        last=pos;
        switch (step) {
        case 0: key(SDL_SCANCODE_M); break;
        case 1: expect(e.map_open,"open"); key(SDL_SCANCODE_R); break;
        case 2: click(nav,A::CityFilters,true,w,h); break;
        case 3: click(nav,A::CityFilterPick,true,w,h,city.labels[index].kind+1); break;
        case 4: {
            if (scenic) {
                expect(city.selected>=0 && city.labels[city.selected].kind==CityLabel::Viewpoint &&
                       !city.destination,"scenic preview");
                if (city.selected!=index) {
                    click(nav,A::CityMapCommand,true,w,h,CityMap::Next);
                    return;
                }
                click(nav,A::CityMapCommand,true,w,h,CityMap::Navigate);
                shot("01-stop");
                break;
            }
            const auto box=std::find_if(city.captions.begin(),city.captions.end(),
                [&](const auto& c){return c.label==index;});
            if (box==city.captions.end()) {
                expect(city.zoom<11.9,"caption hidden");
                key(SDL_SCANCODE_EQUALS);
                return;
            }
            const auto scale=hud_scale(w,h);
            const auto view=city.canvas_view(w/scale,h/scale);
            stick(SDL_EVENT_FINGER_DOWN,box->x/view.w,box->y/view.h);
            stick(SDL_EVENT_FINGER_UP,box->x/view.w,box->y/view.h);
            shot("01-stop");
            break;
        }
        case 5:
            if (e.map_open) { expect(city.selected==index,"caption tap"); return; }
            expect(city.destination && city.destination_index==index &&
                   std::hypot(city.destination->x-target.x,city.destination->z-target.z)<.01,"roadside target");
            if(route_length || verge) {
                const auto& guide=e.navigation.guide();
                initial_distance=guide.distance;
                if(route_length)
                    expect(guide.line.size()>=2 && std::abs(initial_distance-route_length)<route_length*.02,
                           "missing or incorrect initial route");
                else
                    expect(guide.line.size()==2 && std::abs(initial_distance-16)<.1,
                           "missing direct service entrance");
                shot("01a-depart");
            }
            key(SDL_SCANCODE_W,true);
            gas=true;
            break;
        case 6:
            peak=std::max(peak,rider.speed);
            if(route_length || verge) {
                const auto surface=world.surface_kind_at(pos.x,pos.z,false,false);
                expect(world.safe_to_ride(pos.x,pos.z,false,false) && !world.flyover_at(pos.x,pos.z) &&
                       !world.is_tree_blocked(pos.x,pos.z,.5),"unsafe approach");
                if(verge && surface=="grass") {
                    expect(gap<=city.labels[index].radius,"left pavement before the service entrance");
                    if(!entered_grass) shot("02b-verge");
                    entered_grass=true;
                } else expect(!entered_grass && surface=="paved","left the paved route");
            }
            if(route_length) {
                const auto& guide=e.navigation.guide();
                if(gap>2) expect(guide.line.size()>=2,"lost navigation before stopping");
                steer(rider,guide,gap);
                if(progress<3 && traveled>=route_length*(progress+1)/4) {
                    static constexpr const char* views[]={"01b-quarter","01c-half","01d-last"};
                    shot(views[progress++]);
                }
            }
            if (!moving && gap<10) {
                const auto& g=e.navigation.guide();
                expect(std::abs(g.distance-gap)<.1 &&
                       std::abs(wrap_angle(g.heading-std::atan2(target.z-pos.z,target.x-pos.x)))<.02,
                       "misleading final turn or distance");
                moving=true;
                shot("02-approach");
            }
            if (!braking && gap<1.7) {
                if (gas) key(SDL_SCANCODE_W);
                key(SDL_SCANCODE_S,true);
                braking=true;
            } else if (!braking && (gas ? rider.speed>3.4 : rider.speed<2.8)) {
                gas=!gas;
                key(SDL_SCANCODE_W,gas);
            }
            if (city.destination || std::abs(rider.speed)>.08) return;
            expect(moving && braking && peak>=2.8 && gap<2 && city.last_stop==index &&
                   e.navigation.guide().line.empty(),"arrival");
            if(verge)
                expect(entered_grass && (route_length || std::abs(traveled+gap-16)<16*.02),
                       "missed grass entrance");
            if(route_length) {
                expect(progress==3 && std::abs(traveled+gap-route_length)<route_length*.02,
                       "shortened or overlong ride");
                expect(std::abs(traveled+gap-initial_distance)<initial_distance*.02,
                       "ride differs from navigation preview");
            }
            key(SDL_SCANCODE_S);
            parked=pos;
            discoveries=e.discoveries;
            shot("03-arrived");
            break;
        case 7:
            if (venue.empty()) { step=9; return; }
            key(SDL_SCANCODE_E);
            shot("03b-service");
            break;
        case 8:
            expect(journey.screen==Journey::Shop && journey.venues.id()==venue &&
                   !journey.phone.active(),"wrong outdoor interaction");
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 9:
            expect(!journey.open(),"service did not close");
            key(SDL_SCANCODE_M);
            shot("04-local");
            break;
        case 10:
            expect(e.map_open && city.selected<0 && !city.destination && links.at_stop &&
                   links.near_rider && links.selection==index,"missing local stop");
            click(nav,A::ShowRideLinks,true,w,h);
            shot("05-choices");
            break;
        case 11:
            expect(links.open,"choices");
            for (int i=0;i<links.size();++i) {
                if (links.rows[i].kind==RideLinks::Road) {
                    road=links.rows[i].index;
                    click(nav,A::PickRideLink,true,w,h,i);
                    break;
                }
            }
            expect(road>=0,"no local entrance");
            shot("05b-road");
            break;
        case 12:
            expect(e.map_open && city.exploring && !links.open && e.survey.choice()==road &&
                   !city.destination && e.explore_from_map,"wrong road preview");
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 13:
            expect(e.map_open && !city.exploring && !city.destination && links.at_stop &&
                   links.selection==index,"lost the stop after road preview");
            click(nav,A::ShowRideLinks,true,w,h);
            break;
        case 14:
            expect(links.open,"closed local menu");
            for (int i=0;i<links.size();++i) {
                if (links.rows[i].kind==RideLinks::Destination) {
                    next=links.rows[i].index;
                    estimate=links.rows[i].note;
                    click(nav,A::PickRideLink,true,w,h,i);
                    break;
                }
            }
            expect(next>=0 && road>=0,"no onward choices");
            shot("06-preview");
            break;
        case 15:
            expect(e.map_open && !links.open && city.selected==next && !city.destination && !city.last_tap_ns,
                   "preview started automatic navigation");
            key(SDL_SCANCODE_N);
            shot("07-next");
            break;
        case 16: {
            expect(!e.map_open && city.destination && city.destination_index==next &&
                   std::hypot(pos.x-parked.x,pos.z-parked.z)<.05,"departure changed position");
            const auto& guide=e.navigation.guide();
            const auto direct=std::hypot(city.destination->x-parked.x,city.destination->z-parked.z);
            expect(estimate.ends_with("直线 "+std::to_string(std::lround(direct))+" 米"),
                   "incorrect direct distance from stop");
            const auto along=estimate.find("沿路约 ");
            expect((along==std::string::npos)==guide.line.empty(),"missing or spurious road estimate");
            if(!guide.line.empty())
                expect(estimate.find("沿路约 "+std::to_string(std::lround(guide.distance))+" 米")==along,
                       "preview distance differs from navigation");
            std::cout<<"[PASS] outdoor "<<city.labels[index].name<<" -> "<<city.destination_name
                     <<" road="<<road<<" service="<<venue<<" planned="<<initial_distance<<" meters="<<traveled
                     <<" gap="<<gap<<" peak="<<peak<<" fleet="<<traffic.actors().size()<<" "<<estimate<<'\n';
            passed=true;
            break;
        }
        }
        ++step;
    }
};
} // namespace forzero
