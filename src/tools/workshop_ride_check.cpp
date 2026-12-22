#include "race/time_trial.hpp"
#include "tools/workshop_driver.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace forzero;

namespace {
void check_ghost(const RunRecord &run, const Rider &rider, bool endurance) {
    const auto &samples = run.samples;
    if (samples.size() < 2 || samples.size() > 8200 || samples.front().t_ms != 0 ||
        std::abs(samples.back().t_ms - run.time_ms) > .001 ||
        std::hypot(samples.back().x - rider.position.x, samples.back().z - rider.position.z) > .001)
        throw std::runtime_error("Ghost does not cover start to finish");
    bool compressed = false;
    for (size_t i = 1; i < samples.size(); ++i) {
        const double interval = samples[i].t_ms - samples[i - 1].t_ms;
        if (!(interval > 0))
            throw std::runtime_error("Out-of-order ghost at sample " + std::to_string(i));
        if (i < 8200 / 2 && interval > 200)
            compressed = true;
    }
    if (endurance && (run.time_ms <= 960000 || !compressed))
        throw std::runtime_error("Long run did not exercise replay compaction");
}

void check(const WorkshopRoute &course, VehicleId vehicle, const SimParams &params, MapWorldQuery &world,
           const std::string &save_root, int index, bool endurance = false) {
    // WHUT has two distinct open courses. They must never share a PB.
    const auto id = world.campus() + "-" + std::to_string(index) +
                    (endurance ? "-endurance" : course.loop ? "-loop" : "-open");
    const auto route = course.make_trial(world, id, id);
    const auto &weather = params.weather_for("day");
    const BikeParts parts{};
    TimeTrialSession session;
    session.set_save_root(save_root);
    session.set_vehicle(vehicle);
    session.start_route(route, BudgetClass::Open, "day", parts, 360);
    int tick = 0;
    for (int attempt = 1; attempt <= (endurance ? 1 : 2); ++attempt) {
        std::cout << id << (vehicle == VehicleId::Bike ? " bike " : " trail ") << "attempt " << attempt << std::endl;
        if (attempt == 2)
            session.retry(BudgetClass::Open, "day", parts, 360);
        if (session.phase() != TrialPhase::Countdown || session.elapsed_ms() != 0 || session.next_gate() != 0 ||
            session.active_route().route_code != course.code || session.pb_record().has_value() != (attempt == 2))
            throw std::runtime_error("Invalid initial trial state");
        // Same grid placement as place_rider_at_route_start, once before countdown.
        auto rider = make_vehicle_rider(vehicle, params.stock_bike, params, world);
        relocate_rider(rider, route.start_pos, route.start_heading, params);
        rider.bike = build_tuned_vehicle(vehicle, parts, {}, params.cornering.landing_stability_cap);
        WorkshopDriver driver(course);
        int crossed = 0, last_progress = tick, best = 0;
        bool ghost = false;
        while (session.phase() != TrialPhase::Finished) {
            const auto prev = rider.position;
            if (session.phase() == TrialPhase::Racing) {
                // Reuse the slower campus-browser.mjs test pace to exceed the frame buffer.
                const auto input = driver.controls(rider, endurance ? 8.5 : 10.8);
                move_cyclist(rider, input, params.clock.physics_step, false, tick * params.clock.physics_step,
                             tick * params.clock.step_ms, weather, RideMode::Standard, true, world, params);
            }
            const auto event = session.step(prev, rider, world, params.clock.step_ms);
            ++tick;
            if (event.gate_crossed && event.gate_index != crossed++)
                throw std::runtime_error("Gate order mismatch");
            if (attempt == 2 && crossed > 0 && !ghost)
                ghost = session.current_ghost(world).has_value();
            if (driver.nearest > best) {
                best = driver.nearest;
                last_progress = tick;
            }
            if (tick - last_progress > 120 * 15 || session.elapsed_ms() > 1000 * (route.length_m + 30)) {
                std::cerr << "Stopped at " << course.path[driver.nearest].distance << " m, next gate "
                          << session.next_gate() << ", position " << rider.position.x << ", " << rider.position.z
                          << ", speed " << rider.speed << ", heading " << rider.heading << ", surface "
                          << rider.surface_kind << '\n';
                throw std::runtime_error("No forward progress");
            }
        }
        const auto &run = session.last_record().value();
        if (run.splits_ms.size() != route.gates.size() || crossed != int(route.gates.size()) ||
            run.splits_ms.front() <= 0 || run.splits_ms.back() != run.time_ms || (attempt == 2 && !ghost))
            throw std::runtime_error("Invalid timed finish or retry ghost");
        check_ghost(run, rider, endurance);
        const auto pb = load_record_json(session.record_path_for(route, BudgetClass::Open, "day"));
        if (!pb || pb->route_id != route.id || pb->campus != world.campus() || pb->vehicle != vehicle ||
            pb->splits_ms.size() != run.splits_ms.size())
            throw std::runtime_error("Missing saved PB");
        check_ghost(*pb, rider, endurance);
        std::cout << "[PASS] " << crossed << " gates, " << run.time_ms / 1000 << " s, " << run.samples.size()
                  << " samples until " << run.samples.back().t_ms / 1000 << " s\n";
    }
}
} // namespace

int main(int, char **argv) {
    try {
        const auto params = load_sim_params("baselines/hk-dam-r5/params.json");
        if (params.clock.physics_step != 1. / 120.)
            throw std::runtime_error("Expected 120 Hz physics");
        namespace fs = std::filesystem;
        const auto run_id = "stock-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto save_root = (fs::path(argv[0]).parent_path() / "route-workshop/ride-check" / run_id).string();
        const fs::path fixtures = "build/route-workshop";
        std::vector<std::string> maps{"bloomsbury"};
        if (fs::exists(fixtures / "yuehai.json"))
            maps.insert(maps.end(), {"gdut", "shunde2", "whut", "yuehai", "zzu"});
        bool pass = true;
        for (const auto &map : maps) {
            const auto base = "assets/maps/" + map;
            MapWorldQuery world(base + "/world.fzwq", params.flyover_clearance);
            const WorkshopNetwork network(parse_json_file(base + "/workshop.json"));
            const auto data = parse_json_file((fixtures / (map + ".json")).string());
            if (data.at("examples").as_array().size() != (map == "whut" ? 3u : 2u))
                throw std::runtime_error("Missing examples for " + map);
            int index = 0;
            for (const auto &example : data.at("examples").as_array()) {
                ++index;
                std::vector<std::string> stops;
                for (const auto &point : example.at("waypoints").as_array())
                    stops.push_back(point.as_string());
                const auto course = network.build(stops);
                if (course.code != example.at("code").as_string())
                    throw std::runtime_error("R1 mismatch");
                for (auto v : {VehicleId::Bike, VehicleId::Trail}) {
                    try {
                        check(course, v, params, world, save_root, index);
                    } catch (const std::exception &e) {
                        std::cerr << e.what() << '\n';
                        pass = false;
                    }
                }
                if (map == "bloomsbury" && course.loop)
                    check(course, VehicleId::Bike, params, world, save_root, index, true);
            }
        }
        return pass ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
