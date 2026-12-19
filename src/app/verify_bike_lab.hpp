#pragma once
#include "app/garage.hpp"
#include "app/verify_ride_ui.hpp"
#include "race/practice_session.hpp"
#include <iostream>

namespace forzero {
struct BikeLabCheck : RideUiCheck {
    int stage=0, takeover=-1;
    DrivingTuning custom{};
    BikeBenchResult measured{};
    void advance(const RideNavigation& nav,const GarageState& g,const PlayerProfile& profile,
                 const std::string& path,int ticks,int w,int h,const std::string& dir,
                 const Rider& rider,const PracticeSession& practice,double elapsed) {
        using G=GarageState;
        auto require=[&](bool ok){ if(!ok) throw std::runtime_error("Bike garage failed at stage "+std::to_string(stage)); };
        auto choose=[&](int code){click(nav,UiAction::GarageCommand,true,w,h,code);};
        auto shot=[&](const char* name){
            if(!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        capture.clear();
        require(elapsed<40000);
        switch(stage) {
        case 0: key(SDL_SCANCODE_W,true); break;
        case 1: if(ticks<600) return; key(SDL_SCANCODE_TAB); break;
        case 2: if(!g.tested || !g.original) return; require(g.can_test); shot("01-stock");break;
        case 3: choose(G::part);break;
        case 4: choose(G::option+2);break;
        case 5: choose(G::rear_next);break;
        case 6: choose(G::front_more);break;
        case 7: choose(G::gear_less);break;
        case 8:
            if(!g.tested) return;
            require(g.draft && g.draft->rear_tyre=="stock" && g.draft->drive_ratio>0 &&
                g.draft->front_brake_share==.6 && g.preview_key=="traction" && profile.tuning.is_neutral()
                && profile.parts==BikeParts{} && g.baseline && *g.baseline!=*g.tested);
            custom=*g.draft;
            measured=*g.tested;
            shot("02-compare");break;
        case 9: choose(G::details);shot("03-conditions");break;
        case 10: choose(G::details);break;
        case 11: choose(G::confirm);break;
        case 12: require(profile.tuning==custom && profile.parts.tyres=="traction");choose(G::undo_setup);break;
        case 13: require(profile.tuning.is_neutral() && profile.parts==BikeParts{});choose(G::redo_setup);break;
        case 14: require(profile.tuning==custom);choose(G::library_page);break;
        case 15: choose(G::duplicate);break;
        case 16: {
            PlayerProfile restored;
            require(load_player_profile(path,restored) && restored.loadouts.bike.size()==5 &&
                    restored.loadouts.bike.back().tuning==custom && restored.tuning==custom);
            shot("04-saved"); break;
        }
        case 17: choose(G::stock);break;
        case 18: choose(G::confirm);break;
        case 19: require(profile.tuning.is_neutral());choose(G::library_page);break;
        case 20: require(g.tested && *g.tested==measured && g.selection(VehicleId::Bike).tuning==custom);choose(G::test_section);break;
        case 21:
            if(practice.phase()!=PracticePhase::Active)return;
            require(rider.bike.front_brake_share==custom.front_brake_share && rider.bike.drive_ratio==custom.drive_ratio &&
                rider.bike.rear_tyre.has_value() && profile.tuning==custom);
            takeover=practice.takeover_sim_tick();
            key(SDL_SCANCODE_W,true);
            break;
        case 22:
            if(practice.elapsed_ms()<450 && practice.phase()==PracticePhase::Active)return;
            shot("05-takeover");break;
        case 23: key(SDL_SCANCODE_ESCAPE);break;
        case 24:
            if(nav.reveal<1)return;
            click(nav,UiAction::Garage,true,w,h);
            break;
        case 25: require(g.repeat && nav.root);choose(G::stock);break;
        case 26: choose(G::test_section);break;
        case 27:
            if(practice.phase()!=PracticePhase::Active)return;
            require(practice.takeover_sim_tick()==takeover && !rider.bike.rear_tyre &&
                    rider.bike.drive_ratio==0 && profile.tuning.is_neutral());
            passed=true;
            std::cout<<"[PASS] bike garage: preview, tests, install, undo, redo, fifth build, reload and same section takeover at tick "<<takeover<<"\n";
            break;
        }
        ++stage;
    }
};
}
