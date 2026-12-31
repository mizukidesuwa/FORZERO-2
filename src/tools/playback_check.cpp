#include "race/playback.hpp"
#include "app/ride_frame.hpp"
#include "race/profile_archive.hpp"
#include "race/player_profile.hpp"
#include "engine/view_history.hpp"
#include "race/route_store.hpp"
#include "world/map_library.hpp"
#include "world/official_maps.hpp"
#include "sim/bike_build.hpp"
#include "render/camera.hpp"
#include "render/ride_pose.hpp"
#include "render/hud_overlay.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace forzero;
namespace fs=std::filesystem;
namespace {
bool same_view(unsigned from,unsigned to) {
    view_history::Frame a{from,2,960,540,1.,{0,1,0},{0,0,1}};
    auto b=a;
    b.view=to;
    b.eye[0]=.5;
    b.seconds+=.016;
    return view_history::reusable(a,b);
}

void check(bool ok,const std::string& context) {
    if (!ok) throw std::runtime_error(context);
}
double worst=0;
void near(double value,double expected,const std::string& context) {
    const double error=std::abs(value-expected);
    if (!(error<1e-8)) {
        std::cerr<<context<<" expected "<<expected<<" got "<<value<<" error "<<error<<'\n';
        throw std::runtime_error("source mismatch");
    }
    worst=std::max(worst,error);
}
void check_hud(HudState state,UiAction required) {
    for (auto [w,h]:{std::pair{390,844},std::pair{1600,900},std::pair{844,390},std::pair{320,490}}) {
        state.input.touch_ui=w<900;
        std::vector<UiButton> buttons;
        auto vertices=build_game_hud(state,w,h,&buttons);
        check(!vertices.empty() && std::any_of(buttons.begin(),buttons.end(),
            [&](const auto& b){return b.action==required;}),"missing control "+std::to_string(int(required))+
            " on page "+std::to_string(int(state.menu.section))+" at "+std::to_string(w)+"x"+std::to_string(h));
        for (const auto& v:vertices) check(std::isfinite(v.x) && std::isfinite(v.y),"non-finite HUD");
        for (const auto& b:buttons) {
            check(b.w>0 && b.h>0 && b.x>=0 && b.y>=0 && b.x+b.w<=1.001 && b.y+b.h<=1.001,"control bounds");
            for (const auto& other:buttons) if (&b!=&other) {
                check(b.x+b.w<=other.x+.00001 || other.x+other.w<=b.x+.00001 ||
                      b.y+b.h<=other.y+.00001 || other.y+other.h<=b.y+.00001,"overlapping controls");
            }
        }
    }
}
void check_directory() {
    JourneyView view;
    view.page=Playback{}.menu();
    view.page.format=JourneyPage::Directory;
    HudState s;
    s.journey.view=&view;
    check_hud(s,UiAction::JourneyClose);
    for(int i=0;i<12;++i) {
        const auto id="ride-"+std::to_string(i);
        view.page.rows.insert(view.page.rows.begin(),{{"自由骑行","观看完整录制",id},{"导出","记录","share:"+id}});
    }
    view.page.body.clear();
    view.page.rows.insert(view.page.rows.begin(),JourneyRow{"旧地图","地图版本不同","timed",false});
    view.focus=1;
    check_hud(s,UiAction::JourneyTurn);
    for(auto [w,h]:{std::pair{414,896},std::pair{1280,720},std::pair{320,490}}) {
        view.scroll={};
        std::vector<UiButton> buttons;
        JourneyLayout layout;
        for(int i:{1,23,3}) {
            view.focus=i;
            view.reveal=true;
            build_game_hud(s,w,h,&buttons,{},&layout);
            layout.apply_to(view);
            auto pick=[&](int index) {
                return std::find_if(buttons.begin(),buttons.end(),[&](const auto& b){
                    return b.action==UiAction::JourneyPick && b.index==index;
                });
            };
            const auto play=pick(i),share=pick(i+1);
            check(play!=buttons.end() && share!=buttons.end() && play->x+play->w<=share->x &&
                  play->y==share->y && play->h==share->h && pick(0)==buttons.end(),"replay and export hit regions");
            check(view.sheets.at(i)==view.sheet && view.sheets.at(i+1)==view.sheet,"replay focus off screen");
        }
    }
}
void check_menu() {
    HudState s;
    s.menu.open=true;
    check_hud(s,UiAction::RideTools);
    check_hud(s,UiAction::Community);
    check_hud(s,UiAction::Create);
    check_hud(s,UiAction::CityMapOpen);
    check_hud(s,UiAction::Garage);
    check_hud(s,UiAction::Activities);
    check_hud(s,UiAction::Story);
    check_hud(s,UiAction::Phone);
    check_hud(s,UiAction::Explore);
    check_hud(s,UiAction::Honors);
    check_hud(s,UiAction::ReturnToTrack);
    for(auto [w,h]:{std::pair{844,390},std::pair{1194,834},std::pair{390,844}}) {
        auto menu=s;
        menu.input.touch_ui=true;
        std::vector<UiButton> buttons;
        auto button=[&](UiAction action) {
            auto match=std::find_if(buttons.begin(),buttons.end(),[&](auto& b){return b.action==action;});
            check(match!=buttons.end(),"missing pause action");
            return *match;
        };
        build_game_hud(menu,w,h,&buttons);
        const auto home=button(UiAction::ReturnToTrack),explore=button(UiAction::Explore);
        check(home.y==explore.y && home.h==explore.h && home.x+home.w<=explore.x,"home shortcut alignment");
        menu.race.phase=TrialPhase::Racing;
        build_game_hud(menu,w,h,&buttons);
        const auto recover=button(UiAction::ReturnToTrack),retry=button(UiAction::Retry);
        check(recover.x==retry.x && recover.w==retry.w && recover.h==retry.h &&
              recover.y+recover.h<=retry.y+.00001f,"challenge return row alignment");
    }
    {
        auto warning=s;
        warning.menu.options_open=true;
        warning.menu.section=SettingsPage::Graphics;
        warning.menu.generation_available=true;
        warning.menu.generation_caution=true;
        check_hud(warning,UiAction::FrameGeneration);
        warning.menu.graphics.frame_generation=true;
        check_hud(warning,UiAction::FrameGeneration);
    }
    s.menu.section=SettingsPage::RideTools;
    check_hud(s,UiAction::Playback);
    check_hud(s,UiAction::Section);
    s.menu.section=SettingsPage::Create;
    check_hud(s,UiAction::RouteCreation);
    check_hud(s,UiAction::SceneStudio);
    s.menu.section=SettingsPage::RouteCreation;
    check_hud(s,UiAction::Place);
    check_hud(s,UiAction::DrawRoute);
    s.menu.section=SettingsPage::Community;
    check_hud(s,UiAction::Friends);
    s.menu.section=SettingsPage::Root;
    s.menu.options_open=true;
    check_hud(s,UiAction::Bindings);
    check_hud(s,UiAction::Interface);
    s.menu.section=SettingsPage::Interface;
    check_hud(s,UiAction::TrafficHints);
    check_hud(s,UiAction::HonorNotice);
    check_hud(s,UiAction::RideNotices);
    s.menu.section=SettingsPage::Root;
    s.journey.online_race=true;
    const auto rows=ride_menu(s);
    check(rows.size()==3 && rows[0].action==UiAction::Resume && rows[1].action==UiAction::Friends &&
          rows[2].action==UiAction::Leave,"online menu");
    check_hud(s,UiAction::Friends);
}
void check_manual(MapWorldQuery& world,Playback& player,const fs::path& dir) {
    TimeTrialSession trial;
    ActivitySession event;
    Rider rider;
    rider.speed=6;
    for (int i=0;i<1200;++i) player.record(1./120,rider,i/120.,0,trial,event,world);
    check(!player.open("clip") && !player.open_result(),"free ride implicitly recorded");
    check(player.begin_manual(),"start manual recording");
    for (int i=1;i<=1440;++i) {
        rider.position={i/20.,3,8};
        rider.lean=.31;
        rider.crash_time=i>=600 && i<660?.3:0;
        rider.fall_roll=rider.crash_time?.7:0;
        rider.contact_impulse=i==600?1:0;
        player.record(1./120,rider,i/120.,5+i/120.,trial,event,world,"classic",{},.08);
    }
    check(player.end_manual() && !player.manual(),"end manual recording");
    auto latest=[&] {
        for (const auto& row:player.menu().rows) if (row.id.starts_with("ride-")) return row.id;
        return std::string{};
    };
    const auto id=latest();
    check(!id.empty() && fs::exists(player.share_path(id)),"manual file missing");
    check(player.begin_manual(),"second manual recording");
    player.record(.1,rider,0,0,trial,event,world);
    check(player.end_manual() && id!=latest(),"manual recording was overwritten");
    player.bind(dir.string(),world);
    check(player.open(id),"manual reload");
    near(player.duration_ms(),12000,"full ride beyond eight seconds");
    player.seek(5./12);
    near(player.rider().position.x,30,"manual midpoint");
    near(player.rider().fall_roll,.7,"fall roll");
    near(player.rider().crash_time,.3,"recovery");
    player.edit_route(PlaybackRouteAction::Mark,world);
    check(player.draft().marks.empty() && !player.draft().note.empty(),"crashed rider became a gate");
    player.command(PlaybackCommand::Camera);
    player.seek(.55);
    for(double aspect:{.58,1.6}) {
        RideCamera camera;
        const auto& cam=camera.roadside(player.anchor(),player.rider(),player.side(),world,aspect);
        near(cam.near_z,.08,"camera near");
        near(cam.tan_half_fov_y,std::tan((aspect<1?.83:.69)/2),"camera vertical FOV");
    }
    player.seek(1);
    near(player.rider().position.x,72,"exact last sample");
    player.stop();
}

void check_route_draft(MapWorldQuery& world,const fs::path& root) {
    using A=PlaybackRouteAction;
    TimeTrialSession trial;
    ActivitySession event;
    Playback p;
    p.bind(root.string(),world);
    Rider rider;
    rider.speed=10;
    Vec3 origin;
    bool found=false;
    for (auto& spawn:world.spawns()) {
        for (int turn=0;turn<16 && !found;++turn) {
            rider.heading=spawn.heading+turn*std::acos(-1.)/8;
            found=true;
            for (int i=0;i<=40;++i) {
                double x=spawn.x+i*std::cos(rider.heading),z=spawn.z+i*std::sin(rider.heading);
                if (!world.safe_to_ride(x,z,true,false) || world.flyover_at(x,z)) { found=false;break; }
            }
        }
        if (found) {origin={spawn.x,0,spawn.z};break;}
    }
    check(found,"no straight for playback route test");
    auto record=[&](bool jump,bool reset=false) {
        check(p.begin_manual(),"record for workshop");
        for (int i=0;i<=480;++i) {
            double dist=jump?(i<240?0.:40.):i/12.;
            double x=origin.x+dist*std::cos(rider.heading),z=origin.z+dist*std::sin(rider.heading);
            rider.position={x,world.ride_elevation(x,z)+kRoadY,z};
            rider.travel=dist;
            if (reset && i==241) p.cut_manual();
            p.record(1./120,rider,i/120.,0,trial,event,world);
        }
        check(p.end_manual(),"save for workshop");
        for (auto& row:p.menu().rows) if (row.id.starts_with("ride-")) {
            check(p.open(row.id) && p.can_mark_route(),"open recording in workshop");
            return p.share_path(row.id);
        }
        throw std::runtime_error("missing recording");
    };
    auto mark=[&](double fraction,size_t n,bool rejected=false) {
        p.seek(fraction);
        p.edit_route(A::Mark,world);
        check(!p.playing() && p.draft().marks.size()==n && p.draft().note.empty()!=rejected,
              "gate validation at "+std::to_string(fraction)+" "+p.draft().note);
    };
    record(true);
    mark(0,1);mark(1,1,true);
    check(p.draft().note.find("断点")!=std::string::npos,"jump crossed a gate");
    p.stop();
    const auto rejoined=record(false,true);
    p.bind(root.string(),world);
    const auto replay=read_playback(rejoined);
    check(p.open(replay.kind) && p.manual_cuts().size()==1,"rejoin playback reload");
    mark(0,1);mark(1,1,true);
    check(p.draft().note.find("断点")!=std::string::npos,"short reset crossed a gate");
    p.edit_route(A::Cancel,world);
    mark(.6,1);mark(1,2);
    p.stop();
    const auto file=record(false);
    check(p.manual_cuts().empty(),"rejoin cut leaked to next recording");
    const auto original=fs::last_write_time(file);
    mark(0,1);mark(0,1,true);mark(.1,1,true);mark(.5,2);mark(.2,2,true);
    p.edit_route(A::Save,world);
    check(!fs::exists(root/"routes"),"unconfirmed course saved");
    p.edit_route(A::Cancel,world);
    check(p.draft().marks.empty() && !fs::exists(root/"routes"),"cancelled draft saved");
    mark(0,1);mark(.5,2);mark(1,3);
    p.edit_route(A::Preview,world);
    check(p.map() && p.draft().preview,"no map preview");
    p.seek(.5);
    p.edit_route(A::Save,world);
    check(!p.draft().preview && p.draft().marks.size()==3 && !fs::exists(root/"routes"),
          "seek from preview left stale confirmation");
    p.edit_route(A::Preview,world);
    std::ofstream(root/"routes")<<"blocked";
    p.edit_route(A::Save,world);
    check(p.draft().marks.size()==3 && p.draft().preview && p.draft().note.find("失败")!=std::string::npos &&
          fs::is_regular_file(root/"routes"),"blocked save lost draft");
    fs::rename(root/"routes",root/"blocker");
    p.edit_route(A::Save,world);
    auto route=RouteStore(root.string()).load_route(world.campus(),"custom-1");
    check(route && route->gates.size()==3 && route->map_revision==world.map_revision() &&
          p.draft().marks.empty() && fs::last_write_time(file)==original && !fs::exists(root/"records"),
          "workshop retry or source preservation failed");
    mark(0,1);
    p.stop();
    check(p.draft().marks.empty() && !p.can_mark_route(),"draft survived exit");
}

CustomRoute straight(MapWorldQuery& world) {
    CustomRoute route;
    route.id="check";
    route.name="直道";
    route.campus=world.campus();
    route.map_revision=world.map_revision();
    for (double x:{0.,4.,8.}) route.gates.push_back(make_gate_from_pose({x,0,0},0));
    return route;
}

void traffic_recording(const fs::path& root,const std::string& campus) {
    MapWorldQuery world("assets/maps/"+campus+"/world.fzwq");
    TrafficSystem traffic;
    traffic.load("assets/traffic",world.campus());
    Playback player;
    player.bind(root.string(),world);
    TimeTrialSession trial;
    trial.set_save_root(root.string());
    trial.set_traffic_density(2);
    auto route=straight(world);
    trial.start_route(route,BudgetClass::Open,"day",{},1);
    Rider rider;
    rider.speed=1;
    ActivitySession event;
    auto start=[&](const char* paint) {
        traffic.reset_race(2,{},0,route.id,"forward:1:day:none",74013);
        trial.step(rider.position,rider,world,1000./120);
        player.record(1./120,rider,0,0,trial,event,world,paint,{},0,&traffic);
    };
    // Both attempts start at t=0 with the same recipe, but a distinct history.
    start("first");
    trial.retry(BudgetClass::Open,"day",{},1);
    start("classic");
    for (int i=1;i<=961 && trial.phase()!=TrialPhase::Finished;++i) {
        const auto prev=rider.position;
        const double t=i/120.;
        traffic.advance(t,rider,world);
        rider.position.x=t;
        trial.step(prev,rider,world,1000./120);
        player.record(1./120,rider,t,trial.elapsed_ms()*.001,trial,event,world,"classic",{},0,&traffic);
    }
    check(trial.phase()==TrialPhase::Finished && !traffic.actors().empty(),"dynamic traffic finish");
    const auto file=player.share_path("timed");
    const auto plan=traffic.race_record();
    check(!plan.empty() && read_playback(file).traffic_plan==plan,"traffic history on disk");
    const SkySample live_sky{};
    const RideFrame::Clocks clocks{11.,12.,13.,14.};
    const auto frame=[&](const Playback& source) {
        return RideFrame(source,rider,nullptr,live_sky,traffic,nullptr,nullptr,clocks);
    };
    {
        TrafficSystem saved;
        RecordedTick cursor;
        cursor.clock_sec=27.;
        cursor.traffic_sec=31.;
        Rider preview;
        const RideFrame section(player,rider,&preview,live_sky,traffic,&saved,&cursor,clocks);
        check(&section.shown==&preview && section.vehicles.source==&saved && section.places.source==&traffic &&
              section.vehicles.seconds==31. && section.places.seconds==31. && section.birds_time==27. &&
              section.actors_time==11. && section.display_time==12.,"section preview mixed its clocks or traffic");
    }
    auto verify=[&](Playback& p,const char* id) {
        check(p.open(id) && p.paint_id()=="classic" && p.traffic() && p.traffic()->race_record()==plan,
              "retry traffic history lost");
        auto& actors=p.traffic()->actors();
        check(actors.size()==traffic.actors().size(),"traffic count");
        for(double fraction:{.95,.1,0.,.51,1.}) {
            p.seek(fraction);
            near(p.traffic_time(),8*fraction,"traffic seek");
            const auto view=frame(p);
            check(&view.shown==&p.rider() && view.vehicles.source==p.traffic() && view.places.source==p.traffic() &&
                  view.vehicles.seconds==p.traffic_time() && view.places.seconds==p.traffic_time() &&
                  view.actors_time==p.scene_time() && view.display_time==p.scene_time() &&
                  view.sky==p.sky() && &view.audio_sky==(p.sky()?p.sky():&live_sky) &&
                  view.recorded_street().empty(),"playback frame did not follow seek");
            for (size_t i=0;i<actors.size();++i) {
                auto a=traffic_position(actors[i],p.traffic_time());
                auto b=traffic_position(traffic.actors()[i],p.traffic_time());
                check(bool(a)==bool(b),"traffic visibility");
                if (a && b) {
                    near(a->point.x,b->point.x,"traffic x");
                    near(a->point.z,b->point.z,"traffic z");
                    check(a->signal==b->signal && a->mesh==b->mesh,"traffic indication");
                }
            }
        }
        p.stop();
        const auto live=frame(p);
        check(!live.playback && &live.shown==&rider && live.sky==&live_sky &&
              live.vehicles.source==&traffic && live.vehicles.seconds==14. &&
              live.places.source==&traffic && live.places.seconds==13.,"live frame not restored after playback");
    };
    verify(player,"timed");
    player.bind(root.string(),world);
    verify(player,"timed");
    Playback guest;
    guest.bind((root/"guest").string(),world);
    guest.import_file(file,world);
    verify(guest,"friend:0");
    check(guest.open("friend:0"),"reopen shared timed ride");
    const auto follow=guest.view_generation();
    guest.command(PlaybackCommand::Camera);
    const auto first_shot=guest.view_generation();
    check(!same_view(follow,first_shot),"roadside camera reused follow view");
    guest.update(guest.duration_ms()*.0005-.008);
    check(same_view(first_shot,guest.view_generation()),"continuous roadside shot discarded history");
    const auto side=guest.side();
    guest.update(.016);
    check(side!=guest.side() && !same_view(first_shot,guest.view_generation()),
          "nearby roadside cut reused previous shot");
    const auto second_shot=guest.view_generation();
    guest.seek(.502);
    check(!same_view(second_shot,guest.view_generation()),"short timeline jump reused history");
    guest.stop();
    std::ifstream in(file,std::ios::binary);
    std::string line;
    std::getline(in,line);
    auto header=parse_json(line);
    const std::string tracks((std::istreambuf_iterator<char>(in)),{});
    const auto edited=root/"invalid-plan.jsonl";
    auto mismatch=plan;
    mismatch.at(4)=mismatch.at(4)=='1' ? '2' : '1';
    for (auto plan_data:{std::string("unknown"),std::string(350001,'a'),mismatch}) {
        header.set("trafficPlan",JsonValue::make_string(std::move(plan_data)));
        std::ofstream(edited,std::ios::binary)<<to_json_string(header)<<'\n'<<tracks;
        guest.import_file(edited,world);
        check(guest.open("friend:0") && !guest.traffic(),"invalid traffic should preserve ride only");
        const auto view=frame(guest);
        check(!view.vehicles.source && !view.places.source && view.recorded_street().size()==guest.street().size(),
              "invalid plan borrowed live traffic");
        near(guest.duration_ms(),8000,"ride duration without traffic");
        guest.stop();
    }
    traffic.reset("rush",{0,0,500},false,0,"course",3,11,3,"day",0,720,true);
    trial.enter_free_ride();
    check(player.begin_manual(),"traffic recording");
    for (int tick=0;tick<20;++tick) {
        const double t=20+tick*.1;
        for (const auto& car:traffic.actors()) {
            auto pose=traffic_position(car,t);
            if (pose && pose->opacity>0) {
                rider.position=pose->point;
                rider.position.y=traffic_elevation(world,*pose);
                break;
            }
        }
        player.record(.1,rider,t,t,trial,event,world,"classic",{},0,&traffic);
    }
    check(player.end_manual(),"save traffic observations");
    for (const auto& row:player.menu().rows) if (row.id.starts_with("ride-")) {
        guest.import_file(player.share_path(row.id),world);
        check(guest.open("friend:0") && !guest.street().empty(),"nearby traffic lost on disk");
        const auto view=frame(guest);
        check(!view.vehicles.source && view.recorded_street().data()==guest.street().data() &&
              view.recorded_street().size()==guest.street().size(),"manual replay lost recorded street objects");
        guest.stop();
    }
    std::cout<<"[PASS] "<<campus<<" retry, traffic replay, seek, reload, import and malformed traffic isolation\n";
}

void trail_recording(MapWorldQuery& world,const fs::path& root) {
    auto kit=trail::split({});
    kit.suspension[0]={-10,5};
    kit.suspension[1]={15,-20};
    kit.engaged=2;
    kit.items.push_back({"gear4","stock",15});
    for(auto& part:kit.items) {
        if(part.mount=="engine") part.key="rev";
        if(part.mount=="rearTyre") part.key="mud";
        if(part.mount=="fork") part.key="soft";
        if(part.mount=="shock") part.key="stiff";
        if(part.mount=="final") part.teeth=48;
    }
    DrivingTuning tuning;
    tuning.assembly=kit;
    tuning.front_brake_share=.6;
    const auto parts=project_assembly(tuning);
    const BikeStyle look{1,2,1,3,1};
    Playback player;
    player.bind(root.string(),world);
    TimeTrialSession trial;
    trial.set_save_root(root.string());
    trial.set_vehicle(VehicleId::Trail);
    trial.set_tuning(tuning);
    trial.start_route(straight(world),BudgetClass::Open,"day",parts,1,false);
    ActivitySession event;
    Rider r;
    r.vehicle=VehicleId::Trail;
    r.speed=10;
    for(int i=0;i<=130 && trial.phase()!=TrialPhase::Finished;++i) {
        auto prev=r.position;
        r.position.x=.1*i;
        trial.step(prev,r,world,10);
        player.record(.01,r,i*.01,i*.01,trial,event,world,"bay",{},0,nullptr,{},nullptr,look,parts,{},false,tuning);
    }
    check(trial.last_record() && trial.last_record()->tuning==tuning,"trail timed setup");
    auto verify=[&](Playback& pb,const char* type) {
        check(pb.open(type) && pb.look()==look && pb.paint_id()=="bay" && pb.rider().vehicle==VehicleId::Trail &&
              pb.parts()==parts && pb.tuning()==tuning,"motorcycle timed replay lost parts or look");
        pb.stop();
    };
    player.bind(root.string(),world);
    verify(player,"timed");
    Playback guest;
    guest.bind((root/"guest").string(),world);
    guest.import_file(player.share_path("timed"),world);
    verify(guest,"friend:0");
    std::cout<<"[PASS] motorcycle timed replay with hardware, appearance and import\n";
}

void run(MapWorldQuery& world,Playback& p,const std::string& root,double speed,bool team=false,
         std::optional<bool> expect_ghost={}) {
    const auto route=straight(world);
    Rider rider;
    rider.speed=speed;
    ActivitySession event;
    TimeTrialSession trial;
    trial.set_save_root(root);
    BikeParts parts;
    parts.tyres="slick";
    parts.frame="light";
    trial.start_route(route,BudgetClass::Open,"rain",parts,1,team);
    TrafficSystem traffic;
    RivalPose peer;
    peer.name="同行者";
    peer.seat=1;
    peer.motion={.12,.04,.18,.07,.23,.012,.016,.5};
    const auto skin=parse_skin(to_json_string(parse_json_file("tools/skin/example.json")));
    auto second=peer,third=peer;
    second.seat=2;second.skin=skin;second.paint="classic";
    third.seat=3;third.vehicle=VehicleId::Trail;third.name="三号";
    for (int i=0;i<=130;++i) {
        auto prev=rider.position;
        rider.position.x=speed*.01*i;
        peer.position={rider.position.x*.5,0,1};
        second.position={rider.position.x*.25,0,2};
        third.position={rider.position.x*.75,0,3};
        std::vector<RivalPose> peers;
        if(team && i>=3) {
            if(i<50 || i>=65)peers.push_back(peer);
            peers.push_back(second);
            peers.push_back(third);
            if(i>20)std::reverse(peers.begin(),peers.end());
        }
        const auto step=trial.step(prev,rider,world,10);
        if (step.gate_crossed && expect_ghost)
            check(step.split_delta_ms.has_value()==*expect_ghost,"mismatched gate comparison");
        if(i==1 && expect_ghost) {
            check(trial.pb_record() && trial.pb_record()->time_ms==800,"old time lost");
            check(trial.current_ghost(world).has_value()==*expect_ghost &&
                  trial.ghost_gap_meters(rider,world).has_value()==*expect_ghost,"live PB mismatch");
        }
        p.record(.01,rider,i*.01,i*.01,trial,event,world,"shared",WeatherKind(3),0,&traffic,skin,
                 team && i>=3 && (i<50 || i>=65)?&peer:nullptr,{1,2,1,0,1},parts,peers,false,{},
                 SkySample{std::fmod(1439.+i*.02,1440.),1,0,.8f,1,{i*.01,2},true});
        if (trial.phase()==TrialPhase::Finished) break;
    }
    check(trial.last_record().has_value() && p.open("timed"),"timed finish");
    if(expect_ghost) {
        check(!trial.last_was_new_pb() && trial.last_finish_delta_ms()==200,"old result not retained");
        check(p.comparing()==*expect_ghost && p.ghost().has_value()==*expect_ghost,"F2 PB mismatch");
        trial.retry(BudgetClass::Open,"rain",parts,0);
        check(trial.current_ghost(world).has_value()==*expect_ghost,"retry PB mismatch");
    }
    HudState result;
    result.race.result=&trial.last_record().value();
    check_hud(result,UiAction::Playback);
    near(p.data().main.duration(),8000/speed,"line crossing");
    check(p.traffic() && p.paint_id()=="shared" && p.parts()==parts && p.look()[1]==2,"presentation snapshot");
    if (team) {
        check(!p.ghost(),"no ghost before first packet");
        p.seek(.5);
        check(p.ghost() && p.data().peer==peer.name && !p.gap_ms(),"team track without invented splits");
        near(p.ghost()->position.x,2,"opponent mid-run");
        check(p.opponents().size()==3 && p.opponents()[2].vehicle==VehicleId::Trail,"all participants");
        const auto second_track=p.opponents()[1].display_track;
        check(second_track!=p.opponents()[0].display_track,"same-name replay tracks need distinct identities");
        near(p.ghost()->motion.front,.012,"suspension");
        near(p.ghost()->motion.foot,.5,"feet");
        const auto local_view=p.view_generation();
        p.command(PlaybackCommand::Switch);
        const auto peer_view=p.view_generation();
        check(!same_view(local_view,peer_view),"nearby peer must invalidate the old camera");
        near(p.rider().foot_step,.5,"switched feet");
        p.command(PlaybackCommand::Switch);
        check(!same_view(peer_view,p.view_generation()),"two same-name peers cannot share a view");
        near(p.rider().position.x,1,"same-name stable seat");
        check(p.skin()==skin && p.opponents().size()==3,"other viewpoint");
        p.command(PlaybackCommand::Switch);
        check(p.rider().vehicle==VehicleId::Trail,"motorcycle viewpoint");
        p.command(PlaybackCommand::Switch);
        p.seek(.7);
        check(!p.ghost() && p.opponents().size()==2,"no interpolation through lost connection");
        check(p.opponents()[0].display_track==second_track,"dropped peer changed another replay track");
    }
    p.stop();
}

void check_personal_best(MapWorldQuery& world,const fs::path& root) {
    Playback p;
    p.bind(root.string(),world);
    run(world,p,root.string(),10);
    const auto replay=p.share_path("timed");
    auto pending=replay;
    pending+=".tmp";
    std::error_code ec;
    fs::create_hard_link(replay,pending,ec);
    if(!ec) {
        const auto bytes=[&] {
            std::ifstream in(replay,std::ios::binary);
            check(in.good(),"read last timed replay");
            return std::string(std::istreambuf_iterator<char>(in),{});
        };
        const auto previous=bytes();
        run(world,p,root.string(),8);
        check(bytes()==previous && fs::equivalent(replay,pending),"temporary alias truncated timed replay");
        check(!p.menu().body.empty(),"missing replay write warning");
        check(p.share_path("timed").empty(),"failed write exported previous ride");
        fs::remove(pending);
        run(world,p,root.string(),8);
        check(bytes()!=previous && !fs::exists(pending),"replay retry after blocked write");
    } else {
        std::cout<<"[SKIP] replay hard links: "<<ec.message()<<'\n';
    }
    RouteStore store(root.string());
    const auto route=straight(world);
    const auto original=store.load_best(route,BudgetClass::Open,"rain",VehicleId::Bike).value();
    check(RouteStore::can_replay_record(original,route,VehicleId::Bike,world),"original PB replayable");
    auto compare=[&](RunRecord rec,bool expected) {
        check(store.save_best(route,rec,BudgetClass::Open,"rain",VehicleId::Bike),"stage old PB");
        const auto staged=store.load_best(route,BudgetClass::Open,"rain",VehicleId::Bike);
        check(staged && RouteStore::can_replay_record(*staged,route,VehicleId::Bike,world)==expected,"RouteStore replay check");
        Playback player;
        player.bind(root.string(),world);
        run(world,player,root.string(),8,false,expected);
        if(!expected) check(player.menu().body.find("未叠加影子")!=std::string::npos,"missing PB warning");
        const auto saved=store.load_best(route,BudgetClass::Open,"rain",VehicleId::Bike);
        check(saved && saved->time_ms==800,"slower attempt replaced original");
    };
    compare(original,true);
    auto changed=original;
    changed.map_revision.clear();
    compare(changed,false);
    changed.map_revision="obsolete";
    compare(changed,false);
    changed=original;
    changed.samples.at(1).t_ms=0;
    compare(changed,false);
    changed=original;
    changed.splits_ms.pop_back();
    compare(changed,false);
    changed=original;
    changed.samples.at(1).x=1e7;
    compare(changed,false);
}

void check_timed(MapWorldQuery& world,Playback& p,const std::string& root,const JsonValue& source) {
    run(world,p,root,8);
    run(world,p,root,10);
    check(p.open("timed") && p.comparing() && p.ghost(),"original PB retained after new best");
    for (const auto& item:source.at("gap").as_array()) {
        const auto& row=item.as_array();
        p.seek(row[0].as_number()/p.duration_ms());
        near(p.gap_ms().value(),row[1].as_number(),"interpolated gap");
    }
    using C=PlaybackCommand;
    p.seek(0);
    p.command(C::Next);
    check(!p.playing() && p.time_ms()==400,"next split");
    p.command(C::Switch);
    near(p.rider().speed,8,"PB selected");
    near(p.ghost()->speed,10,"ghost changed");
    p.command(C::Previous);
    p.command(C::Toggle);
    p.command(C::Rate);
    p.update(.25);
    near(p.time_ms(),500,"double speed");
    p.command(C::Map);
    p.update(.5);
    check(p.map() && !p.playing() && p.time_ms()==1000,"end pause");
    HudState view;
    view.journey.playback=&p;
    view.ride.world=&world;
    check_hud(view,UiAction::PlaybackSeek);
    p.command(C::Toggle);
    check(p.time_ms()==0 && p.playing(),"restart");
    p.command(C::Exit);
}

void check_chase(MapWorldQuery& world,Playback& p,const std::string& root) {
    Rider r;
    ActivitySession event;
    TimeTrialSession trial;
    CustomRoute route;
    route.id="chase";route.name="捉人测试";route.campus=world.campus();route.map_revision=world.map_revision();
    for(double x:{0.,4.,8.})route.gates.push_back(make_gate_from_pose({x,0,0},0));
    RivalPose peer;
    peer.seat=1;peer.name="一号";
    for(int round:{1,2,3,0,4,5}) {
        trial.start_route(route,BudgetClass::Open,"day",{},1,false,true);
        for(int i=0;i<=101;++i) {
            auto prev=r.position;
            r.position.x=i;
            peer.position.x=i+1;
            trial.step(prev,r,world,100,true);
            p.record(.1,r,i*.1,i*.1,trial,event,world,"classic",{},0,nullptr,{},
                     i>=30 && i<=40?nullptr:&peer,{},{},{},true);
        }
        if(round>3)p.finish_chase(round-3,1,0,{85000,85000,0,0},"逃脱");
        else p.finish_chase(round,0,0,{10000,10000,6900,-1});
    }
    p.bind(root,world);
    for(int i=1;i<=3;++i){
        check(p.open("chase:"+std::to_string(i)) && p.comparing() && p.duration_ms()==10000,"round archive");
        p.seek(.35);
        check(!p.ghost(),"cloak gap");
        p.command(PlaybackCommand::Next);
        check(p.time_ms()==6900,"catch time");
        p.command(PlaybackCommand::Switch);
        check(p.switched() && p.peer_name().find("逃跑")!=std::string::npos,"escapee viewpoint");
        p.seek(1);
        near(p.rider().position.x,102,"last opponent sample");
        p.stop();
    }
    check(!p.open("chase:0"),"unsettled round");
    for(auto slot:{"district:1","district:2"}){
        check(p.open(slot) && p.duration_ms()==85000 && p.data().title.find("逃脱")!=std::string::npos,
              "district archive separate from three chase rounds");
        p.stop();
    }
}

void delivery(MapWorldQuery& world,Playback& player) {
    ActivitySession event;
    TimeTrialSession trial;
    ActivityProgress progress;
    const auto& site=roadside_landmarks(world.campus(),world.map_revision()).front();
    Rider r;
    r.position={site.x+12,site.y,site.z};
    check(event.start_courier(world,r,progress,nullptr,site.id),"start delivery");
    for (int i=0;i<10;++i) {
        r.position.x-=1;
        auto e=event.step(.1,r,world,progress,nullptr);
        player.record(.1,r,i*.1,i*.1,trial,event,world);
        if (e.finished) break;
    }
    check(player.open("delivery") && player.data().finish=="已送达","delivery marker");
    HudState result;
    result.events.active=&event;
    result.events.progress=&progress;
    check_hud(result,UiAction::Playback);
    player.command(PlaybackCommand::Next);
    near(player.time_ms(),event.elapsed_ms(),"delivery time");
    near(player.rider().position.x,r.position.x,"delivery last sample");
    player.stop();
    for (bool fixed:{true,false}) {
        event.stop();
        r.position.x=site.x+100;
        check(event.start_courier(world,r,progress,nullptr,fixed?site.id:std::string_view{}),"timeout start");
        for (int i=0;i<2400 && event.running();++i) {
            event.step(.1,r,world,progress,nullptr);
            player.record(.1,r,i*.1,i*.1,trial,event,world);
        }
        check(event.phase()==ActivityPhase::Timeout && player.open_result(),"timeout result");
        near(player.duration_ms(),event.elapsed_ms(),"timeout duration");
        check(player.data().finish=="已超时" && player.target().has_value(),"timeout marker");
        player.stop();
        check(read_playback(player.share_path(fixed?"delivery":"courier")).record.finish=="已超时","timeout file");
    }
}
} // namespace

int main(int argc,char** argv) try {
    {
        RidePose pose;
        Rider r;
        r.vehicle=VehicleId::Trail;
        r.has_terrain_contact=true;
        r.heading=3.13;
        pose.before_step(r);
        r.heading=-3.13;
        r.position={.25,.02,0};
        r.travel=.25;
        r.lean=.04;
        r.terrain_contact.pitch=.06;
        const auto& half=pose.sample(r,.5);
        near(half.heading,std::acos(-1.),"heading across pi");
        near(half.position.y,.01,"terrain elevation");
        near(half.lean,.02,"display lean");
        near(half.terrain_contact.pitch,.03,"display pitch");
        near(r.position.x,.25,"simulation is unchanged");
        r.position.x=6;
        check(&pose.sample(r,.3)==&r,"do not interpolate relocations");
        pose.reset();
        check(&pose.sample(r,.3)==&r,"camera reset");
        // At 30 m/s even a single repeated physics pose is visible at 144 Hz.
        for (int hz : {60,90,144,165,240}) {
            int tick=0;
            r.position.x=r.travel=0;
            for (int i=1;i<=hz;++i) {
                const double clock=120.*i/hz;
                while (tick+1<=clock) {
                    pose.before_step(r);
                    r.position.x=r.travel=.25*++tick;
                }
                if (!tick) continue;
                const auto& view=pose.sample(r,clock-tick);
                near(view.position.x,(clock-1)*.25,"uniform visual speed");
                near(view.travel,view.position.x,"wheel synchronization");
            }
        }
    }
    check_menu();
    check_directory();
    const auto fixture=parse_json_file("tools/playback/reference.json");
    const auto dir=fs::temp_directory_path()/("forzero-playback-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(dir),"test directory");
    MapWorldQuery world("assets/maps/bloomsbury/world.fzwq");
    {
        Playback imported;
        const auto root=dir/"archived";
        imported.bind(root.string(),world);
        for (const auto* file:{"tools/playback/friend.ghost.json","tools/playback/workshop.ghost.json"}) {
            const auto archived=parse_json_file(file);
            auto course=archived.at("course");
            const auto& run=archived.at("run");
            const auto count=run.at("splits").as_array().size();
            imported.import_file(file,world);
            check(imported.open("friend:0") && !imported.comparing(),"archive must be presentation only");
            check(imported.data().title.find("bloomsbury-p6")!=std::string::npos,"lost source revision");
            near(imported.duration_ms(),run.at("time").as_number(),"archived duration");
            imported.stop();
            auto changed=archived;
            auto new_run=run;
            auto samples=run.at("samples").as_array();
            auto first=samples.front().as_array();
            first[1]=JsonValue::make_number(325);
            first[3]=JsonValue::make_number(112.5);
            samples.front()=JsonValue::make_array(std::move(first));
            new_run.set("samples",JsonValue::make_array(std::move(samples)));
            changed.set("run",std::move(new_run));
            const auto old_concourse=dir/"old-concourse.json";
            std::ofstream(old_concourse)<<to_json_string(changed);
            Playback refused;
            refused.bind(root.string(),world);
            refused.import_file(old_concourse,world);
            check(!refused.open("friend:0"),"regraded ground replayed as old terrain");
            if(course.has("routeCode")) {
                const auto route=RouteStore::resolve_route_code(
                    "R1.bloomsbury.n.bloomsbury-network-v1.forward.1.e1332r~1",world,{});
                check(route && route->layout=="1df22863" && route->route.gates.size()==count,
                      "workshop forward layout mismatch");
            }
            course.set("layout",JsonValue::make_string("12345678"));
            check(!RouteStore::match_archived_course(course,count,world),"different layout restored");
            course=archived.at("course");
            course.set("mapRevision",JsonValue::make_string("foreign"));
            check(!RouteStore::match_archived_course(course,count,world),"different map revision restored");
        }
        check(!imported.open("timed") && !fs::exists(root/"records"),"archive entered PB history");
        std::cout<<"[PASS] archived fixed and workshop ghosts, no ranking writes\n";
    }
    // Legacy records contain presentation samples only. Publishing a new
    // run must not reinterpret or overwrite their original bytes.
    for (int version:{1,2,3}) {
        const auto root=dir/("legacy-"+std::to_string(version));
        Playback recorder;
        recorder.bind(root.string(),world);
        run(world,recorder,root.string(),10);
        const auto original=recorder.share_path("timed");
        std::ifstream in(original);
        std::string line;
        std::getline(in,line);
        auto header=parse_json(line);
        in.close();
        header.set("version",JsonValue::make_number(version));
        std::ostringstream legacy;
        legacy<<to_json_string(header)<<"\n[2,800]\n";
        for (int ms:{0,800}) {
            legacy<<'['<<ms;
            for (int k=1;k<(version==1?21:22);++k) legacy<<','<<(k==3?ms:0);
            legacy<<"]\n";
        }
        legacy<<"[0]\n";
        std::ofstream(original,std::ios::binary)<<legacy.str();
        recorder.bind(root.string(),world);
        check(recorder.open("timed") && recorder.share_path("timed")==original,"legacy playback");
        recorder.seek(1);
        near(recorder.rider().position.x,800,"legacy motion altered");
        recorder.stop();
        run(world,recorder,root.string(),8);
        check(recorder.share_path("timed")!=original && read_playback(original).version==version,"legacy overwritten");
        recorder.bind(root.string(),world);
        check(recorder.open("timed") && read_playback(recorder.share_path("timed")).version==4,"new recording displaced");
        recorder.stop();
        for (auto id:{"ride-11","ride-12"}) {
            auto text=legacy.str();
            const auto at=text.find("\"timed\"");
            check(at!=std::string::npos,"legacy recording type");
            text.replace(at+1,5,id);
            std::ofstream(recorder.share_path(id),std::ios::binary)<<text;
        }
        recorder.bind(root.string(),world);
        for (auto id:{"ride-11","ride-12","ride-11"}) {
            check(recorder.open(id) && !recorder.can_mark_route() &&
                  read_playback(recorder.share_path(id)).version==version,"legacy recording not view-only");
            recorder.stop();
        }
        check(save_player_profile({},(root/"profile.json").string()),"legacy profile");
        ProfileArchive profiles(root);
        const auto zip=dir/("compat-"+std::to_string(version)+".zip");
        profiles.backup(zip);
        profiles.restore(zip);
        const auto restored=ProfileArchive(root).active();
        check(restored!=root && read_playback(restored/"playback"/original.filename()).version==version &&
              read_playback(restored/"playback"/recorder.share_path("timed").filename()).version==4,
              "archive lost one of two replay generations");
    }
    check_personal_best(world,dir/"pb");
    trail_recording(world,dir/"trail");
    traffic_recording(dir/"traffic","whut");
    traffic_recording(dir/"traffic-gdut","gdut");
    Playback p;
    p.bind(dir.string(),world);
    check_chase(world,p,dir.string());
    check_manual(world,p,dir);
    if (argc==1) {
        for (const auto& entry:official_maps) {
            const std::string id(entry.id);
            MapWorldQuery course("assets/maps/"+id+"/world.fzwq");
            check_route_draft(course,dir/"ride-to-route"/id);
            std::cout<<"[PASS] recording to course "<<id<<std::endl;
        }
    } else {
        check(argc>2 && std::string_view(argv[1])=="--draft-maps","expected --draft-maps and test worlds");
        for (int i=2;i<argc;++i) {
            MapWorldQuery course(argv[i]);
            check(course.preview(),"expected a compiled player map fixture");
            check_route_draft(course,dir/"ride-to-route"/std::to_string(i));
            std::cout<<"[PASS] recording to course "<<course.campus()<<"@"<<course.map_revision()<<std::endl;
        }
    }
    check_timed(world,p,dir.string(),fixture);
    delivery(world,p);
    p.bind(dir.string(),world);
    check(!p.open("clip") && p.open("delivery"),"only complete rides persist");
    p.stop();
    check(p.open("timed") && p.comparing() && !p.traffic() && p.paint_id()=="shared" &&
          p.look()[1]==2 && int(p.weather())==3 && p.parts().frame=="light" && p.skin() &&
          p.skin()->id=="sunset","disk reload");
    p.stop();
    run(world,p,dir.string(),10,true);
    p.bind(dir.string(),world);
    check(p.open("timed"),"multiplayer archive");
    p.seek(.5);
    check(p.sky() && p.sky()->heavy && p.sky()->rain==.8f && p.sky()->wind.z==2 &&
          p.sky()->wind.x>0 && p.sky()->wind.x<1 && (p.sky()->minute<1 || p.sky()->minute>=1439),
          "weather track lost or took the long way across midnight");
    check(p.opponents().size()==3 && p.opponents()[1].skin && p.opponents()[1].skin->id=="sunset","reloaded opponents");
    near(p.opponents()[0].motion.foot,.5,"reloaded foot");
    p.stop();
    const auto file=dir/"playback"/(local_stem(world.campus(),world.map_revision())+"_timed.jsonl");
    check(file!=dir/"playback"/"bloomsbury_timed.jsonl","old map recording would be overwritten");
    check(file!=dir/"playback"/(local_stem("bloomsbury","bloomsbury-p7")+"_timed.jsonl"),
          "previous university recording would be overwritten");
    check(p.share_path("timed")==file && p.share_path("../other").empty(),"shareable local rides");
    auto shared=dir/"friend.jsonl";
    fs::copy_file(file,shared);
    Playback guest;
    guest.bind((dir/"guest").string(),world);
    guest.import_file(shared,world);
    check(!guest.open("timed") && guest.open("friend:0"),"friend replay replaced local timing");
    guest.seek(.5);
    check(guest.opponents().size()==3 && guest.sky() && guest.sky()->heavy &&
          guest.opponents()[1].skin && guest.opponents()[1].skin->id=="sunset","shared replay lost weather or rider");
    guest.stop();
    fs::resize_file(shared,32);
    guest.import_file(shared,world);
    check(guest.open("friend:0") && !fs::exists(dir/"guest"/"records"),"bad replay replaced working import");
    guest.stop();
    std::ifstream in(file,std::ios::binary);
    std::string data((std::istreambuf_iterator<char>(in)),{});
    in.close();
    data.replace(data.find(world.map_revision()),world.map_revision().size(),"wrong");
    std::ofstream(file,std::ios::binary)<<data;
    p.bind(dir.string(),world);
    check(!p.open("timed") && !p.menu().rows.front().enabled && p.menu().rows.front().title.find("0:00.800")!=std::string::npos,
          "map mismatch retains original times");
    std::ofstream(file,std::ios::binary)<<data.substr(0,data.size()/2);
    p.bind(dir.string(),world);
    check(!p.open("timed") && !p.menu().body.empty() && p.open("delivery"),"damaged file isolation");
    fs::remove_all(dir);
    std::cout<<"[PASS] 1440 ride ticks, max JS difference "<<worst
             <<", roadside cameras, previous PB, 3 opponents, delivery, chase rounds, shared recordings, restart and bad saves\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
