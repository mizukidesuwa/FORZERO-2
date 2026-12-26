#pragma once
#include "app/verify_ride_ui.hpp"
#include "app/race_prep.hpp"
#include <iostream>

namespace forzero {
// Use the same SDL navigation and hit regions as a player. No direct changes to the session.
struct CourseCheck : RideUiCheck {
    int step = 0, selected = 0, count = 1;
    std::string id;
    bool designed = false;
    int approach = 0;
    void advance(const RideNavigation& nav, const RacePrep& prep, const std::vector<RouteLibraryEntry>& entries,
                 int cursor, bool open, const TimeTrialSession& trial, int w, int h, const std::string& dir, double ms) {
        using A = UiAction;
        auto require = [&](bool ok) {
            if (!ok) throw std::runtime_error("Course UI failed at step "+std::to_string(step));
        };
        capture.clear();
        require(ms<30000);
        auto shot=[&](std::string label) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(label+".bmp")).string();
        };
        switch (step) {
        case 0:
            key(SDL_SCANCODE_L);
            break;
        case 1:
            require(open && !entries.empty());
            for (size_t i=0; i<entries.size(); ++i) {
                const auto& r=entries[i].route;
                if (!r.official || r.id.starts_with("designed-")!=designed) continue;
                if (!selected || prep.can_repeat(r)) selected=int(i);
                if (prep.can_repeat(r)) break;
            }
            require(selected>0);
            key(SDL_SCANCODE_HOME);
            for (int i=0; i<selected; ++i) pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            shot("01-course");
            break;
        case 2: {
            require(open && cursor==selected);
            const auto& r=entries.at(cursor).route;
            const auto* course=prep.official(r);
            require(course && course->awards_medals() && !r.reversed && r.laps==1);
            count=course->loop ? 3 : 1;
            click(nav,A::Direction,true,w,h);
            break;
        }
        case 3:
            require(entries.at(cursor).route.reversed && !prep.official(entries.at(cursor).route)->awards_medals());
            if (count==3) click(nav,A::Laps,true,w,h);
            break;
        case 4:
            if (count==3) {
                require(entries.at(cursor).route.laps==2);
                pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
            }
            shot("02-direction");
            break;
        case 5:
            require(entries.at(cursor).route.laps==count);
            id=entries.at(cursor).route.id;
            click(nav,A::Garage,true,w,h);
            break;
        case 6:
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 7:
            require(open && entries.at(cursor).route.id==id);
            key(SDL_SCANCODE_RETURN);
            shot("03-countdown");
            break;
        case 8:
            require(trial.phase()==TrialPhase::Countdown && trial.active_route().id==id && trial.active_route().reversed);
            key(SDL_SCANCODE_V);
            key(SDL_SCANCODE_W,true);
            shot("03a-rider-view");
            break;
        case 9:
            if (trial.next_gate()==0) {
                if(trial.phase()==TrialPhase::Racing) {
                    if(approach==0 && trial.elapsed_ms()>=840) {
                        ++approach;
                        shot("03b-at-speed");
                    } else if(approach==1 && trial.elapsed_ms()>=1380) {
                        ++approach;
                        shot("03c-at-line");
                    }
                }
                return;
            }
            require(trial.next_gate()==1 && trial.phase()==TrialPhase::Racing);
            shot("04-first-gate");
            break;
        case 10:
            key(SDL_SCANCODE_R);
            break;
        case 11:
            require(trial.phase()==TrialPhase::Countdown && trial.active_route().id==id && trial.next_gate()==0);
            std::cout<<"[PASS] Course selection, garage, start gate and retry: "<<id<<"\n";
            passed=true;
            break;
        }
        ++step;
    }
};
} // namespace forzero
