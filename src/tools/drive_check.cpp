#include "core/json.hpp"
#include "race/rivals.hpp"
#include "sim/ride_sky.hpp"
#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <string_view>

using namespace forzero;
namespace {
void require(bool ok,const char* label) {
    if (!ok) throw std::runtime_error(label);
}

// A known plane keeps wheel probes, centre height and directional grades
// consistent even when the rider rolls backwards or goes broadside.
struct TestRoad final : WorldQuery {
    double slope, bank;
    std::string surface;
    std::optional<std::string> detail;
    bool ledge = false;
    bool puddle = false;
    const std::string name = "drive-check";

    TestRoad(double x, double z = 0, const char* kind = "paved") : slope(x), bank(z), surface(kind) {}
    const std::string& campus() const override { return name; }
    const std::string& map_revision() const override { return name; }
    Vec3 course_ground(bool, const Vec3&) override { return {0, kRoadY, 0}; }
    std::string course_surface_kind(bool, const Vec3&) override { return surface; }
    std::optional<double> flyover_at(double, double) override { return std::nullopt; }
    double ride_elevation(double x, double z) override { return slope*x + bank*z + (ledge && x >= .3 ? .5 : 0); }
    std::string surface_kind_at(double, double, bool, bool) override { return surface; }
    std::optional<std::string> detail_at(double, double, const std::string&, bool) override { return detail; }
    double rider_grade(const Vec3&, double h) override { return slope*std::cos(h) + bank*std::sin(h); }
    std::optional<double> terrain_mesh_height(double x, double z) override { return ride_elevation(x, z); }
    bool in_bounds(double, double) override { return true; }
    bool rain_puddle_at(double, double, bool rain) override { return rain && puddle; }
    bool water_hazard_at(double, double, std::optional<double>) override { return false; }
    bool cliff_hazard_at(double, double, double, std::optional<double>) override { return false; }
    bool safe_to_ride(double, double, bool, bool) override { return true; }
};

struct Trial {
    const SimParams& params;
    TestRoad road;
    Rider r;
    int tick = 0;

    Trial(const SimParams& p, TestRoad profile, VehicleId vehicle = VehicleId::Bike)
        : params(p), road(profile), r(make_vehicle_rider(vehicle, build_vehicle_tuning(vehicle, {}), road)) {
        r.heading = 0;
        r.position.y = road.surface == "paved" ? p.terrain_contact.paved_offset : p.terrain_contact.loose_offset;
    }
    void check(bool ok, const char* label) const {
        if (ok) return;
        std::cerr << (r.vehicle == VehicleId::Bike ? "bike " : "trail ") << road.surface
                  << " slope " << road.slope << " bank " << road.bank << " tick " << tick
                  << " pos " << r.position.x << ',' << r.position.y << ',' << r.position.z
                  << " speed " << r.speed << " lateral " << r.lateral_speed
                  << " pitch " << r.terrain_contact.pitch << '\n';
        throw std::runtime_error(label);
    }
    void step(DriveInput in = {}, const char* weather = "day") {
        step(in, params.weather_for(weather), RideMode::Pro);
    }
    void step(DriveInput in, const WeatherParams& weather, RideMode mode) {
        in.tick = tick;
        in.t_ms = tick * params.clock.step_ms;
        const double dt = params.clock.physics_step;
        move_cyclist(r, in, dt, false, tick * dt, in.t_ms, weather, mode, true, road, params);
        ++tick;
        check(!r.hazard && !r.crash_time && std::isfinite(r.speed) && std::isfinite(r.lateral_speed)
              && std::isfinite(r.position.y), "unexpected hazard, impact or non-finite state");
    }
};

void slope_checks(const SimParams& p, VehicleId id) {
    for (double grade : {-1.5, -1.2, -1., 1., 1.2, 1.5}) {
        for (double speed : {0., 8.}) {
            Trial run(p, grade, id);
            auto& r = run.r;
            r.speed = speed;
            // A short press at rest must not request powered reverse.
            while (run.tick * p.clock.physics_step < 2.) {
                run.step({.brake = speed == 0 && grade > 0 && run.tick < 8});
                const auto& c = r.terrain_contact;
                run.check(c.front && c.rear && c.grounded_support && !c.awaiting_landing && !r.airtime && !c.landing,
                          "lost wheel contact or landed on a continuous slope");
                run.check(std::abs(c.pitch - std::atan(grade)) < 1e-6 &&
                          std::abs(r.position.y - grade*r.position.x - c.offset) < 1e-6,
                          "wheel contact does not follow the plane");
            }
            if (speed == 0)
                run.check(grade*r.speed < -1 && grade*r.position.x < -1, "failed to roll downhill from rest");
        }
    }
    Trial curb(p, 0., id);
    curb.road.ledge = true;
    curb.r.speed = 2;
    for (int i = 0; i < 36; ++i) {
        curb.step();
        curb.check(curb.r.position.x < .3 && std::abs(curb.r.terrain_contact.pitch) < 1e-6 &&
                   curb.r.position.y < .05, "a vertical step lifted the front axle or was crossed");
    }

    Trial rollback(p, .2, id);
    for (int i = 0; i < 120; ++i) rollback.step();
    const double before = rollback.r.speed;
    rollback.check(before < -.5, "rollback not established");
    for (int i = 0; i < 120; ++i) {
        rollback.step({.brake = true, .digital_brake = true, .brake_press = 1});
        if (i == 12) rollback.check(rollback.r.speed > before, "brake did not slow rollback");
    }
    rollback.check(rollback.r.speed == 0, "held brake restarted reverse after stopping rollback");

    for (double bank : {-1.2, 1.2}) {
        for (double speed : {0., 5.}) {
            Trial side(p, {0, bank, "grass"}, id);
            side.r.lateral_speed = -signum(bank)*speed;
            for (int i = 0; i < 120; ++i) {
                side.step();
                const auto& c = side.r.terrain_contact;
                side.check(c.front && c.rear && c.grounded_support && !c.landing, "bounced on a uniform cross slope");
            }
            side.check(side.r.position.z*bank < -.1 && side.r.position.y < -.1, "no downhill motion across grass slope");
        }
    }
    Trial wall(p, {3, 0, "grass"}, id);
    for (int i = 0; i < 360; ++i) wall.step({.gas = true});
    wall.check(wall.r.position.x < .1 && wall.r.speed <= .1, "sustained climb on extreme grass slope");

    Trial climb(p, {1.5, 0, "grass"}, id);
    climb.r.speed = 5;
    double peak = 0;
    for (int i = 0; i < 600; ++i) {
        climb.step({.gas = true});
        peak = std::max(peak, climb.r.position.x);
    }
    climb.check(peak > 1 && climb.r.speed < -1 && climb.r.position.x < peak - 1,
                "momentum must carry an uphill approach before traction runs out");
    Trial locked(p, {-1.5, 0, "grass"}, id);
    for (int i = 0; i < 180; ++i) locked.step({.brake = true});
    locked.check(locked.r.speed > 1, "brakes held beyond the grass contact limit");
}

void control_checks(const SimParams& p, VehicleId id) {
    Trial reverse(p, 0., id);
    for (int i = 0; i < 90; ++i) {
        reverse.step({.brake = true, .digital_brake = true, .brake_press = 1});
        if (reverse.tick*p.clock.physics_step <= p.braking.reverse_hold_seconds)
            reverse.check(reverse.r.speed == 0, "reverse engaged before hold delay");
    }
    reverse.check(reverse.r.speed < -.5 && reverse.r.speed >= -p.braking.max_reverse_speed,
                  "holding the brake from rest must engage controlled reverse");
    reverse.step();
    for (int i = 0; i < 60; ++i)
        reverse.step({.brake = true, .digital_brake = true, .brake_press = 2});
    reverse.check(reverse.r.speed == 0, "fresh press did not stop deliberate reverse");

    Trial braking(p, 0., id), driving(p, 0., id), both(p, 0., id);
    braking.r.speed = driving.r.speed = both.r.speed = 5;
    for (int i = 0; i < 60; ++i) {
        braking.step({.brake = true, .brake_pressure = .35});
        driving.step({.gas = true});
        both.step({.gas = true, .brake = true, .brake_pressure = .35});
    }
    both.check(both.r.throttle > .5 && both.r.brake > .2 && both.r.speed > braking.r.speed + .1 &&
               both.r.speed < driving.r.speed - .1, "both throttle and partial brake must affect motion");

    Trial entry(p, 0., id);
    entry.r.speed = 16;
    for (int i = 0; i < 120; ++i) entry.step({.brake = true, .steering = 1.});
    entry.check(entry.r.slide_angle < -.5 && entry.r.lateral_speed < -2,
                "braking and steering did not initiate a slide from straight running");

    // Enter a slide once, then integrate without resetting the angle or timer.
    Trial slide(p, 0., id);
    slide.r.speed = 25;
    slide.r.lateral_speed = 23.7;
    while (slide.tick * p.clock.physics_step < .5) {
        slide.step({.brake = true});
        slide.check(slide.r.speed > 5 && slide.r.slide_angle > .69 && slide.r.lateral_speed > 0,
                    "pro slide ended before crossing the former 0.46 s tip threshold");
    }

    // With momentum to the left, steering right swings the nose past 90
    // degrees. Countersteering should instead bring the wheels back in line.
    for (double steer : {-1., 1.}) {
        Trial spin(p, 0., id);
        auto& r = spin.r;
        r.speed = 2;
        r.lateral_speed = -16;
        const double entry = std::hypot(r.speed, r.lateral_speed);
        while (spin.tick * p.clock.physics_step < .4) {
            spin.step({.steering = steer});
            spin.check(std::hypot(r.speed, r.lateral_speed) <= entry + 1e-6,
                       "steering added energy during an unpowered slide");
        }
        spin.check(r.speed*steer < 0 && r.position.z < -1, "spin and countersteer did not diverge");
    }
}

void landing_checks(const SimParams& p, VehicleId id) {
    auto land = [&](double yaw, double impact) {
        Trial trial(p, 0., id);
        auto& r = trial.r;
        r.speed = 10;
        r.airtime = .8;
        r.air_yaw = yaw;
        settle_flight(r, 0., impact, p, TerrainContact{}, RideMode::Pro);
        trial.check(!r.airtime && std::abs(wrap_angle(r.heading - yaw)) < 1e-6, "landing lost airborne rotation");
        return r;
    };
    const auto side = land(kPi/2, 3);
    require(!side.crash_time && std::abs(side.speed) < 1e-6 && side.lateral_speed < -5, "soft sideways landing");
    const auto reverse = land(kPi, 3);
    require(!reverse.crash_time && reverse.speed < -9 && std::abs(reverse.lateral_speed) < 1e-6, "soft backwards landing");
    auto fallen = land(kPi/2, 14);
    require(fallen.crash_time > 0 && fallen.lateral_speed < 0, "hard sideways landing lost sliding momentum");
    WheelDynamicsStep step;
    step.dt = p.clock.physics_step;
    double roll = 0;
    for (int i = 0; i < 120; ++i) {
        wheel_dynamics(fallen, step, p);
        roll = std::max(roll, std::abs(fallen.fall_roll));
        if (!fallen.crash_time) break;
    }
    require(roll > 1 && std::abs(fallen.fall_roll) < 1e-6 && !fallen.crash_time, "fall and recovery");
}

void material_checks(const SimParams& p) {
    auto slide = [&](const char* surface, const char* material, const char* weather) {
        Trial run(p, {0,1.2,surface});
        if (std::string_view(material)=="tiles") run.road.detail = material;
        for (int i=0; i<60; ++i) run.step({},weather);
        run.check(run.r.wheel_materials.size()==2 && run.r.wheel_materials[0]==material &&
                  run.r.wheel_materials[1]==material, "wrong cross-slope contact material");
        return -run.r.position.z;
    };
    const double road = slide("paved","road","day");
    const double tiles = slide("paved","tiles","day");
    const double gravel = slide("gravel","gravel","day");
    const double grass = slide("grass","grass","day");
    const double mud = slide("grass","mud","rain");
    require(tiles>road && gravel>tiles && mud>grass && grass>0, "cross-slope material grip");
}

void wet_corner_checks(const SimParams& p, VehicleId id, RideMode mode) {
    const double speed = id == VehicleId::Bike ? 14. : 20.;
    auto corner = [&](SkyMode sky, double entry, bool puddle = false) {
        Trial run(p, 0., id);
        run.road.puddle = puddle;
        run.r.speed = entry;
        const auto weather = RideSky{.mode=sky}.sample().road(p);
        double peak = 0;
        for (int i=0; i<60; ++i) {
            run.step({.brake=true, .brake_pressure=.2, .steering=.4}, weather, mode);
            peak = std::max(peak, run.r.grip_load);
        }
        return peak;
    };
    const double dry = corner(SkyMode::Clear, speed);
    const double light = corner(SkyMode::Showers, speed);
    const double storm = corner(SkyMode::Rain, speed);
    const double slow = corner(SkyMode::Rain, speed*.8);
    const double standing = corner(SkyMode::Showers, speed, true);
    std::cout << (id == VehicleId::Bike ? "bike" : "trail") << " mode " << int(mode)
              << " dry/shower/storm/slower storm/shower puddle "
              << dry << ' ' << light << ' ' << storm << ' ' << slow << ' ' << standing << '\n';
    require(dry < light && light < .93 && light < storm, "lost shower steering margin or weather contrast");
    require(slow < .95 && slow < storm && light < standing, "no benefit from slowing or avoiding water");
}

void physics_checks(const SimParams& p) {
    Trial probe(p, 0.);
    DriveInput gas;
    gas.gas=true;
    probe.step(gas);
    probe.check(probe.r.throttle>0, "missing default throttle pressure");
    DriveInput brake;
    brake.brake=true;
    probe.step(brake);
    probe.check(probe.r.brake>0, "missing default brake pressure");
    probe.r.lateral_speed=1.5;
    probe.r.drop_origin=Vec3{1,2,3};
    relocate_rider(probe.r,{10,8,20},.5,p);
    probe.check(!probe.r.has_terrain_contact && !probe.r.has_suspension &&
                probe.r.lateral_speed==0 && !probe.r.drop_origin,"relocation retained contact state");
    material_checks(p);
    for (auto id : {VehicleId::Bike, VehicleId::Trail}) {
        slope_checks(p, id);
        control_checks(p, id);
        for (auto mode : {RideMode::Standard, RideMode::Advanced, RideMode::Pro})
            wet_corner_checks(p, id, mode);
        landing_checks(p, id);
    }
    std::cout << "[PASS] bike and trail slopes, braking, combined inputs, pro slides and landings\n";
}

// The bank now diverts the old water approach before the timed wall hit.
// Exercise that cooldown independently, with a known 4:3 impact direction.
void wall_check(const SimParams& p) {
    Trial hit(p, 0.);
    hit.road.ledge = true;
    hit.r.position.x = .29;
    hit.r.speed = 6;
    hit.r.heading = std::atan2(3.,4.);
    hit.step();
    const auto& wall = p.wall_slide;
    hit.check(hit.r.position.x < .3 && hit.r.position.z > .02 && hit.r.speed < 6*wall.frontal_max_scale &&
              hit.r.wall_until == wall.impact_cooldown_ms, "missing oblique wall impact or cooldown");
    const double speed = hit.r.speed;
    hit.step();
    hit.check(hit.r.speed > speed*.99 && hit.r.wall_until == wall.impact_cooldown_ms,
              "repeated wall penalty during cooldown");
}

void ghost_check(MapWorldQuery& world) {
    RunRecord record;
    record.time_ms=100;
    record.vehicle=VehicleId::Trail;
    record.samples={{0,-174,0,45,0,4,0,0,{.1,.2,.3,.4,6.25,.06,.04,.8}},
                    {100,-173.6,0,45,0,4,.4,0,{.3,.1,.5,.2,.05,.02,.08,.2}}};
    const std::string path="build/drive-ghost.json";
    require(save_record_json(record,path),"save ghost");
    auto read=load_record_json(path);
    require(bool(read),"load ghost");
    auto pose=sample_ghost_at(*read,50,world);
    require(pose && pose->vehicle==VehicleId::Trail,"trail ghost");
    auto& m=pose->motion;
    auto eq=[](double a,double b){return std::abs(a-b)<1e-10;};
    require(eq(m.front,.04) && eq(m.rear,.06) && eq(m.foot,.5) && eq(m.pitch,.15) && eq(m.lean,.2)
        && eq(m.stand,.4) && eq(m.tuck,.3) && eq(m.pedal,3.15+std::acos(-1.)),"ghost interpolation");
}
void contacts() {
    PeerRide race;
    Rider rider;
    rider.speed=10;
    RivalPose target;
    target.seat=2;
    target.position={2.01,0,0};
    target.speed=4;
    race.poses={&target,1};
    auto road=[](double,double){return true;};
    double x=.10,z=0;
    Vec3 sent;
    race.send=[&](int id,double a,double b){require(id==2,"seat"); sent={a,0,b};};
    race.resolve(rider,x,z,10,road);
    require(std::abs(x-.015)<1e-12 && std::abs(rider.speed-6.34)<1e-12 &&
            std::abs(sent.x-3.66)<1e-12 && rider.rival_impacts==1,"rear-end transfer");
    require(!race.impulse(rider,2,{-1,0,0},709.9) && race.impulse(rider,2,{0,0,2},710)
            && rider.rival_drift.z==2 && !race.impulse(rider,3,{0,0,7},710),"pair cooldown and drift");
    target.pose_age_ms=651;
    x=.10;
    race.resolve(rider,x,z,1500,road);
    require(x==.1 && rider.rival_impacts==2,"stale pose");
    target.pose_age_ms=0;
    race.resolve(rider,x,z,1510,[](double,double){return false;});
    require(x==0,"separation blocked by curb");
    rider.speed=8;
    target.position={6,0,0};
    for (int k=0;k<180;++k) race.player_draft(rider,1./120,true);
    require(rider.draft_charge==.9999999999999974 && rider.drafting,"wake step 180");
    race.player_draft(rider,1./120,true);
    require(rider.draft_charge==1 && rider.drafting,"wake step 181");
    target.position.z=1.6;
    require(race.player_draft(rider,1./120,true).thrust==1.3 && rider.draft_burst>0,"slingshot");
    race={};
    race.chasing=true;
    target.position.z=0;
    race.poses={&target,1};
    race.player_draft(rider,1./120,true);
    require(!rider.drafting && !rider.draft_burst,"chase has no race wake");
}
}
int main(int argc, char** argv) try {
    require(argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--self-test"),
            "usage: forzero_drive_check [--self-test]");
    auto params=load_sim_params("assets/physics/ride.json");
    physics_checks(params);
    wall_check(params);
    if (argc == 2) return 0;
    contacts();
    MapWorldQuery world("assets/maps/tai-tam-tuk/world.fzwq",params.flyover_clearance);
    ghost_check(world);
    const auto fixture=parse_json_file("build/drive-physics.json");
    const auto& cases=fixture.at("cases").as_array();
    require(cases.size()==10,"drive scenario count");
    int failures=0,total=0;
    std::set<std::string> coverage;
    for (const auto& test:cases) {
        const auto name=test.at("name").as_string();
        const auto vehicle=test.at("vehicle").as_string()=="bike"?VehicleId::Bike:VehicleId::Trail;
        const auto& weather=params.weather_for(test.at("weather").as_string());
        auto mode=parse_ride_mode(test.at("rideMode").as_string());
        const RideStart start{{test.at("x").as_number(),kRoadY,test.at("z").as_number()},test.at("angle").as_number()};
        auto r=make_vehicle_rider(vehicle,build_vehicle_tuning(vehicle,{}),world,start);
        r.speed=test.at("speed").as_number();
        bool failed=false;
        std::map<std::string,double> maxima;
        int tick=0;
        const auto& steps=test.at("steps").as_array();
        bool touched_water=false;
        for (const auto& row:steps) {
            DriveInput in{};
            in.tick=tick; in.t_ms=tick*params.clock.step_ms;
            in.gas_pressure=row.at("gas").as_number();
            in.brake_pressure=row.at("brake").as_number();
            in.gas=in.gas_pressure>0;
            in.digital_brake=in.brake=in.brake_pressure>0;
            in.brake_press=row.at("serial").as_int();
            in.has_steering=true;
            in.steering=row.at("steer").as_number();
            in.left=in.steering<0;
            in.right=in.steering>0;
            in.sprint=row.at("sprint").as_int()!=0;
            const auto before=r.position;
            move_cyclist(r,in,params.clock.physics_step,false,tick*params.clock.physics_step,in.t_ms,weather,mode,true,world,params);
            // Geometry checks independent of recorded state values.
            if (name=="sprint-pro" && tick==624) {
                const double dx=r.position.x-before.x, dz=r.position.z-before.z;
                require(dx>0 && std::abs(std::atan2(dz,dx)-.37615)<=1e-11,"parapet tangent");
            }
            if (name=="wall-trail" && tick>=19 && tick<=24) {
                const double dx=r.position.x-before.x, dz=r.position.z-before.z;
                if (tick<24) require(dx>0 && std::abs(std::atan2(dz,dx)-1.3)<=1e-11,"empty cliff corner");
                else require(r.speed==0 && dx==0 && dz==0,"solid cliff face");
            }
            if (name=="grass-bike" && tick==160)
                require(r.position.x < test.at("x").as_number()-.3 && r.speed<0, "stuck on grass bank");
            if (name=="crash-trail" && tick==160)
                require(!r.crash_time && r.speed<0, "no rollback after impact");
            if (name=="air-bike" && tick==80)
                require(r.lateral_speed>.2 && r.terrain_contact.grounded_support, "missing bank slip");
            if (name=="air-trail" && tick==150)
                require(r.crash_time>0 && r.speed>0, "hard landing lost forward motion");
            touched_water |= r.hazard=="water";
            auto compare=[&](const char* key,double value,double expected) {
                const auto err=std::abs(value-expected);
                maxima[key]=std::max(maxima[key],err);
                if (!(err<=1e-11) && !failed) {
                    std::cerr<<std::setprecision(16)<<name<<" tick "<<tick<<" "<<key<<" got "<<value
                             <<" expected "<<expected<<" abs "<<err<<"\n";
                    failed=true;
                }
            };
            auto number=[&](const char* key,double value) {
                compare(key,value,row.at(key).as_number());
                if (value>0) coverage.insert(key);
            };
            const auto& p=row.at("p").as_array();
            compare("x",r.position.x,p[0].as_number());
            compare("y",r.position.y,p[1].as_number());
            compare("z",r.position.z,p[2].as_number());
            number("speed",r.speed); number("heading",r.heading); number("energy",r.energy);
            number("lean",r.lean); number("slip",r.slip); number("stand",r.stand); number("tuck",r.tuck);
            number("crash",r.crash_time); number("air",r.airtime); number("wall",std::max(0.,r.wall_until));
            number("pitch",r.terrain_contact.pitch);
            number("front",r.suspension.front.travel); number("rear",r.suspension.rear.travel);
            compare("puddle",r.in_puddle,row.at("puddle").as_bool());
            compare("surface",r.surface_kind==row.at("surface").as_string(),1);
            compare("hazard",r.hazard.value_or("")==row.at("hazard").as_string(),1);
            coverage.insert(r.surface_kind);
            if (r.in_puddle) coverage.insert("puddle");
            if (r.hazard && coverage.insert(*r.hazard).second) {
                coverage.insert("hazard");
                // Keep the uninterrupted oracle run intact. Exercise the game boundary on a copy.
                Rider recovered=r;
                TimeTrialSession session;
                require(session.recover_hazard(recovered,world,params),"unhandled hazard");
                const auto p=recovered.position;
                require(!recovered.hazard && !recovered.speed && world.safe_to_ride(p.x,p.z,true,false)
                        && recovered.energy==r.energy && recovered.travel==r.travel,"unsafe rejoin");
                CustomRoute route;
                route.start_pos=p;
                route.gates={RouteGate{p,{1,0,0}},RouteGate{{p.x+10,p.y,p.z},{1,0,0}}};
                session.start_route(route,BudgetClass::Open,"day",{},0,false,true);
                recovered=r;
                recovered.hazard="cliff";
                recovered.drop_origin=p;
                require(!session.recover_hazard(recovered,world,params) && !session.elapsed_ms(),"premature cliff reset");
                recovered.drop_origin.reset();
                recovered.hazard="cliff";
                require(session.recover_hazard(recovered,world,params) && session.elapsed_ms()==2000 &&
                        session.next_gate()==1 && !recovered.speed,"race rejoin penalty or gate");
                const auto attempt=session.attempt_serial();
                require(session.return_to_track(recovered,world,params) && session.elapsed_ms()==4000 &&
                        session.next_gate()==1 && session.attempt_serial()==attempt,"manual return restarted or skipped");
                session.enter_free_ride();
                require(!session.return_to_track(recovered,world,params),"manual race return outside race");
            }
            ++tick;
        }
        if (name=="water-trail") require(touched_water,"water hazard not reached");
        double maxerr=0;
        for(auto& [_,err]:maxima) maxerr=std::max(err,maxerr);
        std::cout<<name<<" steps "<<tick<<" max "<<maxerr<<" position "
                 <<std::max({maxima["x"],maxima["y"],maxima["z"]})<<" speed "<<maxima["speed"]<<'\n';
        failures+=failed;
        total+=tick;
    }
    for(auto id:{"gravel","grass","paved","air","crash","puddle","stand","tuck","hazard","water","cliff"})
        require(coverage.contains(id),id);
    require(total==4970,"drive coverage");
    require(failures==0,"ride physics divergence");
    std::cout<<"[PASS] "<<total<<" ride steps and multiplayer contacts\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
