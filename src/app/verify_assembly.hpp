#pragma once
#include "app/garage.hpp"
#include "app/verify_ride_ui.hpp"
#include "race/practice_session.hpp"
#include <iostream>

namespace forzero {
struct AssemblyCheck : RideUiCheck {
    int stage=0, fitted_tick=0;
    BudgetClass initial_budget=BudgetClass::Open;
    DrivingTuning custom{};
    void advance(const RideNavigation& nav,const GarageState& g,const PlayerProfile& profile,
                 BudgetClass budget,const std::string& path,int ticks,int w,int h,const std::string& dir,
                 const Rider& rider,const PracticeSession& practice,double elapsed) {
        using G=GarageState;
        auto require=[&](bool ok){if(!ok)throw std::runtime_error("Assembly failed at stage "+std::to_string(stage));};
        auto choose=[&](int code){click(nav,UiAction::GarageCommand,true,w,h,code);};
        auto shot=[&](const char* name){
            if(!dir.empty())capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        capture.clear();
        require(elapsed<50000);
        switch(stage) {
        case 0: key(SDL_SCANCODE_W,true);break;
        case 1: if(ticks<600)return;key(SDL_SCANCODE_TAB);break;
        case 2: choose(G::asm_open);break;
        case 3: choose(G::asm_blank);break;
        case 4:
            require(g.draft && g.draft->assembly && g.draft->assembly->items.empty() && g.editing(profile.tuning));
            initial_budget=budget;
            shot("01-empty");break;
        case 5:
            key(SDL_SCANCODE_BACKSPACE);
            key(SDL_SCANCODE_Q);
            key(SDL_SCANCODE_B);
            key(SDL_SCANCODE_A);
            key(SDL_SCANCODE_F2);
            break;
        case 6:
            require(!g.in_library && !g.styling && g.pending<0 && g.editing(profile.tuning) &&
                    budget==initial_budget && profile.budget_class==initial_budget);
            key(SDL_SCANCODE_E);
            pad(SDL_GAMEPAD_BUTTON_NORTH);
            break;
        case 7:
            require(!g.in_library && !g.styling && g.pending<0 && g.editing(profile.tuning) &&
                    budget==initial_budget && profile.budget_class==initial_budget);
            key(SDL_SCANCODE_RETURN);break;
        case 8: require(!profile.tuning.assembly && g.draft);choose(G::asm_cycle_next);break;
        case 9: choose(G::asm_save_copy);break;
        case 10: {
            PlayerProfile disk;
            require(load_player_profile(path,disk) && disk.loadouts.bike.size()==5 &&
                disk.loadouts.bike.back().tuning==*g.draft && !disk.tuning.assembly);
            choose(G::library_page);break;
        }
        case 11: require(g.in_library && g.selected==4);choose(G::asm_open);break;
        case 12: require(g.draft && g.draft->assembly->items.size()==1);choose(G::asm_cycle_next+1);break;
        case 13: choose(G::asm_cycle_next+2);break;
        case 14: choose(G::asm_cycle_next+2);break;
        case 15: choose(G::asm_cycle_next+3);break;
        case 16: choose(G::asm_undo);break;
        case 17: require(!resolve_assembly(*g.draft->assembly).sprint);choose(G::asm_redo);break;
        case 18: require(resolve_assembly(*g.draft->assembly).sprint);choose(G::asm_brakes);break;
        case 19: choose(G::asm_cycle_next+4);break;
        case 20: choose(G::asm_cycle_next+5);break;
        case 21: choose(G::asm_cycle_next+4);break;
        case 22: choose(G::asm_brake_more);break;
        case 23: if(!g.show_bench){choose(G::toggle_bench);return;} if(!g.tested)return;shot("02-brakes");break;
        case 24: choose(G::asm_drive);break;
        case 25: choose(G::asm_toggle_ring);break;
        case 26: choose(G::asm_toggle_chain);break;
        case 27: choose(G::asm_add_cog);break;
        case 28: choose(G::asm_add_cog);break;
        case 29: choose(G::asm_cog_more);break;
        case 30: choose(G::asm_pick);break;
        case 31: {
            if(!g.tested || !g.baseline)return;
            auto m=resolve_assembly(*g.draft->assembly);
            require(m.rideable && m.chain && m.cogs==std::vector<int>{21,25} &&
                m.front_brake!=m.rear_brake && m.parts.tyres!=m.rear_tyre && m.cog==21 &&
                g.draft->front_brake_share==.6 && g.tested->brake_30_m>0 && g.tested->accel_0_20_s>0);
            custom=*g.draft;
            shot("03-gears");break;
        }
        case 32: choose(G::asm_road);break;
        case 33: shot("04-build");break;
        case 34: choose(G::asm_save_copy);break;
        case 35: choose(G::asm_install);break;
        case 36: {
            PlayerProfile disk;
            require(profile.tuning==custom && load_player_profile(path,disk) && disk.tuning==custom &&
                disk.loadouts.bike.size()==6 && disk.loadouts.bike.back().tuning==custom);
            fitted_tick=ticks;key(SDL_SCANCODE_TAB);break;
        }
        case 37: click(nav,UiAction::ShiftCog,true,w,h,1);break;
        case 38:
            require(profile.tuning.assembly->engaged==25 && rider.bike.drive_ratio==45./25);
            shot("05-ride");break;
        case 39: if(ticks-fitted_tick<240)return;key(SDL_SCANCODE_PERIOD);break;
        case 40: if(ticks-fitted_tick<480)return;require(practice.has_ride_segment() && profile.tuning==custom && rider.bike.drive_ratio==45./21);key(SDL_SCANCODE_TAB);break;
        case 41: choose(G::stock);break;
        case 42: choose(G::confirm);break;
        case 43: require(profile.tuning.is_neutral());choose(G::library_page);break;
        case 44: require(g.selection(VehicleId::Bike).tuning==custom);shot("06-library");break;
        case 45: choose(G::test_section);break;
        case 46:
            if(practice.phase()!=PracticePhase::Active)return;
            require(profile.tuning.is_neutral() && rider.bike.drive_ratio==45./21);
            passed=true;
            std::cout<<"[PASS] assembly: empty frame, draft, reload, mixed wheels and brakes, cassette, shift, stock, section takeover\\n";
            break;
        }
        ++stage;
    }
};
}
