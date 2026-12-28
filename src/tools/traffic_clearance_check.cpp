#include "sim/traffic_clearance.hpp"
#include <array>
#include <iostream>
#include <stdexcept>

using namespace forzero::clearance;
static void require(bool ok,const char* why) {
    if (!ok) throw std::runtime_error(why);
}

int main() try {
    const Driver bike{.94,.34,5,5,2.5,1.2};
    const Driver car{2,.84,8,8,2.5,1.2};
    std::array road{Obstacle{10,-.9,0,.3,1.2,0,0,true,1}};
    auto small=solve(bike,road),large=solve(car,road);
    require(small.passing && small.target<0 && small.room>=2*bike.half_w &&
            small.room<2*car.half_w && !large.passing && large.limit<car.speed,"vehicle width");
    auto reverse=bike;
    reverse.lane=-bike.lane;
    road[0].side*=-1;
    require(solve(reverse,road).target==-small.target,"mirrored road");
    road[0].side*=-1;
    std::array both{road[0],Obstacle{35,-2.4,0,2,.84,-9}};
    require(!solve(bike,both).passing,"oncoming reservation");
    both[1].front=95;
    require(solve(bike,both).passing,"distant car excluded");
    both[1].front=-3;
    both[1].speed=8;
    require(!solve(bike,both).passing,"rear approach");
    both[1].dy=3;
    require(solve(bike,both).passing,"bridge traffic");
    both[0].dy=-3;
    require(solve(car,both).limit==car.cruise,"lower obstruction");
    both[0].dy=0;
    both[1]={4,0,0,2,.84,0,0,false,8};
    auto queue=solve(bike,both);
    require(!queue.passing && queue.waiting_for==8 && queue.brake==7,"queue priority");
    auto unknown=car;
    unknown.road_half_width=0;
    unknown.lane=5;
    road[0]={12,0,0,1.02,.52,0,0,true,-1};
    require(!solve(unknown,road).passing && solve(car,road).passing,"road data and stopped rider");
    road[0].half_w=4;
    require(!solve(car,road).passing && solve(car,road).room==0,"blocked road");

    // Advance at the same cadence as a live consumer. Test actual swept
    // separation and restart order across a queue of independently driven cars.
    struct Car { Driver driver; double position; };
    std::array cars{Car{car,0},Car{car,-16},Car{car,-32}};
    std::array<int,3> restart{};
    constexpr double dt=.2;
    for (int step=0;step<120;++step) {
        const auto before=cars;
        for (int i=0;i<3;++i) {
            auto& [d,x]=cars[i];
            auto ahead=road[0];
            ahead.front=22-x;
            if (i) ahead={before[i-1].position-x,0,0,car.half_l,car.half_w,before[i-1].driver.speed};
            const auto r=solve(d,{&ahead,i || step<60?1u:0u});
            const double v=next_speed(d,r,dt);
            require(v>=0 && v<=d.speed+1.65*dt+1e-8 && v>=d.speed-7*dt-1e-8,"acceleration");
            if (step==59) require(v==0 && r.blocked,"settled queue");
            if (step>=60 && v>0 && !restart[i]) restart[i]=step;
            d.speed=v;
            x+=dt*v;
            if (i) require(cars[i-1].position-x>2*car.half_l,"queue overlap");
            else if (step<60) require(x+car.half_l<22-ahead.half_l,"missed stop");
        }
    }
    require(restart[0]==60 && restart[1]>restart[0] && restart[2]>restart[1] &&
            cars.back().driver.speed>7,"ordered restart");

    // Pass a cluster without clipping it or steering back before the rear clears.
    auto rider=bike;
    double distance=0,peak=0;
    for (int step=0;step<60;++step) {
        const std::array cluster{Obstacle{12-distance,-rider.shift,0,.3,.3,0,0,true},
                                 Obstacle{15-distance,-rider.shift-.3,0,.3,.4,0,0,true}};
        const auto command=solve(rider,cluster);
        const double shift=next_shift(rider,command);
        require(std::abs(shift-rider.shift)<=lateral_rate*dt+1e-8,"lateral discontinuity");
        rider.shift=shift;
        rider.speed=next_speed(rider,command);
        distance+=rider.speed*dt;
        peak=std::max(peak,std::abs(shift));
        require(std::abs(shift+bike.lane)+bike.half_w<bike.road_half_width,"road edge");
        if (std::abs(12-distance)<bike.half_l+.3) require(std::abs(shift)>.3+bike.half_w,"first contact");
        if (std::abs(15-distance)<bike.half_l+.3) require(std::abs(shift+.3)>.4+bike.half_w,"second contact");
    }
    require(peak>.64 && distance>30 && rider.shift==0,"pass and return");

    // A following car must not keep the lead car trapped after oncoming
    // traffic clears. It can steer only as it moves forward.
    auto lead=car;
    double position=0;
    bool waited=false,restarted=false;
    for (int i=0;i<100;++i) {
        const std::array lane{Obstacle{24-position,-lead.shift,0,.95,.52,0,0,true,-1},
                              Obstacle{98-i*1.6-position,-2*lead.lane-lead.shift,0,2,.84,-8},
                              Obstacle{-6,-lead.shift,0,2,.84,lead.speed+.2}};
        const auto command=solve(lead,lane);
        const double shift=next_shift(lead,command);
        const double speed=next_speed(lead,command);
        if (speed==0) {
            require(!restarted && shift==lead.shift,"unexpected stop or stationary slide");
            waited=true;
        }
        if (waited && speed>0) restarted=true;
        position+=speed*dt;
        lead.shift=shift;
        lead.speed=speed;
        if (std::abs(24-position)<car.half_l+.95) require(std::abs(shift)>car.half_w+.52,"rider overlap");
        if (std::abs(98-(i+1)*1.6-position)<2*car.half_l)
            require(std::abs(shift+2*car.lane)>2*car.half_w,"oncoming overlap");
    }
    require(waited && restarted && position>35 && lead.shift==0,"yield and restart");

    // Opposing traffic first enters the observation radius on approach.
    // Test both waiting for it and clearing before a later arrival.
    for (double start:{120.,140.,180.,220.}) {
        auto driver=car;
        double p=0;
        for (int i=0;i<160 && p<48;++i) {
            const double incoming=start-10*i*dt;
            const std::array lane{Obstacle{28-p,-driver.shift,0,.95,.52,0,0,true},
                                  Obstacle{incoming-p,-2*driver.lane-driver.shift,0,2,.84,-10}};
            auto r=solve(driver,{lane.data(),lane[1].front<=120 ? 2u : 1u});
            driver.shift=next_shift(driver,r);
            driver.speed=next_speed(driver,r);
            p+=driver.speed*dt;
            if (std::abs(incoming-10*dt-p)<2*driver.half_l)
                require(std::abs(driver.shift+2*driver.lane)>2*driver.half_w,"unsafe return timing");
            if (std::abs(28-p)<driver.half_l+.95)
                require(std::abs(driver.shift)>driver.half_w+.52,"obstacle hit during merge");
        }
        require(p>=48 && driver.shift==0,"aborted pass never resumed");
    }
    std::cout<<"clearance, filtering, continuous pass and queue restart passed\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
