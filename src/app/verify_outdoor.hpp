#pragma once

#include "app/journey.hpp"
#include "app/ride_events.hpp"
#include "app/verify_ride_ui.hpp"
#include <iostream>

namespace forzero {

// Place the vehicle once, on a clear run parallel to a surveyed road.
// All selection, navigation, riding and stopping use the SDL event queue.
struct OutdoorCheck : RideUiCheck {
    int step=0, index=-1, next=-1, road=-1, discoveries=0;
    std::string_view venue;
    bool gas=false, moving=false, braking=false;
    Vec3 start{}, target{}, parked{}, last{};
    double peak=0;

    void setup(MapWorldQuery& world,Rider& rider,const SimParams& params,const std::string& name) {
        const auto labels=city_labels(world);
        for (int i=0;i<int(labels.size());++i)
            if (labels[i].has_stop() && labels[i].name==name) { index=i; break; }
        if (index<0) throw std::runtime_error("Missing outdoor check destination: "+name);
        target=labels[index].target(&world);
        if (labels[index].access==CityLabel::Service) {
            const auto* service=nearby_venue(world,target,0);
            if (!service || service->name!=name) throw std::runtime_error("Wrong service at "+name);
            venue=service->id;
        }
        double best=INFINITY,yaw=0;
        for (auto line:world.road_overview()) {
            const double u=line.end_x-line.x,v=line.end_z-line.z,len=std::hypot(u,v);
            if (len<18) continue;
            const double dx=u/len,dz=v/len;
            const double along=(target.x-line.x)*dx+(target.z-line.z)*dz;
            const double side=(target.z-line.z)*dx-(target.x-line.x)*dz;
            if (along<0 || along>len || std::abs(side)>18) continue;
            for (int direction:{1,-1}) {
                if (direction==1 ? along<16 : len-along<16) continue;
                const double cost=std::abs(side)+(direction*side<0?10.:0.);
                if (cost>=best) continue;
                const double angle=std::atan2(direction*dz,direction*dx);
                bool safe=true;
                for (int n=0;n<=32;++n) {
                    const double x=target.x-direction*dx*n*.5,z=target.z-direction*dz*n*.5;
                    if (!world.safe_to_ride(x,z,false,true) || world.is_tree_blocked(x,z,.5) ||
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

    void advance(const RideNavigation& nav,const RideEvents& e,const Journey& journey,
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
                " gap="+std::to_string(gap)+" speed="+std::to_string(rider.speed));
        };
        auto shot=[&](const char* title) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(title)+".bmp")).string();
        };
        capture.clear();
        expect(ms<35000,"timeout");
        expect(traffic.density()==3 && !traffic.actors().empty(),"missing traffic");
        expect(!rider.traffic.touched() && std::hypot(pos.x-last.x,pos.z-last.z)<.65,"contact or jump");
        if(step>=7)expect(std::hypot(pos.x-parked.x,pos.z-parked.z)<.05 && e.discoveries==discoveries,
                          "menu moved the rider or granted a discovery");
        last=pos;
        switch (step) {
        case 0: key(SDL_SCANCODE_M); break;
        case 1: expect(e.map_open,"open"); key(SDL_SCANCODE_R); break;
        case 2: click(nav,A::CityFilters,true,w,h); break;
        case 3: click(nav,A::CityFilterPick,true,w,h,CityLabel::Place+1); break;
        case 4: {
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
            key(SDL_SCANCODE_W,true);
            gas=true;
            break;
        case 6:
            peak=std::max(peak,rider.speed);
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
        case 16:
            expect(!e.map_open && city.destination && city.destination_index==next &&
                   std::hypot(pos.x-parked.x,pos.z-parked.z)<.05,"departure changed position");
            std::cout<<"[PASS] outdoor "<<city.labels[index].name<<" -> "<<city.destination_name
                     <<" road="<<road<<" service="<<venue<<" meters="<<std::hypot(pos.x-start.x,pos.z-start.z)
                     <<" gap="<<gap<<" peak="<<peak<<" fleet="<<traffic.actors().size()<<'\n';
            passed=true;
            break;
        }
        ++step;
    }
};
} // namespace forzero
