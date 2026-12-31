#pragma once

#include "app/verify_traffic_race.hpp"
#include "app/ride_events.hpp"
#include "app/garage.hpp"
#include "race/playback.hpp"
#include "race/section_comparison.hpp"
#include "race/ride_journal.hpp"

namespace forzero {

// A navigation regression on an empty profile. The test chooses the shortest
// measured course for runtime, not as a recommendation for the home screen.
// Only the SDL event queue is written. No map, route, rider or clock edits.
struct FirstRideCheck : RideUiCheck {
    int step=0;
    std::string first_id, next_id;
    bool saw_split=false,marked=false;
    int section=0,nested=0,around=0,garage_check=0;
    double finish=0;
    std::uint64_t attempt=0;
    Vec3 at_finish;
    int place=-1, road=-1, site=-1;
    CityMap::Point center{};
    float zoom=0;
    Vec3 at_map{};
    std::string nearby_course;

    void advance(const RideNavigation& nav, bool hint, VehicleId vehicle, bool city, bool travel,
                 bool garage, bool routes, bool social, const std::vector<RouteLibraryEntry>& entries, int cursor,
                 const TimeTrialSession& trial, const Rider& rider, TrafficRaceCheck& controls,
                 const RideEvents& events,const RacePrep& prep,const PracticeSession& practice,bool editing,
                 int w, int h, const std::string& dir, double ms) {
        using A=UiAction;
        capture.clear();
        auto check=[&](bool ok, const char* message) {
            if(!ok) throw std::runtime_error("First ride step "+std::to_string(step)+": "+message);
        };
        auto shot=[&](const char* name) {
            if(!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        auto selected=[&]() -> const CustomRoute& {
            check(routes && cursor>=0 && std::size_t(cursor)<entries.size(),"no selected route");
            return entries[cursor].route;
        };
        const auto& map=events.city;
        const auto& roads=prep.exploration;
        const auto& links=events.links;
        auto link=[&](RideLinks::Kind kind) {
            for(int i=0;i<links.size();++i)
                if(links.rows[i].kind==kind) return i;
            check(false,"missing place link");
            return -1;
        };
        auto same_place=[&] {
            check(city && !map.exploring && map.selected==place && map.center.x==center.x &&
                  map.center.y==center.y && map.zoom==zoom && !map.destination,"lost map selection");
        };
        if(step>=30 && step<=42)
            check(trial.phase()==TrialPhase::FreeRide && trial.attempt_serial()==attempt &&
                  rider.position.x==at_map.x && rider.position.y==at_map.y && rider.position.z==at_map.z &&
                  !events.busy(),"a preview started a ride or moved the player");
        check(ms<120000,"timeout");
        switch(step) {
        case 0:
            check(hint && vehicle==VehicleId::Bike && trial.phase()==TrialPhase::FreeRide,"expected a fresh ride");
            shot("01-start");
            break;
        case 1: key(SDL_SCANCODE_W,true); break;
        case 2:
            if(rider.travel<.35) check(hint,"startup hint vanished before moving");
            if(rider.travel<4) return;
            check(!hint,"startup hint still active");
            controls.release_gas();
            shot("02-moving");
            break;
        case 3: key(SDL_SCANCODE_M); shot("02a-nearby"); break;
        case 4:
            check(city && !travel,"local map");
            check(links.near_rider && links.size() && map.selected<0 && !map.destination,
                  "nearby landmark missing or selected automatically");
            if(around==0) {
                ++around;
                click(nav,A::ShowRideLinks,true,w,h);
                shot("02b-nearby-choices");
                return;
            }
            if(around==1) {
                ++around;
                check(links.open,"nearby choices");
                key(SDL_SCANCODE_ESCAPE);
                return;
            }
            check(!links.open,"nearby choices did not close");
            click(nav,A::Maps,false,w,h);
            shot("03-travel");
            break;
        case 5:
            check(travel && !city,"map catalog");
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 6:
            check(city && !travel,"return from catalog");
            key(SDL_SCANCODE_M);
            break;
        case 7:
            check(!city && !travel,"return to free ride");
            key(SDL_SCANCODE_TAB);
            shot("04-vehicle");
            break;
        case 8:
            check(garage && vehicle==VehicleId::Bike,"garage entry");
            key(SDL_SCANCODE_RIGHT);
            shot("05-trail");
            break;
        case 9:
            check(garage && vehicle==VehicleId::Trail,"garage vehicle switch");
            key(SDL_SCANCODE_DOWN);
            shot("06-parts");
            break;
        case 10: key(SDL_SCANCODE_TAB); break;
        case 11:
            check(!garage,"leave garage");
            key(SDL_SCANCODE_F1);
            break;
        case 12:
            check(vehicle==VehicleId::Bike,"free ride vehicle shortcut");
            key(SDL_SCANCODE_L);
            shot("07-list");
            break;
        case 13:
            std::cout<<"[FIRST] shortcut="<<selected().id<<" gates="<<selected().timed_gate_count()<<'\n';
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 14:
            check(!routes,"close course list");
            if(!nav.root) key(SDL_SCANCODE_ESCAPE);
            break;
        case 15:
            check(nav.root,"open menu");
            if(nav.reveal<1) return;
            shot("08-menu");
            break;
        case 16:
            click(nav,A::Routes,false,w,h);
            shot("09-featured");
            break;
        case 17: {
            std::cout<<"[FIRST] menu="<<selected().id<<'\n';
            int best=-1;
            for(int i=0;i<int(entries.size());++i) {
                const auto& r=entries[i].route;
                if(r.length_m>0 && r.preview.size()>1 && r.timed_gate_count()>0 &&
                    (best<0 || r.length_m<entries[best].route.length_m)) best=i;
            }
            check(best>=0 && entries.size()>1,"need a measured course and an alternative");
            first_id=entries[best].route.id;
            key(SDL_SCANCODE_HOME);
            for(int i=0;i<best;++i) key(SDL_SCANCODE_DOWN);
            shot("10-short");
            break;
        }
        case 18:
            check(selected().id==first_id,"short course selection");
            key(SDL_SCANCODE_RETURN);
            break;
        case 19:
            check(!routes && trial.active_route().id==first_id && trial.phase()==TrialPhase::Countdown,"start countdown");
            shot("11-countdown");
            break;
        case 20: {
            if(trial.phase()==TrialPhase::Countdown) return;
            if(trial.phase()==TrialPhase::Racing) {
                controls.follow(rider,trial.active_route(),false);
                if(!saw_split && trial.next_gate()>trial.active_route().first_timed_gate()) {
                    saw_split=true;
                    std::cout<<"[FIRST] crossing_ms="<<trial.elapsed_ms()<<'\n';
                    shot("12-crossing");
                }
                return;
            }
            check(trial.phase()==TrialPhase::Finished && trial.last_record() && saw_split,"timed finish");
            controls.mouse_button(SDL_EVENT_MOUSE_BUTTON_UP);
            controls.driver.reset();
            controls.line.path.clear();
            finish=trial.last_finish_ms();
            attempt=trial.attempt_serial();
            at_finish=rider.position;
            ActivityProgress saved;
            RideJournal journal;
            check(events.discoveries>0 && !events.discoveries_pending && !events.progress_file.pending() &&
                  saved.load(events.progress_file.path()) && saved==events.progress &&
                  roads.found(saved)==events.discoveries,"completed roads not saved with this race");
            const auto& route=trial.active_route();
            auto key=exploration_identity(route.campus,route.map_revision);
            check(journal.open(trial.save_root()) && journal.maps.contains(key) &&
                  journal.maps.at(key).found==events.discoveries && journal.maps.at(key).stage>0,
                  "map journal disagrees with new discoveries");
            std::cout<<"[FIRST] new roads="<<events.discoveries<<'/'<<roads.sections().size()<<'\n';
            std::cout<<"[FIRST] finished="<<first_id<<" elapsed_ms="<<trial.last_finish_ms()<<'\n';
            shot("13-finish");
            break;
        }
        case 21: {
            check(attempt==trial.attempt_serial() && trial.last_record() && trial.pb_record() &&
                  trial.last_record()->time_ms==finish && trial.pb_record()->time_ms==finish &&
                  roads.found(events.progress)==events.discoveries,"practice changed official result or progress");
            switch(section) {
            case 0: key(SDL_SCANCODE_F3); shot("13a-select"); break;
            case 1: check(editing && trial.can_practice_result(),"open editor"); key(SDL_SCANCODE_ESCAPE); break;
            case 2:
                check(!editing && trial.can_practice_result(),"cancel selection");
                click(nav,A::SectionSplit,true,w,h,trial.active_route().first_timed_gate()+1);
                break;
            case 3:
                check(editing,"touch selection");
                click(nav,A::SectionStart,true,w,h);
                break;
            case 4:
                check(!editing && trial.phase()==TrialPhase::ResultPractice &&
                      practice.phase()==PracticePhase::LeadInReplay,"practice lead-in");
                {
                    const int gate=trial.active_route().first_timed_gate()+1;
                    const auto& times=trial.last_record()->splits_ms;
                    check(std::abs(times[gate]-times[gate-1]-practice.entry_section_sec()*1000)<9.,
                          "wrong gate interval");
                }
                shot("13b-lead");
                break;
            case 5:
                if(practice.phase()==PracticePhase::LeadInReplay) return;
                if(garage_check<4) {
                    check(vehicle==VehicleId::Bike && trial.phase()==TrialPhase::ResultPractice &&
                          practice.phase()==PracticePhase::Active,"garage lost the result drill");
                    switch(garage_check++) {
                    case 0: key(SDL_SCANCODE_TAB); return;
                    case 1: check(garage,"drill garage"); key(SDL_SCANCODE_RIGHT); shot("13c-vehicle"); return;
                    case 2: check(garage,"drill garage dismissed"); key(SDL_SCANCODE_TAB); return;
                    case 3: check(!garage,"drill did not resume"); break;
                    }
                }
                if(practice.phase()==PracticePhase::Active) {
                    controls.follow(rider,trial.active_route(),false);
                    check(practice.elapsed_ms()<practice.entry_section_sec()*1000+5000,"missed section exit");
                    if(practice.elapsed_ms()>1400 && practice.elapsed_ms()<1417) shot("13c-riding");
                    return;
                }
                check(practice.phase()==PracticePhase::SectionFinished && practice.stats().attempt_count==1,
                      "practice finish");
                controls.mouse_button(SDL_EVENT_MOUSE_BUTTON_UP);
                std::cout<<"[FIRST] section_ms="<<practice.stats().section_ms<<'\n';
                shot("13d-section");
                break;
            case 6: click(nav,A::Leave,true,w,h); shot("13e-back"); break;
            default:
                check(trial.can_practice_result() && practice.phase()==PracticePhase::Off &&
                      rider.position.x==at_finish.x && rider.position.y==at_finish.y && rider.position.z==at_finish.z,
                      "return to original result");
                break;
            }
            if(section++<7) return;
            click(nav,A::Routes,false,w,h);
            shot("14-return");
            break;
        }
        case 22:
            check(selected().id==first_id,"result to course list");
            key(SDL_SCANCODE_HOME);
            if(entries.front().route.id==first_id) key(SDL_SCANCODE_DOWN);
            break;
        case 23:
            next_id=selected().id;
            check(next_id!=first_id,"second route should differ from retry");
            key(SDL_SCANCODE_RETURN);
            shot("15-another");
            break;
        case 24:
            check(!routes && trial.phase()==TrialPhase::Countdown && trial.active_route().id==next_id &&
                  !events.discoveries,"second start");
            key(SDL_SCANCODE_W,true);
            break;
        case 25:
            if(trial.phase()==TrialPhase::Countdown || rider.travel<5) return;
            check(trial.phase()==TrialPhase::Racing && trial.active_route().id==next_id,"second ride");
            controls.release_gas();
            shot("16-riding");
            break;
        case 26: key(SDL_SCANCODE_ESCAPE); break;
        case 27:
            check(nav.root,"pause second ride");
            if(nav.reveal<1) return;
            click(nav,A::Leave,false,w,h);
            break;
        case 28:
            check(trial.phase()==TrialPhase::FreeRide,"exit to free ride");
            key(SDL_SCANCODE_M);
            break;
        case 29:
            check(city && !map.exploring,"place map");
            at_map=rider.position;
            attempt=trial.attempt_serial();
            click(nav,A::CityMapCommand,true,w,h,CityMap::Next);
            shot("17-place");
            break;
        case 30:
            check(map.selected>=0 && links.size()==3 && !links.open,"expected connected landmark");
            place=map.selected;
            center=map.center;
            zoom=map.zoom;
            click(nav,A::ShowRideLinks,true,w,h);
            shot("18-choices");
            break;
        case 31:
            same_place();
            check(links.open,"touch place links");
            site=links.rows[link(RideLinks::Delivery)].index;
            road=links.rows[link(RideLinks::Road)].index;
            nearby_course=links.rows[link(RideLinks::Trial)].name;
            click(nav,A::PickRideLink,true,w,h,link(RideLinks::Delivery));
            shot("19-delivery");
            break;
        case 32:
            check(!city && events.panel && events.tab==2 && events.site==site+1,"wrong delivery destination");
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 33: same_place(); key(SDL_SCANCODE_J); break;
        case 34:
            check(links.open,"keyboard place links");
            click(nav,A::PickRideLink,false,w,h,link(RideLinks::Road));
            shot("20-road");
            break;
        case 35:
            check(city && map.exploring && events.survey.choice()==road,"wrong directed road");
            if (!marked) {
                check(events.survey.can_remember && events.survey.remembered<0,"new journal has a bookmark");
                marked=true;
                click(nav,A::ExploreRemember,true,w,h);
                shot("20a-bookmark");
                return;
            }
            {
                RideJournal saved;
                check(events.survey.remembered==road && saved.open(trial.save_root()) &&
                      saved.maps.at(exploration_identity(prep.draft_key.first,prep.draft_key.second)).next_road==roads.sections().at(road).id,
                      "wrong direction saved in journal");
            }
            click(nav,A::ShowRideLinks,true,w,h);
            shot("21-road-choices");
            break;
        case 36:
            check(links.open && links.exploring,"road links");
            click(nav,A::PickRideLink,true,w,h,link(RideLinks::Trial));
            shot("22-road-race");
            break;
        case 37:
            if(nested==1) {
                check(social && !routes && events.from_map &&
                      prep.selected_id==roads.sections().at(road).course_id,"room lost previewed route");
                ++nested;
                key(SDL_SCANCODE_F4);
                return;
            }
            check(selected().id==roads.sections().at(road).course_id,"wrong course variant");
            if(!nested++) {
                key(SDL_SCANCODE_F4);
                return;
            }
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 38:
            check(city && map.exploring && events.survey.choice()==road,"lost directed road");
            key(SDL_SCANCODE_HOME);
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 39: same_place(); pad(SDL_GAMEPAD_BUTTON_SOUTH); shot("23-pad"); break;
        case 40:
            check(links.open && links.cursor==link(RideLinks::Trial),"controller place links");
            pad(SDL_GAMEPAD_BUTTON_SOUTH);
            break;
        case 41:
            check(selected().name==nearby_course,"wrong nearby course");
            pad(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 42:
            same_place();
            check(!events.from_map && prep.selected_id==next_id,"map preview replaced previous route");
            std::cout<<"[FIRST] landmark="<<map.labels[place].name<<" road="<<road<<" site="<<site<<'\n';
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 43:
            check(!city,"close map");
            key(SDL_SCANCODE_L);
            break;
        case 44: {
            check(selected().id==next_id,"course cursor not restored");
            auto found=std::find_if(entries.begin(),entries.end(),[&](const auto& e){return e.route.id==first_id;});
            check(found!=entries.end() && found->pb_ranked && found->pb_ms &&
                  std::abs(*found->pb_ms-finish)<.0001,"personal best not in route list");
            key(SDL_SCANCODE_HOME);
            for(auto i=entries.begin();i!=found;++i) key(SDL_SCANCODE_DOWN);
            break;
        }
        case 45:
            check(selected().id==first_id,"choose familiar course for next launch");
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 46:
            check(!routes && prep.selected_id==first_id,"lost explicit route selection");
            std::cout<<"[FIRST] Save root "<<trial.save_root()<<'\n';
            std::cout<<"[PASS] First ride, timed finish and different route: "<<next_id<<'\n';
            passed=true;
            break;
        }
        ++step;
    }
};

// Re-enter with the files from FirstRideCheck in a separate process. The
// expected course and time come from the saved selection and the original PB.
struct ReturnRideCheck : RideUiCheck {
    int step=0,found=0,weather_step=0,garage_step=-3,bookmark_step=0;
    std::string course;
    double best=0,finish=0,loss=0;
    std::uint64_t attempt=0;
    void advance(const RideNavigation& nav,bool hint,VehicleId vehicle,const RideEvents& events,
                 const RacePrep& prep,const RideJournal& journal,const TimeTrialSession& trial,bool routes,
                 const std::vector<RouteLibraryEntry>& entries,int cursor,const Rider& rider,TrafficRaceCheck& controls,
                 const SectionEditor& edit,const PracticeSession& practice,const Playback& player,
                 const DrivingTuning& installed,const DrivingTuning& riding,const SectionComparison& pair,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        capture.clear();
        auto check=[&](bool ok,const char* message) {
            if(!ok) throw std::runtime_error("Return ride step "+std::to_string(step)+": "+message);
        };
        auto shot=[&](const char* name) {
            if(!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        check(ms<85000,"timeout");
        switch(step) {
        case 0: {
            course=prep.selected_id;
            found=prep.exploration.found(events.progress);
            const auto map=journal.maps.find(journal.current);
            check(!hint && !course.empty() && trial.phase()==TrialPhase::FreeRide,"expected returning player");
            check(found>0 && map!=journal.maps.end() && map->second.found==found &&
                  map->second.total==int(prep.exploration.sections().size()),"lost exploration");
            key(SDL_SCANCODE_ESCAPE);
            break;
        }
        case 1: {
            check(nav.root && !routes && cursor>=0 && cursor<int(entries.size()),"missing home selection");
            if(nav.reveal<1) return;
            const auto& item=entries[cursor];
            const auto* race=prep.official(item.route);
            check(item.route.id==course && item.pb_ms && item.pb_ranked && race,"missing official personal best");
            best=*item.pb_ms;
            const auto& medals=race->targets(vehicle);
            const auto next=medals.next_medal_ms(best);
            check(medals.accepts(best) && (next ? *next<best : best<=medals.author_ms),"incorrect goal");
            std::cout<<"[RETURN] course="<<course<<" best="<<best<<" target="<<next.value_or(0)
                     <<" roads="<<found<<'\n';
            shot("01-resume");
            break;
        }
        case 2:
            switch(weather_step++) {
            case 0: case 6: click(nav,A::Options,true,w,h); return;
            case 1: case 7: click(nav,A::Environment,true,w,h); return;
            case 2: click(nav,A::Weather,true,w,h); return;
            case 3: case 4: case 9: case 10: key(SDL_SCANCODE_ESCAPE); return;
            case 5:
                check(nav.root && !nav.settings && entries.at(cursor).route.id==course &&
                      !entries.at(cursor).pb_ms && !entries.at(cursor).pb_ranked,"old PB after changing weather");
                shot("01a-weather");
                return;
            case 8: key(SDL_SCANCODE_LEFT); return;
            default:
                check(nav.root && !nav.settings && entries.at(cursor).route.id==course &&
                      entries.at(cursor).pb_ms==best && entries.at(cursor).pb_ranked,"PB missing after restoring weather");
                click(nav,A::Explore,true,w,h); shot("02-explore"); break;
            }
            break;
        case 3:
            check(events.map_open && events.city.exploring && events.survey.found==found,"exploration map");
            if (const auto id=journal.next_road();id && !id->empty()) {
                const auto& list=events.survey;
                check(list.remembered>=0 && prep.exploration.sections().at(list.remembered).id==*id &&
                      !events.city.destination && trial.phase()==TrialPhase::FreeRide,"bookmark lost or auto-started");
                if (!bookmark_step && list.choice()==list.remembered) {
                    ++bookmark_step;
                    click(nav,A::ExploreStep,true,w,h,1);return;
                }
                if (bookmark_step<2) {
                    check(list.choice()!=list.remembered,"expected another entry");
                    bookmark_step=2;
                    click(nav,A::ExploreRecall,true,w,h);shot("02a-recall");return;
                }
                check(list.choice()==list.remembered,"recall moved to a different section");
                std::cout<<"[RETURN] marked section "<<*id<<" preview only\n";
            }
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 4:
            check(nav.root && !events.map_open,"return from exploration");
            click(nav,A::Routes,false,w,h);
            shot("03-course");
            break;
        case 5:
            check(routes && entries.at(cursor).route.id==course && entries.at(cursor).pb_ms==best,
                  "home and course library disagree");
            key(SDL_SCANCODE_RETURN);
            shot("04-again");
            break;
        case 6:
            check(!routes && trial.phase()==TrialPhase::Countdown && trial.active_route().id==course &&
                  trial.pb_record() && trial.pb_record()->time_ms==best && !events.discoveries,
                  "resumed race lost its best or credited old discoveries");
            // Delay the first road segment using normal brake inputs. Compare
            // with the previous process, then drill it without that slowdown.
            controls.brake_early=true;
            attempt=trial.attempt_serial();
            break;
        case 7: {
            if(trial.phase()==TrialPhase::Countdown) return;
            if(trial.phase()==TrialPhase::Racing) {
                controls.follow(rider,trial.active_route(),false);
                return;
            }
            controls.mouse_button(SDL_EVENT_MOUSE_BUTTON_UP);
            controls.driver.reset();
            controls.line.path.clear();
            controls.brake_early=false;
            check(trial.can_practice_result() && !trial.last_was_new_pb() && trial.pb_record() &&
                  trial.pb_record()->time_ms==best && !events.discoveries &&
                  prep.exploration.found(events.progress)==found,"repeat ride changed PB or credited duplicate roads");
            const auto& splits=trial.last_record()->splits_ms;
            const auto& old=trial.pb_record()->splits_ms;
            finish=trial.last_finish_ms();
            loss=(splits.at(1)-splits.at(0))-(old.at(1)-old.at(0));
            check(loss>500 && finish>best,"no measurable slowdown");
            check(edit.slowest_gate==1 && edit.personal && edit.difference(*trial.last_record(),1)==loss,
                  "result did not identify the slower opening interval");
            shot("05-repeated");
            break;
        }
        case 8:
            check(!edit.official_column && edit.reference_ms==trial.pb_record()->splits_ms,"wrong cumulative benchmark");
            click(nav,A::ResultReference,true,w,h);
            step=80;return;
        case 80:
            check(edit.official_column && edit.personal,"official table overwrote training reference");
            shot("05a-official");step=81;return;
        case 81:
            click(nav,A::ResultReference,false,w,h);
            step=82;return;
        case 82:
            check(!edit.official_column && edit.difference(*trial.last_record(),1)==loss,"lost PB reference");
            click(nav,A::ResultSegments,true,w,h);shot("05b-watch");step=83;return;
        case 83:
            check(edit.replay_segments && !edit.official_column,"wrong segment action or benchmark");
            click(nav,A::ReplaySegment,true,w,h,edit.slowest_gate);shot("05c-approach");step=84;return;
        case 84:
            check(player.active() && !player.playing() && player.comparing() &&
                  std::abs(player.time_ms()-trial.last_record()->splits_ms.at(0))<.001,
                  "replay missed segment start");
            key(SDL_SCANCODE_ESCAPE);step=85;return;
        case 85:
            check(!player.active() && edit.replay_segments && edit.difference(*trial.last_record(),1)==loss &&
                  trial.last_finish_ms()==finish && trial.attempt_serial()==attempt,"replay changed result");
            click(nav,A::ResultSegments,true,w,h);step=86;return;
        case 86:
            check(!edit.replay_segments,"could not switch back to practice");
            key(SDL_SCANCODE_F3);shot("06-compare");step=9;return;
        case 9: {
            const auto interval=edit.range(practice,1);
            check(edit.open && edit.personal && interval && edit.first==interval->first && edit.last==interval->last &&
                  edit.split_delta_ms && std::abs(*edit.split_delta_ms-loss)<.001,"wrong practice recommendation");
            click(nav,A::SectionStart,true,w,h);
            break;
        }
        case 10: {
            check(trial.phase()==TrialPhase::ResultPractice,"lost result while training");
            if(practice.phase()==PracticePhase::LeadInReplay) return;
            if(practice.phase()==PracticePhase::Active) {
                controls.follow(rider,trial.active_route(),false);
                return;
            }
            controls.mouse_button(SDL_EVENT_MOUSE_BUTTON_UP);
            const auto& stats=practice.stats();
            check(practice.phase()==PracticePhase::SectionFinished && stats.attempt_count==1 &&
                  stats.section_ms+500<stats.orig_section_ms,"did not recover the slow section");
            std::cout<<"[RETURN] lost_ms="<<loss<<" section_ms="<<stats.orig_section_ms
                     <<" practice_ms="<<stats.section_ms<<'\n';
            shot("07-recovered");
            break;
        }
        case 11: {
            using G=GarageState;
            auto garage=[&](int cmd){click(nav,A::GarageCommand,true,w,h,cmd);};
            auto gear=[&](int teeth) {
                check(installed.assembly && installed.assembly->engaged==stock_cog &&
                      riding.assembly && riding.assembly->engaged==teeth &&
                      std::abs(rider.bike.drive_ratio-double(stock_ring)/teeth)<1e-8,
                      "practice gear, dashboard or garage mismatch");
            };
            switch(garage_step) {
            case -3: click(nav,A::SectionCompare,true,w,h); break;
            case -2:
                check(pair.reference() && pair.reference()->stats.attempt_count==1,"did not pin practice");
                click(nav,A::SectionCompare,true,w,h);
                break;
            case -1:
                check(!pair.reference(),"did not clear reference");
                key(SDL_SCANCODE_LEFT);
                key(SDL_SCANCODE_RETURN);
                break;
            case 0:
                check(pair.reference() && pair.reference()->stats.section_ms==practice.stats().section_ms,
                      "keyboard pin did not use the latest practice");
                controls.driver.reset();
                controls.line.path.clear();
                click(nav,A::Garage,true,w,h);
                break;
            case 1: garage(G::asm_bike_focus+6); break;
            case 2: case 3: garage(G::asm_add_cog); break;
            case 4: garage(G::asm_pick); break;
            case 5: garage(G::test_section); break;
            case 6:
                if(practice.phase()==PracticePhase::LeadInReplay) return;
                check(practice.phase()==PracticePhase::Active,"garage rerun did not start");
                gear(stock_cog); click(nav,A::ShiftCog,true,w,h,1); break;
            case 7: gear(stock_cog+3); click(nav,A::ShiftCog,true,w,h,1); break;
            case 8: gear(stock_cog+6); shot("08-shift"); break;
            case 9: gear(stock_cog+6); key(SDL_SCANCODE_PERIOD); break;
            case 10: gear(stock_cog+3); key(SDL_SCANCODE_PERIOD); break;
            case 11: gear(stock_cog); break;
            default:
                if(practice.phase()==PracticePhase::Active) {
                    controls.follow(rider,trial.active_route(),false);
                    return;
                }
                controls.mouse_button(SDL_EVENT_MOUSE_BUTTON_UP);
                check(practice.phase()==PracticePhase::SectionFinished && installed.assembly &&
                      installed.assembly->engaged==stock_cog,"rerun altered installed gear");
                check(pair.reference() && pair.reference()->stats.attempt_count==1 &&
                      pair.current().stats.attempt_count==2 && pair.changes().find("飞轮")!=std::string::npos &&
                      pair.current().gear==std::to_string(stock_cog)+" 齿","reference or starting gear changed");
                if(garage_step==12) {
                    shot("09-pair");
                    ++garage_step;
                    return;
                }
                std::cout<<"[RETURN] garage rerun, consecutive shifts and restored gear passed, fixed_ms="
                         <<pair.reference()->stats.section_ms<<" retry_ms="<<pair.current().stats.section_ms<<'\n';
                click(nav,A::Leave,true,w,h);
                ++step;
                return;
            }
            ++garage_step;
            return;
        }
        case 12:
            check(!pair.reference() && trial.can_practice_result() && trial.attempt_serial()==attempt && trial.last_finish_ms()==finish &&
                  trial.pb_record() && trial.pb_record()->time_ms==best && !events.discoveries &&
                  prep.exploration.found(events.progress)==found,"drill rewrote race or discoveries");
            click(nav,A::Retry,true,w,h);
            break;
        case 13:
            check(trial.phase()==TrialPhase::Countdown && trial.attempt_serial()==attempt+1 &&
                  !edit.replay_segments && !practice.history_ticks() && !events.discoveries && trial.active_route().id==course,
                  "retry did not start a clean run");
            std::cout<<"[PASS] Returning player, saved exploration, medal target and race restart\n";
            passed=true;
            break;
        }
        ++step;
    }
};
} // namespace forzero
