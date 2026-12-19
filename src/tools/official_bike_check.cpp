#include "race/official_courses.hpp"
#include "race/rivals.hpp"
#include "tools/workshop_driver.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace forzero;
namespace fs = std::filesystem;

void require(bool pass, std::string_view reason) {
    if (!pass) throw std::runtime_error(std::string(reason));
}

// Use only the XZ polyline of the FORZERO 6 benchmark as a navigation aid.
// No poses, speeds, times or controls from the benchmark enter the simulation.
WorkshopRoute guide(const OfficialCourse& course) {
    const auto run = rival_benchmark(course.route, VehicleId::Bike);
    require(run && run->splits_ms == course.bike.splits_ms, "Missing or mismatched benchmark");
    WorkshopRoute layout;
    auto& path = layout.path;
    for (const auto& s : run->samples) {
        if (path.empty()) {
            path.push_back({{s.x, 0, s.z}, 0});
            continue;
        }
        // The driver's search spans 75 rows. Keep it within 19 m, so at
        // Zhaonan bridge it cannot jump to the road 70 m ahead underneath.
        const auto a = path.back();
        const double d = std::hypot(s.x - a.p.x, s.z - a.p.z);
        const int n = static_cast<int>(std::ceil(d / .25));
        for (int i = 1; i <= n; ++i) {
            const double t = double(i) / n;
            path.push_back({{mix(a.p.x, s.x, t), 0, mix(a.p.z, s.z, t)}, a.distance + d*t});
        }
    }
    require(path.size() >= 2, "Missing driving line");
    return layout;
}

// Recompute the crossing time from the two actual rider positions, independently
// of the session clock. Crossings must be on the correct deck and in the arch.
double split(const RouteGate& gate, Vec3 prev, Vec3 next, MapWorldQuery& world, int tick, double step_ms) {
    const auto project = [&](Vec3 p, Vec3 axis) {
        return (p.x - gate.pos.x)*axis.x + (p.z - gate.pos.z)*axis.z;
    };
    const double a = project(prev, gate.forward), b = project(next, gate.forward);
    require(a <= 0 && b > 0, "Wrong crossing direction");
    const double t = -a / (b - a);
    const Vec3 hit{mix(prev.x, next.x, t), mix(prev.y, next.y, t), mix(prev.z, next.z, t)};
    require(std::abs(project(hit, gate.side)) <= gate.half_width, "Outside gate");
    const double road = world.ride_elevation(hit.x, hit.z) + kRoadY;
    require(std::abs(hit.y - road - gate.rise) <= .95, "Wrong level");
    return (tick + t)*step_ms;
}

int attempt(TimeTrialSession& session, const WorkshopRoute& layout,
            MapWorldQuery& world, const SimParams& params, bool retry) {
    const auto& route = session.active_route();
    WorkshopDriver driver(layout);
    require(session.phase() == TrialPhase::Countdown && session.next_gate() == 0 && session.elapsed_ms() == 0
            && session.pb_record().has_value() == retry, "Bad attempt reset or PB collision");
    auto rider = make_vehicle_rider(VehicleId::Bike, params.stock_bike, params, world);
    relocate_rider(rider, route.start_pos, route.start_heading, params);
    rider.bike = build_tuned_vehicle(VehicleId::Bike, {}, {}, params.cornering.landing_stability_cap);
    const auto& weather = params.weather_for("day");
    const auto step_ms = params.clock.step_ms;
    for (int i = 1; i <= 360; ++i) {
        const auto event = session.step(rider.position, rider, world, step_ms);
        require(event.go_signal == (i == 360) && !event.gate_crossed, "Wrong countdown");
    }
    std::vector<double> times;
    int tick = 0;
    const int limit = static_cast<int>(120 * (std::ceil(route.length_m / 5) + 40));
    for (; session.phase() == TrialPhase::Racing; ++tick) {
        const auto prev = rider.position;
        if (tick >= limit)
            throw std::runtime_error("Timeout before gate " + std::to_string(times.size()) + " at "
                + std::to_string(layout.path[driver.nearest].distance) + " m, XZ "
                + std::to_string(prev.x) + ", " + std::to_string(prev.z));
        move_cyclist(rider, driver.controls(rider, 10.8), params.clock.physics_step, false,
            tick * params.clock.physics_step, tick * step_ms, weather, RideMode::Standard,
            true, world, params);
        const auto next = rider.position;
        if (rider.hazard || !(std::hypot(next.x - prev.x, next.z - prev.z) < 1))
            throw std::runtime_error("Interrupted ride at tick " + std::to_string(tick));
        const auto event = session.step(prev, rider, world, step_ms);
        if (!event.gate_crossed) continue;
        const auto index = static_cast<int>(times.size());
        require(event.gate_index == index && session.next_gate() == index + 1, "Wrong gate order");
        try {
            times.push_back(split(route.gates.at(index), prev, next, world, tick, step_ms));
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string(e.what()) + " at gate " + std::to_string(index)
                                     + ", tick " + std::to_string(tick));
        }
        require(event.finished == (times.size() == route.gates.size()), "Wrong finish event");
        if (retry) {
            require(event.split_delta_ms == 0., "Retry split drift at gate " + std::to_string(index));
            if (!event.finished) {
                const auto ghost = session.current_ghost(world);
                require(ghost && ghost->vehicle == VehicleId::Bike
                        && std::hypot(ghost->position.x - next.x, ghost->position.z - next.z) < 1,
                        "Retry ghost missing or off course");
            }
        }
    }
    require(session.phase() == TrialPhase::Finished && session.last_record() && session.last_was_new_pb() == !retry
            && times.size() == route.gates.size(), "Incomplete race or wrong PB decision");
    const auto& record = *session.last_record();
    require(record.splits_ms.size() == times.size() && record.splits_ms.back() == record.time_ms
            && record.time_ms == session.last_finish_ms() && record.time_ms == session.elapsed_ms(),
            "Missing splits or wrong finish time");
    for (std::size_t i = 0; i < times.size(); ++i) {
        require(times[i] > (i ? times[i-1] : 0) && std::abs(times[i] - record.splits_ms[i]) < .00001,
                "Wrong fractional time at gate " + std::to_string(i));
    }
    return tick;
}

// Personal best JSON uses four decimal places. Ghost sample times are rounded to .001 ms.
bool same_motion(const GhostMotion& a, const GhostMotion& b) {
    auto same = [](double x, double y) { return std::abs(x - y) < .000051; };
    return same(a.lean, b.lean) && same(a.pitch, b.pitch) && same(a.stand, b.stand) && same(a.tuck, b.tuck)
        && same(a.pedal, b.pedal) && same(a.front, b.front) && same(a.rear, b.rear) && same(a.foot, b.foot);
}

void verify_ghost(const RunRecord& saved, const RunRecord& run) {
    require(saved.samples.size() == run.samples.size() && saved.samples.size() >= 2
            && saved.samples.front().t_ms == 0 && std::abs(saved.samples.back().t_ms - run.time_ms) <= .0005,
            "Incomplete saved ghost");
    double previous = -1;
    for (std::size_t i = 0; i < run.samples.size(); ++i) {
        const auto& a = saved.samples[i];
        const auto& b = run.samples[i];
        require(a.t_ms > previous && a.t_ms == b.t_ms && a.x == b.x && a.z == b.z && a.y_rel == b.y_rel
                && a.heading == b.heading && a.speed == b.speed && a.travel == b.travel && a.steering == b.steering
                && same_motion(a.motion, b.motion),
                "Saved ghost mismatch at sample " + std::to_string(i));
        previous = a.t_ms;
    }
}

int ride(const OfficialCourse& course, MapWorldQuery& world, const SimParams& params, const std::string& root) {
    const auto& route = course.route;
    const auto layout = guide(course);
    TimeTrialSession session;
    session.set_save_root(root);
    session.set_vehicle(VehicleId::Bike);
    session.start_route(route, BudgetClass::Open, "day", {}, 360);
    const int ticks = attempt(session, layout, world, params, false);
    session.retry(BudgetClass::Open, "day", {}, 360);
    require(attempt(session, layout, world, params, true) == ticks && session.last_finish_delta_ms() == 0.,
            "Retry finish mismatch");
    const auto& run = *session.last_record();
    const auto saved = load_record_json(session.record_path_for(route, BudgetClass::Open, "day"));
    require(saved && saved->route_id == route.id && saved->map_revision == route.map_revision
            && saved->campus == route.campus && saved->weather == "day" && saved->vehicle == VehicleId::Bike
            && saved->budget_class == budget_class_name(BudgetClass::Open)
            && saved->parts == BikeParts{} && saved->tuning == DrivingTuning{}
            && saved->splits_ms.size() == run.splits_ms.size() && saved->time_ms == saved->splits_ms.back(),
            "Wrong saved record");
    for (std::size_t i = 0; i < run.splits_ms.size(); ++i)
        require(std::abs(saved->splits_ms[i] - run.splits_ms[i]) < .000051, "Saved split mismatch");
    verify_ghost(*saved, run);
    const auto medal = course.bike.medal(run.time_ms);
    const bool earned = !route.reversed && route.laps == 1 && run.time_ms > 4000 && run.time_ms <= course.bike.bronze_ms;
    require(medal == course.bike.medal(saved->time_ms) && earned == !medal.empty(),
            "Medal mismatch");
    std::cout << route.route_code << " " << run.splits_ms.size() << " gates " << std::fixed << std::setprecision(3)
              << run.time_ms << " ms " << (medal.empty() ? "-" : medal) << std::endl;
    return 2*ticks;
}
} // namespace

int main(int argc, char** argv) try {
    const bool all = argc == 2 && std::string(argv[1]) == "--all";
    require(argc == 1 || all, "Usage: forzero_official_bike_check [--all]");
    const auto params = load_sim_params("baselines/hk-dam-r5/params.json");
    require(params.clock.physics_step == 1. / 120., "Expected 120 Hz");
    const auto root = fs::temp_directory_path() / ("forzero-bike-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(fs::create_directory(root), "Could not create temporary save directory");
    int done = 0, gates = 0, steps = 0;
    for (const std::string campus : {"bloomsbury","gdut","shunde","shunde2","tai-tam-tuk","whut","yuehai","zzu"}) {
        const auto dir = "assets/maps/" + campus + "/";
        MapWorldQuery world(dir + "world.fzwq", params.flyover_clearance);
        for (const auto& course : load_official_courses(world, dir + "official.json")) {
            if (!all && !course.awards_medals()) continue;
            try {
                steps += ride(course, world, params, root.string());
                gates += course.route.timed_gate_count();
                ++done;
            } catch (const std::exception& e) {
                std::cerr << course.route.route_code << " failed " << e.what() << std::endl;
            }
        }
    }
    fs::remove_all(root);
    std::cout << done << " routes, " << gates << " gates per pass, " << steps << " steps including retry\n";
    require(done == (all ? 164 : 50) && gates == (all ? 2396 : 441), "Incomplete catalog");
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Official bike check failed: " << e.what() << '\n';
    return 1;
}
