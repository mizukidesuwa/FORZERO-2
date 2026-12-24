#pragma once
#include "app/verify_ride_ui.hpp"
#include "world/map_library.hpp"
#include "race/rivals.hpp"
#include <iostream>

namespace forzero {
class LibraryCheck:public RideUiCheck {
    int step=0;
public:
    void advance(const RideNavigation& nav,const MapLibrary& library,MapWorldQuery& world,
        const TimeTrialSession& trial,const std::filesystem::path& root,int w,int h,
        const std::string& dir,double ms,bool reopen,bool dialog) {
        using A=UiAction;
        namespace fs=std::filesystem;
        capture.clear();
        auto expect=[&](bool b){if(!b)throw std::runtime_error("Map library check at "+std::to_string(step));};
        expect(ms<60000);
        auto tap=[&](A action){click(nav,action,true,w,h);};
        auto shot=[&](const char* label){if(!dir.empty()) capture=(fs::path(dir)/label).string();};
        const auto path=root/"exchange"/"FORZERO-map.json";
        if(reopen && step==0) {
            expect(world.campus()=="cycle-crossing" && library.maps().size()==1);
            const auto& route=library.maps().front()->courses.front().route;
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
        case 6: expect(library.maps().size()==1);shot("library.bmp");tap(A::MapEdit);break;
        case 7: expect(fs::exists(path.parent_path()/"FORZERO-map-editor.html"));
            fs::rename(path,path.parent_path()/"original.json");tap(A::MapExport);break;
        case 8: expect(fs::file_size(path)==library.maps()[0]->source.size());
            key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);break;
        case 9: key(SDL_SCANCODE_M);break;
        case 10: tap(A::Maps);break;
        case 11: click(nav,A::MapPage,true,w,h,1);shot("travel.bmp");break;
        case 12: click(nav,A::Select,true,w,h,8);break;
        case 13: if(!world.preview()) return;
            expect(world.campus()=="cycle-crossing");shot("riding.bmp");key(SDL_SCANCODE_L);break;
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
        case 30: key(SDL_SCANCODE_ESCAPE);break;
        case 31: if(!nav.root || nav.reveal<1)return;tap(A::Options);break;
        case 32: tap(A::Storage);break;
        case 33: tap(A::Library);break;
        case 34: tap(A::MapDelete);break;
        case 35: expect(library.maps().size()==1);tap(A::MapDelete);break;
        case 36: expect(library.maps().empty() && installed_map(world.campus(),world.map_revision()));
            key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);break;
        case 37: key(SDL_SCANCODE_M);break;
        case 38: tap(A::Maps);break;
        case 39: click(nav,A::Select,true,w,h,0);break;
        case 40: if(world.preview())return;
            expect(!installed_map("cycle-crossing","1") && fs::exists(root/"records"));
            std::cout<<"[PASS] Restart, confirmed removal, unload on departure and retain records\n";
            passed=true;return;
        }
        ++step;
    }
};
} // namespace forzero
