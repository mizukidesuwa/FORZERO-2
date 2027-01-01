#pragma once
#include "app/garage.hpp"
#include "world/map_library.hpp"
#include "app/journey.hpp"
#include "app/verify_ride_ui.hpp"
#include <fstream>
#include <iostream>

namespace forzero {

// Two independent game processes. Only the verification clipboard and completion
// acknowledgement use files. Joining, riding and all results use the game socket.
struct FriendsCheck : RideUiCheck {
    bool host=false,shared_map=false,speed=false,cruise=false;
    std::string clipboard,original_route;
    int step=-4, drawn_budget=0, stopped_tick=0;
    int last_step=-5;
    double stalled_at=0;
    bool saw_peer=false,chase=false,district=false,custom=false,saw_loading=false,saw_outage=false;
    void advance(const RideNavigation& nav,Journey& j,const TimeTrialSession& trial,
                 const MapWorldQuery& world,const MapLibrary& library,bool paused,int ticks,int w,int h,const std::string& dir,double ms,
                 const TrafficSystem& traffic) {
        using A=UiAction;
        auto& room=j.friends;
        const auto role=std::string(host?"host":"guest");
        const auto base=std::filesystem::path(dir);
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Friends "+role+" step "+std::to_string(step)+
                " trial "+std::to_string(int(trial.phase()))+" gate "+std::to_string(trial.next_gate())+
                " "+room.hud()+" "+j.view.page.title+" "+j.view.page.body);
        };
        auto shot=[&](const std::string& file) { capture=(base/(role+"-"+file+".bmp")).string(); };
        auto pick=[&](const std::string& id) {
            expect(j.screen==Journey::Room || j.screen==Journey::Skins || j.screen==Journey::PlaybackMenu);
            const auto& rows=j.view.page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[&](auto& row){return row.id==id;});
            const bool confirm=id=="leave" && it==rows.end();
            if(confirm) it=std::find_if(rows.begin(),rows.end(),[](auto& row){return row.id=="ask-leave";});
            if (it==rows.end() || !it->enabled) return false;
            if (nav.buttons.empty() || rows.size()!=j.view.sheets.size()) return false;
            int index=int(it-rows.begin());
            if (j.view.sheets.at(index)!=j.view.sheet) {
                click(nav,A::JourneyTurn,true,w,h,j.view.sheets.at(index)>j.view.sheet?1:-1);
                return false;
            }
            click(nav,A::JourneyPick,true,w,h,index);
            if(confirm) shot("10-leave-confirm");
            return !confirm;
        };
        auto read=[&](const char* name) {
            std::ifstream input(base/name);
            std::string line;
            std::getline(input,line);
            return line;
        };
        auto write=[&](const char* name) {
            std::ofstream output(base/name);
            output<<clipboard<<'\n';
            expect(bool(output));
        };
        capture.clear();
        expect(!dir.empty() && ms<120000);
        if(last_step!=step) {last_step=step;stalled_at=ms;}
        else if(ms-stalled_at>8000) {
            std::cerr<<"[Friends check] "<<role<<" step="<<step<<" buttons="<<nav.buttons.size()
                     <<" rows="<<j.view.page.rows.size()<<" sheets="<<j.view.sheets.size()
                     <<" sheet="<<j.view.sheet<<" clipboardBytes="<<clipboard.size()<<" loading="<<room.loading_map()
                     <<" page="<<j.view.page.title<<"\n";
            shot("waiting-"+std::to_string(step));
            stalled_at=ms+60000;
        }
        if (room.loading_map()) {
            saw_loading=true;
            return;
        }
        switch (step) {
        case -4: {
            cruise=read("scenario.txt")=="cruise";
            district=read("scenario.txt")=="district";
            chase=district || read("scenario.txt")=="chase";
            speed=read("scenario.txt")=="speed" || read("scenario.txt")=="speed-map";
            shared_map=read("scenario.txt")=="map" || read("scenario.txt")=="speed-map";
            custom=speed || shared_map || read("scenario.txt")=="custom";
            if (host) { step=0; return; }
            SDL_Event event{};
            event.type=SDL_EVENT_KEY_DOWN;
            event.key.scancode=SDL_SCANCODE_K;
            event.key.mod=SDL_KMOD_SHIFT;
            push(event);
            event.type=SDL_EVENT_KEY_UP;
            push(event);
            break;
        }
        case -3: if (!pick("example")) return; break;
        case -2: if (!pick("apply")) return; break;
        case -1:
            expect(j.skins.active() && j.skins.active()->id=="sunset");
            click(nav,A::JourneyClose,true,w,h);
            break;
        case 0:
            key(SDL_SCANCODE_F4);
            shot("01-menu");
            break;
        case 1:
            if (!host) {
                clipboard=read("invite.txt");
                if (!clipboard.starts_with(speed?"FZ2-C4 127.0.0.1:":"FZ2-4 127.0.0.1:") || clipboard.find('#')+9!=clipboard.size()) return;
            }
            if (!pick(host?"prepare-host":"preview-invite")) return;
            shot(host?"01-network":"01-preview");
            step=80;
            return;
        case 80:
            expect(!room.active());
            if(host && !pick("net:127.0.0.1")) return;
            break;
        case 81:
            expect(!room.active());
            if (!pick(host?"host":"join")) return;
            if(!host){step=2;return;}
            shot("01-created");
            break;
        case 82:
            expect(room.active() && room.can_pick_route());
            original_route=room.selected_route();
            if(!pick("route")) return;
            shot("01-choose");
            break;
        case 83:
            key(SDL_SCANCODE_DOWN);
            break;
        case 84:
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 85:
            expect(room.selected_route()==original_route && j.screen==Journey::Room);
            if(!pick("route")) return;
            break;
        case 86:
            key(SDL_SCANCODE_LEFT);
            break;
        case 87:
            click(nav,A::Select,true,w,h);
            break;
        case 88:
            expect(room.selected_route()!=original_route && j.screen==Journey::Room);
            if(!pick("route")) return;
            break;
        case 89:
            key(SDL_SCANCODE_LEFT);
            break;
        case 90:
            click(nav,A::Select,true,w,h);
            break;
        case 91:
            expect(room.selected_route()==original_route && j.screen==Journey::Room);
            if(!pick("ask-leave")) return;
            break;
        case 92:
            expect(room.active() && !j.view.page.rows.empty() && j.view.page.rows.front().id=="back");
            key(SDL_SCANCODE_RETURN);
            step=2;
            return;
        case 70:
            if(!pick("map:cycle-crossing@1")) {shot("01-map");return;}
            break;
        case 71:
            if(world.campus()!="cycle-crossing") return;
            expect(room.active() && saw_loading && library.maps().size()==1);
            step=2;
            return;
        case 2:
            expect(room.active());
            if(cruise) {
                if(host && !pick("copy")) return;
                step=100;
                return;
            }
            if(shared_map && host && !world.preview()) {
                if(pick("maps")) step=70;
                return;
            }
            if (host && chase && j.view.page.subtitle.find(district?"街区捉人":"多人捉人")==std::string::npos) {
                pick("format");
                return;
            }
            if (host && custom) clipboard="371-419";
            if (host && speed && !room.invite().starts_with("FZ2-C4 ")) {
                pick("speed");
                return;
            }
            if (host && !chase && !pick(custom?"custom":"random")) return;
            break;
        case 100:
            if(!pick("cruise")) return;
            if(host) write("invite.txt");
            break;
        case 101:
            if(room.poses().empty()) return;
            stopped_tick=ticks;
            break;
        case 102:
            if(ticks-stopped_tick<120) return;
            std::cout<<"[Cruise] "<<role<<" density="<<traffic.density()<<" actors="<<traffic.actors().size()<<std::endl;
            expect(traffic.density()==3 && !traffic.actors().empty());
            {
                std::ofstream layout(base/(role+"-routes.txt"));
                layout.precision(17);
                for (auto& a:traffic.actors()) {
                    layout<<a.kind<<' '<<a.start<<' '<<a.direction<<' '<<a.speed<<' '<<a.offset<<' '<<a.work_site;
                    if(a.path) for(const auto& p:a.path->rows) layout<<' '<<p.point.x<<' '<<p.point.z;
                    layout<<'\n';
                }
                expect(bool(layout));
            }
            shot("cruise");
            if (!host) key(SDL_SCANCODE_F4);
            break;
        case 103:
            if(host) {
                if(read("resumed.txt")!="ok") return;
                key(SDL_SCANCODE_F4);
                step=107;
                return;
            }
            if(room.poses().empty() || !pick("meet")) return;
            break;
        case 104:
            expect(!j.open() && traffic.density()==3);
            room.reconnect();
            break;
        case 105:
            if(room.reconnecting()) {saw_outage=true;return;}
            if(!saw_outage || room.poses().empty()) return;
            stopped_tick=ticks;
            break;
        case 106:
            if(ticks-stopped_tick<60) return;
            expect(traffic.density()==3 && !traffic.actors().empty());
            shot("resumed");
            clipboard="ok";
            write("resumed.txt");
            break;
        case 107:
            if(host && !pick("traffic")) return;
            break;
        case 108:
            expect(room.active());
            if(traffic.density()!=0 || !traffic.actors().empty()) return;
            if(!host) write("stopped.txt");
            if(host && read("stopped.txt")!="ok") return;
            break;
        case 109:
            passed=true;
            std::cout<<"[PASS] "<<role<<" shared traffic, meet, reconnect and off\n";
            break;
        case 3:
            expect(room.active());
            if (host && !custom && !chase) {
                if (!pick("cruise")) return;
                step=60;
                return;
            }
            if (host && !pick("copy")) return;
            break;
        case 60: {
            expect(!j.open() && room.active() && !paused);
            SDL_Event lost{};
            lost.type=SDL_EVENT_WINDOW_FOCUS_LOST;
            push(lost);
            shot("cruise-paused");
            break;
        }
        case 61:
            expect(paused && !j.open() && room.active());
            stopped_tick=ticks;
            key(SDL_SCANCODE_P);
            break;
        case 62:
            expect(!paused && room.active() && !j.open());
            if (ticks==stopped_tick) return;
            key(SDL_SCANCODE_P);
            shot("cruise-resumed");
            break;
        case 63:
            expect(!paused && room.active());
            key(SDL_SCANCODE_F4);
            break;
        case 64:
            if (!pick("copy")) return;
            step=4;
            return;
        case 4:
            expect(room.active());
            if (host) {
                expect(clipboard==room.invite() && clipboard.starts_with(speed?"FZ2-C4 127.0.0.1:":"FZ2-4 127.0.0.1:"));
                write("invite.txt");
            }
            if (!pick("ready")) return;
            if(shared_map) {
                auto mounted=installed_map(world.campus(),world.map_revision());
                expect(mounted && mounted->temporary!=host && world.campus()=="cycle-crossing" &&
                       library.maps().size()==size_t(host));
            }
            if (!host && read("cross-map.txt")=="whut") expect(saw_loading);
            shot("02-ready");
            break;
        case 5:
            expect(room.active());
            if (host && !pick("start")) return;
            break;
        case 6:
            expect(room.active());
            if (chase) break;
            if (!j.view.page.title.starts_with("限时改车")) return;
            drawn_budget=room.cap();
            if (custom) expect(drawn_budget>=371 && drawn_budget<=419);
            expect(drawn_budget>=300 && drawn_budget<=700 &&
                   j.view.page.title.find("预算 ¥"+std::to_string(drawn_budget))!=std::string::npos);
            if (!pick("garage")) return;
            step=30;
            return;
        case 30:
            expect(!j.open() && room.cap()==drawn_budget);
            click(nav,A::GarageCommand,true,w,h,GarageState::asm_bike_focus+1);
            break;
        case 31:
            click(nav,A::GarageCommand,true,w,h,GarageState::asm_cycle_next+1);
            shot("02-room-garage");
            break;
        case 32:
            click(nav,A::GarageCommand,true,w,h,GarageState::asm_undo);
            key(SDL_SCANCODE_F4);
            shot("02-tuning");
            break;
        case 33:
            expect(j.screen==Journey::Room && room.cap()==drawn_budget &&
                   j.view.page.title.starts_with("限时改车") &&
                   j.view.page.body.find("已用 ¥0")!=std::string::npos);
            if (!pick("ready")) return;
            step=7;
            return;
        case 7:
            expect(room.active());
            if (!room.racing() || (!district && room.poses().empty())) return;
            if (speed) expect(room.speed_round() && trial.speed_result() &&
                              trial.speed_result()->attempt==room.speed_round());
            if (district) {
                expect(room.chasing() && room.locked()==host && trial.phase()==TrialPhase::Countdown &&
                       trial.isolated() && trial.active_route().route_code.starts_with("R1.bloomsbury.f."));
                shot("03-district");
                step=50;
                return;
            }
            expect(trial.phase()==TrialPhase::Countdown && trial.isolated() && !trial.team() &&
                   trial.active_route().route_code.starts_with(shared_map?"R1.cycle-crossing.f.underpass-run.forward.1":"R1.bloomsbury.n."));
            if (host) expect(room.poses().front().skin && room.poses().front().skin->id=="sunset");
            else expect(!room.poses().front().skin);
            shot("03-countdown");
            if (chase) {
                expect(room.chasing() && room.locked()==host);
                step=20;
                return;
            }
            key(SDL_SCANCODE_W,true);
            key(SDL_SCANCODE_LSHIFT,true);
            break;
        case 8:
            expect(room.active() && room.racing());
            if (trial.elapsed_ms()<1500 || room.poses().size()!=1 || room.poses().front().travel<1) return;
            if (std::abs(room.poses().front().motion.pedal)<.001) return;
            saw_peer=true;
            shot("04-race");
            if (!host && custom) {
                room.reconnect();
                step=40;
                return;
            }
            break;
        case 40:
            expect(room.active() && room.racing() && trial.phase()==TrialPhase::Racing);
            if (room.reconnecting()) { saw_outage=true; return; }
            if (room.poses().empty()) return;
            expect(saw_outage && room.seat()==1 && trial.elapsed_ms()>1500);
            std::cout<<"[guest] resumed same seat and race after socket loss\n";
            shot("04-resumed");
            step=9;
            return;
        case 9:
            expect(room.active() && saw_peer);
            if (room.racing()) return;
            expect(j.screen==Journey::Room && j.view.page.title=="比赛结束" &&
                j.view.page.body.find("退赛")==std::string::npos &&
                j.view.page.body.find("冠军")!=std::string::npos &&
                j.view.page.body.find(" 秒")!=j.view.page.body.rfind(" 秒"));
            shot("05-standings");
            if (speed) expect(j.view.page.body.find("保速达成")!=std::string::npos);
            std::cout<<"["<<role<<"] "<<j.view.page.body<<'\n';
            break;
        case 72:
            if(world.preview()) return;
            expect(!room.active() && world.campus()=="whut" && library.maps().empty() &&
                   !installed_map("cycle-crossing","1"));
            shot("06-return");
            break;
        case 73:
            write("guest-complete.txt");
            passed=true;
            std::cout<<"[PASS] guest verified temporary map, raced, reconnected and returned to whut\n";
            break;
        case 10:
            if(shared_map) {
                if(host && read("guest-complete.txt")!=clipboard) return;
                if(!pick("leave")) return;
                if(!host) {step=72;return;}
                expect(library.maps().size()==1);
                passed=true;
                std::cout<<"[PASS] host shared installed map and finished multiplayer race\n";
                break;
            }
            expect(room.rival_parts().has_value());
            key(SDL_SCANCODE_F4);
            break;
        case 11:
            key(SDL_SCANCODE_TAB);
            break;
        case 12:
            click(nav,A::GarageCommand,true,w,h,GarageState::opponent);
            shot("06-opponent");
            break;
        case 13:
            if (host) {
                if (read("guest-complete.txt")!=clipboard) return;
                key(SDL_SCANCODE_F4);
                break;
            }
            write("guest-complete.txt");
            passed=true;
            std::cout<<"[PASS] "<<role<<" joined, tuned on a shared random cap, checked remote skin, saw moving peer and finished in multiplayer standings\n";
            break;
        case 14:
            if (!pick("leave")) return;
            break;
        case 15:
            expect(!room.active());
            key(SDL_SCANCODE_F4);
            break;
        case 16:
            key(SDL_SCANCODE_F2);
            break;
        case 17:
            if (!pick("timed")) return;
            break;
        case 18:
            expect(j.playback.active() && j.playback.data().peers.size()==1);
            click(nav,A::PlaybackSeek,true,w,h);
            key(SDL_SCANCODE_TAB);
            shot("07-opponent-replay");
            break;
        case 19:
            expect(j.playback.switched() && j.playback.skin() && j.playback.skin()->id=="sunset"
                && j.playback.opponents().size()==1 && std::abs(j.playback.rider().pedal_phase)>.001);
            passed=true;
            std::cout<<"[PASS] host tuned, raced, inspected opponent parts, left the room and replayed the remote rider with skin and pedal motion\n";
            break;
        case 20:
            expect(room.chasing());
            if (trial.elapsed_ms()<500) return;
            expect(room.locked()==host);
            shot("04-chase");
            if (!host) key(SDL_SCANCODE_F4);
            else key(SDL_SCANCODE_W,true);
            break;
        case 21:
            expect(room.chasing());
            if (host) {
                if (trial.elapsed_ms()<1200) return;
                expect(room.locked());
                key(SDL_SCANCODE_W);
            } else if (!pick("cloak")) return;
            break;
        case 22:
            expect(room.chasing());
            if (host) {
                if (trial.elapsed_ms()<1600) return;
                expect(!room.poses().empty() && room.poses().front().travel<.01);
            } else {
                if (room.hud().find("静默中")==std::string::npos) return;
                expect(!room.poses().empty() && room.poses().front().travel<.01);
            }
            shot("05-cloak");
            break;
        case 23:
            expect(room.active());
            if (room.racing()) return;
            expect(j.screen==Journey::Room && j.view.page.title=="本轮成绩" &&
                   j.view.page.body.find("1 胜  3 分")!=std::string::npos &&
                   j.view.page.body.find("全部抓获")!=std::string::npos &&
                   j.view.page.body.find("被抓")!=std::string::npos);
            shot("06-caught");
            std::cout<<"["<<role<<"] "<<j.view.page.body<<'\n';
            break;
        case 50:
            expect(room.chasing());
            if (trial.elapsed_ms()<500) return;
            expect(room.locked()==host && (host?room.radar().empty():room.radar().size()==2));
            shot("04-district-start");
            break;
        case 51:
            expect(room.active());
            if (room.racing()) return;
            expect(j.screen==Journey::Room && j.view.page.title=="本轮成绩" &&
                   j.view.page.body.find("1 胜  1 分")!=std::string::npos &&
                   j.view.page.body.find("抓获跑者")!=std::string::npos);
            shot("05-district-done");
            std::cout<<"["<<role<<"] "<<j.view.page.body<<'\n';
            step=24;
            return;
        case 24:
            if (host && read("guest-complete.txt")!=clipboard) return;
            // Picking may need another frame to turn the page. Let the host
            // leave only once the guest has queued its own leave action.
            if (!pick("leave")) return;
            if (!host) write("guest-complete.txt");
            break;
        case 25:
            expect(!room.active());
            key(SDL_SCANCODE_F4);
            break;
        case 26: key(SDL_SCANCODE_F2); break;
        case 27:
            if (!pick(district?"district:1":"chase:1")) return;
            break;
        case 28:
            expect(j.playback.active() && j.playback.data().peers.size()==1 &&
                   j.playback.duration_ms()>=(district?4000:6000) && j.playback.duration_ms()<=(district?85000:120000));
            click(nav,A::PlaybackSeek,true,w,h);
            key(SDL_SCANCODE_TAB);
            shot("07-chase-replay");
            break;
        case 29:
            expect(j.playback.switched() && j.playback.opponents().size()==1 &&
                   j.playback.peer_name().find(host?"逃跑":"捉人")!=std::string::npos);
            passed=true;
            std::cout<<"[PASS] "<<role<<(district?" district head start, capture and replay ":" chase head start, cloak, near visibility, capture and replay ")
                     <<j.playback.duration_ms()<<" ms\n";
            break;
        }
        ++step;
    }
};
} // namespace forzero
