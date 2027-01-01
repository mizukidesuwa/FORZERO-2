#include "race/official_courses.hpp"
#include "race/rivals.hpp"
#include "race/workshop_network.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace forzero;
constexpr double dt=1./120;
void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

void test_draft(VehicleId vehicle) {
    RivalDraft state;
    GhostPose rider{{},0,9,0,0,vehicle};
    std::array<RivalPose,2> peers;
    peers[0].position={7,0,0};
    peers[1].position={5,0,0};
    peers[0].speed=peers[1].speed=8;
    const bool bike=vehicle==VehicleId::Bike;
    for (int j=0;j<180;j++) {
        auto effect=step_draft(state,rider,peers,dt,true);
        check(state.leader==1 && effect.drag==(bike?.76:.86) && effect.limit==(bike?1.045:1.027),"wake");
        peers[0].position.x=4;
    }
    // JS sums 180 increments to 0.9999999999999974, just below its 8-epsilon snap.
    check(state.charge==0.9999999999999974,"fixed step charge");
    step_draft(state,rider,peers,dt,true);
    check(state.charge==1,"charge");
    peers[1].position.z=1.51;
    auto boost=step_draft(state,rider,peers,dt,true);
    check(state.burst==1.5 && state.charge==0 && boost.thrust==(bike?1.30:1.10),"slingshot");
    check(step_draft(state,rider,peers,dt,false).thrust==0,"braking");
    state={};
    peers[0].position.y=2;
    peers[1].heading=3.14;
    check(step_draft(state,rider,peers,dt,true).limit==1 && state.leader<0,"invalid wake");
}

void compare(const CustomRoute& route, MapWorldQuery& world, VehicleId vehicle) {
    const auto path="build/rivals/"+route.campus+(vehicle==VehicleId::Bike?"-bike.bin":"-trail.bin");
    std::ifstream input(path,std::ios::binary);
    check(bool(input),path);
    Rider rider;
    rider.vehicle=vehicle;
    rider.position=route.start_pos;
    // The JS stationary observer in record() uses event.spawn, before ground elevation.
    rider.position.y=kRoadY;
    rider.heading=route.start_heading;
    RivalRace race;
    check(race.start(route,world,vehicle,3,1),"start");
    int tick=0;
    std::array<double,7> peak{};
    int first=-1;
    while (input.peek()!=EOF) {
        if (tick) race.step(rider,world,dt,0);
        for (const auto& p:race.poses()) {
            std::array<double,7> expected{};
            check(bool(input.read(reinterpret_cast<char*>(expected.data()),sizeof(expected))),"short reference");
            const double actual[]={p.position.x,p.position.y,p.position.z,p.heading,p.speed,p.progress,p.finished_ms};
            for (int j=0;j<7;j++) {
                const double error=std::abs(expected[j]-actual[j]);
                check(std::isfinite(error),"nonfinite");
                if (first<0 && error>1e-7) {
                    std::cout<<path<<" first difference at "<<tick<<" field "<<j<<" error "<<error<<"\n";
                    first=tick;
                }
                peak[j]=std::max(peak[j],error);
            }
        }
        tick++;
    }
    check(tick>0,"empty reference");
    std::cout<<path<<" ticks "<<tick<<" maximum errors";
    for (auto v:peak) std::cout<<" "<<v;
    std::cout<<"\n";
    check(first<0,"reference mismatch");
}

void test_workshop(MapWorldQuery& world, const std::vector<OfficialCourse>& courses) {
    const WorkshopNetwork network(parse_json_file("assets/maps/zzu/workshop.json"));
    const auto layout=network.build({"towerE","yuanN","yuanNW","core","coreN","eastHedgeE","suiE",
        "shoreNW","shoreN","wen","artsN","artsS","yu","towerE"});
    check(layout.status==WorkshopRoute::Status::Ready,"network layout");
    for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) for (bool reverse:{false,true}) {
        const int laps=reverse?2:1;
        const auto custom=layout.make_trial(world,"test","test",reverse,laps);
        const auto* compiled=find_official_course(courses,"clocktower-bay",reverse,laps);
        RivalRace live, authored;
        check(compiled && live.start(custom,world,vehicle,1,0) &&
              authored.start(compiled->route,world,vehicle,1,0),"workshop start");
        const auto gold=workshop_gold_ms(custom,world,vehicle);
        check(gold==compiled->targets(vehicle).gold_ms,"workshop gold");
        for (double best:{0.,*gold*1.2,*gold*.8}) {
            RivalRace previewed;
            check(previewed.start(custom,world,vehicle,1,3,best) &&
                  previewed.pace_basis()==rival_pace(*gold,3,best),"workshop personal pace");
        }
        Rider observer;
        observer.position=custom.start_pos;
        observer.heading=custom.start_heading;
        double peak=0;
        for (int i=0;i<120000 && !live.poses()[0].finished_ms;i++) {
            live.step(observer,world,dt,0);
            authored.step(observer,world,dt,0);
            peak=std::max(peak,std::abs(live.poses()[0].progress-authored.poses()[0].progress));
        }
        check(live.poses()[0].finished_ms>0,"workshop finish");
        check(peak<1e-7 && live.poses()[0].finished_ms==authored.poses()[0].finished_ms,"workshop reference");
        std::cout<<"Workshop "<<laps<<" lap maximum progress error "<<peak<<" m, finish difference "
                 <<live.poses()[0].finished_ms-authored.poses()[0].finished_ms<<" ms\n";
    }
}

void test_player(const CustomRoute& route, MapWorldQuery& world) {
    const auto params=load_sim_params("assets/physics/ride.json");
    RivalRace race;
    check(race.start(route,world,VehicleId::Bike,1,0),"player test start");
    Rider rider=make_cyclist(world);
    rider.position=route.start_pos;
    rider.heading=route.start_heading;
    const auto follow=[&](double gap) {
        const auto& p=race.poses()[0];
        auto pos=p.position;
        pos.x-=gap*std::cos(p.heading);
        pos.z-=gap*std::sin(p.heading);
        relocate_rider(rider,pos,p.heading,params);
        rider.speed=p.speed+2;
    };
    const auto hit=[&]() {
        follow(.8);
        double x=rider.position.x,z=rider.position.z;
        race.resolve(rider,x,z,4000,[](double,double){return true;});
    };
    hit();
    check(rider.rival_impacts==0,"protected grid");
    for (int i=0;i<480;i++) race.step(rider,world,dt,0);
    follow(5);
    rider.speed=8; // Below both speed caps so only rolling drag changes.
    Rider solo=rider;
    const auto advance=[&](Rider& player,RivalRace* pack) {
        move_cyclist(player,{},dt,false,4,4000,params.weather_for("day"),RideMode::Standard,true,
                     world,params,nullptr,4,pack);
    };
    advance(solo,nullptr);
    advance(rider,&race);
    check(rider.drafting && rider.draft_charge>0 && rider.speed>solo.speed && !solo.drafting,"player wake");
    hit();
    check(rider.rival_impacts==1,"contact");
    hit();
    check(rider.rival_impacts==1,"cooldown");
}
} // namespace

int main(int argc, char** argv) try {
    const bool reference=argc==2 && std::string(argv[1])=="--reference";
    test_draft(VehicleId::Bike);
    test_draft(VehicleId::Trail);
    for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
        RivalPose other;
        other.position={.06,0,.84};
        other.vehicle=vehicle;
        other.seat=1;
        PeerRide peers;
        peers.poses={&other,1};
        for (double lean:{0.,-.4,.4}) {
            Rider rider;
            rider.vehicle=vehicle;
            rider.lean=lean;
            rider.position.x=-.5;
            double x=0,z=0;
            peers.resolve(rider,x,z,0,[](double,double){return true;});
            check((z<0)==(lean>0),"banked peer contact");
        }
    }
    check(rival_pace(10000,3,0)==RivalPace{9000,false} &&
          rival_pace(10000,3,9200)==RivalPace{9000,false} &&
          rival_pace(10000,3,9000)==RivalPace{9000,false} &&
          rival_pace(10000,3,8950)==RivalPace{8950,true} &&
          rival_pace(10000,2,8950)==RivalPace{9000,false},"personal pace source");
    int runs=0;
    for (std::string campus:{"bloomsbury","tai-tam-tuk","shunde","shunde2","gdut","whut","zzu","yuehai"}) {
        const auto root="assets/maps/"+campus+"/";
        MapWorldQuery world(root+"world.fzwq");
        auto courses=load_official_courses(world,root+"official.json");
        if (std::filesystem::exists(root+"designed.json")) {
            auto extra=load_designed_courses(world,root+"designed.json");
            courses.insert(courses.end(),extra.begin(),extra.end());
        }
        if (campus=="zzu") test_workshop(world,courses);
        if (campus=="bloomsbury") test_player(courses.front().route,world);
        for (const auto& c:courses) for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
            if (reference && (c.base_id=="quad" || c.base_id=="tai-tam-endurance") && !c.reverse && c.laps==1)
                compare(c.route,world,vehicle);
            const auto run=rival_benchmark(c.route,vehicle);
            check(run && run->time_ms==c.targets(vehicle).benchmark_ms && run->splits_ms==c.targets(vehicle).splits_ms,
                  "benchmark "+c.route.route_code);
            RivalRace race;
            Rider rider;
            rider.position=c.route.start_pos;
            rider.heading=c.route.start_heading;
            rider.vehicle=vehicle;
            const int count=runs%3+1;
            check(race.start(c.route,world,vehicle,count,runs%4,run->time_ms,runs%2),"race "+c.route.route_code);
            check(race.pace_basis()==rival_pace(c.targets(vehicle).gold_ms,runs%4,run->time_ms),
                  "menu and actual pace differ "+c.route.route_code);
            check(int(race.poses().size())==count,"grid");
            const auto start=race.poses()[0].progress;
            for (int i=0;i<120;i++) race.step(rider,world,dt,0);
            check(race.poses()[0].progress>start,"launch");
            check(race.rank(rider,0,true,1000)==1,"finish rank");
            check(race.gate_ranks().size()==c.route.gates.size(),"missing standings");
            for (int i=c.route.first_timed_gate();i<int(c.route.gates.size());++i) {
                const bool last=i+1==int(c.route.gates.size());
                const int rank=race.rank(rider,i+1,last,1000);
                check(race.gate_ranks()[i]==0 && rank>=1 && rank<=count+1,"premature rank");
                race.record_gate(i,rider,last,1000);
                check(race.gate_ranks()[i]==rank,"gate standings differ from race");
            }
            race.clear();
            check(race.poses().empty() && race.gate_ranks().empty(),"clear");
            runs++;
        }
    }
    std::cout<<"Rival launch and benchmarks checked "<<runs<<" runs\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 1;
}
