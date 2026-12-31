#pragma once
#include "app/journey.hpp"
#include "app/verify_ride_ui.hpp"
#include "race/route_store.hpp"
#include <iostream>

namespace forzero {

// The fixture selects the straight Bedford Place course. All menu actions
// and rider inputs below use the regular SDL dispatch path.
struct BudgetCheck : RideUiCheck {
    int step=0, entry=0, opponents=0, difficulty=0, budget_step=0;
    BudgetClass original=BudgetClass::Open;
    std::string route_code, challenge_id;
    void advance(const RideNavigation& nav, const Journey& j, const TimeTrialSession& trial,
                 const RideEvents& events, const PlayerProfile& profile, bool garage, bool routes, BudgetClass budget,
                 int w, int h, const std::string& dir, double ms) {
        using A=UiAction;
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Budget UI failed at entry "+std::to_string(entry)+
                                              " step "+std::to_string(step)+" "+j.view.page.body);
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
        auto saved=[&] { return parse_json_file(trial.save_root()+"/challenges/archive-v2.json"); };
        capture.clear();
        expect(ms<60000);
        if (entry<16) {
            switch (entry) {
            case 0:
                original=budget; opponents=profile.team_size; difficulty=profile.team_difficulty;
                key(SDL_SCANCODE_J); key(SDL_SCANCODE_Q); break;
            case 1:
                expect(events.panel && !routes && !j.open() && profile.team_size==opponents%3+1);
                opponents=profile.team_size;
                key(SDL_SCANCODE_ESCAPE); key(SDL_SCANCODE_L); key(SDL_SCANCODE_J); key(SDL_SCANCODE_Q);
                key(SDL_SCANCODE_E); key(SDL_SCANCODE_I); key(SDL_SCANCODE_F4); shot("00-team");
                break;
            case 2:
                expect(events.panel && routes && !j.open() && profile.team_size==opponents%3+1 &&
                       profile.team_difficulty==(difficulty+1)%4);
                pad(SDL_GAMEPAD_BUTTON_EAST); break;
            case 3:
                expect(routes && !events.panel);
                if (budget_step==0) {
                    expect(nav.pad_ui && budget==original);
                    key(SDL_SCANCODE_B);
                    ++budget_step;
                    return;
                }
                if (budget_step<3) {
                    expect(budget==cycle_budget_class(original,budget_step==1 ? 1:-1));
                    shot(budget_step==1?"00-race-cap-1":"00-race-cap-2");
                    if (budget_step==1) pad(SDL_GAMEPAD_BUTTON_LEFT_STICK);
                    else {
                        expect(nav.pad_ui);
                        click(nav,A::Budget,true,w,h);
                    }
                    ++budget_step;
                    return;
                }
                expect(nav.touch_ui && budget==original && profile.budget_class==original);
                key(SDL_SCANCODE_Q); key(SDL_SCANCODE_TAB); shot("00-garage"); break;
            case 4:
                expect(garage && !j.open() && !nav.pad_ui && !nav.touch_ui);
                key(SDL_SCANCODE_Q); break;
            case 5:
                expect(!garage && j.screen==Journey::Challenge && budget==original && profile.budget_class==original);
                if (!pick("garage")) return;
                break;
            case 6:
                expect(garage && nav.touch_ui); click(nav,A::Back,true,w,h); break;
            case 7:
                expect(j.screen==Journey::Challenge && j.view.page.rows.at(j.view.focus).id=="garage");
                key(SDL_SCANCODE_ESCAPE); break;
            case 8:
                expect(routes && !j.open()); key(SDL_SCANCODE_ESCAPE); key(SDL_SCANCODE_TAB); key(SDL_SCANCODE_Q); break;
            case 9:
                expect(garage && budget!=original); key(SDL_SCANCODE_E); key(SDL_SCANCODE_ESCAPE); break;
            case 10: key(SDL_SCANCODE_ESCAPE);break;
            case 11: click(nav,A::Community,true,w,h);shot("00-versus");break;
            case 12: click(nav,A::Challenges,true,w,h);break;
            case 13:
                expect(j.screen==Journey::Challenge && j.view.page.title=="友人对战");
                pad(SDL_GAMEPAD_BUTTON_EAST);break;
            case 14:
                expect(nav.root && nav.section==SettingsPage::Community);
                pad(SDL_GAMEPAD_BUTTON_EAST);break;
            case 15: expect(nav.root); key(SDL_SCANCODE_ESCAPE);break;
            }
            ++entry;
            return;
        }
        switch (step) {
        case 0: expect(budget==original && !garage && !routes); key(SDL_SCANCODE_Q); shot("01-budget"); break;
        case 1: if (!pick("route")) return; shot("01-route"); step=10; return;
        case 10:
            expect(routes && !j.open());
            key(SDL_SCANCODE_UP); key(SDL_SCANCODE_ESCAPE); break;
        case 11:
            expect(j.screen==Journey::Challenge && j.view.page.rows.at(j.view.focus).id=="route");
            if(!pick("route")) return;
            break;
        case 12:
            expect(routes);
            click(nav,A::Select,true,w,h);
            break;
        case 13: case 14:
            if(!pick("limit")) return;
            shot(step==13?"01-700":"01-open");
            break;
        case 15:
            if(!pick("issue")) return;
            shot("02-created");
            break;
        case 16:
            if(!pick("review:export")) return;
            shot("02-review");
            break;
        case 17:
            if(!pick("save-document")) return;
            break;
        case 18:
            expect(parse_json_file(trial.save_root()+"/exchange/FORZERO-BudgetChallenge.json").at("challengeId").as_string()
                   ==saved().at("selectedId").as_string());
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 19:
            if(!pick("open-document")) return;
            break;
        case 20:
            expect(j.view.page.body.find("已核对")!=std::string::npos &&
                   saved().at("entries").as_array().size()==1);
            step=2;
            return;
        case 2:
            if (!pick("begin")) return;
            challenge_id=saved().at("selectedId").as_string();
            shot("03-start");
            break;
        case 3:
            expect(j.budget.active() && trial.isolated() && !trial.team() && trial.phase()==TrialPhase::Countdown);
            expect(trial.active_budget()==BudgetClass::Open && profile.budget_class==original);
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
            expect(row.at("schemaVersion").as_number()==2 &&
                   row.at("snapshot").at("rulesRevision").as_string()=="forzero-2-competition-v1" &&
                   row.at("snapshot").at("gameVersion").as_string()=="FORZERO 2");
            expect(row.at("snapshot").at("challengeId").as_string()==challenge_id);
            expect(row.at("snapshot").at("budgetLimit").as_string()=="open");
            expect(row.at("timeMs").as_number()==trial.last_record()->time_ms &&
                   row.at("splitsMs").as_array().size()==trial.active_route().gates.size());
            shot("05-result");
            break;
        }
        case 6: click(nav,A::Retry,true,w,h); break;
        case 7:
            expect(j.budget.active() && trial.isolated() && trial.active_budget()==BudgetClass::Open && trial.phase()==TrialPhase::Countdown &&
                   trial.active_route().route_code==route_code && saved().at("selectedId").as_string()==challenge_id);
            key(SDL_SCANCODE_W,true);
            step=21;
            return;
        case 21:
            if (trial.elapsed_ms()<2500) return;
            key(SDL_SCANCODE_LSHIFT,true);
            break;
        case 22:
            if (trial.phase()!=TrialPhase::Finished) return;
            expect(saved().at("entries").as_array().at(0).at("results").as_array().size()==2);
            click(nav,A::Leave,true,w,h);
            break;
        case 23:
            expect(trial.phase()==TrialPhase::FreeRide);
            key(SDL_SCANCODE_Q);
            break;
        case 24:
            if (!pick("rank:1")) return;
            break;
        case 25:
            expect(j.view.page.title=="逐门对照" && j.view.page.rows.size()==3 &&
                   j.view.page.rows[1].detail.starts_with("累计"));
            shot("06-splits");
            break;
        case 26:
            if (!pick("split:1")) return;
            break;
        case 27:
            expect(j.view.page.rows[1].detail.find("本段  我 ")!=std::string::npos);
            shot("07-segment");
            break;
        case 28: key(SDL_SCANCODE_ESCAPE);break;
        case 29:
            expect(j.screen==Journey::Challenge && j.view.page.title=="友人对战" &&
                   saved().at("selectedId").as_string()==challenge_id);
            passed=true;
            std::cout<<"[PASS] SDL budget challenge created, raced twice, ranked separately and compared by gate\n";
            break;
        }
        ++step;
    }
};
} // namespace forzero
