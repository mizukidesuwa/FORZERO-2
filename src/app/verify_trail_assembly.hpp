#pragma once
#include "app/garage.hpp"
#include "app/verify_ride_ui.hpp"
#include "race/practice_session.hpp"
#include <iostream>

namespace forzero {

struct TrailAssemblyCheck : RideUiCheck {
    int stage=0, start_tick=0, next_gear=0;
    DrivingTuning custom;
    void advance(const RideNavigation& nav,const GarageState& g,const PlayerProfile& profile,
                 const std::string& path,int ticks,int w,int h,const std::string& dir,
                 const Rider& rider,const PracticeSession& practice,const TimeTrialSession& trial,double elapsed) {
        using G=GarageState;
        const auto vehicle=VehicleId::Trail;
        auto require=[&](bool ok) {
            if(!ok) throw std::runtime_error("Trail assembly failed at stage "+std::to_string(stage));
        };
        const bool touch=nav.touch_ui || h>w;
        auto choose=[&](int code){click(nav,UiAction::GarageCommand,touch,w,h,code);};
        auto style=[&](int code){click(nav,UiAction::Style,touch,w,h,code);};
        auto shot=[&](const char* name) {
            if(!dir.empty())capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        auto kit=[&]()->const BikeAssembly& {
            const auto& current = g.draft ? *g.draft : profile.trail_tuning;
            require(current.assembly && current.assembly->vehicle==vehicle);
            return *current.assembly;
        };
        capture.clear();
        require(elapsed<80000 && rider.vehicle==vehicle);
        switch(stage) {
        case 0: key(SDL_SCANCODE_W,true);break;
        case 1: if(ticks<600)return;key(SDL_SCANCODE_TAB);break;
        case 2: shot("01-garage");break;
        case 3: style(G::open_style);break;
        case 4: style(1);break;
        case 5: style(2);break;
        case 6: style(3);break;
        case 7: style(4);break;
        case 8: style(5);break;
        case 9: style(G::color_start+2);break;
        case 10: style(G::rotate_left);break;
        case 11: shot("02-paint");break;
        case 12: style(G::apply_style);break;
        case 13: require(profile.trail_look==BikeStyle{1,1,1,1,1} && profile.trail_paint_id=="bay" &&
                        profile.look==BikeStyle{} && profile.paint_id=="classic");choose(G::asm_trail_focus+1);break;
        case 14: require(g.parts_open && g.editor_focus()==1 && !profile.trail_tuning.assembly && !g.draft);choose(G::asm_blank);break;
        case 15: require(kit().items.empty());shot("03-empty");break;
        case 16: require(profile.trail_draft && !is_rideable(profile.trail_draft->tuning));break;
        case 17: require(!profile.trail_tuning.assembly);choose(G::asm_trail_next);break;
        case 18: choose(G::asm_trail_next+2);break;
        case 19: choose(G::asm_save_copy);break;
        case 20: {
            PlayerProfile disk;
            require(load_player_profile(path,disk) && disk.loadouts.trail.size()==5 &&
                    disk.loadouts.trail.back().tuning==*g.draft && !disk.trail_tuning.assembly);
            shot("04-draft");break;
        }
        case 21: choose(G::library_page);break;
        case 22: require(g.in_library && g.selected==4);choose(G::confirm);break;
        case 23: require(kit().items.size()==2);choose(G::asm_trail_next+1);break;
        case 24: choose(G::asm_trail_next+3);break;
        case 25: choose(G::asm_trail_next+4);break;
        case 26: choose(G::asm_trail_next+3);break;
        case 27: choose(G::asm_trail_back+4);break;
        case 28: choose(G::asm_trail_next+2);break;
        case 29: choose(G::asm_trail_next+2);break;
        case 30: choose(G::asm_undo);break;
        case 31: require(resolve_trail(kit()).rear_tyre=="usedSlick");choose(G::asm_redo);break;
        case 32: {
            const auto m=resolve_trail(kit());
            require(m.rideable && !m.chain && m.rear_tyre=="mud" && m.motor.fork=="soft" && m.motor.shock=="stiff");
            shot("05-suspension");break;
        }
        case 33: choose(G::asm_trail_focus+3);break;
        case 34: require(g.editor_focus()==3);key(SDL_SCANCODE_5);break;
        case 35: require(g.editor_page()==4);choose(G::asm_spring_less);break;
        case 36: choose(G::asm_spring_more+1);break;
        case 37: choose(G::asm_spring_more+2);break;
        case 38: choose(G::asm_spring_less+3);break;
        case 39: choose(G::asm_spring_reset);break;
        case 40: require(kit().suspension[0]==SpringTrim{0,5});choose(G::asm_undo);break;
        case 41:
            require(kit().suspension[0]==SpringTrim{-5,5} && kit().suspension[1]==SpringTrim{5,-5});
            shot("05b-damping");break;
        case 42: pad(SDL_GAMEPAD_BUTTON_WEST);break;
        case 43: require(g.editor_page()==0);choose(G::asm_trail_focus+4);break;
        case 44: require(g.editor_focus()==4);pad(SDL_GAMEPAD_BUTTON_WEST);break;
        case 45: require(g.editor_page()==1);pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);break;
        case 46: choose(G::asm_trail_next+5);break;
        case 47: choose(G::asm_trail_next+6);break;
        case 48: choose(G::asm_trail_next+7);break;
        case 49: choose(G::asm_trail_next+8);break;
        case 50: choose(G::asm_trail_next+9);break;
        case 51: choose(G::asm_trail_next+9);break;
        case 52: require(resolve_trail(kit()).chain);shot("06-power");break;
        case 53: key(SDL_SCANCODE_3);break;
        case 54: choose(G::asm_mode_more);break;
        case 55: choose(G::asm_select_gear+1);break;
        case 56: choose(G::asm_tooth_more);break;
        case 57: require(kit().engaged==1 && resolve_trail(kit()).motor.teeth[1]==27);shot("07-gears");break;
        case 58: choose(G::asm_trail_page+3);break;
        case 59: choose(G::asm_trail_next+10);break;
        case 60: choose(G::asm_trail_next+11);break;
        case 61: choose(G::asm_trail_next+10);break;
        case 62: choose(G::asm_brake_more);break;
        case 63: if(!g.show_bench)choose(G::toggle_bench);break;
        case 64: {
            if(!g.tested || !g.baseline) return;
            const auto m=resolve_trail(kit());
            require(g.tested->accel_0_20_s>0 && g.tested->brake_30_m>0 && *g.tested!=*g.baseline &&
                    m.front_brake=="frontDisc" && m.rear_brake=="stock" && profile.trail_tuning.front_brake_share==.6 &&
                    m.motor.engine=="torque" && m.motor.final_teeth==46 && m.price==630);
            custom=profile.trail_tuning;shot("08-brakes");break;
        }
        case 65: if(g.show_bench){choose(G::toggle_bench);return;} style(G::open_style);break;
        case 66: require(g.styling);style(1);break;
        case 67: style(G::apply_style);break;
        case 68: require(!g.draft && profile.trail_tuning==custom && profile.trail_look[0]!=1);choose(G::asm_undo);break;
        case 69: require(profile.trail_look[0]==1 && profile.trail_tuning==custom);break;
        case 70: require(!g.in_library && profile.trail_tuning==custom);choose(G::asm_save_copy);break;
        case 71: pad(SDL_GAMEPAD_BUTTON_SOUTH);break;
        case 72: {
            PlayerProfile disk;
            require(profile.trail_tuning==custom && load_player_profile(path,disk) && disk.trail_tuning==custom &&
                    disk.loadouts.trail.size()==6 && disk.loadouts.trail.back().tuning==custom && !disk.trail_draft &&
                    disk.trail_look==profile.trail_look && rider.bike.trail.manual_start==1 &&
                    rider.bike.trail.suspension[0].damping==1.05 && rider.bike.trail.suspension[1].frequency>1);
            key(SDL_SCANCODE_TAB);break;
        }
        case 73: if(rider.shift>0)return;
            next_gear=rider.gear+(rider.gear>0?-1:1);
            click(nav,UiAction::ShiftCog,touch,w,h,rider.gear>0?1:2);break;
        case 74: require(rider.gear==next_gear);key(SDL_SCANCODE_W,true);start_tick=ticks;break;
        case 75: if(ticks-start_tick<55)return;shot("09-ride");break;
        case 76: key(SDL_SCANCODE_PERIOD);break;
        case 77: require(rider.gear==next_gear+1);break;
        case 78: if(ticks-start_tick<320)return;shot("10b-cockpit");key(SDL_SCANCODE_V);break;
        case 79: if(ticks-start_tick<480)return;key(SDL_SCANCODE_TAB);break;
        case 80: choose(G::library_page);break;
        case 81: require(g.selection(vehicle).tuning==custom);shot("11-library");break;
        case 82: choose(G::copy_setup);break;
        case 83: choose(G::remove);break;
        case 84: choose(G::confirm);break;
        case 85: require(profile.loadouts.trail.size()==5);choose(G::paste_setup);break;
        case 86: require(g.selection(vehicle).tuning==custom && g.selection(vehicle).look==profile.trail_look);
            choose(G::toggle_parts);break;
        case 87: choose(G::stock);break;
        case 88: require(profile.trail_tuning.is_neutral());choose(G::asm_undo);break;
        case 89: require(profile.trail_tuning==custom);choose(G::test_section);break;
        case 90:
            if(practice.phase()!=PracticePhase::Active)return;
            require(profile.trail_tuning==custom && rider.bike.trail.manual_start==1 && rider.bike.rear_tyre);
            shot("12-takeover");break;
        case 91: if(rider.shift>0)return;
            next_gear=rider.gear+(rider.gear>0?-1:1);
            click(nav,UiAction::ShiftCog,touch,w,h,rider.gear>0?1:2);break;
        case 92:
            require(rider.gear==next_gear && profile.trail_tuning==custom);
            if(rider.shift>0)return;
            pad(next_gear?SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);break;
        case 93:
            require(rider.gear==(next_gear?next_gear-1:1));
            if(rider.shift>0)return;
            pad(next_gear?SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);break;
        case 94:
            require(rider.gear==next_gear && profile.trail_tuning==custom);
            key(SDL_SCANCODE_ESCAPE);break;
        case 95:
            if(nav.reveal<1)return;
            require(nav.root);click(nav,UiAction::Leave,touch,w,h);break;
        case 96:
            require(practice.phase()==PracticePhase::Off && rider.bike.trail.manual_start==1 &&
                    rider.bike.rear_tyre && profile.trail_tuning==custom);
            key(SDL_SCANCODE_TAB);break;
        case 97: choose(G::library_page);break;
        case 98: require(g.selection(vehicle).tuning==custom);choose(G::confirm);break;
        case 99: require(profile.trail_tuning==custom);key(SDL_SCANCODE_TAB);break;
        case 100: key(SDL_SCANCODE_RETURN);break;
        case 101:
            require(trial.phase()==TrialPhase::Countdown && trial.active_vehicle()==vehicle &&
                    trial.active_tuning()==custom && rider.gear==0 && rider.bike.trail.manual_start==1);
            require(trial.active_route().preview.size()>1);
            shot("13-start");break;
        case 102:
            if(trial.phase()==TrialPhase::Countdown)return;
            require(trial.phase()==TrialPhase::Racing);
            pad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);break;
        case 103:
            require(rider.gear==1 && trial.active_tuning()==custom);
            key(SDL_SCANCODE_R);break;
        case 104:
            require(trial.phase()==TrialPhase::Countdown && rider.gear==0 && rider.shift==0 &&
                    trial.active_tuning()==custom && trial.active_parts()==profile.trail_parts &&
                    rider.bike.trail.suspension[1].damping==.95);
            std::cout<<"[PASS] trail assembly: paint, draft, split axles, torque, independent stiffness and damping, 5 gears, final, manual shift, bench, share, reload, same-section takeover, return, timed start and retry\n";
            passed=true;break;
        }
        ++stage;
    }
};
} // namespace forzero
