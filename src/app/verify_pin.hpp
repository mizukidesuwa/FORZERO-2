#pragma once
#include "app/ride_events.hpp"
#include "app/scene_studio.hpp"
#include "app/verify_ride_ui.hpp"

#include <iostream>

namespace forzero {

// Select actual road pixels clear of the drawn captions and place markers.
// Never seed the destination or inject a path into the navigation session.
struct PinCheck : RideUiCheck {
    int step=0, named=-1;
    CityMap::Point target{};

    void advance(const RideNavigation& nav,const RideEvents& e,int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        const auto& map=e.city;
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Map pin check failed at step "+std::to_string(step)+
                " map="+std::to_string(e.map_open)+" label="+std::to_string(map.selected)+
                " expected="+std::to_string(named)+" tap="+std::to_string(map.last_tap_ns)+
                " down="+std::to_string(map.fingers.size()));
        };
        auto shot=[&](const std::string& filename) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(filename+".bmp")).string();
        };
        auto pick=[&](bool touch) {
            const float scale=hud_scale(w,h);
            const auto view=map.canvas_view(w/scale,h/scale);
            CityMap::Point best{};
            double score=INFINITY;
            for (const auto& road:map.roads) {
                CityMap::Point point{float((road.x+road.end_x)/2),float((road.z+road.end_z)/2)};
                if (point.x<map.lo.x || point.x>map.hi.x || point.y<map.lo.y || point.y>map.hi.y) continue;
                auto p=view.pixel(point);
                if (!view.contains(p,30) || nav.hit(p.x/view.w,p.y/view.h).action!=A::None) continue;
                if (map.destination && std::hypot(point.x-map.destination->x,point.y-map.destination->z)<50) continue;
                const double distance=std::hypot(point.x-map.rider.x,point.y-map.rider.y);
                const double rank=std::abs(distance-(touch?140:95));
                if (distance<30 || rank>=score) continue;
                if (std::any_of(map.captions.begin(),map.captions.end(),[&](const auto& c){
                    return std::abs(p.x-c.x)<=c.half_width+3 && std::abs(p.y-c.y)<=13;
                })) continue;
                if (std::any_of(map.labels.begin(),map.labels.end(),[&](const auto& l) {
                    if (!l.has_pin() || !map.visible(l)) return false;
                    auto q=view.pixel(CityMap::at(l));
                    return std::hypot(q.x-p.x,q.y-p.y)<26;
                })) continue;
                best=p;
                target=point;
                score=rank;
            }
            expect(std::isfinite(score));
            if (touch) {
                stick(SDL_EVENT_FINGER_DOWN,best.x/view.w,best.y/view.h);
                stick(SDL_EVENT_FINGER_UP,best.x/view.w,best.y/view.h);
            } else {
                SDL_Event ev{};
                ev.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
                ev.button.button=SDL_BUTTON_LEFT;
                ev.button.x=best.x*scale;
                ev.button.y=best.y*scale;
                push(ev);
                ev.type=SDL_EVENT_MOUSE_BUTTON_UP;
                push(ev);
            }
        };
        auto checked=[&] {
            const auto& line=e.navigation.guide().line;
            expect(map.destination && map.destination_index==-1 && line.size()>=2);
            expect(std::hypot(map.destination->x-target.x,map.destination->z-target.y)<.01);
            expect(std::hypot(line.back().x-target.x,line.back().z-target.y)<.01);
        };
        capture.clear();
        expect(ms<25000);
        switch (step) {
        case 0: key(SDL_SCANCODE_Y); break;
        case 1: expect(e.map_open); key(SDL_SCANCODE_R); shot("01-locate"); break;
        case 2: pick(false); shot("02-mouse"); break;
        case 3:
            if (e.map_open) return;
            checked(); shot("03-minimap"); break;
        case 4: key(SDL_SCANCODE_Y); break;
        case 5: expect(e.map_open); key(SDL_SCANCODE_R); shot("04-reopen"); break;
        case 6: pick(true); shot("05-touch"); break;
        case 7:
            if (e.map_open) return;
            checked(); shot("06-updated"); break;
        case 8: key(SDL_SCANCODE_Y); break;
        case 9:
            expect(e.map_open && map.cancel_selected());
            click(nav,A::CityMapCommand,true,w,h,CityMap::Navigate); shot("07-canceled"); break;
        case 10:
            expect(!e.map_open && !map.destination && e.navigation.guide().line.empty());
            key(SDL_SCANCODE_Y);
            break;
        case 11: {
            expect(e.map_open);
            const auto scale=hud_scale(w,h);
            const auto view=map.canvas_view(w/scale,h/scale);
            for (auto& box:map.captions) {
                const auto point=CityMap::at(map.labels[box.label]);
                if (std::hypot(point.x-map.rider.x,point.y-map.rider.y)<50) continue;
                named=box.label;
                stick(SDL_EVENT_FINGER_DOWN,box.x/view.w,box.y/view.h);
                stick(SDL_EVENT_FINGER_UP,box.x/view.w,box.y/view.h);
                break;
            }
            expect(named>=0);
            break;
        }
        case 12:
            if (e.map_open) return;
            expect(map.destination && map.destination_index==named && map.destination_name==map.labels[named].name);
            shot("08-named"); break;
        case 13:
            key(SDL_SCANCODE_Y);
            break;
        case 14:
            expect(e.map_open && map.destination && map.destination_index==named);
            click(nav,A::CityFilters,true,w,h);
            shot("09-filters");
            break;
        case 15:
            expect(map.popup==CityMap::Popup::Categories);
            click(nav,A::CityFilterPick,true,w,h,CityLabel::Viewpoint+1);
            shot("10-viewpoint");
            break;
        case 16:
            expect(map.selected>=0 && map.labels[map.selected].kind==CityLabel::Viewpoint &&
                   !map.labels[map.selected].category.empty() && map.destination_index==named && !map.last_tap_ns);
            expect(e.links.size() && !e.links.open);
            click(nav,A::ShowRideLinks,true,w,h);
            shot("11-scenic-links");
            break;
        case 17:
            expect(e.links.open && map.selected>=0 && e.links.title==map.labels[map.selected].name &&
                   map.destination_index==named);
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 18:
            expect(!e.links.open && map.destination_index==named);
            click(nav,A::CityMapCommand,true,w,h,CityMap::Next);
            break;
        case 19:
            expect(e.map_open && map.selected>=0 && map.labels[map.selected].kind==CityLabel::Viewpoint);
            named=map.selected;
            click(nav,A::CityMapCommand,true,w,h,CityMap::Navigate);
            shot("12-ride");
            break;
        case 20: {
            expect(!e.map_open && map.destination && map.destination_index==named && map.destination_name==map.labels[named].name);
            const auto& line=e.navigation.guide().line;
            expect(line.size()>=2 && std::hypot(line.back().x-map.destination->x,line.back().z-map.destination->z)<.01);
            key(SDL_SCANCODE_Y);
            break;
        }
        case 21:
            expect(e.map_open && map.cancel_selected());
            click(nav,A::CityMapCommand,true,w,h,CityMap::Navigate);
            break;
        case 22:
            expect(!e.map_open && !map.destination && e.navigation.guide().line.empty());
            passed=true;
            std::cout<<"[PASS] Map pin, place name, scenery preview, explicit reroute and cancellation\n";
            break;
        }
        ++step;
    }
};

// Find a real road where the nearest entrance would mean a longer ride.
// Stage only the starting pose. Selection and guidance use regular input.
struct NearbyCheck : RideUiCheck {
    int step=0,entrance=-1;
    bool network=false;
    double start=0,length=0;
    void prepare(MapWorldQuery& world,Rider& rider,const SimParams& params,const RacePrep& prep) {
        CityMap city;
        city.open(world,rider.position);
        ExplorationMap probe;
        const auto& data=prep.exploration;
        network=bool(prep.exploration_network);
        Rider sample=rider;
        for(const auto& road:data.sections()) {
            const auto p=road.gates[road.gates.size()/2].pos;
            if (!world.safe_to_ride(p.x,p.z,true,false)) continue;
            sample.position=p;
            probe.open(city,data,{},sample,world,prep.exploration_network.get());
            const auto& near=probe.items.front();
            const auto& pick=*probe.current();
            if (pick.distance<20 || pick.distance>110) continue;
            if (network && (!probe.by_road || *near.road_distance-*pick.road_distance<10 ||
                            *pick.road_distance>pick.distance+4)) continue;
            const auto goal=data.sections()[pick.index].gates.front().pos;
            const double heading=std::atan2(goal.z-p.z,goal.x-p.x);
            bool clear=true;
            for(int m=0;m<=10;++m)
                if (!world.safe_to_ride(p.x+m*std::cos(heading),p.z+m*std::sin(heading),true,false)) clear=false;
            if (!clear) continue;
            relocate_rider(rider,p,heading,params);
            start=rider.travel;
            std::cout<<"[Nearby] first="<<data.sections()[near.index].name<<" direct="<<near.distance
                     <<" road="<<near.road_distance.value_or(-1)<<" selected="<<data.sections()[pick.index].name
                     <<" direct="<<pick.distance<<" road="<<pick.road_distance.value_or(-1)<<'\n';
            return;
        }
        throw std::runtime_error("No nearby comparison on this map");
    }
    void advance(const RideNavigation& nav,const RideEvents& e,const Rider& rider,int w,int h,
                 const std::string& dir,double ms) {
        using A=UiAction;
        const auto& list=e.survey;
        const auto& guide=e.navigation.guide();
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Nearby entry step "+std::to_string(step)+
                " expected="+std::to_string(length)+" actual="+std::to_string(guide.distance));
        };
        auto shot=[&](const char* name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        capture.clear();
        expect(ms<12000);
        switch(step) {
        case 0: key(SDL_SCANCODE_M); break;
        case 1: expect(e.map_open);key(SDL_SCANCODE_X);break;
        case 2: {
            expect(e.city.exploring && list.current() && !e.city.destination && !list.found &&
                   list.filter==ExplorationMap::Nearby && list.by_road==network);
            const auto& first=list.items.front();
            const auto& choice=*list.current();
            if (network) expect(first.road_distance && choice.road_distance &&
                                *first.road_distance-*choice.road_distance>9);
            else expect(choice.index==first.index && !choice.road_distance);
            entrance=choice.index;
            length=choice.road_distance.value_or(choice.distance);
            shot("01-nearby");break;
        }
        case 3:
            expect(list.can_remember && list.remembered<0);
            click(nav,A::ExploreRemember,true,w,h);break;
        case 4:
            expect(list.remembered==entrance && !e.city.destination);
            click(nav,A::ExploreFilter,true,w,h,ExplorationMap::All);break;
        case 5:
            expect(list.filter==ExplorationMap::All && list.choice()==list.items.front().index && !e.city.destination);
            shot("02-direct");break;
        case 6: if (list.choice()==entrance) click(nav,A::ExploreStep,true,w,h,1);break;
        case 7:
            expect(list.choice()!=entrance && list.remembered==entrance && !e.city.destination);
            click(nav,A::ExploreRecall,true,w,h);break;
        case 8:
            expect(list.choice()==entrance && list.remembered==entrance && !e.city.destination);
            click(nav,A::ExploreRemember,false,w,h);break;
        case 9:
            expect(list.remembered<0 && !e.city.destination);
            click(nav,A::ExploreFilter,true,w,h,ExplorationMap::Nearby);break;
        case 10:
            expect(list.choice()==entrance && !e.city.destination);
            click(nav,A::ExploreGuide,true,w,h);break;
        case 11:
            expect(!e.overlay() && e.city.entry_target && e.road.index==entrance && !e.road.riding &&
                   (network?!guide.line.empty():guide.line.empty()) &&
                   std::abs(guide.distance-length)<(network?.2:1.));
            shot("03-guide");key(SDL_SCANCODE_W,true);break;
        case 12:
            if (rider.travel-start<6) return;
            expect(rider.speed>1 && e.road.index==entrance && guide.distance<length-2);
            key(SDL_SCANCODE_W);shot("04-approach");break;
        case 13:
            std::cout<<"[PASS] Nearby approach travel="<<rider.travel-start<<" m speed="<<rider.speed
                     <<" m/s remaining="<<guide.distance<<" m\n";
            passed=true;break;
        }
        ++step;
    }
};

// Only stage the starting pose. Select the real caption through the map UI,
// ride the approach and brake through the normal SDL and physics loop.
struct BuildingCheck : RideUiCheck {
    int step=0,index=-1,unavailable=-1;
    Vec3 stop;
    double start=0;
    void prepare(MapWorldQuery& world,Rider& rider,const SimParams& params) {
        CityMap probe;
        probe.open(world,rider.position);
        for (int i=0;i<int(probe.labels.size());++i) {
            const auto& label=probe.labels[i];
            if (!label.building() || world.safe_to_ride(label.x,label.z,true,false)) continue;
            probe.clear_destination();
            probe.selected=i;
            probe.command(CityMap::Navigate,&world);
            if (!probe.building_approach) {
                unavailable=i;
                if (index>=0) break;
                continue;
            }
            if (index>=0) continue;
            stop=*probe.destination;
            if (std::hypot(stop.x-label.x,stop.z-label.z)<10) continue;
            // A surveyed stop can be right beside the road. Start on a
            // clear 22 m run-in, including the road before that short leg.
            const auto road=*probe.building_approach;
            const double angle=std::atan2(road.z-stop.z,road.x-stop.x);
            Vec3 p{};
            bool clear=false;
            for (int n=0;n<36 && !clear;++n) {
                const double yaw=angle+n*std::acos(-1.)/18;
                clear=true;
                for (int j=0;j<=88;++j) {
                    p.x=stop.x+j*.25*std::cos(yaw);
                    p.z=stop.z+j*.25*std::sin(yaw);
                    p.y=world.ride_elevation(p.x,p.z)+kRoadY;
                    if (!world.safe_to_ride(p.x,p.z,true,false) || world.is_tree_blocked(p.x,p.z,.8) ||
                        world.flyover_at(p.x,p.z) || world.surface_kind_at(p.x,p.z,true,false)!="paved") {
                        clear=false;
                        break;
                    }
                }
            }
            if (!clear) continue;
            const double distance=std::hypot(stop.x-p.x,stop.z-p.z);
            index=i;
            relocate_rider(rider,p,std::atan2(stop.z-p.z,stop.x-p.x),params);
            start=rider.travel;
            std::cout<<"[MAP] "<<label.name<<" approach="<<distance<<" m\n";
            if (unavailable>=0) break;
        }
        if (index<0) throw std::runtime_error("No building with a blocked caption and a rideable approach");
    }
    std::string barrier;
    void make_barrier(const MapWorldQuery& world,const std::string& save) {
        Scenery project(world);
        project.items.push_back({1,"barrier",stop.x,stop.z});
        barrier=(std::filesystem::path(save)/"stop.fzscene").string();
        project.save(barrier);
    }
    void advance(const RideNavigation& nav,const RideEvents& e,const Rider& rider,const SceneStudio& studio,int w,int h,
                 const std::string& dir,double ms) {
        using A=UiAction;
        const auto& map=e.city;
        const auto distance=std::hypot(stop.x-rider.position.x,stop.z-rider.position.z);
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Building navigation step "+std::to_string(step)+
                " distance="+std::to_string(distance)+" speed="+std::to_string(rider.speed));
        };
        auto shot=[&](const char* name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        capture.clear();
        expect(ms<25000);
        switch (step) {
        case 0: key(SDL_SCANCODE_M); break;
        case 1: expect(e.map_open); click(nav,A::CityFilters,true,w,h); break;
        case 2: click(nav,A::CityFilterPick,true,w,h,CityLabel::Place+1); break;
        case 3:
            expect(e.map_open && map.filter==CityLabel::Place+1 && !map.destination);
            if (map.selected!=index) { click(nav,A::CityMapCommand,true,w,h,CityMap::Next); return; }
            shot("01-caption");
            break;
        case 4: click(nav,A::CityMapCommand,true,w,h,CityMap::Navigate); break;
        case 5:
            expect(!e.map_open && map.destination_index==index && map.building_approach &&
                   map.destination && std::hypot(stop.x-map.destination->x,stop.z-map.destination->z)<.01 &&
                   !e.navigation.guide().line.empty());
            if (!barrier.empty()) {key(SDL_SCANCODE_F12);step=15;return;}
            key(SDL_SCANCODE_M); shot("02-route"); break;
        case 6:
            expect(e.map_open && map.cancel_selected() && map.building_approach);
            key(SDL_SCANCODE_M); key(SDL_SCANCODE_W,true); break;
        case 7:
            expect(!e.map_open && map.destination_index==index);
            if (rider.travel-start<5) return;
            shot("03-approach"); break;
        case 8:
            expect(map.destination_index==index);
            if (distance>7.8) return;
            expect(rider.speed>1.15);
            key(SDL_SCANCODE_W); key(SDL_SCANCODE_S,true); shot("04-brake"); break;
        case 9:
            if (map.destination) return;
            expect(!map.building_approach && e.navigation.guide().line.empty() && distance<=7.8 &&
                   std::abs(rider.speed)<=1.15 && rider.travel-start>10);
            key(SDL_SCANCODE_S); shot("05-arrived"); break;
        case 10:
            std::cout<<"[PASS] Building stop distance="<<distance<<" speed="<<rider.speed
                     <<" travel="<<rider.travel-start<<'\n';
            if (unavailable<0) { passed=true; break; }
            key(SDL_SCANCODE_M); break;
        case 11: click(nav,A::CityFilters,true,w,h); break;
        case 12: click(nav,A::CityFilterPick,true,w,h,CityLabel::Place+1); break;
        case 13:
            expect(e.map_open && !map.destination);
            if (map.selected!=unavailable) { click(nav,A::CityMapCommand,true,w,h,CityMap::Next); return; }
            if (map.labels[unavailable].access==CityLabel::NoStop) {
                expect(!map.can_route() && std::none_of(nav.buttons.begin(),nav.buttons.end(),[](const auto& b) {
                    return b.action==A::CityMapCommand && b.index==CityMap::Navigate;
                }));
            } else click(nav,A::CityMapCommand,true,w,h,CityMap::Navigate);
            shot("06-manual");
            break;
        case 14:
            expect(e.map_open && !map.destination && (map.unavailable_building==unavailable || !map.can_route()));
            std::cout<<"[PASS] No automatic route to "<<map.labels[unavailable].name<<'\n';
            passed=true;
            break;
        case 15: {
            expect(studio.editing());
            SDL_Event file{};
            file.type=SDL_EVENT_DROP_FILE;
            file.drop.data=barrier.c_str();
            push(file);
            break;
        }
        case 16:
            expect(studio.selection() && studio.selection()->kind=="barrier" && studio.selection()->solid);
            shot("02-barrier");
            break;
        case 17: click(nav,A::SceneTool,true,w,h,int(SceneTool::Play)); break;
        case 18:
            expect(!studio.editing() && studio.applied());
            expect(map.destination ? map.destination_index==index && map.building_approach &&
                       std::hypot(stop.x-map.destination->x,stop.z-map.destination->z)>.1 :
                       map.unavailable_building==index && e.navigation.guide().line.empty());
            shot("03-route-change");
            break;
        case 19:
            std::cout<<"[PASS] Blocked stop "<<(map.destination?"replaced":"cancelled")<<'\n';
            passed=true;break;
        }
        ++step;
    }
};
} // namespace forzero
