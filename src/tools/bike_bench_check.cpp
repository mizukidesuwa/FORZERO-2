#include "sim/bike_bench.hpp"

#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>

using namespace forzero;

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
}

int main(int argc, char** argv) try {
    auto params = load_sim_params(argc > 1 ? argv[1] : "baselines/hk-dam-r5/params.json");
    const auto dt = params.clock.physics_step;
    require(dt == 1.0 / 120.0, "v8 physics step");
    std::cout << "advanced 120 Hz, paved, no wind or traffic\n"
              << "build             0-20 s   dry m   wet m    flat      8%  sprint      ms\n"
              << std::fixed << std::setprecision(3);
    auto run = [&](const std::string& label, const BikeParts& parts, const DrivingTuning& tuning = {}) {
        const auto start = std::chrono::steady_clock::now();
        const auto r = run_vehicle_bench(params, VehicleId::Bike, parts, tuning);
        const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::cout << std::left << std::setw(16) << label << std::right;
        bool valid = true;
        for (double v : {r.accel_0_20_s, r.brake_30_m, r.wet_brake_30_m, r.flat_kmh, r.climb_8_kmh,
                         r.sprint_peak_kmh}) {
            std::cout << std::setw(8) << v;
            valid = valid && std::isfinite(v) && v > 0;
        }
        std::cout << std::setw(8) << ms << '\n';
        require(valid, "incomplete trial");
        require(r.accel_0_20_s <= 30 && std::round(r.accel_0_20_s / dt) * dt == r.accel_0_20_s,
                "first crossing must use elapsed physics ticks");
        return r;
    };

    const auto stock = run("stock", {});
    require(stock.climb_8_kmh < stock.flat_kmh && stock.sprint_peak_kmh > stock.flat_kmh, "stock speed ordering");
    require(stock.brake_30_m < stock.wet_brake_30_m, "stock wet braking");
    for (const auto& preset : vehicle_presets(VehicleId::Bike)) run(preset.id, preset.parts);
    const auto low = run("short", {.gears = "short"});
    const auto high = run("long", {.gears = "long"});
    require(low.accel_0_20_s < high.accel_0_20_s && low.flat_kmh < high.flat_kmh &&
            low.climb_8_kmh > high.climb_8_kmh, "gear tradeoff");
    const auto geared = run("short ratio", {}, {.drive_ratio = fitted_drive_ratio({.gears = "short"})});
    require(geared.accel_0_20_s < stock.accel_0_20_s, "custom drive ratio");
    const auto burst = run("burst", {.sprint = "burst"});
    require(burst.sprint_peak_kmh != stock.sprint_peak_kmh && burst.flat_kmh == stock.flat_kmh,
            "isolated sprint");
    const auto mixed = run("mixed", {}, {.rear_tyre = "race"});
    require(mixed.flat_kmh != stock.flat_kmh, "driven tyre");
    const auto rear = run("30% front", {.brakes = "power"}, {.front_brake_share = 0.30});
    const auto front = run("90% front", {.brakes = "power"}, {.front_brake_share = 0.90});
    require(rear.brake_30_m != front.brake_30_m, "brake distribution");
    run("minimum", {}, {-1, -1, -1, -1});
    run("maximum", {"glue", "long", "power", "gravity", "rocket"}, {1, 1, 1, 1});

    const auto trail=run_vehicle_bench(params,VehicleId::Trail,{},{});
    const auto climbing=run_vehicle_bench(params,VehicleId::Trail,{.gears="climb"},{});
    require(trail.flat_kmh>0 && trail.brake_30_m>0 && trail.wet_brake_30_m>0 &&
            trail.sprint_peak_kmh>0 && trail!=stock && climbing!=trail,"trail bench must run the selected vehicle");
    params.course = {};
    require(stock == run_vehicle_bench(params, VehicleId::Bike, {}, {}), "course-independent repeat");
    params.surface_physics.paved_force = 0;
    params.weathers.erase("rain");
    const auto failed = run_vehicle_bench(params, VehicleId::Bike, {}, {});
    require(failed.accel_0_20_s < 0 && failed.wet_brake_30_m < 0 && failed.brake_30_m == stock.brake_30_m,
            "unreachable target and missing weather must not affect valid trials");
    params.bike_handling.brake_base = 0;
    params.contact_materials.at("road").rolling = 0;
    require(run_vehicle_bench(params, VehicleId::Bike, {}, {}).brake_30_m < 0, "timed-out brake trial");
    std::cout << "[PASS] bike bench\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
