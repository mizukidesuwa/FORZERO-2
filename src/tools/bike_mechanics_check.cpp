#include "sim/bike_build.hpp"
#include "sim/rider.hpp"
#include "world/map_world_query.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace forzero;

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void pricing() {
    using B = BudgetClass;
    check(cycle_budget_class(B::Open, 1)==B::Cap400 && cycle_budget_class(B::Cap400, 1)==B::Cap700 &&
          cycle_budget_class(B::Cap700, 1)==B::Open && cycle_budget_class(B::Open, -1)==B::Cap700 &&
          cycle_budget_class(B::Cap700, -1)==B::Cap400 && cycle_budget_class(B::Cap400, -1)==B::Open,
          "single-player budgets must cycle over exactly three limits");
    check(parse_budget_class("party")==B::Party && budget_class_name(B::Party)=="party" &&
          solo_budget_class(B::Party)==B::Open,"legacy identity and current selection must remain distinct");
    for (const auto v : {VehicleId::Bike, VehicleId::Trail}) {
        const BikeParts glue{.tyres="glue"};
        const auto first=summarize_budget(v,glue,B::Cap400);
        check(first.valid && first.illegal && first.total_price==380 && first.limit==400,
              "entertainment tyres should leave 20 at the lowest cap");
        const auto mixed=BikeParts{.tyres="glue",.gears=v==VehicleId::Bike?"long":"speed"};
        const auto low=summarize_budget(v,mixed,B::Cap400);
        const auto high=summarize_budget(v,mixed,B::Cap700);
        check(!low.valid && high.valid && low.illegal && high.illegal &&
              low.total_price==high.total_price && low.over==low.total_price-400,
              "entertainment parts must still respect price caps");
        check(build_within_limits(v,glue,{},380,true) && !build_within_limits(v,glue,{},379,true) &&
              !build_within_limits(v,glue,{},400,false),"room permissions independent of cost");
    }
    for (const auto& front : slot_option_keys(VehicleId::Bike, 0)) {
        BikeParts parts{.tyres = front, .gears = "long"};
        for (const auto& rear : slot_option_keys(VehicleId::Bike, 0)) {
            DrivingTuning tuning{.rear_tyre = rear};
            const int price = 220 + (part_price(VehicleId::Bike, 0, front) + part_price(VehicleId::Bike, 0, rear) + 1) / 2;
            const bool illegal = front == "glue" || rear == "glue";
            const auto summary = summarize_build(VehicleId::Bike, parts, BudgetClass::Cap400, tuning);
            check(summary.total_price == price && summary.over == std::max(0, price - 400) &&
                  summary.illegal == illegal && summary.valid == (price <= 400), "two tyre budget");
            check(summarize_build(VehicleId::Bike, parts, BudgetClass::Open, tuning).valid &&
                  build_tuned_vehicle(VehicleId::Bike, parts, tuning).illegal == illegal, "glue on either axle");
            check(build_within_limits(VehicleId::Bike, parts, tuning, 400, false) == (!illegal && price <= 400),
                  "canonical limit check");
        }
        for (const auto* rear : {"", "unknown"})
            check(summarize_build(VehicleId::Bike, parts, BudgetClass::Cap400, {.rear_tyre = rear}).total_price ==
                  summarize_budget(VehicleId::Bike, parts, BudgetClass::Cap400).total_price, "missing rear follows front");
    }
    auto trail = build_tuned_vehicle(VehicleId::Trail, {}, {.rear_tyre = "glue", .front_brake_share = .5, .drive_ratio = 2});
    check(!trail.illegal && !trail.rear_tyre && trail.front_brake_share == 0 && trail.drive_ratio == 0,
          "bicycle controls must not reach a motorcycle");
}

struct Dam {
    SimParams params = load_sim_params("assets/physics/ride.json");
    MapWorldQuery world{"assets/maps/tai-tam-tuk/world.fzwq", params.flyover_clearance};

    Rider start(const BikeTuning& bike) {
        auto rider = make_vehicle_rider(VehicleId::Bike, bike, world);
        rider.speed = 10;
        return rider;
    }

    void step(Rider& rider, DriveInput input, RideMode mode, const char* weather, int tick = 0) {
        input.tick = tick;
        input.t_ms = tick * params.clock.step_ms;
        const double dt = params.clock.physics_step;
        move_cyclist(rider, input, dt, false, tick * dt, input.t_ms, params.weather_for(weather), mode, true, world, params);
    }
};

void legacy(Dam& dam, RideMode mode) {
    for (const auto& preset : vehicle_presets(VehicleId::Bike)) {
        for (const auto& trim : tuning_presets()) {
            auto same = trim.tuning;
            same.rear_tyre = preset.parts.tyres;
            same.drive_ratio = fitted_drive_ratio(preset.parts);
            auto old = dam.start(apply_driving_tuning(build_vehicle_tuning(VehicleId::Bike, preset.parts), trim.tuning));
            auto bike = dam.start(build_tuned_vehicle(VehicleId::Bike, preset.parts, same));
            for (int tick = 0; tick < 120; ++tick) {
                DriveInput input;
                input.gas = tick < 60;
                input.sprint = tick < 36;
                input.has_steering = true;
                input.steering = tick < 48 ? .15 : -.1;
                input.brake = tick >= 70;
                for (auto* r : {&old, &bike}) dam.step(*r, input, mode, "rain", tick);
                if (old.position.x != bike.position.x || old.position.z != bike.position.z || old.speed != bike.speed ||
                    old.heading != bike.heading || old.cadence != bike.cadence || old.front_grip != bike.front_grip ||
                    old.rear_grip != bike.rear_grip || old.slip != bike.slip) {
                    throw std::runtime_error(preset.id + "/" + trim.id + "/" + ride_mode_name(mode) +
                                             " first mismatch at tick " + std::to_string(tick));
                }
            }
        }
    }
}

void braking(Dam& dam, RideMode mode) {
    DriveInput input;
    input.brake = true;
    const auto& params = dam.params;
    auto stop = [&](double share) {
        auto rider = dam.start(build_tuned_vehicle(VehicleId::Bike, {.brakes = "power"}, {.front_brake_share = share}));
        dam.step(rider, input, mode, "day");
        // Reconstruct the requested forces before the tyre limits and load transfer.
        const double load = params.chassis_for(VehicleId::Bike).front;
        const auto& axles = rider.suspension;
        const double front = axles.front.brake_use * load * axles.front.contact * rider.front_material_grip;
        const double rear = axles.rear.brake_use * (1 - load) * axles.rear.contact * rider.rear_material_grip;
        check(std::abs(front / (front + rear) - share) < 1e-12, "axle demand must match selected share");
        for (int i = 1; i < 480 && rider.speed > 0; ++i) dam.step(rider, input, mode, "day", i);
        check(rider.speed == 0 && rider.travel > 0 && !rider.hazard, "brake to rest");
        return rider.travel;
    };
    const double rear = stop(.3), front = stop(.9);
    check(rear != front, "brake split did not affect stopping distance");
    std::cout << ride_mode_name(mode) << " 10 m/s to rest, 30% front " << rear << " m, 90% front " << front << " m\n";
}

void tyres(Dam& dam) {
    auto usage = [&](const char* front, const char* rear) {
        auto rider = dam.start(build_tuned_vehicle(VehicleId::Bike, {.tyres = front}, {.tyre_pressure = .5, .rear_tyre = rear, .front_brake_share = .5}));
        DriveInput input;
        input.brake = true;
        dam.step(rider, input, RideMode::Pro, "rain");
        return rider.suspension;
    };
    const auto race = usage("race", ""), traction = usage("traction", ""), mixed = usage("race", "traction");
    check(mixed.front.brake_use == race.front.brake_use && mixed.rear.brake_use == traction.rear.brake_use &&
          mixed.front.brake_use != traction.front.brake_use && mixed.rear.brake_use != race.rear.brake_use,
          "wet braking must use each tyre independently");
    auto bike = build_tuned_vehicle(VehicleId::Bike, {.tyres = "race"}, {.rear_tyre = "traction"});
    auto swapped = build_tuned_vehicle(VehicleId::Bike, {.tyres = "traction"}, {.rear_tyre = "race"});
    check(bike.rolling == swapped.rolling && bike.road_speed < swapped.road_speed, "rolling pair and driven wheel");
    auto a = dam.start(bike), b = dam.start(swapped);
    for (auto* rider : {&a, &b}) {
        rider->puddle_depth = 1;
        dam.step(*rider, {}, RideMode::Pro, "rain");
    }
    check(a.front_grip < b.front_grip && a.rear_grip > b.rear_grip, "wet cornering grip must follow each axle");
}

void gearing(Dam& dam) {
    const auto low = fitted_drive_ratio({.gears = "short"}), high = fitted_drive_ratio({.gears = "long"});
    check(low == 1.8832 && high == 2.3968 && fitted_drive_ratio({}) == 2.14, "v8 gear range");
    auto run = [&](double ratio) {
        auto rider = dam.start(build_tuned_vehicle(VehicleId::Bike, {}, {.gear_trim = .5, .drive_ratio = ratio}));
        DriveInput input;
        input.gas = true;
        const double target = 60 * rider.speed / (kTau * dam.params.tyre_radius * ratio);
        dam.step(rider, input, RideMode::Advanced, "day");
        check(std::abs(rider.cadence - target * blend_rate(9, dam.params.clock.physics_step)) < 1e-12,
              "crank speed must follow tooth ratio");
        return rider;
    };
    const auto a = run(low), b = run(high);
    check(a.speed > b.speed && a.cadence > b.cadence && a.pedal_phase < b.pedal_phase, "wheel torque and crank phase");
    check(a.bike.road_speed == b.bike.road_speed && a.bike.road_speed != build_vehicle_tuning(VehicleId::Bike, {}).road_speed,
          "legacy gear trim remains independent");
}
} // namespace

int main() try {
    Dam dam;
    pricing();
    for (auto mode : {RideMode::Standard, RideMode::Advanced, RideMode::Pro}) {
        legacy(dam, mode);
        braking(dam, mode);
    }
    tyres(dam);
    gearing(dam);
    std::cout << "[PASS] 7200 preset steps, tyre budgets and contacts, brake distribution, ratio and cadence\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
}
