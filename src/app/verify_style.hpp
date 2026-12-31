#pragma once
#include "app/garage.hpp"
#include "app/verify_ride_ui.hpp"
#include <iostream>
namespace forzero {
struct StyleCheck : RideUiCheck {
    int stage=0, viewing=0;
    int start_tick=0;
    void advance(const RideNavigation& nav,const GarageState& g,const PlayerProfile& profile,
                 const std::string& path,int ticks,int w,int h,const std::string& dir) {
        using G=GarageState;
        using A=UiAction;
        auto require=[&](bool ok) {
            if (!ok) throw std::runtime_error("Garage style failed at step "+std::to_string(stage));
        };
        auto shot=[&](const char* name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        auto press=[&](int code){click(nav,A::Style,true,w,h,code);};
        auto choose=[&](int code){click(nav,A::GarageCommand,true,w,h,code);};
        capture.clear();
        using V=GarageView;
        auto view=[&](int code){click(nav,A::GarageView,true,w,h,code);};
        if(stage==1 && viewing<13) {
            switch(viewing++) {
            case 0: require(!g.can_test);shot("01a-vehicle");break;
            case 1: view(V::Open);shot("01b-inspect");break;
            case 2: require(g.view.open);view(V::Part+2);break;
            case 3: require(g.view.focus==2 && !g.angle);pad(SDL_GAMEPAD_BUTTON_DPAD_UP);break;
            case 4: require(g.view.zoom>1);key(SDL_SCANCODE_H);break;
            case 5:
                require(!g.view.names);
                stick(SDL_EVENT_FINGER_DOWN,.31f,.45f);
                stick(SDL_EVENT_FINGER_MOTION,.44f,.45f);
                stick(SDL_EVENT_FINGER_UP,.44f,.45f);
                shot("01c-turn");break;
            case 6: require(g.angle>.6f);view(V::Pan);break;
            case 7:
                stick(SDL_EVENT_FINGER_DOWN,.4f,.32f);
                stick(SDL_EVENT_FINGER_MOTION,.33f,.42f);
                stick(SDL_EVENT_FINGER_UP,.33f,.42f);break;
            case 8: require(g.view.x<0 && g.view.y>0);view(V::Show);shot("01d-clean");break;
            case 9: require(g.view.pure);view(V::Drag);break;
            case 10: require(!g.view.pure);pad(SDL_GAMEPAD_BUTTON_NORTH);break;
            case 11: require(g.view.zoom==1 && !g.angle && !g.view.x && !g.view.y);pad(SDL_GAMEPAD_BUTTON_EAST);break;
            case 12: require(!g.view.open && profile.parts==BikeParts{});break;
            }
            return;
        }
        const BikeStyle look{1,1,1,1,1};
        switch (stage) {
        case 0: key(SDL_SCANCODE_TAB); shot("01-garage"); break;
        case 1: press(G::open_style); break;
        case 2: require(g.styling); press(1); break;
        case 3: press(2); break;
        case 4: press(3); break;
        case 5: press(4); break;
        case 6: press(5); break;
        case 7: press(G::color_start+1); break;
        case 8: press(G::rotate_left); shot("02-style"); break;
        case 9: require(g.angle<0 && g.pending_style==look && profile.look==look); press(G::apply_style); break;
        case 10: {
            PlayerProfile saved;
            require(!g.styling && profile.look==look && load_player_profile(path,saved) &&
                    saved.look==look && saved.paint_id==bike_paints()[1].id && saved.parts==BikeParts{});
            press(G::open_style); break;
        }
        case 11: press(1); break;
        case 12: press(G::apply_style); shot("03-committed"); break;
        case 13: if(!g.can_redo(profile.tuning)){require(profile.look!=look);choose(G::asm_undo);return;} require(profile.look==look); choose(G::library_page); shot("04-library"); break;
        case 14: choose(G::save); break;
        case 15: choose(G::confirm); break;
        case 16: {
            PlayerProfile saved;
            require(load_player_profile(path,saved) && saved.loadouts.bike[0].look==look);
            choose(G::library_page); break;
        }
        case 17: key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_W,true);start_tick=ticks; break;
        case 18: if (ticks-start_tick<115) return;shot("05-ride");break;
        case 19: key(SDL_SCANCODE_TAB);break;
        case 20: key(SDL_SCANCODE_K,false,SDL_KMOD_SHIFT);break;
        case 21: click(nav,A::JourneyClose,true,w,h); break;
        case 22: press(G::open_style);break;
        case 23: require(g.styling);passed=true;std::cout<<"[PASS] Garage style, rotate, autosave, undo, loadout, ride and skin studio\n";break;
        }
        ++stage;
    }
};
}
