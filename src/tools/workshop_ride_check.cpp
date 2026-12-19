#include "race/time_trial.hpp"
#include "race/workshop_network.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace forzero;

namespace {
// FORZERO-6 scripts/lib/drive-fixed-course.mjs and src/world/geometry.js
// coursePlan. The driver sees the full stitched line, but can only send input.
struct Driver {
    const std::vector<WorkshopSample> &path;
    std::vector<double> speeds;
    double spacing;
    int nearest = 0;

    Vec3 along(double d) const {
        d = clamp(d, 0, path.back().distance);
        const auto b = std::lower_bound(path.begin() + 1, path.end(), d,
                                        [](const WorkshopSample &row, double at) { return row.distance < at; });
        const auto &a = *(b - 1);
        const double t = (d - a.distance) / std::max(.0001, b->distance - a.distance);
        return {mix(a.p.x, b->p.x, t), 0, mix(a.p.z, b->p.z, t)};
    }

    double angle(double d) const {
        const auto a = along(d - .67), b = along(d + .67);
        return std::atan2(b.z - a.z, b.x - a.x);
    }

    explicit Driver(const WorkshopRoute &course) : path(course.path) {
        const double length = path.back().distance;
        const int n = static_cast<int>(std::ceil(length / 2.35));
        spacing = length / n;
        speeds.resize(n + 1);
        for (int i = n; i >= 0; --i) {
            const double d = clamp(i * spacing, 2.45, length - 2.45);
            const double curvature = std::abs(wrap_angle(angle(d + 2.4) - angle(d - 2.4))) / 4.8;
            speeds[i] = clamp(std::sqrt(7.9 / std::max(.001, curvature)), 5.35, 14.9);
            if (i < n)
                speeds[i] = std::min(speeds[i], std::sqrt(speeds[i + 1] * speeds[i + 1] + 2 * 4.65 * spacing));
        }
    }

    DriveInput controls(const Rider &r, double limit) {
        double best = 1e12;
        for (int i = std::max(0, nearest - 7); i < std::min(int(path.size()), nearest + 76); ++i) {
            const double x = path[i].p.x - r.position.x, z = path[i].p.z - r.position.z;
            if (x * x + z * z < best) {
                nearest = i;
                best = x * x + z * z;
            }
        }
        const double d = path[nearest].distance;
        const auto goal = along(d + clamp(1.7 + r.speed * .29, 1.85, 5.8));
        const double turn =
            wrap_angle(std::atan2(goal.z - r.position.z, goal.x - r.position.x) - r.heading - r.yaw_rate * .085);
        const double i = std::min((d + .65) / spacing, double(speeds.size() - 1));
        const double planned = mix(speeds[std::floor(i)], speeds[std::ceil(i)], i - std::floor(i));
        const double speed = std::min({planned, limit,
                                       std::abs(turn) > .75   ? 5.4
                                       : std::abs(turn) > .38 ? 7.9
                                                              : limit});
        DriveInput input;
        input.has_steering = false;
        input.left = turn < -.025;
        input.right = turn > .025;
        input.gas = r.speed < speed - .06;
        input.brake = r.speed > speed + .32;
        return input;
    }
};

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
           bool endurance = false) {
    const std::string id = endurance ? "endurance" : course.loop ? "loop" : "open";
    const auto route = course.make_trial(world, id, id);
    const auto &weather = params.weather_for("day");
    const BikeParts parts{};
    TimeTrialSession session;
    // Every test starts without a stale personal best from a previous run.
    static const auto save_root = std::string("build/route-workshop/ride-check/stock-") +
                                  std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    session.set_save_root(save_root);
    session.set_vehicle(vehicle);
    session.start_route(route, BudgetClass::Open, "day", parts, 360);
    int tick = 0;
    for (int attempt = 1; attempt <= (endurance ? 1 : 2); ++attempt) {
        std::cout << id << (vehicle == VehicleId::Bike ? " bike " : " trail ") << "attempt " << attempt << std::endl;
        if (attempt == 2)
            session.retry(BudgetClass::Open, "day", parts, 360);
        if (session.phase() != TrialPhase::Countdown || session.elapsed_ms() != 0 || session.next_gate() != 0 ||
            session.active_route().route_code != course.code || (attempt == 2 && !session.pb_record()))
            throw std::runtime_error("Invalid initial trial state");
        // Same grid placement as place_rider_at_route_start, once before countdown.
        auto rider = make_vehicle_rider(vehicle, params.stock_bike, params, world);
        relocate_rider(rider, route.start_pos, route.start_heading, params);
        rider.bike = build_tuned_vehicle(vehicle, parts, {}, params.cornering.landing_stability_cap);
        Driver driver(course);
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
        if (!pb || pb->vehicle != vehicle || pb->splits_ms.size() != run.splits_ms.size())
            throw std::runtime_error("Missing saved PB");
        check_ghost(*pb, rider, endurance);
        std::cout << "[PASS] " << crossed << " gates, " << run.time_ms / 1000 << " s, " << run.samples.size()
                  << " samples until " << run.samples.back().t_ms / 1000 << " s\n";
    }
}
} // namespace

int main() {
    try {
        const auto params = load_sim_params("baselines/hk-dam-r5/params.json");
        if (params.clock.physics_step != 1. / 120.)
            throw std::runtime_error("Expected 120 Hz physics");
        MapWorldQuery world("assets/maps/bloomsbury/world.fzwq", params.flyover_clearance);
        const WorkshopNetwork network(parse_json_file("assets/maps/bloomsbury/workshop.json"));
        const auto data = parse_json_file("build/route-workshop/bloomsbury.json");
        if (data.at("examples").as_array().size() != 2)
            throw std::runtime_error("Expected both London examples");
        bool pass = true;
        for (const auto &example : data.at("examples").as_array()) {
            std::vector<std::string> stops;
            for (const auto &point : example.at("waypoints").as_array())
                stops.push_back(point.as_string());
            const auto course = network.build(stops);
            if (course.code != example.at("code").as_string())
                throw std::runtime_error("R1 mismatch");
            for (auto v : {VehicleId::Bike, VehicleId::Trail}) {
                try {
                    check(course, v, params, world);
                } catch (const std::exception &e) {
                    std::cerr << e.what() << '\n';
                    pass = false;
                }
            }
            if (course.loop)
                check(course, VehicleId::Bike, params, world, true);
        }
        return pass ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
