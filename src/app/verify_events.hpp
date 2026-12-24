#pragma once
#include "app/verify_ride_ui.hpp"
#include "app/ride_events.hpp"
#include "race/route_store.hpp"

namespace forzero {
// Only the initial location of the stop and delivery fixtures is staged.
// All subsequent actions go through the same SDL events as a human ride.
struct EventCheck : RideUiCheck {
    int step=0, start=0;
    bool bus=false, delivery=false, team=false, pursuit=false;
    static std::pair<Vec3,double> approach(MapWorldQuery& world, const RoadsideLandmark& goal) {
        // Find an unobstructed approach to this entrance, outside the arrival radius.
        for (int i=0;i<72;++i) {
            const double angle=i*kTau/72.;
            for (int d=6; d<=24; ++d) {
                const double x=goal.x-d*std::cos(angle), z=goal.z-d*std::sin(angle);
                if (!world.safe_to_ride(x,z,false,true) || world.is_tree_blocked(x,z,.4)) break;
                if (d==24) return {{x,world.ride_elevation(x,z)+kRoadY,z},angle};
            }
        }
        throw std::runtime_error("No safe approach to the delivery fixture");
    }
    Vec3 origin;
    void advance(const RideNavigation& nav, const RideEvents& e, const TimeTrialSession& trial,
                 const Rider& rider, int ticks, int w, int h, const std::string& dir, double ms) {
        using A=UiAction;
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Activity UI failed at step "+std::to_string(step));
        };
        auto shot=[&](std::string name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(name+".bmp")).string();
        };
        auto tap=[&](A action,int index=-1) { click(nav,action,true,w,h,index); };
        auto leave=[&] { tap(A::Leave); };
        capture.clear();
        expect(ms<45000);
        if (pursuit) {
            switch(step) {
            case 0: key(SDL_SCANCODE_J); break;
            case 1: tap(A::EventTab,1); break;
            case 2: tap(A::EventOption,1); break;
            case 3: tap(A::EventStart); shot("01-count"); break;
            case 4: expect(e.session.strong() && e.session.countdown()); break;
            case 5: {
                if (e.session.running()) return;
                ActivityProgress saved;
                expect(e.session.phase()==ActivityPhase::Escaped && saved.load(e.progress_file));
                expect(saved.attempts==1 && saved.wins==0 && saved==e.progress);
                shot("02-escaped");
                break;
            }
            case 6: tap(A::Retry); break;
            case 7: expect(e.session.strong() && e.session.countdown()); passed=true; break;
            }
        } else if (team) {
            switch(step) {
            case 0: key(SDL_SCANCODE_L); break;
            case 1: tap(A::Activities); break;
            case 2: tap(A::EventOption,0); break;
            case 3: tap(A::EventStart); shot("01-start"); break;
            case 4:
                expect(trial.team() && e.pack.poses().size()==1 && trial.active_route().id=="team-bedford");
                key(SDL_SCANCODE_W,true);
                key(SDL_SCANCODE_LSHIFT,true);
                break;
            case 5: if (trial.elapsed_ms()<1700) return; shot("02-race"); break;
            case 6: {
                if (trial.phase()!=TrialPhase::Finished) return;
                expect(!trial.last_was_new_pb() && !trial.pb_record() && trial.last_record());
                PlayerProfile local;
                expect(load_player_profile(trial.save_root()+"/profile.json",local));
                int rank=e.pack.rank(rider,trial.next_gate(),true,trial.elapsed_ms());
                auto id=e.win_id(trial.active_route(),trial.active_vehicle(),local.team_difficulty);
                expect(local.team_size==1 && local.team_wins[id]==(rank==1?1:0));
                expect(!RouteStore(trial.save_root()).load_best(trial.active_route(),trial.active_budget(),trial.active_weather(),trial.active_vehicle(),trial.traffic_density()).has_value());
                std::cout<<"[PASS] Workshop team race "<<trial.elapsed_ms()<<" ms, rank "<<rank
                         <<", wins "<<local.team_wins[id]<<", solo record untouched\n";
                shot("03-finish");
                break;
            }
            case 7: tap(A::Retry); break;
            case 8: expect(trial.team() && trial.phase()==TrialPhase::Countdown); passed=true; break;
            }
        } else if (bus) {
            switch(step) {
            case 0: expect(e.bus.nearby(rider.position)>=0); break;
            case 1: tap(A::BusCommand); shot("01-stops"); break;
            case 2: expect(e.bus.choosing()); key(SDL_SCANCODE_RETURN); shot("02-depart"); break;
            case 3:
                expect(e.bus.active());
                if (e.bus.waiting()) {
                    if (e.bus.primary().empty()) return;
                    tap(A::BusCommand,BusRide::Action);
                }
                break;
            case 4: expect(e.bus.onboard()); start=ticks; origin=rider.position; break;
            case 5:
                if (ticks-start<360) return;
                expect(std::hypot(origin.x-rider.position.x,origin.z-rider.position.z)>1);
                shot("03-passenger");
                break;
            case 6: tap(A::Menu); start=ticks; break;
            case 7: expect(nav.root && ticks==start); key(SDL_SCANCODE_ESCAPE); break;
            case 8: expect(e.bus.onboard()); tap(A::BusCommand,BusRide::Action); shot("04-arrived"); break;
            case 9: expect(!e.bus.active() && !e.bus.choosing()); passed=true; break;
            }
        } else if (delivery) {
            switch(step) {
            case 0: key(SDL_SCANCODE_J); break;
            case 1: tap(A::EventTab,2); break;
            case 2: tap(A::EventChoice,1); break;
            case 3: expect(e.site==1); origin=rider.position; tap(A::EventStart); key(SDL_SCANCODE_W,true); break;
            case 4: {
                if (e.session.running()) {
                    if (e.session.elapsed_ms()>1100 && !start) { shot("approach"); start=1; }
                    return;
                }
                expect(start && std::hypot(rider.position.x-origin.x,rider.position.z-origin.z)>15);
                expect(e.session.phase()==ActivityPhase::Delivered);
                ActivityProgress saved;
                expect(saved.load(e.progress_file) && saved.total_deliveries==1 && saved==e.progress);
                shot("delivered");
                break;
            }
            case 5: tap(A::Retry); break;
            case 6: if (e.session.running()) return; expect(e.progress.total_deliveries==2); leave(); break;
            case 7: expect(!e.busy()); passed=true; break;
            }
        } else switch(step) {
        case 0: key(SDL_SCANCODE_Y); shot("01-map"); break;
        case 1: expect(e.map_open && !e.city.labels.empty()); tap(A::CityMapCommand,CityMap::Next); shot("02-place"); break;
        case 2: expect(e.city.can_route()); tap(A::CityMapCommand,CityMap::Navigate); shot("03-guide"); break;
        case 3: expect(!e.map_open); key(SDL_SCANCODE_L); break;
        case 4: tap(A::Activities); shot("04-hub"); break;
        case 5: expect(e.panel); tap(A::EventOption,1); break;
        case 6: tap(A::EventStart); shot("05-grid"); break;
        case 7:
            expect(trial.team() && !trial.pb_record() && e.pack.poses().size()==3);
            key(SDL_SCANCODE_W,true);
            break;
        case 8:
            if (trial.elapsed_ms()<1700 || trial.phase()!=TrialPhase::Racing) return;
            expect(e.pack.poses()[0].travel>0 && trial.next_gate()>0);
            shot("06-race");
            break;
        case 9: key(SDL_SCANCODE_R); break;
        case 10: expect(trial.phase()==TrialPhase::Countdown && trial.team()); key(SDL_SCANCODE_ESCAPE); break;
        case 11: leave(); break;
        case 12: expect(!trial.team() && e.pack.poses().empty()); key(SDL_SCANCODE_J); break;
        case 13: pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT); shot("07-pursuit"); break;
        case 14: expect(e.tab==1); tap(A::EventStart); shot("08-head-start"); break;
        case 15: expect(e.session.countdown()); origin=rider.position; break;
        case 16:
            if (e.session.countdown()) return;
            expect(e.session.chase() && e.session.running() &&
                std::hypot(origin.x-rider.position.x,origin.z-rider.position.z)<.2);
            key(SDL_SCANCODE_W,true);
            break;
        case 17: if (e.session.elapsed_ms()<700) return; shot("09-chase"); break;
        case 18: key(SDL_SCANCODE_F); break;
        case 19: expect(e.session.elapsed_ms()>=2700); key(SDL_SCANCODE_ESCAPE); break;
        case 20: leave(); break;
        case 21: key(SDL_SCANCODE_J); break;
        case 22: tap(A::EventTab,2); shot("10-courier"); break;
        case 23: key(SDL_SCANCODE_RETURN); break;
        case 24: expect(e.session.target() && !e.session.orders().empty()); start=ticks; key(SDL_SCANCODE_W,true); break;
        case 25: if (ticks<start+85) return; shot("11-deliver"); break;
        case 26: tap(A::CityMapOpen); shot("12-route"); break;
        case 27: expect(e.map_open); key(SDL_SCANCODE_ESCAPE); break;
        case 28: expect(e.session.running()); key(SDL_SCANCODE_ESCAPE); break;
        case 29: leave(); break;
        case 30: expect(!e.busy() && !e.overlay()); passed=true; break;
        }
        if (passed) std::cout<<"[PASS] SDL "<<(pursuit?"chase result":team?"team finish":bus?"bus trip":delivery?"delivery save and retry":"navigation, team race, chase and courier")<<"\n";
        ++step;
    }
};
} // namespace forzero
