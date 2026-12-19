#pragma once
#include "app/garage.hpp"
#include "app/verify_ride_ui.hpp"
#include <iostream>
namespace forzero {
struct StyleCheck : RideUiCheck {
    int stage=0;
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
        case 9: require(g.angle<0 && g.pending_style==look && profile.look==BikeStyle{}); press(G::apply_style); break;
        case 10: {
            PlayerProfile saved;
            require(!g.styling && profile.look==look && load_player_profile(path,saved) &&
                    saved.look==look && saved.paint_id==bike_paints()[1].id && saved.parts==BikeParts{});
            press(G::open_style); break;
        }
        case 11: press(1); break;
        case 12: press(G::cancel_style); shot("03-committed"); break;
        case 13: require(profile.look==look); choose(G::library_page); shot("04-library"); break;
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
        case 20: click(nav,A::Skins,true,w,h);break;
        case 21: click(nav,A::JourneyClose,true,w,h); break;
        case 22: press(G::open_style);break;
        case 23: require(g.styling);passed=true;std::cout<<"[PASS] Garage style preview, rotate, save, cancel, loadout, ride and skin studio\n";break;
        }
        ++stage;
    }
};
}
