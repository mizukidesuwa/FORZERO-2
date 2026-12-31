#pragma once
#include "app/ride_events.hpp"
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
} // namespace forzero
