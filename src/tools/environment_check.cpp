#include "race/player_profile.hpp"
#include "race/practice_session.hpp"
#include "sim/bike_build.hpp"
#include "sim/ride_sky.hpp"
#include "render/graphics.hpp"
#include "render/tire_effects.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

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
    check(sky.record_key()=="rain" && rain.rain && rain.grip_scale>.9 && rain.grip_scale<.97 &&
          rain.brake_scale>.9 && rain.brake_scale<1,"shower grip and braking");
    sky.mode=SkyMode::Rain;
    const auto heavy=sky.sample().road(params);
    check(sky.record_key()=="heavy" && heavy.rain && heavy.wetness>rain.wetness &&
          heavy.grip_scale<rain.grip_scale && heavy.brake_scale<rain.brake_scale,"heavy rain");
    sky.set(1439,6,int(SkyMode::Changing),47);
    const auto peak=sky.sample().road(params);
    check(peak.grip_scale>heavy.grip_scale && peak.grip_scale<rain.grip_scale,"moving rain front");
    sky.advance(30.);
    const auto storm=sky.sample();
    check(sky.minute==119 && !storm.rain && storm.road(params).rain && storm.wet>0 &&
          storm.road(params).grip_scale>peak.grip_scale && storm.road(params).grip_scale<1,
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

bool same_except_air_motes(const RenderChoice& a, const RenderChoice& b) {
    const auto ba=a.budget(), bb=b.budget();
    return a.quality==b.quality && a.scale==b.scale && a.custom==b.custom &&
           ba.near_shadow==bb.near_shadow && ba.far_shadow==bb.far_shadow &&
           ba.mirror_scale==bb.mirror_scale && ba.mirror_edge==bb.mirror_edge &&
           ba.mirror_interval==bb.mirror_interval && ba.fade_start==bb.fade_start &&
           ba.fade_end==bb.fade_end && ba.ao_step==bb.ao_step &&
           ba.volume==bb.volume && ba.full_bloom==bb.full_bloom && ba.far_focus==bb.far_focus;
}

void graphics(const SimParams& params, MapWorldQuery& map) {
    GraphicsSettings settings;
    settings.load(95,0,-4);
    check(settings==GraphicsSettings{},"invalid graphics settings did not fall back");
    check(!settings.air_motes && !RenderChoice{}.air_motes,"air motes must be opt-in");
    AutoGraphics automatic;
    auto drive=[](AutoGraphics& a,double seconds,double interval,bool active=true) {
        for(double t=0;t<seconds;t+=interval) a.sample(interval,.005,1./60.,active);
    };
    const auto start=automatic.choice();
    using Q=FxaaQuality;
    check(start.details().fxaa==Q::High,"auto FXAA did not start at high");
    for(auto [mode,level]:{std::pair{GraphicsMode::Economy,Q::Low}, {GraphicsMode::Standard,Q::Medium},
                          {GraphicsMode::Clear,Q::High}, {GraphicsMode::Ultra,Q::Ultra}})
        check(RenderChoice{mode}.details().fxaa==level,"incorrect preset FXAA");
    for(auto [preset,pixels]:{std::pair{FsrMode::UltraQuality,1477u},{FsrMode::Quality,1280u},
                             {FsrMode::Balanced,1129u},{FsrMode::Performance,960u}}) {
        for(auto algorithm:{FsrAlgorithm::Fsr1,FsrAlgorithm::Fsr31}) {
            GraphicsSettings g;
            g.fsr=preset;
            g.fsr_algorithm=algorithm;
            g.scale=90;
            AutoGraphics test(g);
            drive(test,20,.033);
            check(test.choice().scene_edge(1920)==pixels && test.choice().quality==GraphicsMode::Economy &&
                  test.choice().fsr_algorithm==algorithm,"Auto pressure changed fixed FSR settings");
            drive(test,60,1./60.);
            check(test.choice().scene_edge(1920)==pixels && test.choice().quality==GraphicsMode::Clear &&
                  test.choice().fsr_algorithm==algorithm,"Auto recovery changed fixed FSR settings");
        }
    }
    AutoGraphics pressure;
    drive(pressure,4,.033);
    check(pressure.choice().quality==GraphicsMode::Standard && pressure.choice().scale<100 &&
          pressure.choice().details().fxaa==Q::Medium,"auto FXAA changed with scale");
    drive(pressure,20,.033);
    check(pressure.choice().quality==GraphicsMode::Economy && pressure.choice().details().fxaa==Q::Low,
          "auto FXAA did not reach low");
    drive(automatic,10,.035,false);
    drive(automatic,2,1./60.);
    drive(automatic,.1,.1);
    check(automatic.choice()==start,"menu or one long frame reduced graphics");
    drive(automatic,5,.033);
    check(automatic.choice().quality!=start.quality,"render budget did not adapt to sustained pressure");
    drive(automatic,60,1./60.);
    check(automatic.choice()==start,"render budget did not recover");

    // Differential trajectory: toggling air motes via toggle_air_motes must not
    // disturb tier, scale, budgets, timers, or transition timing vs untouched control.
    GraphicsSettings toggled_settings{};
    AutoGraphics toggled(toggled_settings), control(toggled_settings);
    for(int i=0;i<200;++i) {
        toggled.sample(1./30.,1./30.,1./60.,true);
        control.sample(1./30.,1./30.,1./60.,true);
    }
    const auto pre_toggle=control.choice();
    check(pre_toggle.quality!=start.quality && pre_toggle.scale<start.scale,
          "expected auto graphics to downgrade tier and scale before air motes toggle");
    check(toggled.choice()==control.choice(),"identical auto controllers diverged before toggle");

    toggle_air_motes(toggled_settings,toggled);
    check(toggled_settings.mode==GraphicsMode::Auto && toggled_settings.air_motes &&
          toggled.choice().air_motes && !control.choice().air_motes,
          "air motes toggle did not flip only preference and active flag");
    check(same_except_air_motes(toggled.choice(),control.choice()),
          "turning air motes on altered auto graphics state or budget");

    std::vector<int> toggled_changes, control_changes;
    auto prev_t=toggled.choice(), prev_c=control.choice();
    int frame=0;
    auto step_pair=[&](double interval,double work,bool expect_motes) {
        toggled.sample(interval,work,1./60.,true);
        control.sample(interval,work,1./60.,true);
        const auto cur_t=toggled.choice(), cur_c=control.choice();
        check(cur_t.air_motes==expect_motes && !cur_c.air_motes,"air motes flag drifted during sampling");
        check(same_except_air_motes(cur_t,cur_c),
              "air motes toggle caused auto graphics trajectory to diverge");
        if(cur_t.quality!=prev_t.quality || cur_t.scale!=prev_t.scale) toggled_changes.push_back(frame);
        if(cur_c.quality!=prev_c.quality || cur_c.scale!=prev_c.scale) control_changes.push_back(frame);
        prev_t=cur_t;
        prev_c=cur_c;
        ++frame;
    };
    for(int i=0;i<240;++i) step_pair(1./30.,1./30.,true);
    check(!control_changes.empty() && toggled_changes==control_changes,
          "continued-pressure tier transition timing changed after turning air motes on");

    const auto pressure_changes=control_changes.size();
    for(int i=0;i<300;++i) step_pair(1./60.,.005,true);
    toggle_air_motes(toggled_settings,toggled);
    check(!toggled_settings.air_motes && toggled.choice()==control.choice(),
          "turning air motes back off diverged from control during recovery");
    prev_t=toggled.choice();
    for(int i=0;i<6000;++i) step_pair(1./60.,.005,false);
    check(control_changes.size()>pressure_changes && toggled_changes==control_changes,
          "recovery transition timing changed after toggling air motes");
    check(toggled.choice()==start && control.choice()==start,
          "auto graphics did not fully recover after air motes toggles");

    // Manual tiers remain locked when toggling air motes under pressure.
    for(auto mode:{GraphicsMode::Economy,GraphicsMode::Standard,GraphicsMode::Clear,GraphicsMode::Ultra}) {
        GraphicsSettings manual{mode,85,90};
        AutoGraphics fixed(manual);
        drive(fixed,15,.04);
        toggle_air_motes(manual,fixed);
        check(manual.air_motes && fixed.choice()==RenderChoice{mode,85,{},true},
              "manual tier changed unexpectedly when enabling air motes");
        drive(fixed,15,.04);
        toggle_air_motes(manual,fixed);
        check(!manual.air_motes && fixed.choice()==RenderChoice{mode,85,{},false},
              "manual tier changed unexpectedly when restoring air motes");
    }

    // Custom preset preserves every detail field across air motes toggles.
    GraphicsSettings custom{GraphicsMode::Custom,85,60};
    custom.custom={GraphicsMode::Economy,GraphicsMode::Ultra,GraphicsMode::Standard,1,0,false,Q::Off};
    AutoGraphics custom_ctrl(custom);
    toggle_air_motes(custom,custom_ctrl);
    drive(custom_ctrl,15,.04);
    check(custom.air_motes &&
          custom_ctrl.choice()==RenderChoice{GraphicsMode::Custom,85,custom.custom,true},
          "custom preset changed unexpectedly when enabling air motes");
    toggle_air_motes(custom,custom_ctrl);
    check(!custom.air_motes &&
          custom_ctrl.choice()==RenderChoice{GraphicsMode::Custom,85,custom.custom,false},
          "custom preset changed unexpectedly when restoring air motes");

    // Reset defaults restores Auto 100% with air motes disabled.
    GraphicsSettings reset{};
    AutoGraphics reset_ctrl(reset);
    check(reset.mode==GraphicsMode::Auto && reset.scale==100 && reset.fps==0 && !reset.air_motes &&
          reset_ctrl.choice()==start,"reset did not restore default air motes and auto mode");

    // Persistence round-trip for both states.
    struct TempFile {
        std::filesystem::path path;
        ~TempFile() { std::error_code ec; std::filesystem::remove(path,ec); }
    } tmp{std::filesystem::temp_directory_path() /
          ("forzero_env_graphics_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json")};
    PlayerProfile saved;
    saved.graphics=custom;
    saved.graphics.air_motes=false;
    check(save_player_profile(saved,tmp.path.string()),"failed to save profile with airMotes=false");
    PlayerProfile loaded;
    check(load_player_profile(tmp.path.string(),loaded) && loaded.graphics==saved.graphics &&
          !loaded.graphics.air_motes,"airMotes=false did not persist across reload");
    saved.graphics.air_motes=true;
    check(save_player_profile(saved,tmp.path.string()),"failed to save profile with airMotes=true");
    check(load_player_profile(tmp.path.string(),loaded) && loaded.graphics.air_motes,
          "airMotes=true did not persist across reload");
    for(auto level:{Q::Off,Q::Low,Q::Medium,Q::High,Q::Ultra}) {
        saved.graphics.custom.fxaa=level;
        check(save_player_profile(saved,tmp.path.string()) && load_player_profile(tmp.path.string(),loaded) &&
              loaded.graphics==saved.graphics,"FXAA level did not survive profile reload");
    }
    saved.graphics.fsr=FsrMode::Balanced;
    saved.graphics.sharpness=0;
    check(save_player_profile(saved,tmp.path.string()) && load_player_profile(tmp.path.string(),loaded) &&
          loaded.graphics==saved.graphics,"FSR preferences lost on reload");
    saved.graphics.fsr_algorithm=FsrAlgorithm::Fsr31;
    saved.graphics.frame_generation=true;
    check(save_player_profile(saved,tmp.path.string()) && load_player_profile(tmp.path.string(),loaded) &&
          loaded.graphics==saved.graphics,"FSR 3.1 preferences lost on reload");
    auto read_aa=[&](const char* fields,Q expected) {
        std::ofstream out(tmp.path);
        out<<R"({"schema":"forzero-profile-v1","quality":5)"<<fields<<'}';
        out.close();
        check(out && load_player_profile(tmp.path.string(),loaded) &&
              AutoGraphics(loaded.graphics).choice().details().fxaa==expected,"FXAA migration failed");
    };
    read_aa("",Q::Medium);
    check(loaded.graphics.fsr==FsrMode::Off && loaded.graphics.sharpness==25 &&
          loaded.graphics.fsr_algorithm==FsrAlgorithm::Fsr1 && !loaded.graphics.frame_generation,"Legacy FSR defaults");
    read_aa(R"(,"fsr1Mode":2,"fsr1Sharpness":45)",Q::Medium);
    check(loaded.graphics.fsr==FsrMode::Quality && loaded.graphics.sharpness==45 &&
          loaded.graphics.fsr_algorithm==FsrAlgorithm::Fsr1,"Legacy FSR 1 profile changed algorithm");
    read_aa(R"(,"fsr1Mode":6,"fsr1Sharpness":105,"fsrAlgorithm":2)",Q::Medium);
    check(loaded.graphics.fsr==FsrMode::Off && loaded.graphics.sharpness==25 &&
          loaded.graphics.fsr_algorithm==FsrAlgorithm::Fsr1,"Invalid FSR options");
    read_aa(R"(,"fxaa":false)",Q::Off);
    read_aa(R"(,"fxaa":true)",Q::Medium);
    read_aa(R"(,"fxaa":false,"fxaaQuality":4)",Q::Ultra);
    read_aa(R"(,"fxaaQuality":1.5)",Q::Medium);
    read_aa(R"(,"fxaaQuality":5)",Q::Medium);
    // Rain state and tire spray simulation are independent of air motes toggles.
    RideSky sky;
    sky.mode=SkyMode::Rain;
    const auto rain_before=sky.sample();
    auto rider_on=make_vehicle_rider(VehicleId::Bike,build_tuned_vehicle(VehicleId::Bike,{},{}), map);
    rider_on.speed=10.;
    rider_on.in_puddle=true;
    auto rider_off=rider_on;
    TireEffectsState spray_on, spray_off;
    GraphicsSettings spray_settings{};
    spray_settings.air_motes=true;
    AutoGraphics spray_ctrl(spray_settings);
    for(int i=0;i<20;++i) spray_on.step(params.clock.physics_step,rider_on,map,true,false);
    toggle_air_motes(spray_settings,spray_ctrl);
    for(int i=0;i<20;++i) spray_off.step(params.clock.physics_step,rider_off,map,true,false);
    const auto rain_after=sky.sample();
    check(rain_after.rain==rain_before.rain && rain_after.wet==rain_before.wet,
          "rain precipitation state changed after toggling air motes");
    check(!spray_on.active_particles().empty() &&
          spray_on.active_particles().size()==spray_off.active_particles().size() &&
          spray_on.mark_count()==spray_off.mark_count(),
          "tire spray differed after toggling air motes");
    for(std::size_t i=0;i<spray_on.active_particles().size();++i) {
        const auto& a=spray_on.active_particles()[i];
        const auto& b=spray_off.active_particles()[i];
        for(int k=0;k<4;++k)
            check(a.pos[k]==b.pos[k] && a.vel[k]==b.vel[k] && a.style[k]==b.style[k],
                  "tire spray particle diverged after toggling air motes");
    }
}

void timed_practice(const SimParams& params, MapWorldQuery& map) {
    auto rider=make_vehicle_rider(VehicleId::Bike,build_tuned_vehicle(VehicleId::Bike,{},{}),map);
    rider.speed=6.;
    RideSky race;
    race.set(1439,0,int(SkyMode::Changing),35);
    race.wind={6,3,true};
    const double dt=params.clock.physics_step, ms=params.clock.step_ms;
    PracticeSession practice;
    // A prior recovery added two seconds to the race clock only.
    for(int i=0;i<=240;++i) {
        const double elapsed=2000.+i*ms;
        race.wind_clock=elapsed/1000.;
        const auto sky=race.sample();
        practice.record_pre_step(i,i*dt,i*ms,rider,{},"timed",sky,i*dt,0,true);
        practice.set_timed_wind(race.wind,elapsed);
        move_cyclist(rider,{},dt,false,i*dt,i*ms,sky.road(params),RideMode::Standard,true,map,params);
    }
    const auto dry=params.weather_for("day");
    auto compare=[&](int tick) {
        race.wind_clock=(2000.+tick*ms)/1000.;
        const auto expected=race.sample();
        const auto actual=practice.timed_sky();
        check(actual && std::abs(actual->wind.x-expected.wind.x)<1e-11 &&
              std::abs(actual->wind.z-expected.wind.z)<1e-11 &&
              actual->cloud_wind.x==expected.cloud_wind.x && actual->cloud_wind.z==expected.cloud_wind.z &&
              actual->minute==expected.minute && actual->wet==expected.wet && actual->rain==expected.rain,
              "timed practice wind clock or frozen weather changed");
    };
    check(!practice.timed_sky() && practice.select_section(120,240,rider,map,dry,RideMode::Standard,params),
          "select timed practice");
    for(int tick=24;tick<120;++tick) {
        compare(tick);
        practice.step_lead_in(rider,map,dry,RideMode::Standard,params);
    }
    // Stay short of the exit until after the last recorded sample.
    for(int tick=120;tick<300;++tick) {
        compare(tick);
        practice.step_active(rider.position,rider,ms);
    }
    const auto& gate=practice.practice_gates().front();
    rider.position={gate.pos.x+gate.forward.x,gate.pos.y,gate.pos.z+gate.forward.z};
    check(practice.step_active(gate.pos,rider,ms).section_finished,"timed section did not finish");
    compare(300);
    check(practice.restart_section(rider,map,dry,RideMode::Standard,params),"timed section restart");
    compare(24);
    practice.exit_practice();
    check(!practice.timed_sky() && practice.history_ticks()==241 && practice.source(120).sim_tick==120,
          "leaving practice lost the result or retained the timed sky");

    // The cap can expire between snapshots. Take over at the oldest legal
    // tick, replay a second time and leave without duplicating the history.
    practice.clear_history();
    const int cap=PracticeSession::kMaxTimedHistoryTicks;
    const int excess=17;
    Rider expected;
    rider=make_vehicle_rider(VehicleId::Bike,build_tuned_vehicle(VehicleId::Bike,{},{}),map);
    rider.speed=6.;
    for(int i=0;i<cap+excess;++i) {
        if(i==excess+96) expected=rider;
        race.wind_clock=i*dt;
        auto sky=race.sample();
        practice.record_pre_step(i,i*dt,i*ms,rider,{},"timed",sky,i*dt,0,true);
        practice.set_timed_wind(race.wind,i*ms);
        if(i<excess+220)
            move_cyclist(rider,{},dt,false,i*dt,i*ms,sky.road(params),RideMode::Standard,true,map,params);
    }
    practice.finish_timed_history();
    check(practice.source_size()==std::size_t(cap) && practice.source(0).sim_tick==excess,"timed history cap");
    const auto* origin=&practice.source(0);
    check(practice.select_section(96,216,rider,map,dry,RideMode::Standard,params) &&
          &practice.source(0)==origin && practice.history_ticks()==std::size_t(cap),"timed selection copied history");
    for(int attempt=0;attempt<2;++attempt) {
        if(attempt) check(practice.restart_section(rider,map,dry,RideMode::Standard,params),"restart oldest");
        for(int i=0;i<96;++i) practice.step_lead_in(rider,map,dry,RideMode::Standard,params);
        check(practice.phase()==PracticePhase::Active && rider.position.x==expected.position.x &&
              rider.position.z==expected.position.z && rider.speed==expected.speed &&
              std::abs(practice.traffic_time(0)-(excess+96)*dt)<1e-9,"oldest timed section drift");
    }
    practice.exit_practice();
    check(&practice.source(0)==origin && practice.source_size()==std::size_t(cap),"result recording lost");
    check(practice.select_section(96,216,rider,map,dry,RideMode::Standard,params),"second selection");
    practice.clear_history();
    practice.exit_practice();
    check(!practice.history_ticks() && !practice.source_size(),"cleared recording resurrected on exit");
}

void riding(const SimParams& params, MapWorldQuery& map, VehicleId vehicle) {
    auto rider=make_vehicle_rider(vehicle,build_tuned_vehicle(vehicle,{},{}), map);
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
    auto params=load_sim_params("assets/physics/ride.json");
    MapWorldQuery map("assets/maps/tai-tam-tuk/world.fzwq",params.flyover_clearance);
    graphics(params,map);
    weather(params);
    timed_practice(params,map);
    for(auto vehicle:{VehicleId::Bike,VehicleId::Trail}) riding(params,map,vehicle);
    std::cout<<"[PASS] night weather, wet road, wind, PB separation and double takeover on both vehicles\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
