#pragma once
#include "app/journey.hpp"
#include "app/verify_ride_ui.hpp"
#include <iostream>

namespace forzero {

// Only the initial free-ride location is staged. All subsequent transitions
// use SDL keys or the hit regions of the last frame, including pagination.
struct PhoneCheck : RideUiCheck {
    bool arcade=false;
    int step=0,app_step=0;
    std::string item;
    double meters=0,freeze=0;
    float dragged=0;
    // Open the actual home screen at every stop.
    void handset(const RideNavigation& nav,const Journey& j,const std::string& campus,bool maps,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        capture.clear();
        if(ms>35000) throw std::runtime_error("Phone travel timed out at "+campus+" step "+std::to_string(step));
        auto shot=[&](std::string name) {
            if(!dir.empty()) capture=(std::filesystem::path(dir)/(name+".bmp")).string();
        };
        switch(step) {
        case 0: key(SDL_SCANCODE_I);shot("phone-"+campus);break;
        case 1:
            if(j.screen!=Journey::Handset || !j.phone.home()) throw std::runtime_error("Phone unavailable at "+campus);
            if(++app_step==8) {passed=true;std::cout<<"[PASS] Eight map travel and handset desktops\n";return;}
            item=campus;
            key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_M);break;
        case 2: click(nav,A::Maps,true,w,h);break;
        case 3:
            if(!maps) throw std::runtime_error("Travel list did not open");
            click(nav,A::MapFocus,true,w,h,app_step);break;
        case 4:
            if(!maps || campus!=item) throw std::runtime_error("Browsing changed maps");
            shot("preview-"+std::to_string(app_step));break;
        case 5:
            if(app_step%3==0) key(SDL_SCANCODE_RETURN);
            else if(app_step%3==1) pad(SDL_GAMEPAD_BUTTON_SOUTH);
            else click(nav,A::Select,true,w,h,app_step);
            shot("load-"+std::to_string(app_step));break;
        case 6:
            if(campus==item || maps) return;
            step=0;return;
        }
        ++step;
    }
    void advance(const RideNavigation& nav,const Journey& j,const RideEvents& e,const Rider& r,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        const auto& page=j.view.page;
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Phone UI failed at step "+std::to_string(step)+" app "+std::to_string(app_step)+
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
            if(app_step<15) {
                auto focused=[&](const char* id){return j.open() && page.rows.at(j.view.focus).id==id;};
                switch(app_step++) {
                case 0: pick("ride-log");shot("03a-record");break;
                case 1: expect(nav.section==SettingsPage::RideLog); tap(A::Honors);break;
                case 2: expect(nav.section==SettingsPage::Honors); key(SDL_SCANCODE_ESCAPE);break;
                case 3: expect(nav.section==SettingsPage::RideLog); key(SDL_SCANCODE_ESCAPE);break;
                case 4: expect(focused("ride-log"));pick("honors");break;
                case 5: expect(nav.section==SettingsPage::Honors);pad(SDL_GAMEPAD_BUTTON_EAST);break;
                case 6: expect(focused("honors"));pick("explore");break;
                case 7: expect(e.map_open && e.city.exploring);key(SDL_SCANCODE_ESCAPE);break;
                case 8: expect(focused("explore"));pick("community");shot("03b-community");break;
                case 9: expect(nav.section==SettingsPage::Community);tap(A::Challenges);break;
                case 10: expect(j.screen==Journey::Challenge);key(SDL_SCANCODE_ESCAPE);break;
                case 11: expect(nav.section==SettingsPage::Community);tap(A::Friends);break;
                case 12: expect(j.screen==Journey::Room);key(SDL_SCANCODE_ESCAPE);break;
                case 13: expect(nav.section==SettingsPage::Community);key(SDL_SCANCODE_ESCAPE);break;
                case 14: expect(focused("community"));break;
                }
                return;
            }
            expect(j.screen==Journey::Handset && j.phone.home());
            if (!pick("venues")) return;
            shot("04-ledger"); break;
        case 5:
            expect(j.screen==Journey::Places && page.body.find(item)!=std::string::npos && page.rows.size()==15);
            expect(!page.phone.offer.item.empty() && page.phone.offer.item!=item && !j.offer_hidden &&
                   page.phone.receipts.size()==1 && page.phone.receipts.front().item==item);
            tap(A::HideOffer); shot("04a-dismissed"); break;
        case 6: {
            expect(j.screen==Journey::Places && j.offer_hidden && page.phone.offer.item.empty() &&
                   page.rows.size()==15 && j.venues.count("whut")==1 && !e.navigation.active());
            // The bottom row still shows its name and navigation arrow at
            // 414 x 896, even though its last 18 logical units are clipped.
            if(w==414 && h==896) {
                const auto last=nav.hit(.5f,j.view.scroll.bottom-20.f/j.view.scroll.canvas_height);
                expect(last.action==A::JourneyPick && last.index==6);
            }
            // A drag starting on a destination never navigates, even if the
            // finger initially stays within the row that was pressed.
            const auto b=std::find_if(nav.buttons.begin(),nav.buttons.end(),[&](const UiButton& b) {
                return b.action==A::JourneyPick && b.index==1;
            });
            expect(b!=nav.buttons.end() && j.view.scroll.limit>0);
            const float u=b->x+b->w/2,v=b->y+b->h/2,unit=1/j.view.scroll.canvas_height;
            stick(SDL_EVENT_FINGER_DOWN,u,v);
            stick(SDL_EVENT_FINGER_MOTION,u,v-12*unit);
            stick(SDL_EVENT_FINGER_MOTION,u,v-113*unit);
            stick(SDL_EVENT_FINGER_UP,u,v-113*unit);
            shot("04b-swiped"); break;
        }
        case 7: {
            expect(j.screen==Journey::Places && j.view.scroll.offset>95 && !e.navigation.active());
            dragged=j.view.scroll.offset;
            SDL_Event wheel{};
            wheel.type=SDL_EVENT_MOUSE_WHEEL;
            wheel.wheel.y=1;
            push(wheel); break;
        }
        case 8:
            expect(j.view.scroll.offset<dragged && j.view.scroll.offset>0 && !e.navigation.active());
            tap(A::Back); break;
        case 9: if (!pick("venues")) return; break;
        case 10:
            expect(j.screen==Journey::Places && page.phone.offer.item.empty() &&
                   page.body.find(item)!=std::string::npos && j.venues.count("whut")==1);
            tap(A::PhoneDesktop); break;
        case 11:
            expect(j.screen==Journey::Handset && j.phone.home());
            if (!pick("ride")) return;
            shot("04c-gauges"); break;
        case 12:
            expect(page.phone.app==HandsetContent::Ride);
            pad(SDL_GAMEPAD_BUTTON_EAST); break;
        case 13: if (!pick("map")) return; shot("05-map"); break;
        case 14:
            expect(!j.open() && e.map_open && j.returning);
            key(SDL_SCANCODE_Y); break;
        case 15:
            expect(!e.map_open && j.screen==Journey::Handset && j.phone.home());
            if (!pick("story")) return;
            shot("06-story"); break;
        case 16:
            expect(j.phone.story_home());
            if (!pick("start")) return;
            shot("07-morning"); break;
        case 17:
            expect(!j.open() && j.phone.active() && j.phone.unread()==2 && j.phone.target() && j.phone.minute()==476);
            tap(A::Phone); shot("07a-desktop"); break;
        case 18:
            expect(j.phone.unread()==2 && !page.phone.sender.empty() && !page.phone.preview.empty());
            pad(SDL_GAMEPAD_BUTTON_DPAD_UP); break;
        case 19:
            expect(page.rows.at(j.view.focus).id=="messages");
            key(SDL_SCANCODE_RIGHT); break;
        case 20:
            expect(page.rows.at(j.view.focus).id=="schedule");
            key(SDL_SCANCODE_LEFT); break;
        case 21:
            expect(page.rows.at(j.view.focus).id=="messages");
            pad(SDL_GAMEPAD_BUTTON_SOUTH); shot("08-messages"); break;
        case 22:
            expect(page.phone.app==HandsetContent::Inbox && j.phone.unread()==2);
            tap(A::Back); break;
        case 23: tap(A::PhoneNotice); break;
        case 24:
            expect(page.phone.app==HandsetContent::Chat && page.title=="室友阿哲" && j.phone.unread()==1 &&
                   page.phone.bubbles.size()==1 && !page.phone.bubbles.front().mine);
            tap(A::Back); break;
        case 25: {
            expect(page.phone.app==HandsetContent::Inbox && j.phone.unread()==1);
            const auto b=std::find_if(nav.buttons.begin(),nav.buttons.end(),[](const auto& button) {
                return button.action==A::PhoneDesktop;
            });
            expect(b!=nav.buttons.end());
            const float u=b->x+b->w/2,v=b->y+b->h/2;
            stick(SDL_EVENT_FINGER_DOWN,u,v);
            stick(SDL_EVENT_FINGER_MOTION,u,v-.09f);
            stick(SDL_EVENT_FINGER_UP,u,v-.09f);
            break;
        }
        case 26: if (!pick("messages")) return; shot("08a-read"); break;
        case 27: if (!pick("chat:室友阿哲")) return; shot("09-message"); break;
        case 28: {
            const auto b=std::find_if(nav.buttons.begin(),nav.buttons.end(),[&](const auto& button) {
                return button.action==A::JourneyPick && page.rows.at(button.index).id=="reply:seat:ok";
            });
            expect(b!=nav.buttons.end());
            const float u=b->x+b->w/2,v=b->y+b->h/2;
            // Down and up both land inside the same short reply.
            stick(SDL_EVENT_FINGER_DOWN,u,v);
            stick(SDL_EVENT_FINGER_MOTION,u,v-12/j.view.scroll.canvas_height);
            stick(SDL_EVENT_FINGER_UP,u,v);
            break;
        }
        case 29:
            expect(page.phone.bubbles.size()==1 && page.rows.at(j.view.focus).id=="reply:seat:ok");
            pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT); break;
        case 30:
            expect(page.rows.at(j.view.focus).id=="reply:seat:no");
            key(SDL_SCANCODE_LEFT); break;
        case 31:
            expect(j.phone.unread()==1 && page.body.find("过道")!=std::string::npos &&
                   page.rows.at(j.view.focus).id=="reply:seat:ok");
            if (!pick("reply:seat:ok")) return;
            shot("10-reply"); break;
        case 32:
            expect(page.body.find("在路上了")!=std::string::npos && page.phone.bubbles.size()==3 &&
                   page.phone.bubbles[1].mine && !page.phone.bubbles[2].mine);
            tap(A::Back); break;
        case 33: tap(A::Back); break;
        case 34: if (!pick("schedule")) return; shot("11-schedule"); break;
        case 35:
            expect(page.body.find("高等数学")!=std::string::npos);
            if (!pick("place:lesson")) return;
            shot("12-lesson"); break;
        case 36:
            expect(j.phone.preview() && page.title=="鉴湖主楼");
            if (!pick("trip:lesson")) return;
            break;
        case 37:
            expect(!j.open() && j.phone.target());
            key(SDL_SCANCODE_W,true);
            meters=r.travel;
            break;
        case 38:
            if (r.travel<meters+2) return;
            key(SDL_SCANCODE_W);
            key(SDL_SCANCODE_I); break;
        case 39: if (!pick("story")) return; break;
        case 40: if (!pick("exit")) return; break;
        case 41: {
            expect(!j.phone.active() && !j.open());
            Phone saved;
            expect(saved.load(j.phone_file));
            saved.open(true);
            saved.page("whut",0,0);
            expect(saved.select("start")=="start" && saved.unread()==1 && saved.target() && saved.spending_total()==0);
            key(SDL_SCANCODE_I); break;
        }
        case 42: if (!pick("story")) return; shot("13-resume"); break;
        case 43: if (!pick("start")) return; shot("14-riding"); break;
        case 44:
            expect(!j.open() && j.phone.active() && j.phone.unread()==1 && j.phone.target() && j.venues.count("whut")==1);
            key(SDL_SCANCODE_I); break;
        case 45: if(!pick("schedule"))return; break;
        // Advance through the actual schedule and accept a meeting, then abandon
        // navigation. Neither the reply nor a changed destination proves attendance.
        case 46:
            if (!j.open()) { key(SDL_SCANCODE_I); return; }
            if (j.phone.home()) { pick("schedule"); return; }
            if (j.phone.minute()<720) {
                if (page.title=="确认安排") pick("yes");
                else pick("trip:rest");
                return;
            }
            if (!pick("messages")) return;
            shot("14-afternoon"); break;
        case 47: if (!pick("chat:项目群")) return; break;
        case 48: if (!pick("reply:notice:join")) return; shot("14a-invite"); break;
        case 49: expect(!j.open() && j.phone.target()); key(SDL_SCANCODE_I); break;
        case 50: if (!pick("schedule")) return; break;
        case 51: if (!pick("trip:free")) return; break;
        case 52: if (!pick("yes")) return; break;
        case 53:
            if (!j.open()) { expect(!j.phone.target()); key(SDL_SCANCODE_I); return; }
            if (!pick("schedule")) return;
            break;
        case 54: if (!pick("week")) return; shot("14b-week"); break;
        case 55:
            expect(page.title=="本周早课" && page.body.find("上午没课")!=std::string::npos);
            if (!pick("back")) return;
            break;
        case 56:
            if (!j.open()) { key(SDL_SCANCODE_I); return; }
            if (j.phone.home()) { pick("schedule"); return; }
            if (j.phone.minute()<1000) {
                if (page.title=="确认安排") pick("yes");
                else pick("trip:rest");
                return;
            }
            if (!pick("messages")) return;
            break;
        case 57: if (!pick("chat:球友大齐")) return; shot("14c-ride"); break;
        case 58: if (!pick("reply:ride-invite:go")) return; break;
        case 59: expect(!j.open() && j.phone.target()); key(SDL_SCANCODE_I); break;
        case 60:
            if (!j.open()) { key(SDL_SCANCODE_I); return; }
            if (j.phone.home()) { pick("schedule"); return; }
            if (j.phone.minute()<1045) {
                if (page.title=="确认安排") pick("yes");
                else pick("trip:rest");
                return;
            }
            if (!pick("messages")) return;
            break;
        case 61: if (!pick("chat:球友大齐")) return; shot("14d-left"); break;
        case 62:
            expect(page.body.find("我先出发")!=std::string::npos);
            if (!pick("withdraw")) return;
            shot("14e-withdraw");
            break;
        case 63:
            expect(page.body.find("别等我")!=std::string::npos && !j.phone.target());
            expect(std::any_of(page.phone.bubbles.begin(),page.phone.bubbles.end(),[](const auto& bubble) {
                return bubble.mine && bubble.text.find("别等我")!=std::string::npos;
            }));
            if (!pick("back")) return;
            break;
        case 64: tap(A::Back); break;
        case 65: tap(A::Back); break;
        case 66: expect(j.open() && j.phone.home()); break;
        case 67: if (!pick("schedule")) return; break;
        case 68: if(!pick("trip:sleep"))return; break;
        case 69: if(!pick("yes"))return; shot("15-recap"); break;
        case 70:
            expect(j.phone.minute()==1380 && page.body.find("没去成")!=std::string::npos &&
                   page.body.find("开了周会")==std::string::npos && page.body.find("答应了大齐")==std::string::npos);
            if(!pick("resume"))return;
            break;
        case 71: expect(!j.open() && j.phone.minute()==1380); key(SDL_SCANCODE_I); shot("15a-night-home"); break;
        case 72: if(!pick("schedule"))return; shot("16-night"); break;
        case 73: if(!pick("trip:sleep"))return; break;
        case 74: if(!pick("next"))return; break;
        case 75: expect(!j.open() && j.phone.minute()<480); key(SDL_SCANCODE_I); break;
        case 76: if(!pick("schedule"))return; shot("17-tomorrow"); break;
        case 77: {
            Phone reloaded;
            expect(reloaded.load(j.phone_file));
            reloaded.open(true);
            reloaded.page("whut",0,0);
            expect(reloaded.select("start")=="start" && reloaded.minute()==j.phone.minute());
            reloaded.open();
            expect(reloaded.page("whut",0,0).subtitle==page.subtitle && reloaded.spending_total()==0);
            passed=true;
            std::cout<<"[PASS] SDL phone, dismiss, swipe, wheel, dashboard, notification, speech sides, recap, same-night ride, next day restore, venues, ledger, map return, WHUT Day, reply, schedule, ride and saved journal\n";
            break;
        }
        }
        ++step;
    }
};
} // namespace forzero
