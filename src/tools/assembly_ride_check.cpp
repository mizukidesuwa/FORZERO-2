#include "race/practice_session.hpp"
#include "race/section_comparison.hpp"
#include "sim/bike_bench.hpp"
#include "sim/bike_build.hpp"
#include "sim/rider.hpp"
#include "world/map_world_query.hpp"

#include <iostream>
#include <stdexcept>

using namespace forzero;

namespace {
void require(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

BikeComponent& find(BikeAssembly& kit, std::string_view mount) {
    for (auto& item : kit.items) if (item.mount == mount) return item;
    throw std::runtime_error("missing " + std::string(mount));
}

void remove_part(BikeAssembly& kit, std::string_view mount) {
    std::erase_if(kit.items, [&](const auto& item) { return item.mount == mount; });
    if (mount == "cog") kit.engaged = 0;
}

DrivingTuning setup(const BikeAssembly& kit, double share = 0) {
    require(valid_assembly(kit), "invalid test assembly");
    DrivingTuning t;
    t.assembly = kit;
    t.front_brake_share = share;
    return t;
}

struct Dam {
    SimParams params = load_sim_params("assets/physics/ride.json");
    MapWorldQuery road{"assets/maps/tai-tam-tuk/world.fzwq", params.flyover_clearance};
    RideMode mode = RideMode::Standard;
    std::string weather = "day";

    Rider start(const BikeAssembly& kit, double speed = 8, double share = 0) {
        auto bike = build_tuned_vehicle(VehicleId::Bike, {}, setup(kit, share));
        auto rider = make_vehicle_rider(VehicleId::Bike, bike, road);
        rider.speed = speed;
        return rider;
    }

    void step(Rider& rider, DriveInput input, int tick = 0) {
        const double dt = params.clock.physics_step;
        input.tick = tick;
        input.t_ms = tick * params.clock.step_ms;
        move_cyclist(rider, input, dt, false, tick * dt, input.t_ms, params.weather_for(weather), mode, true, road, params);
        require(std::isfinite(rider.speed) && !rider.hazard && !rider.crash_time, "invalid ride");
    }
};

void brakes(Dam& dam) {
    DriveInput stop;
    stop.brake = true;
    stop.brake_press = 1;
    auto brake = [&](const char* front, const char* rear, double share = .6) {
        auto kit = split_vehicle_assembly(VehicleId::Bike, {}, {});
        if (front) find(kit, "frontBrake").key = front;
        else remove_part(kit, "frontBrake");
        if (rear) find(kit, "rearBrake").key = rear;
        else remove_part(kit, "rearBrake");
        auto rider = dam.start(kit, 8, share);
        dam.step(rider, stop);
        return rider.suspension;
    };
    const auto power = brake("power", "power"), control = brake("control", "control");
    const auto mixed = brake("power", "control"), swapped = brake("control", "power");
    auto close = [](double a, double b) { return std::abs(a - b) < 1e-12; };
    require(close(mixed.front.brake_use, power.front.brake_use) && close(mixed.rear.brake_use, control.rear.brake_use) &&
            close(swapped.front.brake_use, control.front.brake_use) && close(swapped.rear.brake_use, power.rear.brake_use) &&
            mixed.front.brake_use != swapped.front.brake_use && mixed.rear.brake_use != swapped.rear.brake_use,
            "each fitted brake must keep its own power and wet response");
    const auto front = brake("power", nullptr), rear = brake(nullptr, "control");
    require(front.rear.brake_use == 0 && rear.front.brake_use == 0 &&
            close(front.front.brake_use * .6, mixed.front.brake_use) &&
            close(rear.rear.brake_use * .4, mixed.rear.brake_use), "single brake must receive all pressure");
    const auto automatic = brake("power", "control", 0);
    require(automatic.front.brake_use > 0 && automatic.rear.brake_use > 0, "automatic split dropped an axle");

    auto kit = split_vehicle_assembly(VehicleId::Bike, {}, {});
    remove_part(kit, "frontBrake");
    remove_part(kit, "rearBrake");
    for (double speed : {0., 8.}) {
        auto rider = dam.start(kit, speed), coast = rider;
        for (int i = 0; i < 240; ++i) {
            dam.step(rider, stop, i);
            dam.step(coast, {}, i);
            require(rider.speed == coast.speed && rider.speed >= 0 && !rider.stationary_brake &&
                    !rider.brake && !rider.brake_deceleration, "brakeless bike stopped or reversed");
        }
    }
}

void drivetrain(Dam& dam) {
    DriveInput gas;
    gas.gas = true;
    auto kit = split_vehicle_assembly(VehicleId::Bike, {}, {});
    find(kit, "ring").teeth = 36;
    kit.items.push_back({"cog", "stock", 12});
    auto low = dam.start(kit);
    auto high = low;
    kit.engaged = 12;
    high.bike = build_tuned_vehicle(VehicleId::Bike, {}, setup(kit));
    require(low.bike.drive_ratio == 36. / stock_cog && high.bike.drive_ratio == 3, "gear selection or clamp");
    dam.step(low, gas);
    dam.step(high, gas);
    require(low.speed > high.speed && low.cadence > high.cadence && low.pedal_phase < high.pedal_phase,
            "selected rear cog must affect thrust and cadence");
    find(kit, "ring").teeth = 48;
    auto larger = dam.start(kit);
    dam.step(larger, gas);
    require(larger.speed < high.speed && larger.cadence < high.cadence, "chainring must affect thrust and cadence");

    gas.sprint = true;
    for (auto part : {"chain", "ring", "cog", "sprint"}) {
        auto incomplete = kit;
        remove_part(incomplete, part);
        auto rider = dam.start(incomplete);
        const bool connected = std::string_view(part) == "sprint";
        auto reference = dam.start(kit);
        DriveInput expected;
        expected.gas = connected;
        for (int i = 0; i < 120; ++i) {
            dam.step(rider, gas, i);
            dam.step(reference, expected, i);
            require(!rider.sprinting && rider.energy == 1 && rider.speed == reference.speed &&
                    rider.cadence == reference.cadence, "disconnected drive or disabled sprint changed motion");
        }
        require((rider.cadence > 0) == connected && rider.speed > 0, "coasting or pedalling");
    }
}

void rewind_shifts(Dam& dam) {
    auto kit = split_vehicle_assembly(VehicleId::Bike, {}, {});
    kit.items.push_back({"cog", "stock", 15});
    auto rider = dam.start(kit, 4);
    RunRecord run;
    run.tuning = setup(kit);
    run.parts = project_assembly(run.tuning);
    PracticeSession practice;
    DriveInput gas;
    gas.gas = true;
    const auto& params = dam.params;
    const auto& weather = params.weather_for(dam.weather);
    std::vector<Rider> before;
    // Reconstruct from the snapshot at tick 120, replay [144,240), then
    // hand over a gear selected exactly on tick 240, before pedalling.
    for (int tick = 0; tick <= 480; ++tick) {
        if (tick == 131 || tick == 144 || tick == 145 || tick == 202 || tick == 239 || tick == 240 || tick == 360) {
            kit.engaged = kit.engaged == 15 ? stock_cog : 15;
            rider.bike = build_tuned_vehicle(VehicleId::Bike, {}, setup(kit));
        }
        if (tick >= 144 && tick <= 240) before.push_back(rider);
        practice.record_pre_step(tick, tick * params.clock.physics_step, tick * params.clock.step_ms,
                                 rider, gas, "assembly", {}, {}, kit.engaged);
        dam.step(rider, gas, tick);
    }
    auto compare = [&](int tick) {
        const auto& expected = before.at(tick - 144);
        const auto* recorded = practice.recorded_tick_at_cursor();
        if (!recorded || recorded->sim_tick != tick || recorded->drive_ratio != expected.bike.drive_ratio ||
            rider.bike.drive_ratio != expected.bike.drive_ratio || rider.bike.force != expected.bike.force ||
            rider.bike.high_force != expected.bike.high_force || rider.cadence != expected.cadence ||
            rider.pedal_phase != expected.pedal_phase || rider.speed != expected.speed ||
            rider.position.x != expected.position.x || rider.position.z != expected.position.z)
            throw std::runtime_error("gear rewind mismatch at tick " + std::to_string(tick));
    };
    require(practice.anchor_section_from_history(2., .8, rider, dam.road, weather, dam.mode, params), "anchor shifts");
    const auto* entry = practice.anchored_takeover_tick();
    require(entry && entry->engaged == stock_cog && kit.engaged == 15, "entry and finish cogs");
    auto installed = run.tuning;
    installed.assembly->engaged = kit.engaged;
    require(practice.source(239).takeover_tuning(run, run.parts, run.tuning) == installed,
            "an earlier section must use its own cog, not the starting cog");
    require(entry->takeover_tuning(run, run.parts, installed) == run.tuning &&
            installed.assembly->engaged == 15, "takeover must restore the entry cog without changing the installed setup");
    auto live=installed;
    require(entry->restore_cog(live) && live==run.tuning && !entry->restore_cog(live),
            "free ride takeover must match recorded cog");
    require(!RecordedTick{}.restore_cog(live) && live==run.tuning,"missing free ride gear");
    auto changed = installed;
    find(*changed.assembly, "ring").teeth = 36;
    require(entry->takeover_tuning(run, run.parts, changed) == changed, "changed chainring lost its selected cog");
    changed = installed;
    changed.brake_bias = .25;
    require(entry->takeover_tuning(run, run.parts, changed) == changed, "changed tuning lost its selected cog");
    require(RecordedTick{}.takeover_tuning(run, run.parts, installed) == installed, "missing cog changed setup");
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (attempt) require(practice.restart_section(rider, dam.road, weather, dam.mode, params), "restart shifts");
        compare(144);
        for (int tick = 145; tick <= 240; ++tick) {
            practice.step_lead_in(rider, dam.road, weather, dam.mode, params);
            compare(tick);
        }
        require(practice.phase() == PracticePhase::Active, "shift takeover");
    }
    practice.exit_practice();
    require(practice.start_quick_rewind(2., 0., rider, dam.road, weather, dam.mode, params), "instant rewind");
    compare(240);

    // The oldest visible tick may be between snapshots after history rolls.
    // Shift in the hidden prefix, then seek all the way back to its boundary.
    practice.clear_history();
    kit.engaged = stock_cog;
    rider = dam.start(kit, 4);
    Rider oldest;
    for (int tick = 0; tick < int(PracticeSession::kMaxHistoryTicks) + 17; ++tick) {
        if (tick == 8) {
            kit.engaged = 15;
            rider.bike = build_tuned_vehicle(VehicleId::Bike, {}, setup(kit));
        }
        if (tick == 17) oldest = rider;
        DriveInput input;
        input.gas = tick < 17;
        practice.record_pre_step(tick, tick * params.clock.physics_step, tick * params.clock.step_ms,
                                 rider, input, "assembly");
        dam.step(rider, input, tick);
    }
    require(practice.start_quick_rewind(30., 0., rider, dam.road, weather, dam.mode, params), "oldest rewind");
    require(practice.takeover_sim_tick() == 17 && oldest.speed == rider.speed && oldest.cadence == rider.cadence &&
            oldest.position.x == rider.position.x && oldest.position.z == rider.position.z, "shift before oldest tick");
}

void price_and_bench(const SimParams& params) {
    auto kit = split_vehicle_assembly(VehicleId::Bike, {.tyres = "race", .brakes = "power", .frame = "agile"}, {.rear_tyre = "traction"});
    find(kit, "rearBrake").key = "control";
    kit.items.push_back({"cog", "stock", 28});
    auto tuning = setup(kit);
    const auto projected = canonicalize_build(VehicleId::Bike, {}, tuning);
    require(validate_build_projection(VehicleId::Bike, projected, tuning), "canonical projection");
    require(!tuning.is_neutral() && detect_tuning_preset_label(tuning) == "CUSTOM", "assembly preset");
    const auto budget = summarize_build(VehicleId::Bike, projected, BudgetClass::Cap400, tuning);
    const int price = part_price(VehicleId::Bike, 3, "agile") + (part_price(VehicleId::Bike, 0, "race") +
        part_price(VehicleId::Bike, 0, "traction") + part_price(VehicleId::Bike, 2, "power") +
        part_price(VehicleId::Bike, 2, "control") + part_price(VehicleId::Bike, 1, "short")) / 2;
    require(budget.total_price == price && budget.over == budget.total_price - 400 &&
            !budget.valid && !budget.illegal && !budget_swap(VehicleId::Bike, {}, 0, BudgetClass::Cap400, tuning),
            "charge installed components including spare cogs");
    auto bike = build_tuned_vehicle(VehicleId::Bike, projected, tuning);
    require(bike.tyres == "race" && bike.rear_tyre && bike.frame == "agile", "tyres or frame lost");
    find(kit, "rearTyre").key = "glue";
    require(summarize_build(VehicleId::Bike, {}, BudgetClass::Open, setup(kit)).valid &&
            summarize_build(VehicleId::Bike, {}, BudgetClass::Open, setup(kit)).illegal &&
            build_tuned_vehicle(VehicleId::Bike, {}, setup(kit)).illegal,
            "illegal rear tyre");
    auto front = split_vehicle_assembly(VehicleId::Bike, {}, {}), rear = front;
    remove_part(front, "rearBrake");
    remove_part(rear, "frontBrake");
    auto a = run_vehicle_bench(params, VehicleId::Bike, {}, setup(front)),
         b = run_vehicle_bench(params, VehicleId::Bike, {}, setup(rear));
    require(a.brake_30_m > 0 && b.brake_30_m > 0 && a.brake_30_m != b.brake_30_m &&
            a.wet_brake_30_m > 0 && b.wet_brake_30_m > 0 && a.wet_brake_30_m != b.wet_brake_30_m,
            "one-axle braking must affect stopping distance");
    std::cout << "30 km/h to rest (dry, wet) front only " << a.brake_30_m << ", " << a.wet_brake_30_m
              << " m, rear only " << b.brake_30_m << ", " << b.wet_brake_30_m << " m\n";
    kit = split_vehicle_assembly(VehicleId::Bike, {}, {});
    remove_part(kit, "chain");
    auto no_chain = run_vehicle_bench(params, VehicleId::Bike, {}, setup(kit));
    require(no_chain.accel_0_20_s < 0 && no_chain.flat_kmh < 0 && no_chain.climb_8_kmh < 0 &&
            no_chain.sprint_peak_kmh < 0 && no_chain.brake_30_m > 0, "chainless bench");
    kit = split_vehicle_assembly(VehicleId::Bike, {}, {});
    for (auto part : {"frontBrake", "rearBrake", "sprint"}) remove_part(kit, part);
    auto bare = run_vehicle_bench(params, VehicleId::Bike, {}, setup(kit));
    require(bare.accel_0_20_s > 0 && bare.brake_30_m < 0 && bare.wet_brake_30_m < 0 &&
            bare.sprint_peak_kmh < 0, "brakeless bench");
    remove_part(kit, "frame");
    require(!is_rideable(setup(kit)) && run_vehicle_bench(params, VehicleId::Bike, {}, setup(kit)) == BikeBenchResult{}, "missing frame");
}
void compare_attempts() {
    SectionComparison pair;
    auto kit=split_vehicle_assembly(VehicleId::Bike,{});
    kit.items.push_back({"cog","stock",24});
    auto first=setup(kit);
    auto finish=[&](int n,double ms) {
        PracticeSectionStats stats;
        stats.attempt_count=n;
        stats.section_ms=ms;
        pair.finish(stats);
    };
    pair.begin(VehicleId::Bike,{},first,0);
    pair.toggle_reference();
    require(!pair.reference(),"unfinished run pinned");
    finish(1,6200);
    pair.toggle_reference();
    auto second=first;
    second.assembly->items.back().teeth=27;
    pair.begin(VehicleId::Bike,{},second,0);
    finish(2,6550);
    require(pair.reference() && pair.reference()->cost==pair.current().cost &&
            pair.reference()->stats.section_ms==6200 && pair.current().stats.section_ms==6550 &&
            pair.changes().find("飞轮")!=std::string::npos,"same price, different cassette");
    std::reverse(first.assembly->items.begin(),first.assembly->items.end());
    pair.begin(VehicleId::Bike,{},first,0);
    finish(3,6110);
    require(pair.changes()=="接管配装相同","mount order is not a change");
    first.assembly->engaged=24;
    pair.begin(VehicleId::Bike,{},first,0);
    first.assembly->engaged=21;
    finish(4,5800);
    require(pair.current().gear=="24 齿" && pair.reference()->gear=="21 齿" &&
            pair.changes()=="接管挡位不同","starting gear, not the final shift");
    pair.begin(VehicleId::Bike,{},first,0);
    pair.refit();
    finish(5,6450);
    require(pair.changes().find("途中")!=std::string::npos,"mixed setup reported as one");
    pair.begin(VehicleId::Bike,{},{},0);
    finish(6,6210);
    require(pair.reference()->cost!=pair.current().cost && pair.reference()->stats.attempt_count==1,
            "price difference or reference lost on retry");
    auto motor=split_vehicle_assembly(VehicleId::Trail,{});
    motor.engaged=1;
    DrivingTuning manual;
    manual.assembly=motor;
    pair.begin(VehicleId::Trail,{},manual,3);
    require(!pair.reference() && pair.current().gear=="手动 4 挡","manual motorcycle takeover");
    finish(1,4800);
    pair.toggle_reference();
    pair.begin(VehicleId::Trail,{},manual,2);
    finish(2,4700);
    require(pair.reference()->gear=="手动 4 挡" && pair.current().gear=="手动 3 挡","live gear comparison");
    pair.clear();
    require(!pair.reference() && !pair.current().stats.attempt_count,"different section leaked a reference");
    manual.assembly->items.push_back({trail::gear_mount[1],"stock",27});
    pair.begin(VehicleId::Trail,{},manual,2);
    finish(1,5300);
    pair.toggle_reference();
    manual.assembly->items.back().teeth=28;
    pair.begin(VehicleId::Trail,{},manual,2);
    finish(2,5250);
    require(pair.reference()->cost==pair.current().cost && pair.changes().find("2 挡")!=std::string::npos,
            "same price, second gear changed from 27 to 28 teeth");
}
} // namespace

int main() try {
    compare_attempts();
    Dam dam;
    price_and_bench(dam.params);
    rewind_shifts(dam);
    for (auto mode : {RideMode::Standard, RideMode::Advanced, RideMode::Pro}) {
        dam.mode = mode;
        for (auto weather : {"day", "rain"}) {
            dam.weather = weather;
            std::cout << ride_mode_name(mode) << " " << weather << '\n';
            brakes(dam);
            drivetrain(dam);
        }
    }
    std::cout << "[PASS] axle brakes, coasting, chainring and cog choice, rewind, sprint, pricing and bench\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
}
