#pragma once
#include "app/verify_ride_ui.hpp"
#include "app/journey.hpp"
#include "app/ride_events.hpp"

namespace forzero {
struct StoryCheck : RideUiCheck {
    int step=0;
    bool economy=false;
    BikeParts original;
    VehicleId vehicle{};
    double start_distance=0;
    void advance(const RideNavigation& nav,const Journey& j,const TimeTrialSession& trial,
                 int w,int h,const std::string& dir,double ms,const Rider& rider,const BikeParts& parts,
                 const RideEvents& events) {
        using A=UiAction;
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Story UI failed at "+std::to_string(step)+" "+j.view.page.body);
        };
        auto pick=[&](const std::string& id) {
            auto& rows=j.view.page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[&](auto& row){return row.id==id;});
            if(it==rows.end() || !it->enabled) {
                std::string message="Expected "+id+" at step "+std::to_string(step)+" "+j.view.page.title+" "+j.view.page.body;
                for(const auto& row:rows) message+=" ["+row.id+"]";
                throw std::runtime_error(message);
            }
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
        case 0: original=parts; vehicle=rider.vehicle; key(SDL_SCANCODE_I); break;
        case 1: if (!pick("story")) return; break;
        case 2: if (!pick("workshop")) return; break;
        case 3: if (!pick("file:0")) return; break;
        case 4:
            if (!pick("trial")) return;
            if (economy) {step=40;return;}
            shot("01-ride-club"); break;
        case 40: if(!pick("shop")) return;break;
        case 41: if(!pick("buy:bike")) return;break;
        case 42: if(!pick("equip:bike")) return;break;
        case 43: if(!pick("buy:bike:1:short")) return;break;
        case 44: if(!pick("equip:bike:1:short")) return;break;
        case 45:
            expect(parts.gears=="short" && rider.vehicle==VehicleId::Bike);
            shot("01-build");break;
        case 46: if(!pick("ledger")) return;break;
        case 47:
            expect(j.view.page.subtitle.find("260")!=std::string::npos);
            shot("02-ledger");break;
        case 48: case 49: click(nav,A::Back,true,w,h);break;
        case 50: if(!pick("debug")) return;break;
        case 51: if(!pick("debug:conditions")) return;break;
        case 52: shot("03-conditions");break;
        case 53: if(!pick("debug:")) return;break;
        case 54: if(!pick("retry:signup")) return;break;
        case 55:
            expect(!j.story.equipment() && parts==original && rider.vehicle==vehicle);
            if(!pick("resume-trial")) return;
            break;
        case 56:
            expect(parts.gears=="short");
            if(!pick("choice:join")) return;
            break;
        case 57: case 58: if(!pick("start")) return;break;
        case 59:
            if(j.story.running()) return;
            expect(j.view.page.body.find("已获得 1 项奖励")!=std::string::npos);
            if(!pick("shop")) return;
            break;
        case 60: if(!pick("ledger")) return;break;
        case 61:
            expect(j.view.page.subtitle.find("400")!=std::string::npos && j.view.page.rows.size()==5);
            shot("04-rewards");break;
        case 62: case 63: click(nav,A::Back,true,w,h);break;
        case 64:
            if(!pick("ride")) return;
            break;
        case 65: expect(!j.open());start_distance=rider.travel;key(SDL_SCANCODE_W,true);break;
        case 66:
            if(rider.travel-start_distance<1.) return;
            expect(rider.speed>0 && parts.gears=="short");
            shot("05-ride");break;
        case 67:
            if(rider.travel-start_distance<4.) return;
            shot("06-ride");break;
        case 68:
            key(SDL_SCANCODE_W);
            key(SDL_SCANCODE_M);step=80;return;
        case 80:
            expect(events.map_open && j.story.equipment() && !j.story.running());
            click(nav,A::CityMapCommand,true,w,h,CityMap::Next);
            break;
        case 81:
            expect(events.map_open && events.city.selected>=0);
            if(events.city.labels[events.city.selected].kind!=CityLabel::Landmark) {
                click(nav,A::CityMapCommand,true,w,h,CityMap::Next);
                return;
            }
            key(SDL_SCANCODE_J);
            break;
        case 82:
            expect(!events.links.open && !events.links.size() && !events.panel && !events.from_map);
            key(SDL_SCANCODE_M);break;
        case 83:
            expect(!events.map_open && !events.busy());
            key(SDL_SCANCODE_I);step=69;return;
        case 69: if(!pick("story")) return;break;
        case 70: if(!pick("workshop")) return;break;
        case 71: if(!pick("exit")) return;break;
        case 72:
            expect(!j.story.playing() && parts==original && rider.vehicle==vehicle);
            passed=true;
            std::cout<<"[PASS] story purchase, kit, ledger, isolated debug, ride and restore\n";
            break;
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
