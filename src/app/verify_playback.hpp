#pragma once

#include "app/journey.hpp"
#include "race/route_store.hpp"
#include "app/verify_ride_ui.hpp"
#include "app/verify_traffic_race.hpp"
#include "core/path_utf8.hpp"
#include <algorithm>
#include <iostream>

namespace forzero {

// Uses the staged Bedford course twice so the previous best has a known map revision.
struct PlaybackCheck : RideUiCheck {
    int step=0;
    bool steering=false;
    float press_x=0,press_y=0;
    double paused=0, finish=0, recording_start=0;
    std::string drop_path;
    int drill=0;
    std::uint32_t seed=0;
    std::uint64_t attempt=0;
    std::vector<double> grid,splits;
    std::filesystem::file_time_type recorded;
    void advance(const RideNavigation& nav,const Journey& j,const TimeTrialSession& trial,
                 const PracticeSession& practice,const TrafficSystem& traffic,bool editing,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        using P=PlaybackCommand;
        const auto& player=j.playback;
        auto check=[&](bool ok) {
            if (!ok) throw std::runtime_error("Playback UI failed at step "+std::to_string(step)+
                " drill "+std::to_string(drill)+" phase "+std::to_string(int(trial.phase()))+" "+j.view.page.body);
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
            if(step==2) {
                grid=TrafficRaceCheck::grid(traffic);
                seed=trial.traffic_nonce();
                attempt=trial.attempt_serial();
            } else check(grid==TrafficRaceCheck::grid(traffic) && seed==trial.traffic_nonce() &&
                         trial.attempt_serial()==attempt+1 && !practice.history_ticks());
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
        case 4: {
            // Drop the first run before retrying. Only the second run has a PB
            // comparison, so a failed menu import cannot reuse this recording.
            check(j.screen==Journey::PlaybackMenu);
            if (drop_path.empty()) {
                drop_path=path_utf8(player.share_path("timed"));
                check(!drop_path.empty());
                auto e=input_event();
                e.type=SDL_EVENT_DROP_FILE;
                e.drop.data=drop_path.c_str();
                push(e);
                return;
            }
            const auto& rows=j.view.page.rows;
            check(std::any_of(rows.begin(),rows.end(),[](const auto& row){return row.id=="friend:0" && row.enabled;}));
            if (!pick("friend:0")) return;
            break;
        }
        case 5:
            check(player.active() && player.playing() && !player.roadside() && std::abs(player.duration_ms()-finish)<.01);
            if (player.time_ms()<350) return;
            tap(P::Toggle);
            shot("02-follow");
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
            shot("04-roadside");
            break;
        case 9: check(player.roadside()); tap(P::Exit); break;
        case 10:
            check(!player.active() && trial.last_finish_ms()==finish);
            if (j.open()) key(SDL_SCANCODE_ESCAPE);
            break;
        case 11: if (j.open()) {key(SDL_SCANCODE_ESCAPE); return;} break;
        case 12: {
            // Run two real takes against the recorded street. The first run,
            // its file, and the next official traffic draw must all survive.
            check(trial.last_record() && trial.last_finish_ms()==finish && trial.attempt_serial()==attempt);
            switch(drill) {
            case 0:
                splits=trial.last_record()->splits_ms;
                recorded=std::filesystem::last_write_time(player.share_path("timed"));
                pad(SDL_GAMEPAD_BUTTON_START);
                break;
            case 1:
                if(nav.root && !editing) {
                    if(nav.reveal<1) return;
                    check(nav.row==0);
                    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
                    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
                    pad(SDL_GAMEPAD_BUTTON_SOUTH);
                    shot("04a-section");
                    return;
                }
                check(editing && trial.can_practice_result());
                pad(SDL_GAMEPAD_BUTTON_SOUTH);
                break;
            case 2: case 4:
                check(trial.phase()==TrialPhase::ResultPractice);
                if(practice.phase()==PracticePhase::LeadInReplay) return;
                check(practice.phase()==PracticePhase::Active);
                key(SDL_SCANCODE_W,true);
                key(SDL_SCANCODE_LSHIFT,true);
                break;
            case 3: case 5:
                if(practice.phase()==PracticePhase::Active) {
                    check(practice.elapsed_ms()<practice.entry_section_sec()*1000+4000);
                    return;
                }
                check(practice.phase()==PracticePhase::SectionFinished && practice.stats().attempt_count==(drill-1)/2);
                if(drill==3) click(nav,A::Retry,true,w,h);
                else click(nav,A::Leave,true,w,h);
                break;
            case 6:
                check(trial.can_practice_result() && practice.phase()==PracticePhase::Off &&
                      trial.pb_record() && trial.pb_record()->splits_ms==splits && trial.last_record()->splits_ms==splits &&
                      recorded==std::filesystem::last_write_time(player.share_path("timed")));
                click(nav,A::Playback,true,w,h);
                break;
            case 7:
                check(player.active() && player.playing() && std::abs(player.duration_ms()-finish)<.01);
                tap(P::Exit);
                break;
            default:
                check(!player.active() && trial.can_practice_result());
                click(nav,A::Retry,true,w,h);
                std::cout<<"[PASS] Two section attempts preserved result, timed recording and PB\n";
                ++step;
                return;
            }
            ++drill;
            return;
        }
        case 15: check(player.active() && !j.open() && player.time_ms()<200); break;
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
        case 25:
            if(nav.section==SettingsPage::Root) {
                click(nav,A::RideTools,true,w,h);
                shot("09a-tools");
                return;
            }
            click(nav,A::Playback,true,w,h);
            shot("09b-library");
            break;
        case 26: if(!pick("share:timed"))return;break;
        case 27: if(!pick("import"))return;break;
        case 28: if(!pick("friend:0"))return;break;
        case 29:
            check(player.active() && !player.can_mark_route() && player.comparing() && player.ghost() && trial.last_finish_ms()==finish);
            tap(P::Exit);break;
        case 30:
            check(!player.active() && trial.phase()==TrialPhase::FreeRide);
            key(SDL_SCANCODE_F2);break;
        case 31:
            if (!pick("record")) return;
            recording_start=ms;
            break;
        case 32:
            check(player.manual() && !player.active());
            if (!steering) {
                key(SDL_SCANCODE_A,true);
                steering=true;
            }
            if (ms-recording_start<1000) return;
            key(SDL_SCANCODE_A);
            key(SDL_SCANCODE_F2);
            break;
        case 33:
            if (!pick("record")) return;
            break;
        case 34: {
            check(!player.manual());
            const auto& rows=j.view.page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[](const auto& row){return row.id.starts_with("ride-");});
            check(it!=rows.end() && std::filesystem::exists(player.share_path(it->id)));
            shot("10-recorded");
            if (!pick(it->id)) return;
            break;
        }
        case 35:
            check(player.active() && player.can_mark_route() && player.duration_ms()>500 && !player.comparing());
            if (player.time_ms()<450) return;
            check(std::abs(player.rider().lean)>.05);
            shot("11-lean");
            tap(P::Toggle);break;
        case 36: tap(P::Exit); break;
        case 37:
            check(!player.active());
            key(SDL_SCANCODE_F2);
            break;
        case 38: {
            check(j.screen==Journey::PlaybackMenu);
            const auto& rows=j.view.page.rows;
            auto timed=std::find_if(rows.begin(),rows.end(),[](auto& row){return row.id=="timed";});
            check(timed!=rows.end() && timed+1!=rows.end() && (timed+1)->id=="share:timed");
            check(std::any_of(rows.begin(),rows.end(),[](auto& row){return row.id=="import-legacy" && row.enabled;}));
            const auto b=std::find_if(nav.buttons.begin(),nav.buttons.end(),[&](auto& button){
                return button.action==A::JourneyPick && button.index==int(timed-rows.begin());
            });
            check(b!=nav.buttons.end());
            press_x=b->x+b->w-.006f;press_y=b->y+b->h*.5f;
            stick(SDL_EVENT_FINGER_DOWN,press_x,press_y);
            break;
        }
        case 39:
            check(nav.down.action==A::JourneyPick && !player.active());
            stick(SDL_EVENT_FINGER_MOTION,press_x,press_y+.004f);
            stick(SDL_EVENT_FINGER_UP,press_x,press_y+.004f);
            break;
        case 40:
            check(player.active() && player.playing());
            tap(P::Exit);
            break;
        case 41: key(SDL_SCANCODE_F2);break;
        case 42: click(nav,A::Back,false,w,h);break;
        case 43: check(!j.open()); key(SDL_SCANCODE_F2);break;
        case 44: click(nav,A::JourneyClose,true,w,h);break;
        case 45:
            check(!j.open() && !player.active());
            passed=true;
            std::cout<<"[PASS] SDL manual recording, result playback, roadside camera, pause, rate, touch and mouse seek, retry, split, map, rider switch, JSONL drop, export and import\n";
            break;
        }
        ++step;
    }
};

struct ReplayRouteCheck : RideUiCheck {
    int step=0;
    double start=0,rejoin_ms=0;
    Vec3 parked,before;
    std::filesystem::path file;
    std::filesystem::file_time_type recorded;
    void advance(const RideNavigation& nav,const Journey& j,const TimeTrialSession& trial,
                 const Rider& rider,bool routes,const std::vector<RouteLibraryEntry>& entries,int cursor,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        using P=PlaybackCommand;
        using R=PlaybackRouteAction;
        const auto& p=j.playback;
        const auto& draft=p.draft();
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Recording to course step "+std::to_string(step)+
                " travel="+std::to_string(rider.travel)+" marks="+std::to_string(draft.marks.size())+
                " gate="+std::to_string(trial.next_gate())+" "+draft.note);
        };
        auto pick=[&](bool recording) {
            expect(j.screen==Journey::PlaybackMenu);
            const auto& rows=j.view.page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[&](const auto& row){
                return recording?row.id=="record":row.id.starts_with("ride-");
            });
            expect(it!=rows.end() && it->enabled);
            int n=int(it-rows.begin());
            if (j.view.sheets.at(n)!=j.view.sheet) {
                click(nav,A::JourneyTurn,true,w,h,j.view.sheets.at(n)>j.view.sheet?1:-1);
                return false;
            }
            if (!recording) {
                file=p.share_path(it->id);
                recorded=std::filesystem::last_write_time(file);
            }
            click(nav,A::JourneyPick,true,w,h,n);
            return true;
        };
        auto tap=[&](P command){click(nav,A::PlaybackCommand,true,w,h,int(command));};
        auto edit=[&](R action){click(nav,A::PlaybackRoute,true,w,h,int(action));};
        auto scrub=[&](float fraction) {
            const auto bar=std::find_if(nav.buttons.begin(),nav.buttons.end(),[](auto& b){return b.action==A::PlaybackSeek;});
            expect(bar!=nav.buttons.end());
            const auto x=bar->x+bar->w*fraction,y=bar->y+bar->h*.5f;
            stick(SDL_EVENT_FINGER_DOWN,x,y);
            stick(SDL_EVENT_FINGER_UP,x,y);
        };
        auto shot=[&](std::string name){
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(name+".bmp")).string();
        };
        capture.clear();
        expect(ms<35000);
        switch(step) {
        case 0: key(SDL_SCANCODE_F2);break;
        case 1: if (!pick(true)) return;break;
        case 2:
            expect(p.manual());
            start=rider.travel;
            key(SDL_SCANCODE_W,true);break;
        case 3:
            if (!rejoin_ms) {
                if (rider.travel-start<160) return;
                before=rider.position;
                rejoin_ms=ms;
                key(SDL_SCANCODE_W);
                key(SDL_SCANCODE_R);
                return;
            }
            if (ms-rejoin_ms<200) return;
            std::cout<<"[Recording] manual="<<p.manual()<<" speed="<<rider.speed<<" rejoin displacement "
                     <<std::hypot(before.x-rider.position.x,before.z-rider.position.z)<<" m"<<std::endl;
            expect(p.manual() && std::hypot(before.x-rider.position.x,before.z-rider.position.z)<18.);
            key(SDL_SCANCODE_F2);break;
        case 4: if (!pick(true)) return;break;
        case 5: if (!pick(false)) return;break;
        case 6:
            expect(p.active() && p.can_mark_route() && !p.manual());
            parked=rider.position;
            tap(P::Previous);shot("01-paused");break;
        case 7: expect(!p.playing());edit(R::Mark);break;
        case 8:
            expect(draft.marks.size()==1);
            tap(P::Next);step=80;return;
        case 80: edit(R::Mark);shot("01a-cut");step=81;return;
        case 81:
            expect(draft.marks.size()==1 && draft.note.find("断点")!=std::string::npos);
            edit(R::Cancel);step=82;return;
        case 82:
            expect(draft.marks.empty());
            scrub(.2f);step=9;return;
        case 9:
            expect(std::abs(p.time_ms()/p.duration_ms()-.2)<.01);
            edit(R::Mark);break;
        case 10: click(nav,A::PlaybackSeek,false,w,h);break;
        case 11: edit(R::Mark);shot("02-midpoint");break;
        case 12: expect(draft.marks.size()==2);scrub(.8f);break;
        case 13: expect(std::abs(p.time_ms()/p.duration_ms()-.8)<.01);edit(R::Mark);break;
        case 14: expect(draft.marks.size()==3);edit(R::Preview);break;
        case 15: expect(draft.preview && p.map());edit(R::Continue);break;
        case 16: edit(R::Undo);break;
        case 17: expect(draft.marks.size()==2);edit(R::Mark);break;
        case 18: edit(R::Preview);shot("03-preview");break;
        case 19: expect(draft.preview && draft.marks.size()==3);edit(R::Save);shot("04-saved");break;
        case 20: {
            auto route=RouteStore(trial.save_root()).load_route("bloomsbury","custom-1");
            expect(route && route->gates.size()==3 && draft.marks.empty() &&
                   std::filesystem::last_write_time(file)==recorded && !trial.last_record());
            tap(P::Exit);break;
        }
        case 21:
            expect(!p.active() && std::hypot(rider.position.x-parked.x,rider.position.z-parked.z)<.6);
            key(SDL_SCANCODE_L);break;
        case 22:
            expect(routes && std::any_of(entries.begin(),entries.end(),[](auto& r){return r.route.id=="custom-1";}));
            if (entries.at(cursor).route.id!="custom-1") {key(SDL_SCANCODE_DOWN);return;}
            expect(!entries.at(cursor).pb_ms);
            shot("05-library");break;
        case 23: key(SDL_SCANCODE_RETURN);break;
        case 24:
            expect(trial.phase()==TrialPhase::Countdown && trial.active_route().id=="custom-1");
            key(SDL_SCANCODE_W,true);break;
        case 25:
            if (trial.next_gate()<2) return;
            shot("06-through");break;
        case 26:
            if (trial.phase()!=TrialPhase::Finished) return;
            expect(trial.last_record() && trial.last_record()->splits_ms.size()==3 && trial.pb_record() &&
                   std::filesystem::last_write_time(file)==recorded);
            shot("07-finish");break;
        case 27:
            expect(p.has_timed_result());
            click(nav,A::ResultSegments,true,w,h);
            shot("08-segments");break;
        case 28:
            click(nav,A::ReplaySegment,true,w,h,1);break;
        case 29:
            expect(p.active() && !p.playing() && p.time_ms()==0 && !p.can_mark_route());
            tap(P::Exit);break;
        case 30:
            expect(!p.active() && trial.phase()==TrialPhase::Finished);
            click(nav,A::ReplaySegment,false,w,h,2);
            shot("09-replay");break;
        case 31:
            expect(p.active() && !p.playing() && std::abs(p.time_ms()-trial.last_record()->splits_ms[1])<.001);
            tap(P::Exit);break;
        case 32:
            click(nav,A::ResultSegments,false,w,h);break;
        case 33:
            expect(!p.active() && trial.last_record() && trial.pb_record() &&
                   std::any_of(nav.buttons.begin(),nav.buttons.end(),[](auto& b){
                       return b.action==A::SectionSplit && b.index==2;
                   }));
            std::cout<<"[PASS] Free ride to new course, start and 2 timed gates, first finish "<<trial.last_finish_ms()<<" ms\n";
            passed=true;break;
        }
        ++step;
    }
};
} // namespace forzero
