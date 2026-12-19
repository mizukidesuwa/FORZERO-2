#include "online/friends.hpp"
#include "race/workshop_network.hpp"
#include <array>
#include <chrono>
#include <iostream>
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

void run() {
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
    host.select("route",ctx);
    host.select("format",ctx);
    host.select("weather",ctx);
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
                for (auto& r:peers) total+=int(r.speed);
                if (total!=18) return false;
            }
            return true;
        },"pose relay");
        c[3].room.retire();
        spin([&]{return Clock::now()>=started+5050ms;},"countdown",6000);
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
}
} // namespace

int main() {
    try {
        run();
        std::cout<<"[PASS] four TCP riders, lobby, rules, reverse course, ready reset, builds, pose relay, tie, DNF, BO3, rematch, exit\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<"[FAIL] "<<e.what()<<'\n';
        return 1;
    }
}
