#pragma once
#include "app/journey.hpp"
#include "app/verify_ride_ui.hpp"
#include "race/route_store.hpp"
#include <iostream>

namespace forzero {

// The fixture selects the straight Bedford Place course. All menu actions
// and rider inputs below use the regular SDL dispatch path.
struct BudgetCheck : RideUiCheck {
    int step=0;
    std::string route_code, challenge_id;
    void advance(const RideNavigation& nav, const Journey& j, const TimeTrialSession& trial,
                 int w, int h, const std::string& dir, double ms) {
        using A=UiAction;
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Budget UI failed at step "+std::to_string(step)+" "+j.view.page.body);
        };
        auto shot=[&](const std::string& name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(name+".bmp")).string();
        };
        auto pick=[&](const std::string& id) {
            expect(j.screen==Journey::Challenge);
            const auto& rows=j.view.page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return r.id==id;});
            expect(it!=rows.end() && it->enabled);
            int index=int(it-rows.begin());
            if (j.view.sheets.at(index)!=j.view.sheet) {
                click(nav,A::JourneyTurn,true,w,h,j.view.sheets.at(index)>j.view.sheet ? 1 : -1);
                return false;
            }
            click(nav,A::JourneyPick,true,w,h,index);
            return true;
        };
        auto saved=[&] { return parse_json_file(trial.save_root()+"/challenges/archive.json"); };
        capture.clear();
        expect(ms<45000);
        switch (step) {
        case 0: key(SDL_SCANCODE_Q); shot("01-budget"); break;
        case 1: if (!pick("issue")) return; shot("02-created"); break;
        case 2:
            if (!pick("begin")) return;
            challenge_id=saved().at("selectedId").as_string();
            shot("03-start");
            break;
        case 3:
            expect(j.budget.active() && trial.isolated() && !trial.team() && trial.phase()==TrialPhase::Countdown);
            route_code=trial.active_route().route_code;
            expect(route_code.starts_with("R1.bloomsbury.n."));
            key(SDL_SCANCODE_W,true);
            key(SDL_SCANCODE_LSHIFT,true);
            break;
        case 4:
            if (trial.elapsed_ms()<1700) return;
            shot("04-race");
            break;
        case 5: {
            if (trial.phase()!=TrialPhase::Finished) return;
            expect(!j.budget.active() && !trial.last_was_new_pb() && !trial.pb_record() && trial.last_record());
            expect(!RouteStore(trial.save_root()).load_best(trial.active_route(),trial.active_budget(),trial.active_weather(),trial.active_vehicle(),trial.traffic_density()).has_value());
            auto archive=saved();
            const auto& row=archive.at("lastResult");
            expect(row.at("snapshot").at("challengeId").as_string()==challenge_id);
            expect(row.at("timeMs").as_number()==trial.last_record()->time_ms &&
                   row.at("splitsMs").as_array().size()==trial.active_route().gates.size());
            shot("05-result");
            break;
        }
        case 6: click(nav,A::Retry,true,w,h); break;
        case 7:
            expect(j.budget.active() && trial.isolated() && trial.phase()==TrialPhase::Countdown &&
                   trial.active_route().route_code==route_code && saved().at("selectedId").as_string()==challenge_id);
            passed=true;
            std::cout<<"[PASS] SDL budget challenge created, raced, ranked separately and retried\n";
            break;
        }
        ++step;
    }
};
} // namespace forzero
