#include "race/practice_session.hpp"
#include "sim/bike_build.hpp"
#include "sim/ride_sky.hpp"
#include "render/graphics.hpp"
#include <iostream>
#include <stdexcept>

using namespace forzero;

namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void weather(const SimParams& params) {
    RideSky sky;
    check(sky.record_key()=="day" && sky.sample().road(params).grip_scale==1., "default road");
    sky.mode=SkyMode::Showers;
    const auto rain=sky.sample().road(params);
    check(sky.record_key()=="rain" && rain.grip_scale==params.weather_for("rain").grip_scale,"rain preset");
    sky.mode=SkyMode::Rain;
    check(sky.record_key()!="rain" && sky.sample().road(params).brake_scale<rain.brake_scale,"heavy rain");
    sky.set(1439,6,int(SkyMode::Changing),47);
    sky.advance(30.);
    const auto storm=sky.sample();
    check(sky.minute==119 && !storm.rain && storm.road(params).rain && storm.wet>0,
          "a shower should leave wet tarmac after midnight");
    sky.advance(58.);
    check(!sky.sample().road(params).rain && sky.sample().wet==0,"road did not dry out");
    sky.wind={5,1,true};
    const auto key=sky.record_key();
    sky.advance(.125);
    check(key==sky.at_start().record_key() && sky.at_start().wind_clock==0,
          "trial retry conditions changed");
    ++sky.wind.direction;
    check(key!=sky.record_key(),"wind direction lost from PB key");
}

void graphics() {
    GraphicsSettings settings;
    settings.load(95,0,-4);
    check(settings==GraphicsSettings{},"invalid graphics settings did not fall back");
    AutoGraphics automatic;
    auto drive=[](AutoGraphics& a,double seconds,double interval,bool active=true) {
        for(double t=0;t<seconds;t+=interval) a.sample(interval,.005,1./60.,active);
    };
    const auto start=automatic.choice();
    drive(automatic,10,.035,false);
    drive(automatic,2,1./60.);
    drive(automatic,.1,.1);
    check(automatic.choice()==start,"menu or one long frame reduced graphics");
    drive(automatic,5,.033);
    check(automatic.choice().quality!=start.quality,"render budget did not adapt to sustained pressure");
    drive(automatic,60,1./60.);
    check(automatic.choice()==start,"render budget did not recover");
    AutoGraphics fixed({GraphicsMode::Ultra,85,90});
    drive(fixed,30,.04);
    check(fixed.choice()==RenderChoice{GraphicsMode::Ultra,85},"manual GPU selection changed");
}

void riding(const SimParams& params, MapWorldQuery& map, VehicleId vehicle) {
    auto rider=make_vehicle_rider(vehicle,build_tuned_vehicle(vehicle,{},{}),params,map);
    rider.speed=6.;
    const double dt=params.clock.physics_step;
    auto coast=[&](double speed) {
        auto trial=rider;
        auto road=params.weather_for("day");
        road.wind={speed*std::cos(rider.heading),speed*std::sin(rider.heading)};
        move_cyclist(trial,{},dt,false,0,0,road,RideMode::Standard,true,map,params);
        return trial.speed;
    };
    check(coast(-8)<coast(0) && coast(0)<coast(8),"headwind/tailwind response");

    RideSky sky;
    sky.set(1439,6,int(SkyMode::Changing),35);
    sky.wind={6,3,true};
    PracticeSession trial;
    std::vector<Rider> before;
    for(int step=0;step<=480;++step) {
        before.push_back(rider);
        sky.advance(dt);
        auto sample=sky.sample();
        trial.record_pre_step(step,step*dt,step*params.clock.step_ms,rider,{},"weather",sample);
        move_cyclist(rider,{},dt,false,step*dt,step*params.clock.step_ms,sample.road(params),
                     RideMode::Standard,true,map,params);
    }
    const auto dry=params.weather_for("day");
    check(trial.anchor_section_from_history(2.,.8,rider,map,dry,RideMode::Standard,params),
          "failed to anchor windy sector");
    for(int retry=0;retry<2;++retry) {
        if(retry) check(trial.restart_section(rider,map,dry,RideMode::Standard,params),"restart");
        while(trial.phase()==PracticePhase::LeadInReplay)
            trial.step_lead_in(rider,map,dry,RideMode::Standard,params);
        const auto& target=before.at(trial.takeover_sim_tick());
        check(rider.position.x==target.position.x && rider.position.z==target.position.z &&
              rider.speed==target.speed && rider.wind_exposure==target.wind_exposure,
              "weather reconstruction diverged at takeover");
    }
}
} // namespace

int main() try {
    auto params=load_sim_params("baselines/hk-dam-r5/params.json");
    MapWorldQuery map("baselines/hk-dam-r5/world-tai-tam-tuk-r5.json",params.flyover_clearance);
    graphics();
    weather(params);
    for(auto vehicle:{VehicleId::Bike,VehicleId::Trail}) riding(params,map,vehicle);
    std::cout<<"[PASS] night weather, wet road, wind, PB separation and double takeover on both vehicles\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
