#pragma once

#include "app/journey.hpp"
#include "app/verify_ride_ui.hpp"
#include <iostream>

namespace forzero {

// Uses the staged Bedford course twice so the previous best has a known map revision.
struct PlaybackCheck : RideUiCheck {
    int step=0;
    double paused=0, finish=0;
    void advance(const RideNavigation& nav,const Journey& j,const TimeTrialSession& trial,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        using P=PlaybackCommand;
        const auto& player=j.playback;
        auto check=[&](bool ok) {
            if (!ok) throw std::runtime_error("Playback UI failed at step "+std::to_string(step)+
                " phase "+std::to_string(int(trial.phase()))+" "+j.view.page.body);
        };
        auto shot=[&](std::string name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(name+".bmp")).string();
        };
        auto pick=[&](const std::string& id) {
            check(j.screen==Journey::PlaybackMenu);
            const auto& rows=j.view.page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[&](const auto& row){return row.id==id;});
            check(it!=rows.end() && it->enabled);
            int n=int(it-rows.begin());
            if (j.view.sheets.at(n)!=j.view.sheet) {
                click(nav,A::JourneyTurn,true,w,h,j.view.sheets.at(n)>j.view.sheet?1:-1);
                return false;
            }
            click(nav,A::JourneyPick,true,w,h,n);
            return true;
        };
        auto tap=[&](P p){ click(nav,A::PlaybackCommand,true,w,h,int(p)); };
        capture.clear();
        check(ms<75000);
        switch(step) {
        case 0: key(SDL_SCANCODE_L); break;
        case 1: key(SDL_SCANCODE_RETURN); break;
        case 2: case 13:
            check(trial.phase()==TrialPhase::Countdown && trial.active_route().id=="team-bedford");
            key(SDL_SCANCODE_W,true);
            if (step==2) key(SDL_SCANCODE_LSHIFT,true);
            break;
        case 3: case 14:
            if (trial.phase()!=TrialPhase::Finished) return;
            check(trial.pb_record() && trial.last_record());
            finish=trial.last_finish_ms();
            if (step==3) key(SDL_SCANCODE_F2);
            else click(nav,A::Playback,true,w,h);
            shot(step==3?"01-menu":"05-comparison");
            break;
        case 4: if (!pick("clip")) return; break;
        case 5:
            check(player.active() && player.playing() && player.roadside() && player.duration_ms()<=8000.01);
            if (player.time_ms()<350) return;
            tap(P::Toggle);
            shot("02-roadside");
            break;
        case 6:
            check(!player.playing());
            paused=player.time_ms();
            tap(P::Rate);
            break;
        case 7:
            check(player.time_ms()==paused && player.rate()==2);
            click(nav,A::PlaybackSeek,true,w,h);
            shot("03-seek");
            break;
        case 8:
            check(!player.playing() && std::abs(player.time_ms()/player.duration_ms()-.5)<.015);
            tap(P::Camera);
            shot("04-follow");
            break;
        case 9: check(!player.roadside()); tap(P::Exit); break;
        case 10:
            check(!player.active() && trial.last_finish_ms()==finish);
            if (j.open()) key(SDL_SCANCODE_ESCAPE);
            break;
        case 11: if (j.open()) {key(SDL_SCANCODE_ESCAPE); return;} break;
        case 12: click(nav,A::Retry,true,w,h); break;
        case 15: if (!pick("timed")) return; break;
        case 16:
            check(player.active() && player.comparing() && player.ghost() && player.gap_ms());
            tap(P::Next);
            break;
        case 17:
            check(!player.playing() && player.time_ms()==trial.last_record()->splits_ms.front());
            tap(P::Map);
            shot("06-route");
            break;
        case 18: check(player.map()); tap(P::Switch); break;
        case 19:
            check(player.switched());
            click(nav,A::PlaybackSeek,false,w,h);
            shot("07-two-riders");
            break;
        case 20:
            check(std::abs(player.time_ms()/player.duration_ms()-.5)<.015);
            check(player.gap_ms().value_or(0)>0);
            tap(P::Map);
            shot("08-chase");
            break;
        case 21: check(!player.map()); tap(P::Toggle); break;
        case 22: check(player.playing()); key(SDL_SCANCODE_ESCAPE); break;
        case 23:
            check(!player.active() && trial.last_finish_ms()==finish && trial.phase()==TrialPhase::Finished);
            click(nav,A::Leave,true,w,h);
            break;
        case 24:
            check(trial.phase()==TrialPhase::FreeRide);
            key(SDL_SCANCODE_ESCAPE);
            shot("09-pause");
            break;
        case 25: if(nav.section==SettingsPage::Root){click(nav,A::RideTools,true,w,h);return;}
            click(nav,A::Playback,true,w,h);step=40;return;
        case 40: if(!pick("share:timed"))return;break;
        case 41: if(!pick("import"))return;break;
        case 42: if(!pick("friend:0"))return;break;
        case 43:
            check(player.active() && player.comparing() && player.ghost() && trial.last_finish_ms()==finish);
            tap(P::Exit);break;
        case 44: check(!player.active());key(SDL_SCANCODE_F2);step=26;return;
        case 26: {
            check(j.screen==Journey::PlaybackMenu);
            SDL_Event e{}; e.type=SDL_EVENT_DROP_FILE;
            e.drop.data="tools/playback/friend.ghost.json";
            push(e);break;
        }
        case 27: if(!pick("friend:0"))return; break;
        case 28:
            check(player.active() && !player.comparing() && player.duration_ms()==9000.4);
            tap(P::Map);shot("10-archive");break;
        case 29: check(player.map());tap(P::Exit);break;
        case 30:
            check(!player.active() && trial.phase()==TrialPhase::FreeRide);
            key(SDL_SCANCODE_F2);
            break;
        case 31: {
            check(j.screen==Journey::PlaybackMenu);
            SDL_Event e{}; e.type=SDL_EVENT_DROP_FILE;
            e.drop.data="tools/playback/workshop.ghost.json";
            push(e);break;
        }
        case 32: if(!pick("friend:0"))return; break;
        case 33:
            check(player.active() && player.duration_ms()==18000 && player.data().title.find("反向")!=std::string::npos);
            tap(P::Next);shot("11-workshop");break;
        case 34: check(player.time_ms()==500);tap(P::Exit);break;
        case 35:
            check(!player.active() && trial.phase()==TrialPhase::FreeRide);
            passed=true;
            std::cout<<"[PASS] SDL roadside camera, pause, rate, touch and mouse seek, retry, split, map, rider switch, legacy and workshop imports\n";
            break;
        }
        ++step;
    }
};
} // namespace forzero
