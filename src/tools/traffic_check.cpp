#include "race/practice_session.hpp"
#include "render/mesh_pack.hpp"
#include "render/traffic.hpp"
#include "world/map_world_query.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace forzero;

static void require(bool ok, const std::string& context) {
    if (!ok) throw std::runtime_error(context);
}

static double max_error = 0;
static int checks = 0;
static void compare(double x, double y, const std::string& context) {
    double error = std::abs(x - y);
    require(error < 1e-8, context + " expected=" + std::to_string(y) + " got=" + std::to_string(x));
    max_error = std::max(max_error, error);
    ++checks;
}

static void verify_positions(TrafficSystem& traffic, const std::string& ref, const std::string& map) {
    const auto data = parse_json_file(ref + "/" + map + ".json");
    for (const auto& test : data.as_array()) {
        int tide = test.at("tide").as_int();
        const auto& spawn = test.at("spawn").as_array();
        auto mode = test.at("mode").as_string();
        std::string label = map + " " + mode + " tide=" + std::to_string(tide);
        Vec3 start = tide < 0 ? Vec3{spawn[0].as_number(), 0, spawn[2].as_number()} : Vec3{1e6, 0, 1e6};
        traffic.reset(mode, start, tide < 0, 0, test.string_or("course", "course"), 3, 1234, tide,
                      tide == -2 ? "reverse:3:day:none" : "forward:1:day:none");
        const auto& actors = test.at("actors").as_array();
        compare(traffic.actors().size(), actors.size(), label + " actor count");
        for (std::size_t i = 0; i < actors.size(); i++) {
            auto& a = traffic.actors()[i];
            auto& times = test.at("times").as_array();
            for (std::size_t j = 0; j < times.size(); j++) {
                auto p = traffic_position(a, times[j].as_number());
                auto& expected = actors[i].as_array()[j];
                auto where = label + " actor=" + std::to_string(i) + " " + a.kind +
                             " time=" + std::to_string(times[j].as_number());
                require(bool(p) != expected.is_null(), where + " visibility");
                if (!p) continue;
                double actual[] = {p->point.x, p->point.z,          p->forward.x,   p->forward.z,
                                   p->opacity, double(p->entering), double(p->mesh)};
                for (int k = 0; k < 7; k++)
                    compare(actual[k], expected.as_array()[k].as_number(), where + " field=" + std::to_string(k));
            }
        }
    }
}

static void verify_impacts(const std::string& ref) {
    auto cases = parse_json_file(ref + "/impacts.json");
    for (auto& test : cases.as_array()) {
        Rider r;
        r.vehicle = test.at("vehicle").as_string() == "trail" ? VehicleId::Trail : VehicleId::Bike;
        r.speed = 5;
        auto kind = test.at("kind").as_string();
        require(traffic_impact(r, kind, -7, 4, -1, 0, true), "approaching " + kind);
        double x = 0, z = 0;
        advance_traffic_impact(r, x, z, 1. / 120, true);
        compare(r.speed, test.at("speed").as_number(), kind + " speed");
        compare(r.lift_velocity, test.at("lift").as_number(), kind + " lift");
        compare(r.traffic.kick_x, test.at("x").as_number(), kind + " kick x");
        compare(r.traffic.kick_z, test.at("z").as_number(), kind + " kick z");
        compare(x, test.at("step").as_array()[0].as_number(), kind + " dx");
        compare(z, test.at("step").as_array()[2].as_number(), kind + " dz");
    }
}

static void verify_shuttle(TrafficSystem& traffic, const std::string& directory) {
    namespace fs = std::filesystem;
    auto assets = fs::path(directory).parent_path();
    auto file = assets / "maps/whut/world.fzwq";
    auto config = assets.parent_path() / "baselines/hk-dam-r5/params.json";
    if (!fs::exists(file) || !fs::exists(config)) {
        std::cout << "WHUT world or params unavailable, ride check skipped\n";
        return;
    }
    auto params = load_sim_params(config.string());
    MapWorldQuery world(file.string(), params.flyover_clearance);
    traffic.reset("sparse", {}, false, 0, "course", 3, 1234, 3);
    auto it = std::find_if(traffic.actors().begin(), traffic.actors().end(),
                           [](const auto& a) { return a.kind == "shuttle" && a.role == TrafficActor::None; });
    require(it != traffic.actors().end(), "No scheduled shuttle");
    const auto& actor = *it;
    constexpr double time = 5.6;
    auto pose = traffic_position(actor, time);
    require(pose && !pose->entering && pose->opacity == 1, "No active WHUT shuttle");
    bool dwell = false, return_leg = false;
    double stop_time=0;
    for (double t = 0; t < 600; t += .5) {
        auto p = traffic_position(actor, t);
        if (!p) {
            return_leg = true;
            continue;
        }
        auto next = traffic_position(actor, t + 3);
        if (!dwell && next && p->point.x == next->point.x && p->point.z == next->point.z) {dwell=true;stop_time=t;}
    }
    require(dwell && return_leg, "Shuttle missed the stop or the invisible return");
    double fx = pose->forward.x * actor.direction, fz = pose->forward.z * actor.direction;
    double heading = std::atan2(fz, fx);
    auto start = pose->point;
    start.x += fx * (actor.half_l + .4);
    start.z += fz * (actor.half_l + .4);
    start.y = world.ride_elevation(start.x, start.z) + kRoadY;
    CameraFrame camera;
    camera.eye = {start.x - 8 * fx, start.y + 2, start.z - 8 * fz};
    camera.target = start;
    camera.vp = mat4_multiply(mat4_perspective_zo(1.1, 1.78, .2, 400), mat4_look_at(camera.eye, start));
    camera.initialized = true;
    for (auto vehicle : {VehicleId::Bike, VehicleId::Trail}) {
        auto r = make_vehicle_rider(vehicle, params.stock_bike, params, world);
        relocate_rider(r, start, heading, params);
        auto draws = prepare_traffic(traffic, time, world, camera, r);
        require(std::any_of(draws.begin(), draws.end(),
                            [&](auto& d) {
                                auto origin = mat4_transform_point(d.model, {});
                                return d.mesh == std::size_t(actor.model) && d.opacity == 1 &&
                                       std::hypot(origin.x - pose->point.x, origin.z - pose->point.z) < 1e-4;
                            }),
                "Camera missed shuttle");
        auto step = [&](Rider& rider, int tick, bool collision) {
            move_cyclist(rider, {}, params.clock.physics_step, false, 0, 0, params.weather_for("day"),
                         RideMode::Standard, collision, world, params, &traffic,
                         time + tick * params.clock.physics_step);
        };
        auto disabled = r, empty = r;
        step(disabled, 0, false);
        move_cyclist(empty, {}, params.clock.physics_step, false, 0, 0, params.weather_for("day"), RideMode::Standard,
                     true, world, params);
        require(!disabled.traffic.impacts && disabled.speed == empty.speed &&
                    disabled.position.x == empty.position.x && disabled.position.z == empty.position.z,
                "Collision disabled should match the unobstructed ride");
        PracticeSession practice;
        practice.set_traffic(&traffic);
        auto record = [&](int tick) {
            double clock = time + (tick - 1) * params.clock.physics_step;
            practice.record_pre_step(tick, clock, clock * 1000, r, {}, "whut");
        };
        record(0);
        step(r, 0, true);
        require(r.traffic.impacts == 1 && r.speed > 0, "Shuttle failed to push rider");
        auto copied = r;
        for (int tick = 1; tick <= 120; tick++) {
            record(tick);
            step(r, tick, true);
            step(copied, tick, true);
            require(r.position.x == copied.position.x && r.position.z == copied.position.z &&
                        r.speed == copied.speed && r.traffic.impacts == 1,
                    "Rewind or immunity divergence");
        }
        const auto& weather = params.weather_for("day");
        require(practice.start_quick_rewind(.4, .6, r, world, weather, RideMode::Standard, params),
                "Rewind unavailable");
        while (practice.phase() == PracticePhase::LeadInReplay)
            practice.step_lead_in(r, world, weather, RideMode::Standard, params);
        auto at = practice.anchored_takeover_tick();
        require(at && r.traffic.impacts == 1, "Shuttle contact lost during practice replay");
        compare(r.position.x, at->pos.x, "rewound x");
        compare(r.position.z, at->pos.z, "rewound z");
        compare(r.speed, at->speed, "rewound speed");
    }
    // Hold full throttle into a stationary shuttle, long past impact immunity.
    const auto parked=traffic_position(actor,stop_time).value();
    const double dx=parked.forward.x*actor.direction, dz=parked.forward.z*actor.direction;
    for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
        for (bool side:{false,true}) {
            auto rider=make_vehicle_rider(vehicle,build_vehicle_tuning(vehicle,{}),params,world);
            const double ux=side?-dz:dx, uz=side?dx:dz;
            const double gap=(side?actor.half_w:actor.half_l)+(vehicle==VehicleId::Bike?.46:.52);
            const double x=parked.point.x-ux*gap, z=parked.point.z-uz*gap;
            relocate_rider(rider,{x,world.ride_elevation(x,z)+kRoadY,z},std::atan2(uz,ux),params);
            DriveInput gas{};
            gas.gas=true; gas.gas_pressure=1;
            double peak=0;
            for (int tick=1;tick<=240;++tick) {
                const double clock=stop_time+tick*params.clock.physics_step;
                move_cyclist(rider,gas,params.clock.physics_step,false,clock,clock*1000,
                    params.weather_for("day"),RideMode::Standard,true,world,params,&traffic,clock);
                peak=std::max(peak,std::abs(rider.speed)*3.6);
            }
            const double moved=std::hypot(rider.position.x-x,rider.position.z-z);
            std::cout<<vehicle_id_name(vehicle)<<(side?" side":" rear")<<" against shuttle: peak km/h "
                     <<peak<<" distance "<<moved<<" travel "<<rider.travel<<'\n';
            require(peak<.05 && moved<.001 && std::abs(rider.travel)<.001,"false speed or distance at parked shuttle");
            rider.heading+=kPi;
            for (int tick=241;tick<=300;++tick) {
                const double clock=stop_time+tick*params.clock.physics_step;
                move_cyclist(rider,gas,params.clock.physics_step,false,clock,clock*1000,
                    params.weather_for("day"),RideMode::Standard,true,world,params,&traffic,clock);
            }
            require(rider.speed>0 && rider.travel>0,"cannot ride away after contact");
        }
    }
    auto index = std::distance(traffic.actors().begin(), it);
    traffic.reset("sparse", pose->point, false, 0, "course", 3, 1234, 3, "forward:1:day:none", time);
    auto& entering = traffic.actors().at(index);
    auto first = traffic_position(entering, time), middle = traffic_position(entering, time + .825),
         visible = traffic_position(entering, time + 2), active = traffic_position(entering, time + 5.5);
    require(first && first->entering && first->opacity == 0 && middle && middle->entering && visible &&
                visible->opacity == 1 && visible->entering && active && !active->entering,
            "Shuttle reveal and collision grace at nonzero scene time");
    compare(middle->opacity, .5, "entry fade");
    std::cout << "WHUT shuttle passed dwell, reentry, camera, rewind and both rider contact checks\n";
}

int main(int argc, char** argv) try {
    require(argc >= 2, "usage: forzero_traffic_check assets/traffic [build/traffic-reference]");
    const std::string directory = argv[1];
    auto meshes = load_mesh_pack(directory + "/vehicles.fzms");
    TrafficSystem traffic;
    for (std::string id : {"tai-tam-tuk", "shunde", "shunde2", "bloomsbury", "yuehai", "whut", "gdut", "zzu"}) {
        traffic.load(directory, id);
        if (argc >= 3) verify_positions(traffic, argv[2], id);
        traffic.reset("off", {}, false);
        require(traffic.actors().empty(), id + " off");
        int last = 0;
        for (auto mode : {"sparse", "standard", "rush"}) {
            traffic.reset(mode, {}, false, 0, "course", 3, 1234, 3);
            auto count = int(traffic.actors().size());
            require(id == "tai-tam-tuk" ? count == 0 : count > last, id + " density");
            last = count;
        }
        if (id == "tai-tam-tuk") continue;
        int shuttles = 0;
        for (const auto& a : traffic.actors()) {
            require(a.model >= 0, id + " model");
            for (int model : {a.model, a.signal, a.pedal, a.lod}) {
                if (model >= 0) require(std::size_t(model) < meshes.submeshes.size(), id + " mesh index");
            }
            shuttles += a.kind == "shuttle";
        }
        if (id == "whut" || id == "gdut" || id == "zzu") require(shuttles > 0, id + " shuttle");
        std::cout << id << " rush=" << last << " shuttles=" << shuttles << "\n";
        if (id == "whut") verify_shuttle(traffic, directory);
    }
    if (argc >= 3) verify_impacts(argv[2]);
    std::cout << "traffic meshes=" << meshes.submeshes.size() << " reference comparisons=" << checks
              << " max error=" << max_error << "\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "traffic failed: " << e.what() << "\n";
    return 1;
}
