#pragma once
#include "app/verify_ride_ui.hpp"
#include "app/ride_events.hpp"
#include "race/route_store.hpp"
#include "race/playback.hpp"

namespace forzero {
// A manual course with a return gate on a straight. The rider misses it
// going out, brakes to a stop, backs across, then pedals to the finish.
struct GateRecoveryCheck : RideUiCheck {
    int step=0;
    std::string id;
    double missed_at=0;
    CustomRoute prepare(const RouteStore& store,const CustomRoute& road) {
        const auto& start=road.gates.front();
        const double angle=std::atan2(start.forward.z,start.forward.x);
        auto gate=[&](double along,bool reversed=false) {
            auto p=start.pos;
            p.x+=along*start.forward.x;
            p.z+=along*start.forward.z;
            return make_gate_from_pose(p,angle+(reversed?std::acos(-1.):0));
        };
        auto route=store.create_manual_route(road.campus,road.map_revision,start.pos,angle,
                                             {gate(0),gate(15,true),gate(35)});
        if (!route) throw std::runtime_error("Cannot stage a return gate");
        id=route->id;
        return *route;
    }
    void advance(const TimeTrialSession& trial,const Rider& rider,bool routes,const std::string& dir,double ms) {
        capture.clear();
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Gate recovery step "+std::to_string(step)+
                " gate="+std::to_string(trial.next_gate())+" speed="+std::to_string(rider.speed)+
                " travel="+std::to_string(rider.travel));
        };
        auto shot=[&](const char* name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        auto release=[&](SDL_Scancode code) {
            auto e=input_event();
            e.type=SDL_EVENT_KEY_UP;e.key.scancode=code;
            push(e);
        };
        expect(ms<28000);
        switch(step) {
        case 0: key(SDL_SCANCODE_L);break;
        case 1: expect(routes);key(SDL_SCANCODE_RETURN);break;
        case 2:
            expect(!routes && trial.active_route().id==id && trial.phase()==TrialPhase::Countdown);
            key(SDL_SCANCODE_W,true);break;
        case 3:
            expect(trial.next_gate()==1);
            if (trial.gate_miss()==GateMiss::None) return;
            expect(trial.gate_miss()==GateMiss::Reversed && rider.speed>0);
            missed_at=trial.elapsed_ms();
            release(SDL_SCANCODE_W);
            key(SDL_SCANCODE_S,true);shot("01-reversed");break;
        case 4:
            expect(trial.next_gate()==1);
            if (std::abs(rider.speed)>.02) return;
            release(SDL_SCANCODE_S);shot("02-stopped");break;
        case 5: key(SDL_SCANCODE_S,true);break;
        case 6:
            if (trial.next_gate()==1) return;
            expect(trial.next_gate()==2 && rider.speed<0 && trial.gate_miss()==GateMiss::None);
            std::cout<<"[Gate] reverse crossing "<<missed_at<<" ms, corrected "<<trial.elapsed_ms()<<" ms\n";
            release(SDL_SCANCODE_S);
            key(SDL_SCANCODE_W,true);shot("03-corrected");break;
        case 7:
            if (trial.phase()!=TrialPhase::Finished) return;
            expect(trial.last_record() && trial.last_record()->splits_ms.size()==3 &&
                   trial.last_record()->splits_ms[1]>missed_at && trial.gate_miss()==GateMiss::None);
            shot("04-finished");break;
        case 8:
            std::cout<<"[PASS] reversed gate, stopped, backed through, finished "<<trial.elapsed_ms()<<" ms\n";
            passed=true;break;
        }
        ++step;
    }
};

// Find a shared road through the real map controls. Previewing another
// route must not start a race, award discovery or replace the saved pick.
struct RoadLinksCheck : RideUiCheck {
    int step=0,road=-1,course=-1;
    std::string prior;
    Vec3 at{};
    void advance(const RideNavigation& nav,const RideEvents& events,const RacePrep& prep,
                 const TimeTrialSession& trial,const Rider& rider,bool routes,
                 const std::vector<RouteLibraryEntry>& entries,int selected,int w,int h,
                 const std::string& dir,double ms) {
        using A=UiAction;
        capture.clear();
        auto expect=[&](bool ok) {
            if(!ok) throw std::runtime_error("Road choices step "+std::to_string(step));
        };
        auto tap=[&](A action,int i=-1){ click(nav,action,true,w,h,i); };
        auto shot=[&](const char* name) {
            if(!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        const auto& links=events.links;
        expect(ms<45000 && trial.phase()==TrialPhase::FreeRide && !events.busy() && !events.city.destination);
        if(step>2) expect(at.x==rider.position.x && at.z==rider.position.z && !events.survey.found);
        switch(step) {
        case 0: key(SDL_SCANCODE_M); break;
        case 1: expect(events.map_open); key(SDL_SCANCODE_X); break;
        case 2:
            expect(events.city.exploring);
            prior=prep.selected_id;
            at=rider.position;
            tap(A::ExploreFilter,ExplorationMap::All);
            break;
        case 3:
            expect(events.survey.filter==ExplorationMap::All && events.survey.current());
            if(links.pages()<2) {
                expect(events.survey.cursor+1<int(events.survey.matches.size()));
                tap(A::ExploreStep,1);
                return;
            }
            road=events.survey.choice();
            tap(A::ShowRideLinks);
            shot("01-options");
            break;
        case 4:
            expect(links.open && !links.page());
            tap(A::RideLinksPage,1);
            shot("02-page");
            break;
        case 5:
            expect(links.page()==1 && links.cursor==RideLinks::page_size);
            pad(SDL_GAMEPAD_BUTTON_DPAD_UP);
            break;
        case 6:
            expect(!links.page() && links.cursor==RideLinks::page_size-1);
            key(SDL_SCANCODE_DOWN);
            break;
        case 7:
            expect(links.page()==1 && links.rows.at(links.cursor).kind==RideLinks::Trial);
            course=links.rows.at(links.cursor).index;
            tap(A::PickRideLink,links.cursor);
            shot("03-route");
            break;
        case 8:
            expect(routes && events.from_map && entries.at(selected).route.id==prep.courses.at(course).route.id);
            key(SDL_SCANCODE_ESCAPE);
            shot("04-back");
            break;
        case 9:
            expect(!routes && !events.from_map && events.city.exploring && events.survey.choice()==road &&
                   prep.selected_id==prior);
            std::cout<<"[PASS] Shared road "<<road<<" previewed "<<prep.courses.at(course).route.id
                     <<" and returned without starting a race\n";
            passed=true;
            break;
        }
        ++step;
    }
};

// Only the initial location of the stop and delivery fixtures is staged.
// All subsequent actions go through the same SDL events as a human ride.
struct EventCheck : RideUiCheck {
    int step=0, start=0, browse=0;
    int entrance=-1, guide_step=0;
    int priority_index=-1;
    double order_timer=0;
    RivalPace previewed_pace;
    bool pass_by=false;
    bool bus=false, delivery=false, single_stop=false, delivery_road=false, team=false, pursuit=false, explore=false;
    static std::pair<Vec3,double> approach(MapWorldQuery& world, const RoadsideLandmark& goal) {
        // Find an unobstructed approach to this entrance, outside the arrival radius.
        for (int i=0;i<72;++i) {
            const double angle=i*kTau/72.;
            for (int d=6; d<=24; ++d) {
                const double x=goal.x-d*std::cos(angle), z=goal.z-d*std::sin(angle);
                if (!world.safe_to_ride(x,z,false,true) || world.is_tree_blocked(x,z,.4)) break;
                if (d==24) return {{x,world.ride_elevation(x,z)+kRoadY,z},angle};
            }
        }
        throw std::runtime_error("No safe approach to the delivery fixture");
    }
    Vec3 origin;
    void advance(const RideNavigation& nav, const RideEvents& e, const TimeTrialSession& trial,const JourneyPage& phone,
                 const Rider& rider,const Playback& player,int ticks, int w, int h, const std::string& dir, double ms) {
        using A=UiAction;
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Activity UI failed at step "+std::to_string(step)+" browse "+std::to_string(browse));
        };
        auto shot=[&](std::string name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(name+".bmp")).string();
        };
        auto tap=[&](A action,int index=-1) { click(nav,action,true,w,h,index); };
        auto leave=[&] { tap(A::Leave); };
        capture.clear();
        expect(ms<45000);
        if (delivery_road) {
            switch(step) {
            case 0: key(SDL_SCANCODE_M); break;
            case 1: expect(e.map_open); tap(A::CityMapCommand,CityMap::Next); break;
            case 2: {
                expect(e.map_open && e.city.selected>=0);
                const auto& p=e.city.labels[e.city.selected];
                if(p.kind!=CityLabel::Landmark || std::hypot(p.x-rider.position.x,p.z-rider.position.z)<100) {
                    expect(++browse<int(e.city.labels.size()));
                    tap(A::CityMapCommand,CityMap::Next);
                    return;
                }
                tap(A::ShowRideLinks);
                shot("01-choices");
                break;
            }
            case 3: {
                expect(e.links.open);
                int i=0;
                while(i<e.links.size() && e.links.rows[i].kind!=RideLinks::Delivery) ++i;
                expect(i<e.links.size());
                tap(A::PickRideLink,i);
                break;
            }
            case 4: expect(e.panel && e.tab==2 && e.site>0); tap(A::EventStart); break;
            case 5:
                expect(e.session.phase()==ActivityPhase::Delivering && !e.from_map && !e.discoveries);
                origin=rider.position;
                key(SDL_SCANCODE_W,true); key(SDL_SCANCODE_LSHIFT,true);
                break;
            case 6:
                expect(e.session.running());
                if(!e.discoveries) return;
                expect(std::hypot(rider.position.x-origin.x,rider.position.z-origin.z)>16);
                shot("02-ride");
                break;
            case 7: key(SDL_SCANCODE_ESCAPE); break;
            case 8: {
                expect(nav.root && !e.discoveries_pending);
                ActivityProgress saved;
                expect(saved.load(e.progress_file.path()) && saved==e.progress && !saved.total_deliveries);
                if(nav.reveal<1) return;
                leave();
                break;
            }
            case 9: expect(!e.busy() && !e.map_open); key(SDL_SCANCODE_M); break;
            case 10: expect(e.map_open); key(SDL_SCANCODE_X); break;
            case 11:
                expect(e.city.exploring && e.survey.found==e.discoveries && e.survey.found>0);
                shot("03-kept");
                break;
            case 12:
                // A passed check exits before drawing the frame.
                std::cout<<"[PASS] Courier exploration kept on exit, roads="<<e.survey.found<<'\n';
                passed=true;
                break;
            }
        } else if (explore) {
            if(step==0 && guide_step<5) {
                switch(guide_step) {
                case 0: key(SDL_SCANCODE_M); break;
                case 1: expect(e.map_open); key(SDL_SCANCODE_X); break;
                case 2:
                    expect(e.city.exploring && !e.survey.found);
                    tap(A::ExploreFilter,ExplorationMap::All);
                    break;
                case 3:
                    expect(e.survey.filter==ExplorationMap::All && e.survey.current());
                    if(e.survey.choice()!=entrance) {
                        expect(e.survey.cursor+1<int(e.survey.matches.size()));
                        tap(A::ExploreStep,1);
                        return;
                    }
                    tap(A::ExploreGuide);
                    break;
                case 4:
                    expect(!e.overlay() && e.city.entry_target && e.city.destination &&
                           e.road.index==entrance && !e.road.riding && !e.road.path.line.empty());
                    origin=*e.city.destination;
                    shot("00-entry");
                    break;
                }
                ++guide_step;
                return;
            }
            if(step==3 && browse<38) {
                auto back=[] { key(SDL_SCANCODE_ESCAPE); };
                switch(browse) {
                case 0: back(); break;
                case 1:
                    if(nav.reveal<1) return;
                    expect(nav.root);
                    shot("02a-menu");
                    break;
                case 2: tap(A::Explore); shot("02b-survey"); break;
                case 3:
                    expect(e.map_open && e.city.exploring && e.survey.found>0);
                    tap(A::ExploreFilter,ExplorationMap::Known); shot("02c-found"); break;
                case 4:
                    expect(e.survey.filter==ExplorationMap::Known && !e.survey.matches.empty());
                    tap(A::ExploreSelect,0); shot("02d-route"); break;
                case 5: expect(!e.city.destination); back(); break;
                case 6: expect(nav.root && !e.map_open); tap(A::Honors); shot("02e-honors"); break;
                case 7: expect(nav.section==SettingsPage::Honors); tap(A::HonorVisit); break;
                case 8: expect(e.map_open && e.city.exploring); back(); break;
                case 9: expect(nav.section==SettingsPage::Honors); tap(A::HonorSelect,2); shot("02f-goal"); break;
                case 10: tap(A::HonorVisit); shot("02g-routes"); break;
                case 11: tap(A::SpeedChallenge); shot("02h-challenge"); break;
                case 12: expect(e.panel && e.tab==3 && trial.phase()==TrialPhase::FreeRide); back(); break;
                case 13: expect(!e.panel && nav.root); back(); break;
                case 14: expect(nav.section==SettingsPage::Honors); back(); break;
                case 15: tap(A::CityMapOpen); break;
                case 16: expect(e.map_open && !e.city.exploring); tap(A::CityFilters); shot("02i-categories"); break;
                case 17: expect(e.city.popup==CityMap::Popup::Categories); tap(A::CityFilterPick,e.city.next_filter(0,1)); break;
                case 18: expect(e.city.filter!=0 && e.city.popup==CityMap::Popup::None); tap(A::Spawn,0); shot("02j-reset"); break;
                case 19: expect(e.city.popup==CityMap::Popup::Spawn); back(); break;
                case 20: expect(e.map_open && e.city.popup==CityMap::Popup::None); key(SDL_SCANCODE_X); break;
                case 21: expect(e.city.exploring); back(); break;
                case 22: expect(e.map_open && !e.city.exploring); back(); break;
                case 23: expect(nav.root && !e.map_open); back(); break;
                case 24: expect(!nav.root && !e.overlay()); key(SDL_SCANCODE_I);break;
                case 25: {
                    auto log=std::find_if(phone.rows.begin(),phone.rows.end(),[](const auto& row){return row.id=="ride-log";});
                    expect(log!=phone.rows.end());
                    tap(A::JourneyPick,int(log-phone.rows.begin()));break;
                }
                case 26: expect(nav.section==SettingsPage::RideLog);tap(A::LogPage,0);shot("02k-footprint");break;
                case 27: back();break;
                case 28: expect(nav.section==SettingsPage::RideLog);back();break;
                case 29: back();break;
                case 30: back();break;
                case 31: if(nav.reveal<1) return;tap(A::Honors);break;
                case 32: tap(A::HonorNotice);shot("02l-muted");break;
                case 33: key(SDL_SCANCODE_H);back();break;
                case 34: tap(A::Explore);break;
                case 35:
                    expect(e.survey.filter==ExplorationMap::Nearby && e.survey.matches.size()<=3 &&
                           e.survey.current() && !e.survey.current()->discovered && !e.city.destination);
                    tap(A::ExploreStep,-1);break;
                case 36: expect(!e.city.destination);tap(A::ExploreGuide);shot("02m-entry");break;
                case 37: expect(!e.overlay() && e.city.destination && e.city.entry_target);break;
                }
                ++browse;
                return;
            }
            switch(step) {
            case 0: key(SDL_SCANCODE_W,true); key(SDL_SCANCODE_LSHIFT,true); break;
            case 1:
                expect(e.city.entry_target && e.city.destination && e.progress.discovered.empty());
                if(!e.road.riding) return;
                expect(std::hypot(e.city.destination->x-origin.x,e.city.destination->z-origin.z)>10 &&
                       std::abs(wrap_angle(e.road.path.heading-rider.heading))<.25 && e.road.path.distance>5);
                shot("01-free"); break;
            case 2:
                if (e.city.destination) return;
                expect(!e.city.entry_target && e.road.index<0 && !e.progress.discovered.empty() && rider.speed>1.15);
                std::cout<<"[PASS] Guided road crossed at "<<rider.speed<<" m/s, navigation cleared\n";
                key(SDL_SCANCODE_W,false); key(SDL_SCANCODE_LSHIFT,false); shot("02-found"); break;
            case 3: key(SDL_SCANCODE_J); break;
            case 4: pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT); shot("03-collection"); break;
            case 5: expect(e.panel && e.tab==3); tap(A::EventStart); shot("04-countdown"); break;
            case 6:
                expect(trial.speed_result() && trial.active_route().id=="team-bedford");
                key(SDL_SCANCODE_W,true); key(SDL_SCANCODE_LSHIFT,true); break;
            case 7: if (trial.next_gate()<1) return; shot("05-first"); break;
            case 8: {
                if (trial.phase()!=TrialPhase::Finished) return;
                ActivityProgress saved;
                expect(e.discoveries>0 && !e.discoveries_pending &&
                       trial.speed_result() && trial.speed_result()->verdict==SpeedVerdict::Passed &&
                       saved.load(e.progress_file.path()) && saved==e.progress && saved.discovered.contains("@explore:1:solo"));
                shot("06-result");
                break;
            }
            case 9: key(SDL_SCANCODE_R); break;
            case 10:
                expect(!e.discoveries && trial.phase()==TrialPhase::Countdown && trial.speed_result() &&
                       trial.speed_result()->verdict==SpeedVerdict::Pending);
                passed=true; break;
            }
        } else if (pursuit) {
            switch(step) {
            case 0: key(SDL_SCANCODE_J); break;
            case 1: tap(A::EventTab,1); break;
            case 2: tap(A::EventOption,1); break;
            case 3: tap(A::EventStart); shot("01-count"); break;
            case 4: expect(e.session.strong() && e.session.countdown()); break;
            case 5: {
                if (e.session.running()) { expect(!e.session.chase_review());return; }
                ActivityProgress saved;
                expect(e.session.phase()==ActivityPhase::Escaped && saved.load(e.progress_file.path()));
                expect(saved.attempts==1 && saved.wins==0 && saved==e.progress);
                expect(e.session.chase_review() && player.has_pursuit_result());
                if (pass_by) {
                    const auto& review=*e.session.chase_review();
                    expect(review.sight_ms && review.last_break && review.last_break->at_ms<*review.sight_ms &&
                           review.last_break->reason==ChaseReview::Reason::Distance);
                }
                shot("02-escaped");
                break;
            }
            case 6:
                if (e.session.chase_review()->sight_ms && !browse) {
                    tap(A::ChaseMoment,0);++browse;return;
                }
                if (browse==1) {
                    expect(player.active() && !player.playing() && player.switched() &&
                           std::abs(player.time_ms()-*e.session.chase_review()->sight_ms)<.001);
                    std::cout<<"[Pursuit] last sighting replay "<<player.time_ms()<<" ms\n";
                    shot("02a-sighting");++browse;return;
                }
                if (browse==2 || browse==5) {key(SDL_SCANCODE_ESCAPE);++browse;return;}
                if (pass_by && browse==3) {
                    expect(!player.active() && e.ended());
                    tap(A::ChaseMoment,1);++browse;return;
                }
                if (browse==4) {
                    expect(player.active() && !player.playing() && player.switched() &&
                           std::abs(player.time_ms()-e.session.chase_review()->last_break->at_ms)<.001);
                    std::cout<<"[Pursuit] lock break replay "<<player.time_ms()<<" ms\n";
                    shot("02b-lock");++browse;return;
                }
                expect(!player.active() && e.ended());
                tap(A::Retry);break;
            case 7:
                expect(e.session.strong() && e.session.countdown() && !e.discoveries && !e.session.chase_review());
                if (pass_by) { passed=true;break; }
                key(SDL_SCANCODE_W,true); key(SDL_SCANCODE_LSHIFT,true);
                break;
            case 8:
                if(e.session.running() && !e.discoveries) return;
                expect(e.discoveries>0);
                shot("03-retry");
                break;
            case 9: key(SDL_SCANCODE_ESCAPE); break;
            case 10: {
                ActivityProgress saved;
                expect(!e.discoveries_pending && saved.load(e.progress_file.path()) && saved==e.progress);
                std::cout<<"[PASS] Pursuit retry, roads="<<e.discoveries<<'\n';
                passed=true;
                break;
            }
            }
        } else if (team) {
            switch(step) {
            case 0: key(SDL_SCANCODE_L); break;
            case 1: tap(A::Activities); break;
            case 2: tap(A::EventOption,0); break;
            case 3:
                if (browse<3) { tap(A::EventOption,1);++browse;return; }
                expect(e.pack_preview && e.pack_preview->pace.ms>0 && !e.pack_preview->pace.from_personal);
                previewed_pace=e.pack_preview->pace;
                if (browse++==3) { shot("00-elite");return; }
                tap(A::EventStart);shot("01-start");break;
            case 4:
                expect(trial.team() && e.pack.poses().size()==1 && trial.active_route().id=="team-bedford" &&
                       e.pack_difficulty==3 && e.pack.pace_basis()==previewed_pace);
                key(SDL_SCANCODE_W,true);
                key(SDL_SCANCODE_LSHIFT,true);
                break;
            case 5: if (trial.elapsed_ms()<1700) return; shot("02-race"); break;
            case 6: {
                if (trial.phase()!=TrialPhase::Finished) return;
                expect(!trial.last_was_new_pb() && !trial.pb_record() && trial.last_record());
                ActivityProgress saved;
                expect(e.discoveries>0 && !e.discoveries_pending &&
                       saved.load(e.progress_file.path()) && saved==e.progress);
                PlayerProfile local;
                expect(load_player_profile(trial.save_root()+"/profile.json",local));
                int rank=e.pack.rank(rider,trial.next_gate(),true,trial.elapsed_ms());
                auto id=e.win_id(trial.active_route(),trial.active_vehicle(),local.team_difficulty);
                expect(local.team_size==1 && local.team_wins[id]==(rank==1?1:0));
                const auto& places=e.pack.gate_ranks();
                expect(places.size()==trial.last_record()->splits_ms.size() && places.size()>=2 &&
                       places.back()==rank && places[places.size()-2]>0 && player.has_timed_result());
                std::cout<<"[Team] last two gate ranks "<<places[places.size()-2]<<" -> "<<places.back()<<"\n";
                expect(!RouteStore(trial.save_root()).load_best(trial.active_route(),trial.active_budget(),trial.active_weather(),trial.active_vehicle(),trial.traffic_density()).has_value());
                std::cout<<"[PASS] Workshop team race "<<trial.elapsed_ms()<<" ms, rank "<<rank
                         <<", wins "<<local.team_wins[id]<<", solo record untouched\n";
                shot("03-finish");
                break;
            }
            case 7:
                tap(A::ReplaySegment,int(e.pack.gate_ranks().size())-1);break;
            case 8: {
                const auto& splits=trial.last_record()->splits_ms;
                expect(player.active() && !player.playing() && !player.switched() &&
                       std::abs(player.time_ms()-splits[splits.size()-2])<.001);
                std::cout<<"[Team] segment replay starts at "<<player.time_ms()<<" ms\n";
                shot("04-team-replay");break;
            }
            case 9: key(SDL_SCANCODE_ESCAPE);break;
            case 10:
                expect(!player.active() && trial.phase()==TrialPhase::Finished);
                tap(A::Retry);break;
            case 11:
                expect(!e.discoveries && trial.team() && trial.phase()==TrialPhase::Countdown &&
                       e.pack.pace_basis()==previewed_pace &&
                       std::all_of(e.pack.gate_ranks().begin(),e.pack.gate_ranks().end(),[](int n){return !n;}));
                std::cout<<"[PASS] elite pace basis "<<previewed_pace.ms<<" ms matches launch and retry\n";
                passed=true;break;
            }
        } else if (bus) {
            switch(step) {
            case 0: expect(e.bus.nearby(rider.position)>=0); break;
            case 1: tap(A::BusCommand); shot("01-stops"); break;
            case 2: expect(e.bus.choosing()); key(SDL_SCANCODE_RETURN); shot("02-depart"); break;
            case 3:
                expect(e.bus.active());
                if (e.bus.waiting()) {
                    if (e.bus.primary().empty()) return;
                    tap(A::BusCommand,BusRide::Action);
                }
                break;
            case 4: expect(e.bus.onboard()); start=ticks; origin=rider.position; break;
            case 5:
                if (ticks-start<360) return;
                expect(std::hypot(origin.x-rider.position.x,origin.z-rider.position.z)>1);
                shot("03-passenger");
                break;
            case 6: tap(A::Menu); start=ticks; break;
            case 7: expect(nav.root && ticks==start); key(SDL_SCANCODE_ESCAPE); break;
            case 8: expect(e.bus.onboard()); tap(A::BusCommand,BusRide::Action); shot("04-arrived"); break;
            case 9: expect(!e.bus.active() && !e.bus.choosing() && e.progress.discovered.empty()); passed=true; break;
            }
        } else if (delivery) {
            switch(step) {
            case 0: key(SDL_SCANCODE_J); break;
            case 1: tap(A::EventTab,2); break;
            case 2: if(!single_stop) tap(A::EventChoice,1); break;
            case 3: expect(e.site==(single_stop?0:1)); origin=rider.position; tap(A::EventStart); key(SDL_SCANCODE_W,true); break;
            case 4: {
                if (e.session.running()) {
                    if (e.session.elapsed_ms()>1100 && !start) { shot("approach"); start=1; }
                    return;
                }
                expect(start && std::hypot(rider.position.x-origin.x,rider.position.z-origin.z)>15);
                expect(e.session.phase()==ActivityPhase::Delivered && e.session.fixed_target()!=single_stop);
                ActivityProgress saved;
                expect(saved.load(e.progress_file.path()) && saved.total_deliveries==1 && saved==e.progress);
                shot("delivered");
                break;
            }
            case 5: tap(A::Retry); break;
            case 6:
                if (single_stop) {
                    expect(e.panel && e.tab==2 && !e.busy() && e.progress.total_deliveries==1);
                    expect(std::none_of(nav.buttons.begin(),nav.buttons.end(),[](const auto& b){return b.action==A::EventStart;}));
                    shot("leave-stop");
                    key(SDL_SCANCODE_RETURN);
                    break;
                }
                expect(e.panel && e.tab==2 && e.site==2 && !e.busy() && e.progress.total_deliveries==1);
                shot("next-stop");
                key(SDL_SCANCODE_R);
                break;
            case 7:
                expect(e.panel && !e.busy() && e.progress.total_deliveries==1);
                if (single_stop) {
                    key(SDL_SCANCODE_ESCAPE);
                    step=13;
                    return;
                }
                key(SDL_SCANCODE_UP);
                break;
            case 8: expect(e.panel && e.site==1); shot("current-stop"); break;
            case 9: tap(A::EventStart); break;
            case 10:
                expect(e.panel && e.site==2 && !e.busy() && e.progress.total_deliveries==1);
                tap(A::EventStart);
                break;
            case 11:
                expect(!e.panel && e.session.running() && e.session.fixed_target() && e.session.target() &&
                       !at_courier_stop(rider.position,*e.session.target()));
                key(SDL_SCANCODE_ESCAPE);
                break;
            case 12: if(nav.reveal<1) return; leave(); break;
            case 13: {
                ActivityProgress saved;
                expect(!e.panel && !e.busy() && saved.load(e.progress_file.path()) && saved.total_deliveries==1 && saved==e.progress);
                passed=true;
                break;
            }
            }
        } else switch(step) {
        case 0: key(SDL_SCANCODE_Y); shot("01-map"); break;
        case 1: expect(e.map_open && !e.city.labels.empty()); tap(A::CityMapCommand,CityMap::Next); shot("02-place"); break;
        case 2: expect(e.city.can_route()); tap(A::CityMapCommand,CityMap::Navigate); shot("03-guide"); break;
        case 3: expect(!e.map_open); key(SDL_SCANCODE_L); break;
        case 4: tap(A::Activities); shot("04-hub"); break;
        case 5: expect(e.panel); tap(A::EventOption,1); break;
        case 6:
            // WHUT's classic sprint has no pacing path. The panel must not
            // silently replace it. Choose the next route as a player would.
            if(browse==0) { tap(A::EventStart); ++browse; return; }
            if(browse==1) {
                expect(e.panel && trial.phase()==TrialPhase::FreeRide && !e.pack.poses().size());
                tap(A::EventChoice,1); ++browse; shot("04b-choice"); return;
            }
            tap(A::EventStart); shot("05-grid"); break;
        case 7:
            expect(trial.team() && !trial.pb_record() && e.pack.poses().size()==3);
            key(SDL_SCANCODE_W,true);
            break;
        case 8:
            if (trial.elapsed_ms()<1700 || trial.phase()!=TrialPhase::Racing) return;
            expect(e.pack.poses()[0].travel>0 && trial.next_gate()>0);
            shot("06-race");
            break;
        case 9: key(SDL_SCANCODE_R); break;
        case 10: expect(trial.phase()==TrialPhase::Countdown && trial.team()); key(SDL_SCANCODE_ESCAPE); break;
        case 11: leave(); break;
        case 12: expect(!trial.team() && e.pack.poses().empty()); key(SDL_SCANCODE_J); break;
        case 13: pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT); shot("07-pursuit"); break;
        case 14: expect(e.tab==1); tap(A::EventStart); shot("08-head-start"); break;
        case 15: expect(e.session.countdown()); origin=rider.position; break;
        case 16:
            if (e.session.countdown()) return;
            expect(e.session.chase() && e.session.running() &&
                std::hypot(origin.x-rider.position.x,origin.z-rider.position.z)<.2);
            key(SDL_SCANCODE_W,true);
            break;
        case 17: if (e.session.elapsed_ms()<700) return; shot("09-chase"); break;
        case 18: key(SDL_SCANCODE_F); break;
        case 19: expect(e.session.elapsed_ms()>=2700); key(SDL_SCANCODE_ESCAPE); break;
        case 20: leave(); break;
        case 21: key(SDL_SCANCODE_J); break;
        case 22: tap(A::EventTab,2); shot("10-courier"); break;
        case 23: key(SDL_SCANCODE_RETURN); break;
        case 24: expect(e.session.target() && !e.session.orders().empty()); start=ticks; key(SDL_SCANCODE_W,true); break;
        case 25: if (ticks<start+85) return; shot("11-deliver"); break;
        case 26: tap(A::CityMapOpen); shot("12-route"); break;
        case 27:
            expect(e.map_open && e.links.orders() && !e.links.open && e.links.size()==int(e.session.orders().size()));
            priority_index=int(e.session.target()==e.session.orders().front());
            order_timer=e.session.remaining_sec();
            tap(A::ShowRideLinks);
            break;
        case 28:
            expect(e.links.open && e.links.rows.at(priority_index).note.find("直线")!=std::string::npos);
            shot("13-orders");
            break;
        case 29: tap(A::PickRideLink,priority_index); break;
        case 30:
            expect(!e.links.open && e.session.priority()==e.session.orders().at(priority_index) &&
                   e.session.target()==e.session.priority() && e.session.remaining_sec()==order_timer);
            shot("14-priority");
            break;
        case 31: key(SDL_SCANCODE_J); break;
        case 32:
            expect(e.links.open && e.links.cursor==priority_index);
            key(SDL_SCANCODE_RETURN); break;
        case 33:
            expect(!e.links.open && !e.session.priority() && e.session.remaining_sec()==order_timer);
            tap(A::ShowRideLinks); break;
        case 34: tap(A::PickRideLink,priority_index); break;
        case 35: expect(e.session.priority()); key(SDL_SCANCODE_ESCAPE); break;
        case 36:
            expect(!e.map_open && e.session.running() && e.session.priority()==e.session.target());
            start=ticks;
            key(SDL_SCANCODE_W,true);
            break;
        case 37:
            if(ticks<start+60) return;
            expect(e.session.priority() && e.session.target()==e.session.priority());
            shot("15-riding");
            break;
        case 38: key(SDL_SCANCODE_ESCAPE); break;
        case 39: leave(); break;
        case 40: expect(!e.busy() && !e.overlay() && !e.session.priority()); passed=true; break;
        }
        if (passed) std::cout<<"[PASS] SDL "<<(explore?"free discovery, collection, speed challenge and retry":pursuit?"chase result":team?"team finish":bus?"bus trip":single_stop?"one-stop map, continuous delivery, leave before reordering":delivery?"delivery saved once, retry and choose next stop":delivery_road?"map to courier":"navigation, team race, chase and courier")<<"\n";
        ++step;
    }
};
} // namespace forzero
