#pragma once
#include "app/garage.hpp"
#include "app/verify_ride_ui.hpp"
#include "race/practice_session.hpp"
#include <iostream>

namespace forzero {
struct BikeLabCheck : RideUiCheck {
    int stage=0, takeover=-1;
    bool instant=false;
    DrivingTuning custom{};
    BikeBenchResult measured{};
    GarageLoadout saved;
    void advance(const RideNavigation& nav,const GarageState& g,const PlayerProfile& profile,
                 const std::string& path,int ticks,int w,int h,const std::string& dir,
                 const Rider& rider,const PracticeSession& practice,double elapsed) {
        using G=GarageState;
        auto require=[&](bool ok){ if(!ok) throw std::runtime_error(vehicle_id_name(rider.vehicle)+" garage failed at stage "+std::to_string(stage)); };
        auto choose=[&](int code){click(nav,UiAction::GarageCommand,true,w,h,code);};
        auto shot=[&](const char* name){
            if(!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        capture.clear();
        require(elapsed<40000);
        if (stage==2 && !g.show_bench) {
            require(!g.tested && !g.baseline && !g.original);
            if(!instant) { instant=true; shot("00-instant"); return; }
            choose(G::toggle_bench);
            return;
        }
        const auto v=rider.vehicle;
        const bool motor=v==VehicleId::Trail;
        const auto& tuning=motor ? profile.trail_tuning : profile.tuning;
        const auto& parts=motor ? profile.trail_parts : profile.parts;
        const int focus=motor ? G::asm_trail_focus : G::asm_bike_focus;
        const int next=motor ? G::asm_trail_next : G::asm_cycle_next;
        switch(stage) {
        case 0: key(SDL_SCANCODE_W,true);break;
        case 1: if(ticks<600)return;key(SDL_SCANCODE_TAB);break;
        case 2:
            if(!g.tested || !g.original)return;
            require(g.can_test && g.tested->flat_kmh>0 && g.tested->wet_brake_30_m>0 && *g.tested==*g.original);
            shot("01-stock");break;
        case 3: choose(focus+1);break;
        case 4:
            require(g.parts_open && !g.show_bench && g.editor_page()==0 && g.editor_focus()==1 &&
                    !g.tested && !g.draft && !tuning.assembly);
            choose(next+1);break;
        case 5:
            require(parts.tyres=="usedSlick" && tuning.assembly && !g.draft);
            choose(next+1);break;
        case 6:
            require(parts.tyres==(motor?"mud":"traction") && tuning.rear_tyre=="stock");
            choose(next+2);break;
        case 7:
            require(tuning.rear_tyre=="usedSlick");
            choose(focus+(motor?7:4));break;
        case 8:
            require(g.editor_page()==1 && g.editor_focus()==(motor?2:0));
            choose(motor ? G::asm_trail_next+7 : G::asm_brake_more);break;
        case 9:
            if (motor) {
                require(parts==BikeParts{"mud","climb"});
                choose(G::spin_right);
            } else {
                require(tuning.front_brake_share==.6);
                choose(G::asm_bike_focus+6);
            }
            break;
        case 10:
            if (motor) require(g.angle>0);
            else choose(G::asm_ring_less);
            break;
        case 11:
            require(!g.tested && !g.draft && tuning.assembly);
            if (!motor) require(resolve_assembly(*tuning.assembly).ring==stock_ring-1);
            custom=tuning;
            shot("02-instant");break;
        case 12: choose(G::toggle_bench);break;
        case 13:
            if(!g.tested || !g.baseline)return;
            require(*g.tested!=*g.baseline && g.tested->brake_30_m>0 && g.tested->flat_kmh>0);
            measured=*g.tested;
            shot(motor?"01-compare":"02-compare");break;
        case 14: choose(G::details);break;
        case 15: require(g.detail);shot("03-conditions");choose(G::details);break;
        case 16: require(!g.detail);choose(G::asm_undo);break;
        case 17:
            require(tuning.assembly && tuning!=custom && tuning.rear_tyre=="usedSlick");
            if (motor) require(parts==BikeParts{"mud","stock"});
            else require(resolve_assembly(*tuning.assembly).ring==stock_ring && tuning.front_brake_share==.6);
            choose(G::asm_redo);break;
        case 18: require(tuning==custom);choose(G::library_page);break;
        case 19: require(g.in_library);choose(G::duplicate);break;
        case 20: {
            PlayerProfile disk;
            require(g.selected==4 && load_player_profile(path,disk));
            saved=g.selection(v);
            const auto& slots=disk.loadouts.slots(v);
            require(saved.parts==parts && saved.tuning==custom && slots.size()==5 && slots.back()==saved &&
                    (motor?disk.trail_tuning:disk.tuning)==custom);
            shot("04-saved");choose(G::copy_setup);break;
        }
        case 21: choose(G::remove);break;
        case 22: choose(G::confirm);break;
        case 23:
            require(profile.loadouts.slots(v).size()==4 && tuning==custom);
            choose(G::toggle_parts);break;
        case 24: require(g.parts_open && !g.in_library);choose(G::stock);break;
        case 25: require(tuning.is_neutral() && parts==BikeParts{});choose(G::asm_undo);break;
        case 26: require(tuning==custom && parts==saved.parts);choose(G::asm_redo);break;
        case 27: require(tuning.is_neutral() && parts==BikeParts{});choose(G::library_page);break;
        case 28: choose(G::paste_setup);break;
        case 29: {
            PlayerProfile disk;
            require(g.selected==4 && load_player_profile(path,disk) && disk.loadouts.slots(v).size()==5 &&
                    disk.loadouts.slots(v).back()==saved && (motor?disk.trail_tuning:disk.tuning).is_neutral());
            shot("02-collected");choose(G::paste_setup);break;
        }
        case 30:
            require(profile.loadouts.slots(v).size()==5 && g.selection(v)==saved && tuning.is_neutral());
            choose(G::confirm);break;
        case 31:
            require(!g.in_library && !g.draft && tuning==custom && parts==saved.parts);
            choose(G::toggle_bench);break;
        case 32:
            if (!g.tested)return;
            require(*g.tested==measured);
            choose(G::test_section);break;
        case 33:
            if(practice.phase()!=PracticePhase::Active)return;
            require(tuning==custom && parts==saved.parts && rider.bike.rear_tyre.has_value());
            if (motor) require(rider.bike.tyres=="mud" && rider.bike.gears=="climb");
            else require(rider.bike.front_brake_share==custom.front_brake_share &&
                         rider.bike.drive_ratio==resolve_assembly(*custom.assembly).ratio);
            takeover=practice.takeover_sim_tick();
            key(SDL_SCANCODE_W,true);break;
        case 34:
            if(practice.elapsed_ms()<450 && practice.phase()==PracticePhase::Active)return;
            shot(motor?"03-trial":"05-takeover");break;
        case 35: key(motor?SDL_SCANCODE_TAB:SDL_SCANCODE_ESCAPE);break;
        case 36:
            if(!motor) {
                if(nav.reveal<1)return;
                click(nav,UiAction::Garage,true,w,h);
            }
            break;
        case 37: require(g.repeat && (motor || nav.root));choose(G::toggle_parts);break;
        case 38: choose(G::stock);break;
        case 39: require(tuning.is_neutral());choose(G::test_section);break;
        case 40:
            if(practice.phase()!=PracticePhase::Active)return;
            require(practice.takeover_sim_tick()==takeover && !rider.bike.rear_tyre &&
                    rider.bike.tyres=="stock" && rider.bike.gears=="stock" &&
                    parts==BikeParts{} && tuning.is_neutral());
            if(!motor) require(rider.bike.drive_ratio==0);
            passed=true;
            std::cout<<"[PASS] "<<vehicle_id_name(v)
                     <<" garage: tap to fit, real bench, undo, redo, collection, share, reload and repeat at tick "
                     <<takeover<<"\n";break;
        }
        ++stage;
    }
};
}
