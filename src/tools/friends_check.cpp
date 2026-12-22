#include "online/friends.hpp"
#include "online/friends_rules.hpp"
#include "race/workshop_network.hpp"
#include <array>
#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>

namespace {
using namespace forzero;
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
void check(bool ok,const std::string& detail) {
    if (!ok) throw std::runtime_error(detail);
}

struct Client {
    FriendsRoom room;
    TimeTrialSession trial;
    Rider rider;
    bool enabled(const BudgetContext& ctx,const std::string& id) const {
        for (auto& row:room.page(ctx).rows) if (row.id==id) return row.enabled;
        return false;
    }
    // Use real timing gates and the isolated race timer, with synthetic crossings.
    void finish(MapWorldQuery& world,double interval) {
        const auto& route=trial.active_route();
        while (trial.phase()==TrialPhase::Countdown) trial.step(rider.position,rider,world,1000./120);
        for (int i=route.first_timed_gate();i<int(route.gates.size());++i) {
            auto& gate=route.gates[i];
            auto p=gate.pos, f=gate.forward;
            rider.position={p.x+.1*f.x,p.y+gate.rise,p.z+.1*f.z};
            check(trial.step({p.x-.1*f.x,p.y+gate.rise,p.z-.1*f.z},rider,world,interval).gate_crossed,"missed gate");
        }
        check(trial.phase()==TrialPhase::Finished && trial.last_record() && !trial.pb_record(),"isolated race");
    }
};

void rules() {
    using namespace room_rules;
    for (const auto& scene:districts) {
        auto root=std::string("assets/maps/")+scene.map+"/";
        MapWorldQuery city(root+"world.fzwq");
        auto courses=load_official_courses(city,root+"official.json");
        check(district_scene(city.campus(),city.map_revision())==&scene &&
              find_official_course(courses,scene.course,false,1),"district catalog revision");
        for (int i:{0,1}) {
            DistrictRound r;
            auto& a=scene.zones[i];
            auto& b=scene.zones[i+2];
            check(!r.sample(scene,b.x,b.z,1) && !r.sample(scene,a.x,a.z,-1) &&
                  r.sample(scene,a.x,a.z,1000) && r.trigger==i && !r.sample(scene,a.x,a.z,2000) &&
                  !r.sample(scene,b.x,b.z,district_limit) && r.sample(scene,b.x,b.z,district_limit-1) &&
                  r.exit==i+2,"district zone order");
        }
    }
    State duel;
    duel.format=District;
    duel.players[0].here=duel.players[3].here=true;
    duel.begin_round();
    check(duel.hunter==0 && duel.district.runner==3 && !duel.settle(84999) &&
          duel.settle(85000) && duel.district.winner==0,"hunter wins on timeout");
    duel.begin_round();
    check(duel.hunter==3 && duel.district.runner==0,"duel rotation");
    duel.players[0].result=-1;
    check(duel.settle(15000) && duel.phase==Done && duel.score(0)==duel.score(3),"retirement and split result");
    GhostMotion m{1};
    std::istringstream legacy("");
    check(read_motion(legacy,m) && m.lean==0 && m.pedal==0,"legacy pose defaults");
    for (auto bad:{"0 0","0 0 0 0 0 0 0 0 0","0 0 2 0 0 0 0 0","0 0 0 0 999 0 0 0"}) {
        std::istringstream invalid(bad);
        check(!read_motion(invalid,m),"invalid motion");
    }
    ChaseLock lock;
    check(!lock.step(1,1,0) && !lock.step(1,1,450) && lock.step(1,1,650),"continuous chase lock");
    check(!lock.step(1,1,1101) && !lock.step(2,1,1280) && lock.step(2,.85,1281),"lock gap and instant catch");
    State s;
    s.phase=Tuning;
    s.format=Chase;
    s.random_budget=true;
    s.cap=300;
    for (auto& p:s.players) { p.here=true; p.ready=true; p.parts.tyres="race"; }
    s.players[1].ready=false;
    s.players[2].parts.gears="short";
    s.players[3].parts.sprint="rocket";
    check(!s.accepts(s.players[2].parts) && !s.accepts(s.players[3].parts),"reject over-budget and illegal");
    s.begin_round();
    check(s.hunter==0 && !s.players[0].stock && s.players[0].parts.tyres=="race","confirmed tuning");
    for (int i=1;i<4;++i) check(s.players[i].stock && s.players[i].parts==BikeParts{},"deadline fallback");
    s.players[1].result=59999;
    s.players[2].result=60000;
    check(!s.settle(119999) && s.settle(120000),"survival deadline");
    check(s.players[0].points==4 && s.players[1].points==0 && s.players[2].points==1 &&
          s.players[3].points==3 && s.players[3].wins==1 && s.score(0)>s.score(3),"chase points");
    s.begin_round();
    check(s.hunter==1,"rotate hunter");
    s.players[1].result=-1;
    check(s.settle(30000) && s.players[3].wins==2,"hunter retires");
    s.begin_round();
    s.players[0].result=s.players[1].result=11000;
    s.players[3].result=-1;
    check(s.hunter==2 && s.settle(11000) && s.phase==Done && s.players[2].points==9,"chase sweep bonus");
}

void run() {
    rules();
    const std::string root="assets/maps/bloomsbury/";
    MapWorldQuery world(root+"world.fzwq");
    const auto courses=load_official_courses(world,root+"official.json");
    WorkshopNetwork network(parse_json_file(root+"workshop.json"));
    auto bedford=network.build({"560.1,361.3","669.2,512.6"}).make_trial(world,"team-bedford","贝德福德短程");
    BudgetContext ctx{world,courses,&courses.front().route,VehicleId::Bike,{},false,0};
    auto owner=ctx;
    owner.parts=bike_presets().at(1).parts;
    std::array<Client,5> c;
    auto& host=c[0].room;
    auto skin=parse_skin(to_json_string(parse_json_file("tools/skin/example.json")));
    host.set_skin(skin);
    c[1].room.set_skin(skin);
    auto spin=[&](auto predicate,const std::string& why,int timeout=2500) {
        auto until=Clock::now()+std::chrono::milliseconds(timeout);
        do {
            for (auto& a:c) a.room.update(&a==&c[0]?owner:ctx,a.rider,a.trial);
            if (predicate()) return;
            std::this_thread::sleep_for(2ms);
        } while (Clock::now()<until);
        for (auto& a:c) std::cerr<<a.room.page(ctx).body<<"\n";
        throw std::runtime_error(why);
    };
    // Exercise the same async handshake as the game, supplying a second real map.
    {
        MapWorldQuery other("assets/maps/whut/world.fzwq");
        const auto local=load_official_courses(other,"assets/maps/whut/official.json");
        BudgetContext away{other,local,&local.front().route,VehicleId::Bike,{},false,0};
        auto& g=c[1].room;
        host.select("host",ctx);
        auto switch_map=[&](const BudgetContext& h,const BudgetContext& v,const std::string& map) {
            auto until=Clock::now()+2500ms;
            while (Clock::now()<until) {
                host.update(h,c[0].rider,c[0].trial);
                g.update(v,c[1].rider,c[1].trial);
                if (g.begin_map_load()==map) return;
                std::this_thread::sleep_for(2ms);
            }
            throw std::runtime_error("map request "+map);
        };
        g.select("join",away,host.invite());
        switch_map(ctx,away,"bloomsbury");
        check(g.loading_map() && !g.accept_map(other) && g.accept_map(world),"validate before upload");
        g.map_loaded(away);
        check(!g.active(),"cancel map transfer");
        spin([&]{return host.hud().find("1 人")!=std::string::npos;},"release failed map slot");
        g.select("join",away,host.invite());
        switch_map(ctx,away,"bloomsbury");
        g.map_loaded(ctx);
        spin([&]{return c[1].enabled(ctx,"ready");},"join from other map");
        host.select("ready",owner);
        g.select("ready",ctx);
        spin([&]{return c[0].enabled(ctx,"start");},"map ready");
        host.show_maps({{"whut","武理"}});
        host.select("map:whut",ctx);
        check(host.begin_map_load()=="whut" && host.accept_map(other),"host map selection");
        host.map_loaded(away);
        switch_map(away,ctx,"whut");
        g.map_loaded(away);
        for (int i=0;i<100 && !c[1].enabled(away,"ready");++i) {
            host.update(away,c[0].rider,c[0].trial);
            g.update(away,c[1].rider,c[1].trial);
            std::this_thread::sleep_for(2ms);
        }
        check(c[1].enabled(away,"ready") && !c[0].enabled(away,"start") &&
              g.page(away).subtitle.find(away.selected->name)!=std::string::npos,"map swap invalidates readiness");
        g.leave();
        host.leave();
    }
    // No route selection, preparation, or common vehicle is needed for a meet-up.
    {
        auto touring=owner;
        touring.selected=nullptr;
        auto visitor=ctx;
        visitor.vehicle=VehicleId::Trail;
        auto& guest=c[1].room;
        host.select("host",touring);
        guest.select("join",visitor,host.invite());
        auto roll=[&](double x) {
            auto until=Clock::now()+2500ms;
            c[1].rider.position.x=x;
            while (Clock::now()<until) {
                host.update(touring,c[0].rider,c[0].trial);
                guest.update(visitor,c[1].rider,c[1].trial);
                if (host.poses().size()==1 && guest.poses().size()==1 &&
                    host.poses().front().position.x==x && host.poses().front().vehicle==VehicleId::Trail &&
                    host.poses().front().skin && guest.poses().front().skin && guest.radar().size()==1) return;
                std::this_thread::sleep_for(2ms);
            }
            throw std::runtime_error("mixed vehicle ride without a race");
        };
        roll(3.);
        roll(7.);
        check(!host.racing() && !guest.take_launch() && c[1].enabled(visitor,"meet"),"free ride started a round");
        guest.leave();
        spin([&]{return host.poses().empty() && host.radar().empty();},"stale co-rider after leave");
        host.leave();
        c[1].rider={};
    }
    {
        const auto original=owner;
        owner.sky.set(1205,0,int(SkyMode::Rain),0);
        owner.sky.wind={4,6,true};
        auto kit=split_bike({},{});
        for(auto& item:kit.items) if(item.mount=="rearTyre") item.key="race";
        kit.items.push_back({"cog","stock",17});
        owner.tuning.assembly=kit;
        owner.tuning.front_brake_share=.65;
        owner.parts=project_assembly(owner.tuning);
        auto& guest=c[1].room;
        host.select("host",owner);
        guest.select("join",ctx,host.invite());
        spin([&]{return c[1].enabled(ctx,"ready");},"assembly room");
        host.select("custom",owner,"0");
        check(!c[0].enabled(owner,"ready"),"extra rear tyre or cog bypassed price");
        host.select("custom",owner,"1500");
        host.select("ready",owner);
        spin([&]{return guest.rival() && guest.rival()->tuning==owner.tuning;},"assembly preview");
        guest.select("ready",ctx);
        spin([&]{return c[0].enabled(owner,"start");},"assembly agreement");
        host.select("start",owner);
        auto start=host.take_launch();
        check(start && start->setup.tuning==owner.tuning,"host lost assembled drivetrain");
        c[0].trial.start_route(start->setup.route,start->setup.budget,"heavy",start->setup.parts,
                               start->countdown_ticks,false,true);
        spin([&]{return guest.racing();},"guest assembly start");
        auto opponent=guest.rival();
        auto launch=guest.take_launch();
        check(guest.environment()==owner.sky.at_start() && opponent && opponent->tuning==owner.tuning &&
              launch && launch->setup.tuning==ctx.tuning,"guest lost tuning or wind");
        guest.leave();
        host.leave();
        c[0].trial.enter_free_ride();
        owner.sky=original.sky;
        owner.parts=original.parts;
        owner.tuning=original.tuning;
    }
    {
        const auto original=owner;
        auto& guest=c[1].room;
        ctx.vehicle=owner.vehicle=VehicleId::Trail;
        c[0].rider.vehicle=c[1].rider.vehicle=ctx.vehicle;
        auto kit=trail::split({});
        kit.suspension[0]={-10,5};
        kit.suspension[1]={15,-20};
        for(auto& part:kit.items) {
            if(part.mount=="engine") part.key="torque";
            if(part.mount=="fork") part.key="soft";
            if(part.mount=="shock") part.key="stiff";
            if(part.mount=="rearTyre") part.key="mud";
        }
        kit.engaged=2;
        kit.items.push_back({"gear2","stock",27});
        owner.tuning.assembly=kit;
        owner.tuning.front_brake_share=.6;
        owner.parts=project_assembly(owner.tuning);
        host.select("host",owner);
        guest.select("join",ctx,host.invite());
        spin([&]{return c[1].enabled(ctx,"ready");},"trail assembly join");
        host.select("custom",owner,"509");
        check(!c[0].enabled(owner,"ready"),"partial motorcycle bill accepted");
        host.select("custom",owner,"510");
        host.select("ready",owner);
        spin([&]{return guest.rival() && guest.rival()->tuning==owner.tuning;},"trail assembly preview");
        guest.select("ready",ctx);
        spin([&]{return c[0].enabled(owner,"start");},"trail assembly ready");
        host.select("start",owner);
        auto start=host.take_launch();
        check(start && start->setup.tuning==owner.tuning && start->setup.vehicle==ctx.vehicle,
              "lost custom bike at race start");
        c[0].trial.set_vehicle(owner.vehicle);
        c[0].trial.set_tuning(owner.tuning);
        c[0].trial.start_route(start->setup.route,start->setup.budget,"day",start->setup.parts,start->countdown_ticks,false,true);
        spin([&]{return guest.racing();},"trail guest start");
        auto launch=guest.take_launch();
        check(launch && launch->setup.vehicle==ctx.vehicle && launch->setup.tuning==ctx.tuning &&
              guest.rival() && guest.rival()->tuning==owner.tuning,"mismatched guest setup");
        guest.leave();
        host.leave();
        c[0].trial.enter_free_ride();
        ctx.vehicle=owner.vehicle=original.vehicle;
        c[0].rider={};c[1].rider={};
        owner.parts=original.parts;
        owner.tuning=original.tuning;
        c[0].trial.set_vehicle(owner.vehicle);
        c[0].trial.set_tuning(owner.tuning);
        std::cout<<"[PASS] trail builds in a two-player room, 509 rejected, 510 accepted\n";
    }
    host.select("host",ctx);
    auto invitation=host.invite();
    check(invitation.starts_with("FZ2-1 127.0.0.1:"),"default listener must be loopback");
    c[1].room.select("join",ctx,"invalid invitation");
    check(!c[1].room.active(),"invalid invitation");
    auto wrong=invitation;
    wrong.back()=wrong.back()=='A'?'B':'A';
    c[1].room.select("join",ctx,wrong);
    spin([&]{return !c[1].room.active();},"wrong room code");
    host.select("ready",owner);
    check(!host.rival_parts(),"solo lobby has no opponent");
    check(!c[0].enabled(ctx,"start"),"cannot start solo");
    for (int i=1;i<4;++i) {
        c[i].room.select("join",ctx,invitation);
        spin([&]{return c[i].enabled(ctx,"ready");},"join");
        c[i].room.select("ready",ctx);
    }
    spin([&]{return c[0].enabled(ctx,"start") && host.hud().find("4 人")!=std::string::npos;},"everyone ready");
    spin([&]{return host.rival_parts()==ctx.parts && c[2].room.rival_parts()==owner.parts;},"prepared builds");
    c[4].room.select("join",ctx,invitation);
    spin([&]{return !c[4].room.active();},"fifth rider rejected");
    check(c[4].room.page(ctx).body.find("四人")!=std::string::npos,"full room feedback");

    ctx.selected=&bedford;
    owner.selected=&bedford;
    host.select("import",ctx,bedford.route_code+"\r\n");
    host.select("custom",ctx,"0");
    spin([&]{return c[2].room.cap()==0 && !c[0].enabled(owner,"ready") && c[1].enabled(ctx,"ready");},"zero budget");
    for (auto invalid:{"-1","20-3","1-","20a","2147483648","1-2-3",""}) {
        host.select("custom",ctx,invalid);
        check(host.cap()==0,"invalid custom budget discarded");
    }
    host.select("custom",ctx,"2147483647");
    spin([&]{return c[1].room.cap()==2147483647;},"custom maximum");
    host.select("format",ctx);
    host.select("weather",ctx);
    host.select("collision",ctx);
    host.select("traffic",ctx);
    host.select("mode",ctx);
    host.select("mode",ctx);
    host.select("budget",ctx);
    check(!c[0].enabled(ctx,"start"),"invalidate prior readiness");
    spin([&] {
        for (int i=0;i<4;++i) {
            auto p=c[i].room.page(ctx);
            if (p.subtitle.find("三局两胜")==std::string::npos || p.body.find("雨天")==std::string::npos ||
                 p.body.find("CAP 400")==std::string::npos || p.body.find("已准备")!=std::string::npos) return false;
        }
        return true;
    },"rules");
    check(!host.rival_parts() && !c[1].room.rival_parts(),"old builds invalidated");
    BudgetContext wrong_type=ctx;
    wrong_type.vehicle=VehicleId::Trail;
    check(!c[2].enabled(wrong_type,"ready") && c[2].enabled(wrong_type,"vehicle"),"reject wrong vehicle");

    for (int round=1;round<=2;++round) {
        for (int i=0;i<4;++i) c[i].room.select("ready",i==0?owner:ctx);
        spin([&]{return c[0].enabled(ctx,"start");},"ready");
        auto started=Clock::now();
        host.select("start",owner);
        spin([&] {
            bool all=true;
            for (int i=0;i<4;++i) {
                auto& client=c[i];
                if (auto launch=client.room.take_launch()) {
                    auto& s=launch->setup;
                    check(launch->countdown_ticks>0 && launch->countdown_ticks<=600,"start countdown");
                    check(launch->mode==RideMode::Advanced,"host ride mode");
                    check(s.route.route_code==bedford.route_code && s.traffic==1 && s.rain &&
                        s.budget==BudgetClass::Cap400 && s.vehicle==VehicleId::Bike,"launch mismatch");
                    client.rider.position=s.route.start_pos;
                    client.rider.speed=3+i;
                    client.rider.lean=.1;
                    client.rider.air_pitch=.2;
                    client.rider.stand=.3;
                    client.rider.tuck=.4;
                    client.rider.pedal_phase=-.5-i;
                    client.rider.has_suspension=true;
                    client.rider.suspension.front.travel=.06;
                    client.rider.suspension.rear.travel=-.07;
                    client.rider.foot_step=.8;
                    client.trial.start_route(s.route,s.budget,"rain",s.parts,launch->countdown_ticks,false,true);
                }
                all=all && client.room.racing() && client.trial.phase()==TrialPhase::Countdown;
            }
            return all;
        },"synchronized launch");
        spin([&]{
            for (int i=0;i<4;++i) {
                auto& peers=c[i].room.poses();
                if (peers.size()!=3) return false;
                int total=i+3;
                for (auto& r:peers) {
                    total+=int(r.speed);
                    check(r.seat!=i && r.seat>=0 && r.pose_age_ms>=0,"peer identity");
                    const auto& m=r.motion;
                    check(m.lean==.1 && m.pitch==.2 && m.stand==.3 && m.tuck==.4 &&
                          m.pedal==-.5-r.seat && m.front==.06 && m.rear==-.07 && m.foot==.8,"peer motion");
                    check(r.seat<=1 ? r.skin && r.skin->hash==skin->hash : !r.skin,"peer skin");
                }
                if (total!=18) return false;
            }
            return true;
        },"pose relay");
        const int seat=c[1].room.seat();
        c[1].room.reconnect();
        spin([&]{return c[1].room.reconnecting() && host.page(owner).body.find("重连中")!=std::string::npos;},"keep lost seat");
        spin([&]{return !c[1].room.reconnecting() && host.poses().size()==3 && c[1].room.poses().size()==3;},"restore live race");
        check(c[1].room.seat()==seat && !c[1].room.take_launch() && c[1].room.racing(),"resume without new launch");
        c[3].room.retire();
        spin([&]{return Clock::now()>=started+5050ms;},"countdown",6000);
        check(c[1].room.collision(),"collision rule");
        c[1].room.send_contact(2,7,0);
        c[1].room.send_contact(2,0,0);
        c[1].room.send_contact(2,3,-4);
        spin([&]{
            const auto contacts=c[2].room.take_contacts();
            if (contacts.empty()) return false;
            check(contacts.size()==1 && contacts.front().first==1 && contacts.front().second.x==3 &&
                  contacts.front().second.z==-4,"impulse validation");
            return true;
        },"guest to guest impulse");
        check(host.take_contacts().empty(),"impulses are private");
        c[2].room.reconnect(); // A finish reached in the gap must be submitted exactly once.
        for (int i=0;i<3;++i) c[i].finish(world,1000+std::min(i,1)*100);
        spin([&]{
            for (int i=0;i<4;++i) if (c[i].room.racing()) return false;
            return true;
        },"settle");
        for (int i=0;i<4;++i) {
            auto p=c[i].room.page(ctx);
            check(c[i].room.rival_parts()==(i==0?ctx.parts:owner.parts),"fastest opponent build");
            check(p.title==(round==2?"比赛结束":"本轮成绩"),"clinch");
            check(p.body.find(round==2?"2 胜  8 分":"1 胜  4 分")!=std::string::npos,"leader");
            check(p.body.find("退赛")!=std::string::npos,"retired");
            std::string tied=round==2?"0 胜  6 分":"0 胜  3 分";
            check(p.body.find(tied)!=std::string::npos && p.body.find(tied)!=p.body.rfind(tied),"tie ranking");
        }
    }
    host.select("again",ctx);
    spin([&]{return c[1].enabled(ctx,"ready");},"rematch");
    check(!host.rival_parts() && !c[1].room.rival_parts(),"new match discards last round's build");
    auto reverse=network.build({"560.1,361.3","669.2,512.6"}).make_trial(world,"team-bedford","贝德福德短程",true);
    owner.selected=&reverse;
    host.select("route",owner);
    spin([&]{return c[2].room.page(ctx).subtitle.ends_with("反向  1 圈");},"reverse workshop route");
    c[1].room.leave();
    spin([&]{return host.hud().find("3 人")!=std::string::npos;},"leave");
    host.select("ready",owner);
    for (int i:{2,3}) c[i].room.select("ready",ctx);
    spin([&]{return c[0].enabled(owner,"start");},"three remaining ready");
    host.select("start",owner);
    spin([&]{return c[2].room.racing() && c[3].room.racing();},"reverse start");
    for (int i:{0,2,3}) {
        auto launch=c[i].room.take_launch();
        check(launch && launch->setup.route.reversed && launch->setup.route.start_heading==reverse.start_heading &&
              launch->setup.route.route_code.find(".reverse.1.")!=std::string::npos,"reverse launch mismatch");
    }
    host.leave();
    spin([&]{return !c[2].room.active() && !c[3].room.active();},"host closes");

    owner.selected=ctx.selected;
    owner.parts=ctx.parts;
    auto& guest=c[1].room;
    auto connect=[&](int format) {
        host.select("host",ctx);
        for (int i=0;i<format;++i) host.select("format",ctx);
        guest.select("join",ctx,host.invite());
        spin([&]{return c[1].enabled(ctx,"ready");},"special lobby");
    };
    auto prepare=[&] {
        host.select("ready",ctx);
        guest.select("ready",ctx);
        spin([&]{return c[0].enabled(ctx,"start");},"special ready");
        host.select("start",ctx);
    };
    auto launch_both=[&] {
        spin([&]{return host.racing() && guest.racing();},"special start");
        for (int i:{0,1}) {
            auto next=c[i].room.take_launch();
            check(next.has_value(),"special launch");
            const auto& setup=next->setup;
            c[i].rider.position=setup.route.start_pos;
            c[i].rider.speed=0;
            c[i].trial.start_route(setup.route,setup.budget,"day",setup.parts,next->countdown_ticks,false,true);
        }
        check(c[0].trial.active_route().route_code==c[1].trial.active_route().route_code,"shared route draw");
    };
    connect(room_rules::Single);
    host.select("custom",ctx,"0-0");
    spin([&]{return guest.page(ctx).body.find("随机 ¥0 至 0")!=std::string::npos;},"custom random budget");
    prepare();
    spin([&]{return guest.cap()==0 && host.cap()==0;},"zero random amount");
    guest.select("ready",ctx);
    host.select("ready",ctx);
    launch_both();
    host.retire(); guest.retire();
    spin([&]{return !host.racing() && !guest.racing();},"custom settle");
    host.leave();
    spin([&]{return !guest.active();},"close custom");
    connect(room_rules::Blind);
    host.select("random",ctx);
    spin([&]{return guest.page(ctx).body.find("随机")!=std::string::npos;},"random budget");
    for (int i=0;i<3;++i) {
        prepare();
        spin([&]{return guest.page(ctx).title.starts_with("限时改车");},"timed tuning");
        check(host.cap()>=300 && host.cap()<=700 && guest.cap()==host.cap(),"same budget");
        auto costly=ctx;
        costly.parts={"race","long","power","aero","burst"};
        check(!c[1].enabled(costly,"ready"),"budget gate");
        guest.select("ready",ctx);
        host.select("ready",ctx);
        launch_both();
        check(c[0].trial.active_route().official,"blind draws local official course");
        host.retire(); guest.retire();
        spin([&]{return !host.racing() && !guest.racing();},"blind settle");
        check(guest.page(ctx).title==(i==2?"比赛结束":"本轮成绩"),"blind three rounds");
    }
    host.leave();
    spin([&]{return !guest.active();},"close blind");
    connect(room_rules::District);
    c[2].room.select("join",ctx,host.invite());
    spin([&]{return !c[2].room.active();},"district third rider rejected");
    check(c[2].room.page(ctx).body.find("两人")!=std::string::npos,"duel capacity");
    prepare();
    launch_both();
    auto& d=*room_rules::district_scene(world.campus(),world.map_revision());
    auto& runner=c[1].rider;
    check(host.chasing() && host.locked() && !guest.locked() && runner.position.x==d.x &&
          runner.position.z==d.z && !host.collision() && host.cap()<0,"district spawn and rules");
    auto enter=[&](int i) { runner.position={d.zones[i].x,0,d.zones[i].z}; };
    enter(2);
    spin([&]{return c[0].room.hud().find("再等 3 秒")!=std::string::npos;},"district countdown",6500);
    check(guest.radar().size()==2 && guest.hud().find("经过")!=std::string::npos,"exit requires trigger");
    enter(1);
    spin([&]{return host.radar().size()==1 && guest.hud().find("撤离")!=std::string::npos;},"district clue");
    enter(3);
    spin([&]{return !host.racing() && !guest.racing();},"district exit");
    check(guest.chase_result().caption.find(d.zones[3].name)!=std::string::npos &&
          host.page(ctx).body.find("1 胜  1 分")!=std::string::npos,"district escape score");
    prepare(); launch_both();
    check(guest.locked() && !host.locked(),"duel rotate over TCP");
    guest.retire();
    spin([&]{return !host.racing() && !guest.racing();},"district retirement");
    check(guest.page(ctx).title=="比赛结束" && guest.page(ctx).body.find("冠军")!=guest.page(ctx).body.rfind("冠军"),"duel tie");
    host.leave();
    spin([&]{return !guest.active();},"close district");
    connect(room_rules::Chase);
    prepare();
    auto started=Clock::now();
    launch_both();
    check(host.chasing() && guest.chasing() && host.locked() && !guest.locked(),"hunter release");
    const auto origin=c[0].rider.position;
    c[1].rider.position.x+=110;
    spin([&]{return host.poses().empty() && !host.radar().empty();},"far radar ping",5500);
    spin([&]{return c[1].enabled(ctx,"cloak");},"cloak available",5500);
    guest.select("cloak",ctx);
    spin([&]{return guest.hud().find("静默中")!=std::string::npos && host.radar().empty();},"cloaked radar");
    c[1].rider.position=origin;
    c[1].rider.position.y+=2;
    spin([&]{return !host.poses().empty() && !host.radar().empty();},"cloak does not hide nearby rider");
    spin([&]{return Clock::now()>=started+11200ms;},"six second runner lead",7500);
    check(!host.locked() && host.racing(),"height separation");
    c[1].rider.position=origin;
    spin([&]{return !host.racing() && !guest.racing();},"catch");
    check(guest.page(ctx).body.find("1 胜  3 分")!=std::string::npos,"catch and sweep");
    prepare();
    launch_both();
    check(!host.locked() && guest.locked(),"guest is next hunter");
    guest.retire();
    spin([&]{return !host.racing() && !guest.racing();},"hunter retirement");
    check(host.page(ctx).body.find("2 胜  6 分")!=std::string::npos,"survival scoring");
    host.leave();
    spin([&]{return !guest.active();},"close chase");
}
} // namespace

int main() {
    try {
        run();
        std::cout<<"[PASS] mixed cruising, assembled gear, weather, four TCP riders, cross-map join and switch, race reconnect, custom budgets, reverse course, builds, skins, pose and impulse relay, tie, DNF, BO3, rematch, blind, tuning, chase, cloak, six district scenes, escape, role swap, exit\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<"[FAIL] "<<e.what()<<'\n';
        return 1;
    }
}
