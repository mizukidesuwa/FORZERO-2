#include "race/playback.hpp"
#include "engine/view_history.hpp"
#include "race/route_store.hpp"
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
void check_clip(MapWorldQuery& world,Playback& player,const JsonValue& source) {
    TimeTrialSession trial;
    ActivitySession event;
    Rider rider;
    for (int i=1;i<=1440;++i) {
        rider.position={std::min(1200,i)/20.,3,8};
        rider.speed=i<1200?6:0;
        rider.lean=i<1200?.31:std::max(0.,.31-(i-1200)*.01);
        rider.crash_time=rider.lean>=.005 && i>=1200?.1:0;
        rider.heading=i<800?3.13:-3.13;
        rider.travel=i/20.;
        rider.steering=.12;
        rider.pedal_phase=std::fmod(i*.04,2*kPi);
        rider.stand=.2;
        rider.tuck=.3;
        player.record(1./120,rider,i/120.,5+i/120.,trial,event,world,"classic",{},.08);
        if (i%120!=0) continue;
        const auto& row=source.at("samples").as_array().at(i/120-1).as_array();
        auto at=[&](int n){return row.at(n).as_number();};
        const auto label="clip tick "+std::to_string(i);
        check(i==at(0) && player.open("clip")==(at(1)>=1),label+" availability");
        if (!player.active()) continue;
        near(player.duration_ms()/1000,at(1),label+" duration");
        player.seek(.55);
        near(player.rider().position.x,at(2),label+" x");
        near(std::remainder(player.rider().heading-at(3),2*kPi),0,label+" heading");
        near(std::remainder(player.rider().pedal_phase-at(4),2*kPi),0,label+" pedal");
        near(player.scene_time(),at(5),label+" scene");
        near(player.traffic_time(),at(6),label+" traffic");
        near(player.brake_pitch(),.08,label+" brake");
        if (i>=1080) {
            check(player.side()==-1 && player.data().main.frames.size()==121,"shot change and ring capacity");
            RideCamera camera;
            for (double aspect:{.58,1.6}) {
                const auto& cam=camera.roadside(player.anchor(),player.rider(),player.side(),world,aspect);
                near(cam.near_z,.08,"camera near");
                near(cam.tan_half_fov_y,std::tan((aspect<1?.83:.69)/2),"camera vertical FOV");
            }
        }
        player.seek(1);
        near(player.rider().lean,at(7),label+" settled lean");
        player.stop();
    }
    rider.speed=6;
    rider.position.z+=80;
    for (int i=0;i<12;++i) player.record(1./120,rider,0,0,trial,event,world);
    check(!player.open("clip"),"teleport reset");
    rider.vehicle=VehicleId::Trail;
    for (int i=0;i<168;++i) player.record(1./120,rider,0,0,trial,event,world);
    check(player.open("clip") && player.rider().vehicle==VehicleId::Trail,"motorcycle clip");
    player.stop();
    player.clear_clip();
    for (int i=0;i<180;++i) {
        rider.position.x=i*.6;
        player.record(.1,rider,0,0,trial,event,world);
    }
    check(player.open("clip"),"slow clock");
    near(player.rider().position.x,59.4,"rolling clip boundary");
    player.seek(7.95/8);
    near(player.rider().position.x,107.1,"rolling clip tail");
    player.stop();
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
    auto verify=[&](Playback& p,const char* id) {
        check(p.open(id) && p.paint_id()=="classic" && p.traffic() && p.traffic()->race_record()==plan,
              "retry traffic history lost");
        auto& actors=p.traffic()->actors();
        check(actors.size()==traffic.actors().size(),"traffic count");
        for(double fraction:{.95,.1,0.,.51,1.}) {
            p.seek(fraction);
            near(p.traffic_time(),8*fraction,"traffic seek");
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
    };
    verify(player,"timed");
    player.bind(root.string(),world);
    verify(player,"timed");
    Playback guest;
    guest.bind((root/"guest").string(),world);
    guest.import_file(file,world);
    verify(guest,"friend:0");
    std::ifstream in(file,std::ios::binary);
    std::string line;
    std::getline(in,line);
    auto header=parse_json(line);
    const std::string tracks((std::istreambuf_iterator<char>(in)),{});
    const auto edited=root/"invalid-plan.jsonl";
    // Import historical openings through the same archive path as friends'
    // recordings. The rider track must still be playable after a mismatch.
    for (bool r2:{true,false}) {
        std::string previous=r2 ? "R2 " : "R3 ";
        const bool gdut=campus=="gdut";
        previous+=gdut ? "2683063677 1851637900 2 0 0 0 108" :
            r2 ? "3766992327 2049900846 2 -857.09900000000005 78.324299999999994 0.20176234000000001 75" :
                 "3766992327 2999839676 2 -857.09900000000005 78.324299999999994 0.20176234000000001 82";
        for (int n=gdut ? 108 : r2 ? 75 : 82;n;--n) previous+=" 0";
        header.set("trafficPlan",JsonValue::make_string(previous));
        std::ofstream(edited,std::ios::binary)<<to_json_string(header)<<'\n'<<tracks;
        guest.import_file(edited,world);
        check(guest.open("friend:0") && guest.traffic(),"historical traffic missing");
        guest.seek(.85);
        guest.seek(.15);
        check(guest.traffic()->race_record()==previous,"historical traffic changed after seek");
        guest.stop();
    }
    auto mismatch=plan;
    mismatch.at(4)=mismatch.at(4)=='1' ? '2' : '1';
    for (auto plan_data:{std::string("unknown"),std::string(350001,'a'),mismatch}) {
        header.set("trafficPlan",JsonValue::make_string(std::move(plan_data)));
        std::ofstream(edited,std::ios::binary)<<to_json_string(header)<<'\n'<<tracks;
        guest.import_file(edited,world);
        check(guest.open("friend:0") && !guest.traffic(),"invalid traffic should preserve ride only");
        near(guest.duration_ms(),8000,"ride duration without traffic");
        guest.stop();
    }
    std::cout<<"[PASS] "<<campus<<" retry, R2/R3/R4 traffic replay, seek, reload, import and malformed traffic isolation\n";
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
        fs::remove(pending);
        run(world,p,root.string(),8);
        check(bytes()!=previous && !fs::exists(pending),"replay retry after blocked write");
    } else {
        std::cout<<"[SKIP] replay hard links: "<<ec.message()<<'\n';
    }
    RouteStore store(root.string());
    const auto route=straight(world);
    const auto path=store.record_path(route,BudgetClass::Open,"rain",VehicleId::Bike);
    const auto original=store.load_best(route,BudgetClass::Open,"rain",VehicleId::Bike).value();
    check(RouteStore::can_replay_record(original,route,VehicleId::Bike,world),"original PB replayable");
    auto compare=[&](RunRecord rec,bool expected,bool omit_revision=false) {
        check(store.save_best(route,rec,BudgetClass::Open,"rain",VehicleId::Bike),"stage old PB");
        if(omit_revision) {
            auto json=parse_json_file(path);
            std::erase_if(json.obj_val,[](const auto& field){return field.first=="mapRevision";});
            std::ofstream(path)<<to_json_string(json);
        }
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
    compare(original,false,true);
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

void check_archive(MapWorldQuery& world,Playback& player,const fs::path& dir) {
    using J=JsonValue;
    auto ghost=parse_json_file("tools/playback/friend.ghost.json");
    const auto path=dir/"archive.json";
    const auto raw=to_json_string(ghost);
    player.import_file("tools/playback/friend.ghost.json",world);
    check(player.open("friend:0") && player.look()[0]==2 && player.look()[4]==1,"ghost import");
    near(player.duration_ms(),9000.4,"rounded final pose");
    near(player.rider().position.y,std::floor((world.ride_elevation(-40,-194)+.041)*1000+.5)/1000,"ghost elevation");
    const auto follow=player.view_generation();
    player.command(PlaybackCommand::Camera);
    const auto first_shot=player.view_generation();
    check(!same_view(follow,first_shot),"roadside camera reused follow view");
    player.update(player.duration_ms()*.0005-.008);
    check(same_view(first_shot,player.view_generation()),"continuous roadside shot discarded history");
    const auto side=player.side();
    player.update(.016);
    check(side!=player.side() && !same_view(first_shot,player.view_generation()),
          "nearby roadside cut reused previous shot");
    const auto second_shot=player.view_generation();
    player.seek(.502);
    check(!same_view(second_shot,player.view_generation()),"short timeline jump reused history");
    player.seek(1);
    near(player.rider().position.x,-63,"archive finish");
    player.stop();
    auto changed=ghost;
    auto course=ghost.at("course");
    course.set("layout",J::make_string("00000000"));
    changed.set("course",course);
    auto entry=[](std::string s){return J::make_object({{"replay",J::make_string(s)}});};
    auto archive=J::make_object({{"format",J::make_string("forzero-6-save")},{"version",J::make_number(1)},
                                {"friends",J::make_array({entry(to_json_string(changed)),entry(raw),entry("{")})}});
    std::ofstream(path,std::ios::binary)<<to_json_string(archive);
    player.import_file(path,world);
    check(player.menu().body.find("跳过 2")!=std::string::npos && !player.open("friend:1"),"archive isolation");
    auto run=ghost.at("run"),samples=run.at("samples");
    samples.arr_val.at(1).arr_val.at(2)=J::make_number(41);
    run.set("samples",samples);
    ghost.set("run",run);
    std::ofstream(path,std::ios::binary)<<to_json_string(ghost);
    player.import_file(path,world);
    check(player.menu().body.find("未找到")!=std::string::npos && player.open("friend:0"),"invalid height retains previous");
    player.stop();
    auto workshop=parse_json_file("tools/playback/workshop.ghost.json");
    auto route=workshop.at("course");
    const auto reverse=to_json_string(workshop);
    route.set("routeCode",J::make_string("R1.bloomsbury.n.bloomsbury-network-v1.forward.1.e1332r~1"));
    auto variant=route.at("variant");
    variant.set("direction",J::make_string("forward"));
    route.set("variant",variant);
    workshop.set("course",route);
    auto invalid=to_json_string(workshop);
    route.set("layout",J::make_string("1df22863"));
    workshop.set("course",route);
    archive.set("friends",J::make_array({entry(reverse),entry(invalid),entry(to_json_string(workshop))}));
    std::ofstream(path,std::ios::binary)<<to_json_string(archive);
    player.import_file(path,world);
    check(player.menu().body.find("跳过 1")!=std::string::npos && player.open("friend:0") &&
          player.data().title.find("反向")!=std::string::npos,"workshop reverse and mismatched geometry");
    player.stop();
    check(player.open("friend:1") && player.duration_ms()==18000,"workshop forward");
    player.stop();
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
}
} // namespace

int main() try {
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
    const auto fixture=parse_json_file("tools/playback/reference.json");
    const auto dir=fs::temp_directory_path()/("forzero-playback-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(dir),"test directory");
    MapWorldQuery world("assets/maps/bloomsbury/world.fzwq");
    check_personal_best(world,dir/"pb");
    trail_recording(world,dir/"trail");
    traffic_recording(dir/"traffic","whut");
    traffic_recording(dir/"traffic-gdut","gdut");
    Playback p;
    p.bind(dir.string(),world);
    check_archive(world,p,dir);
    check_chase(world,p,dir.string());
    check_clip(world,p,fixture);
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
    const auto file=dir/"playback"/"bloomsbury_timed.jsonl";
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
    // The previous native format stored exactly 21 values and one opponent.
    const std::string old=R"({"version":1,"campus":"bloomsbury","kind":"timed","revision":"bloomsbury-p6","title":"旧版","vehicle":"bike","paint":"classic","weather":0,"peer":"对手","parts":["stock","stock","stock","stock","stock"],"skin":""}
[2,0,1000]
[0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0]
[1000,1,1,1,0,0,0,1,0,1,0,0,0,0,0,0,0,0,0,0,0]
[2]
[0,0,0,0,0,2,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0]
[1000,1,1,2,0,2,0,2,0,2,0,0,0,0,0,0,0,0,0,0,0]
)";
    std::ofstream(file,std::ios::binary)<<old;
    p.bind(dir.string(),world);
    check(p.open("timed") && p.opponents().size()==1 && p.ghost() && p.ghost()->motion.foot==0,"v1 native recording");
    p.command(PlaybackCommand::Switch);
    near(p.rider().speed,2,"v1 native viewpoint");
    p.stop();
    std::ofstream(file,std::ios::binary)<<data.substr(0,data.size()/2);
    p.bind(dir.string(),world);
    check(!p.open("timed") && !p.menu().body.empty() && p.open("delivery"),"damaged file isolation");
    fs::remove_all(dir);
    std::cout<<"[PASS] 1440 ride ticks, max JS difference "<<worst
             <<", roadside cameras, previous PB, 3 opponents, delivery, chase rounds, workshop and legacy archives, restart and bad saves\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
