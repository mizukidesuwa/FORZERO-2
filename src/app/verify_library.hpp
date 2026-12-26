#pragma once
#include "app/verify_workshop.hpp"
#include "world/map_library.hpp"
#include "world/traffic.hpp"
#include "race/rivals.hpp"
#include <iostream>

namespace forzero {
class LibraryCheck:public WorkshopRideInput {
    int step=0;
    double start=-1,shown_at=-1;
    std::string removed,revision;
    WorkshopRoute deck;
    bool approaching=false,crossed=false;
public:
    void advance(const RideNavigation& nav,const MapLibrary& library,MapWorldQuery& world,
        const TimeTrialSession& trial,const std::filesystem::path& root,int w,int h,
        const std::string& dir,double ms,bool reopen,bool dialog,const TrafficSystem& traffic,double clock,const Rider& rider) {
        using A=UiAction;
        namespace fs=std::filesystem;
        capture.clear();
        auto expect=[&](bool b){if(!b)throw std::runtime_error("Map library check at "+std::to_string(step));};
        if(ms>=60000) throw std::runtime_error("Map library timeout at "+std::to_string(step)+
            ", gate "+std::to_string(trial.next_gate())+", position "+std::to_string(rider.position.x)+
            ", "+std::to_string(rider.position.y)+", "+std::to_string(rider.position.z));
        auto tap=[&](A action){click(nav,action,true,w,h);};
        auto shot=[&](const char* label){if(!dir.empty()) capture=(fs::path(dir)/label).string();};
        const auto path=root/"exchange"/"FORZERO-map.json";
        const auto map=library.maps().size()==1 ? resolve_local_map(library.maps().front()) : LocalEntry{};
        const bool dynamic=map && bool(map->desc.traffic);
        if(reopen && step==0 && world.campus()=="quarry-grid") {
            expect(map && map->canonical.size()>240000 && destination(world)==map->desc.id);
            shot("reopened.bmp");
            step=30;
            return;
        }
        if(reopen && step==0 && dynamic) {
            expect(world.preview() && destination(world)==library.maps().front()->desc.id && !traffic.actors().empty());
            step=30;
        }
        if(reopen && step==0) {
            expect(world.campus()=="cycle-crossing" && library.maps().size()==1);
            const auto& route=map->courses.front().route;
            TimeTrialSession retry;
            retry.set_save_root(root.string());
            retry.start_route(route,BudgetClass::Open,"day",{},1);
            auto rider=make_cyclist(load_sim_params("baselines/hk-dam-r5/params.json"),world);
            rider.position=route.start_pos;
            retry.step(rider.position,rider,world,8);
            expect(retry.current_ghost(world).has_value());
            step=30;
        }
        switch(step) {
        case 0: key(SDL_SCANCODE_ESCAPE);break;
        case 1: if(!nav.root || nav.reveal<1)return;tap(A::Options);break;
        case 2: tap(A::Storage);break;
        case 3: tap(A::Library);break;
        case 4: tap(A::MapImport);break;
        case 5:
            expect(library.maps().size()==1);
            if(dialog) {
                expect(library.maps()[0]->desc.id=="cycle-crossing@1");
                shot("installed.bmp");
                tap(A::MapExport);
                step=41;
                return;
            }
            tap(A::MapImport);break;
        case 41:
            std::cout<<"[PASS] System picker imported map and returned from export\n";
            passed=true;return;
        case 6: expect(library.maps().size()==1);shot("library.bmp");step=51;return;
        case 51: tap(A::MapEdit);step=7;return;
        case 7: expect(fs::exists(path.parent_path()/"FORZERO-map-editor.html"));
            fs::rename(path,path.parent_path()/"original.json");tap(A::MapExport);break;
        case 8: expect(map && fs::file_size(path)==map->source.size());
            key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);break;
        case 9: key(SDL_SCANCODE_M);break;
        case 10: tap(A::Maps);break;
        case 11: click(nav,A::MapPage,true,w,h,1);shot("travel.bmp");break;
        case 12: click(nav,A::Select,true,w,h,8);shot("loading.bmp");break;
        case 13: if(!world.preview()) return;
            if(shown_at<0) shown_at=ms;
            if(ms-shown_at<180) return;
            if(world.campus()=="quarry-grid") {
                expect(map && map->canonical.size()>240000 && map->courses.front().route.gates.size()==6);
                shot("quarry.bmp");key(SDL_SCANCODE_L);step=70;return;
            }
            if(!dynamic && world.campus()=="fixture-deck") {
                key(SDL_SCANCODE_L);step=60;return;
            }
            if (dynamic) {
                expect(destination(world)==library.maps().front()->desc.id && traffic.density()>0);
                if (start<0) { start=clock; shot("start.bmp"); return; }
                if (clock-start<2) return;
                for (auto& a:traffic.actors()) {
                    if (a.role!=TrafficActor::None) continue;
                    auto p=traffic_position(a,start),q=traffic_position(a,clock);
                    if (!p || !q || q->opacity<.5) continue;
                    double d=std::hypot(q->point.x-p->point.x,q->point.z-p->point.z);
                    if (d<1) continue;
                    std::cout<<"[PASS] "<<destination(world)<<" "<<a.kind<<" moved "<<d<<" m in "
                             <<clock-start<<" s, fleet="<<traffic.actors().size()<<"\n";
                    shot("riding.bmp");step=22;return;
                }
                if (clock-start>4) start=-1;
                return;
            }
            expect(world.campus()=="cycle-crossing");shot("riding.bmp");key(SDL_SCANCODE_M);step=49;return;
        case 49: tap(A::Explore);shot("explore.bmp");break;
        case 50: key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);step=52;return;
        case 52: if(!nav.root || nav.reveal<1)return;tap(A::Create);break;
        case 53: tap(A::RouteCreation);break;
        case 54: tap(A::DrawRoute);shot("no-network.bmp");break;
        case 55: expect(nav.section==SettingsPage::RouteCreation);
            key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_L);step=14;return;
        case 22: passed=true;return;
        case 60: {
            const auto& courses=map->courses;
            const auto it=std::find_if(courses.begin(),courses.end(),[](const auto& c) {
                return !c.reverse && c.base_id=="fixture-flyover";
            });
            expect(it!=courses.end());
            const int row=int(std::count_if(courses.begin(),it,[](const auto& c){return !c.reverse;}));
            click(nav,A::RoutePick,true,w,h,row);
            shot("deck-route.bmp");break;
        }
        case 61: key(SDL_SCANCODE_RETURN);shot("deck-start.bmp");break;
        case 62: {
            const auto& route=trial.active_route();
            expect(trial.phase()==TrialPhase::Countdown && route.package_deck && route.gates.size()==3 &&
                   route.gates[1].rise>1 && route.preview.size()>1);
            // Sample the selected course, including the run-up, for the same
            // keyboard driver used on routes made in the workshop.
            deck.path.push_back({route.start_pos,0});
            for(const auto p:route.preview) {
                const auto a=deck.path.back();
                const double length=std::hypot(p.x-a.p.x,p.z-a.p.z);
                const int n=int(std::ceil(length/.25));
                for(int i=1;i<=n;++i) {
                    const double t=double(i)/n;
                    deck.path.push_back({{mix(a.p.x,p.x,t),0,mix(a.p.z,p.z,t)},a.distance+t*length});
                }
            }
            driver.emplace(deck);
            break;
        }
        case 63: {
            if(trial.phase()==TrialPhase::Countdown) return;
            if(trial.phase()==TrialPhase::Finished) {
                expect(crossed && trial.next_gate()==3 && trial.last_was_new_pb());
                shot("deck-finish.bmp");break;
            }
            expect(trial.phase()==TrialPhase::Racing);
            const double at=deck.path.at(driver->nearest).distance;
            // Slow down before each tight right-angle turn onto/off the ramp.
            const double turn=std::abs(wrap_angle(driver->angle(at+8)-driver->angle(at-3)));
            drive(rider,turn>.25 ? 2.4 : 6.);
            const auto& gate=trial.active_route().gates[1];
            const auto p=rider.position;
            if(!approaching && trial.next_gate()==1 && std::hypot(p.x-gate.pos.x,p.z-gate.pos.z)<12) {
                approaching=true;
                shot("deck-approach.bmp");
            }
            if(!crossed && trial.next_gate()==2) {
                expect(approaching && world.flyover_at(p.x,p.z) && std::abs(p.y-gate.pos.y-gate.rise)<.95);
                crossed=true;
                shot("deck-crossed.bmp");
                std::cout<<"[DECK] rider_y="<<p.y<<" gate_y="<<gate.pos.y+gate.rise<<" rise="<<gate.rise<<"\n";
            }
            return;
        }
        case 64: std::cout<<"[PASS] Imported upper-deck gate and finish "<<trial.last_finish_ms()<<" ms\n";
            passed=true;return;
        case 70: key(SDL_SCANCODE_RETURN);break;
        case 71: expect(trial.phase()==TrialPhase::Countdown);
            key(SDL_SCANCODE_W,true);break;
        case 72: if(trial.next_gate()<1)return;
            shot("quarry-start.bmp");break;
        case 73: if(trial.next_gate()<2)return;
            expect(trial.phase()==TrialPhase::Racing && world.campus()=="quarry-grid");
            shot("quarry-second.bmp");break;
        case 74: std::cout<<"[PASS] Large player map: "<<map->canonical.size()
            <<" canonical bytes, two gates crossed via keyboard\n";
            passed=true;return;
        case 14: tap(A::Direction);shot("reverse.bmp");break;
        case 15: tap(A::Direction);break;
        case 16: key(SDL_SCANCODE_RETURN);break;
        case 17: expect(trial.phase()==TrialPhase::Countdown && !trial.active_route().reversed);
            key(SDL_SCANCODE_W,true);break;
        case 18: if(trial.next_gate()<1)return;shot("start.bmp");break;
        case 19: if(trial.next_gate()<2)return;shot("bridge.bmp");break;
        case 20: if(trial.phase()!=TrialPhase::Finished)return;
            expect(trial.next_gate()==3 && trial.last_was_new_pb());
            shot("finish.bmp");break;
        case 21: std::cout<<"[PASS] Local map import, export, travel and finish "<<trial.last_finish_ms()<<" ms\n";
            passed=true;return;
        case 30: removed=world.campus();revision=world.map_revision();key(SDL_SCANCODE_ESCAPE);break;
        case 31: if(!nav.root || nav.reveal<1)return;tap(A::Options);break;
        case 32: tap(A::Storage);break;
        case 33: tap(A::Library);break;
        case 34: tap(A::MapDelete);break;
        case 35: expect(library.maps().size()==1);tap(A::MapDelete);break;
        case 36: expect(library.maps().empty() && installed_map(world.campus(),world.map_revision()));
            key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);break;
        case 37: key(SDL_SCANCODE_M);break;
        case 38: tap(A::Maps);break;
        case 39: click(nav,A::MapFocus,true,w,h,0);step=44;return;
        case 44: click(nav,A::Select,true,w,h,0);step=40;return;
        case 40: if(world.preview())return;
            expect(!installed_map(removed,revision) && fs::exists(root/"records"));
            std::cout<<"[PASS] Restart, confirmed removal, unload on departure and retain records\n";
            passed=true;return;
        }
        ++step;
    }
};
} // namespace forzero
