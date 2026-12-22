#pragma once
#include "app/verify_ride_ui.hpp"
#include "app/journey.hpp"

namespace forzero {
struct StoryCheck : RideUiCheck {
    int step=0;
    void advance(const RideNavigation& nav,const Journey& j,const TimeTrialSession& trial,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Story UI failed at "+std::to_string(step)+" "+j.view.page.body);
        };
        auto pick=[&](const std::string& id) {
            auto& rows=j.view.page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[&](auto& row){return row.id==id;});
            expect(it!=rows.end() && it->enabled);
            int i=int(it-rows.begin());
            if (j.view.sheets.at(i)!=j.view.sheet) {
                click(nav,A::JourneyTurn,true,w,h,j.view.sheets.at(i)>j.view.sheet?1:-1);
                return false;
            }
            click(nav,A::JourneyPick,true,w,h,i);
            return true;
        };
        auto shot=[&](std::string name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(name+".bmp")).string();
        };
        capture.clear();
        expect(ms<30000);
        switch(step) {
        case 0: key(SDL_SCANCODE_I); break;
        case 1: if (!pick("story")) return; break;
        case 2: if (!pick("workshop")) return; break;
        case 3: if (!pick("file:0")) return; break;
        case 4: if (!pick("trial")) return; shot("01-ride-club"); break;
        case 5:
            expect(j.view.page.format==JourneyPage::Message);
            if(!pick("schedule"))return;
            shot("01a-schedule"); step=20; return;
        case 20: if(!pick("place:breakfast"))return; shot("01b-map"); break;
        case 21: expect(!j.open() && j.returning && j.story_map && !j.story.running()); key(SDL_SCANCODE_Y); break;
        case 22: expect(j.screen==Journey::Workshop && !j.returning); click(nav,A::Back,true,w,h); break;
        case 23: if(!pick("inbox"))return; break;
        case 24: if(!pick("mail:invite"))return; shot("01c-message"); break;
        case 25: if(!pick("place"))return; shot("01d-place"); break;
        case 26: expect(!j.open() && j.returning && j.story_map); key(SDL_SCANCODE_Y); break;
        case 27: expect(j.view.page.format==JourneyPage::Message); click(nav,A::Back,true,w,h); break;
        case 28: click(nav,A::Back,true,w,h); break;
        case 29: if(!pick("next"))return; shot("01e-reply"); step=6; return;
        case 6: if (!pick("choice:yes")) return; break;
        case 7: if (!pick("start")) return; shot("02-arrival"); break;
        case 8: if (!pick("start")) return; break;
        case 9:
            if (j.story.running()) return;
            expect(j.open() && j.view.page.body.find("400")!=std::string::npos);
            if (!pick("start")) return;
            shot("03-trial");
            break;
        case 10:
            expect(j.story.task()=="time-trial" && trial.isolated() && trial.active_budget()==BudgetClass::Cap400);
            key(SDL_SCANCODE_ESCAPE); break;
        case 11: click(nav,A::Leave,true,w,h); shot("04-finish"); break;
        case 12:
            expect(j.view.page.body.find("已获得 1 项奖励")!=std::string::npos && !j.prior &&
                trial.phase()==TrialPhase::FreeRide && !j.story.running());
            passed=true;
            std::cout<<"[PASS] SDL external story, choice, travel, visit, capped trial, cancellation and chapter reward\n";
            break;
        }
        ++step;
    }
};
}
