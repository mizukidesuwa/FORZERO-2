#pragma once
#include "app/journey.hpp"
#include "app/verify_ride_ui.hpp"
#include <iostream>

namespace forzero {

// Only the initial free-ride location is staged. All subsequent transitions
// use SDL keys or the hit regions of the last frame, including pagination.
struct PhoneCheck : RideUiCheck {
    bool arcade=false;
    int step=0;
    std::string item;
    double meters=0,freeze=0;
    void advance(const RideNavigation& nav,const Journey& j,const RideEvents& e,const Rider& r,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        const auto& page=j.view.page;
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Phone UI failed at step "+std::to_string(step)+
                " "+page.title+" "+page.body);
        };
        auto shot=[&](const std::string& name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(name+".bmp")).string();
        };
        auto tap=[&](A action,int index=-1) { click(nav,action,true,w,h,index); };
        auto pick=[&](std::string_view id) {
            const auto& rows=page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[&](const auto& row){return row.id==id;});
            expect(it!=rows.end() && it->enabled);
            int i=int(it-rows.begin());
            if (j.view.sheets.at(i)!=j.view.sheet) {
                tap(A::JourneyTurn,j.view.sheets.at(i)>j.view.sheet?1:-1);
                return false;
            }
            tap(A::JourneyPick,i);
            return true;
        };
        capture.clear();
        if (arcade) {
            expect(ms<65000);
            const auto t=j.venues.arcade_time();
            const auto count=j.venues.count("whut");
            switch(step) {
            case 0: key(SDL_SCANCODE_E); shot("01-opening"); break;
            case 1:
                expect(j.screen==Journey::Shop && j.venues.id()=="dila-dx" && !j.venues.arcade_replay());
                if(t<3.27)return;
                pick("pause"); freeze=t; shot("02-pause"); break;
            case 2: expect(t==freeze && count==0); break;
            case 3: expect(t==freeze); pick("pause"); break;
            case 4: if(t<6.44)return; shot("03-overhead"); break;
            case 5: if(t<11.18)return; shot("04-reverse"); break;
            case 6: if(t<14.2)return; expect(!page.body.empty()); shot("05-miss"); break;
            case 7: if(t<17.7)return; expect(page.body.find("7 ")!=std::string::npos); shot("06-phone"); break;
            case 8: if(t<20.5)return; shot("07-exit"); break;
            case 9:
                if(j.open())return;
                expect(count==1);
                key(SDL_SCANCODE_E); shot("08-replay"); break;
            case 10: expect(j.venues.arcade_replay()); pick("leave"); break;
            case 11: expect(!j.open() && count==1); key(SDL_SCANCODE_E); break;
            case 12:
                expect(j.venues.arcade_replay());
                if(t<2.5)return;
                shot("09-encore"); break;
            case 13: pick("skip"); break;
            case 14: expect(!j.open() && count==2); key(SDL_SCANCODE_I); break;
            case 15: if(!pick("venues"))return; shot("10-ledger"); break;
            case 16:
                expect(count==2 && page.subtitle.find("8")!=std::string::npos);
                passed=true;
                std::cout<<"[PASS] SDL arcade, both cuts, pause, miss, dorm chat, cancellation and two purchases\n";
            }
            ++step;
            return;
        }
        expect(ms<45000);
        switch (step) {
        case 0:
            expect(!e.bus.active() && e.bus.nearby(r.position)<0 && !j.phone.active());
            key(SDL_SCANCODE_E); shot("01-venue"); break;
        case 1:
            expect(j.screen==Journey::Shop && !page.rows.empty() && j.venues.count("whut")==0);
            item=page.rows.front().title;
            if (!pick(page.rows.front().id)) return;
            shot("02-purchase"); break;
        case 2:
            expect(j.venues.count("whut")==1);
            if (!pick("leave")) return;
            break;
        case 3: expect(!j.open()); key(SDL_SCANCODE_I); shot("03-phone"); break;
        case 4:
            expect(j.screen==Journey::Handset && j.phone.home());
            if (!pick("venues")) return;
            shot("04-ledger"); break;
        case 5:
            expect(j.screen==Journey::Places && page.body.find(item)!=std::string::npos && page.rows.size()==15);
            tap(A::Back); break;
        case 6: if (!pick("map")) return; shot("05-map"); break;
        case 7:
            expect(!j.open() && e.map_open && j.returning);
            key(SDL_SCANCODE_Y); break;
        case 8:
            expect(!e.map_open && j.screen==Journey::Handset && j.phone.home());
            if (!pick("story")) return;
            shot("06-story"); break;
        case 9:
            expect(j.phone.story_home());
            if (!pick("start")) return;
            shot("07-morning"); break;
        case 10:
            expect(!j.open() && j.phone.active() && j.phone.unread()==2 && j.phone.target() && j.phone.minute()==476);
            tap(A::Phone); break;
        case 11: if (!pick("messages")) return; shot("08-messages"); break;
        case 12: if (!pick("chat:室友阿哲")) return; shot("09-message"); break;
        case 13:
            expect(j.phone.unread()==1 && page.body.find("过道")!=std::string::npos);
            if (!pick("reply:seat:ok")) return;
            shot("10-reply"); break;
        case 14:
            expect(page.body.find("在路上了")!=std::string::npos);
            tap(A::Back); break;
        case 15: tap(A::Back); break;
        case 16: if (!pick("schedule")) return; shot("11-schedule"); break;
        case 17:
            expect(page.body.find("高等数学")!=std::string::npos);
            if (!pick("place:lesson")) return;
            shot("12-lesson"); break;
        case 18:
            expect(j.phone.preview() && page.title=="鉴湖主楼");
            if (!pick("trip:lesson")) return;
            break;
        case 19:
            expect(!j.open() && j.phone.target());
            key(SDL_SCANCODE_W,true);
            meters=r.travel;
            break;
        case 20:
            if (r.travel<meters+2) return;
            key(SDL_SCANCODE_W);
            key(SDL_SCANCODE_I); break;
        case 21: if (!pick("story")) return; break;
        case 22: if (!pick("exit")) return; break;
        case 23: {
            expect(!j.phone.active() && !j.open());
            Phone saved;
            expect(saved.load(j.phone_file));
            saved.open(true);
            saved.page("whut",0,0);
            expect(saved.select("start")=="start" && saved.unread()==1 && saved.target() && saved.ledger()->purchases.empty());
            key(SDL_SCANCODE_I); break;
        }
        case 24: if (!pick("story")) return; shot("13-resume"); break;
        case 25: if (!pick("start")) return; shot("14-riding"); break;
        case 26:
            expect(!j.open() && j.phone.active() && j.phone.unread()==1 && j.phone.target() && j.venues.count("whut")==1);
            key(SDL_SCANCODE_I); break;
        case 27: if(!pick("schedule"))return; break;
        case 28: if(!pick("trip:sleep"))return; break;
        case 29: if(!pick("yes"))return; shot("15-recap"); break;
        case 30: expect(j.phone.minute()==1380); if(!pick("resume"))return; break;
        case 31: expect(!j.open() && j.phone.minute()==1380); key(SDL_SCANCODE_I); break;
        case 32: if(!pick("schedule"))return; shot("16-night"); break;
        case 33: if(!pick("trip:sleep"))return; break;
        case 34: if(!pick("next"))return; break;
        case 35: expect(!j.open() && j.phone.minute()<480); key(SDL_SCANCODE_I); break;
        case 36: if(!pick("schedule"))return; shot("17-tomorrow"); break;
        case 37: {
            Phone reloaded;
            expect(reloaded.load(j.phone_file));
            reloaded.open(true);
            reloaded.page("whut",0,0);
            expect(reloaded.select("start")=="start" && reloaded.minute()==j.phone.minute());
            reloaded.open();
            expect(reloaded.page("whut",0,0).subtitle==page.subtitle && reloaded.ledger()->purchases.empty());
            passed=true;
            std::cout<<"[PASS] SDL phone, recap, same-night ride, next day restore, venues, ledger, map return, WHUT Day, reply, schedule, ride and saved journal\n";
            break;
        }
        }
        ++step;
    }
};
} // namespace forzero
