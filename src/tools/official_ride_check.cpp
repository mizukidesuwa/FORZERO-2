#include "race/official_courses.hpp"
#include "race/route_store.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

namespace {
using namespace forzero;

// FORZERO 6 scripts/lib/drive-fixed-course.mjs. The fixture contains the route
// and its plannedSpeed samples only. The driver can send keyboard actions.
struct Driver {
    struct Row { double x, z, distance, speed; };
    std::vector<Row> path;
    int nearest = 0;

    explicit Driver(const JsonValue& fixture) {
        for (const auto& item : fixture.at("rows").as_array()) {
            const auto& v = item.as_array();
            path.push_back({v.at(0).as_number(), v.at(1).as_number(), v.at(2).as_number(), v.at(3).as_number()});
        }
        if (path.size() < 2) throw std::runtime_error("Empty driver path");
    }

    DriveInput actions(const Rider& rider) {
        double best = std::numeric_limits<double>::infinity();
        for (int i = std::max(0, nearest - 7); i < std::min(static_cast<int>(path.size()), nearest + 76); ++i) {
            const double x = path[i].x - rider.position.x, z = path[i].z - rider.position.z;
            if (x*x + z*z < best) {
                best = x*x + z*z;
                nearest = i;
            }
        }
        const double at = std::min(path.back().distance, path[nearest].distance + clamp(1.7 + .29 * rider.speed, 1.85, 5.8));
        const auto b = std::lower_bound(path.begin() + 1, path.end(), at,
            [](const Row& r, double d) { return r.distance < d; });
        const auto& a = *(b - 1);
        const double t = (at - a.distance) / std::max(.0001, b->distance - a.distance);
        const double aim = std::atan2(mix(a.z, b->z, t) - rider.position.z, mix(a.x, b->x, t) - rider.position.x);
        const double turn = wrap_angle(aim - rider.heading - rider.yaw_rate * .085);
        const double speed = std::min(path[nearest].speed, std::abs(turn) > .75 ? 5.4 : std::abs(turn) > .38 ? 7.9 : 10.8);
        DriveInput input;
        input.has_steering = false;
        input.left = turn < -.025;
        input.right = turn > .025;
        input.gas = rider.speed < speed - .06;
        input.brake = rider.speed > speed + .32;
        return input;
    }
};

Rider stock_rider(const CustomRoute& route, VehicleId vehicle, const SimParams& params, MapWorldQuery& world) {
    auto rider = make_vehicle_rider(vehicle, params.stock_bike, params, world);
    relocate_rider(rider, route.start_pos, route.start_heading, params);
    rider.bike = build_tuned_vehicle(vehicle, {}, {}, params.cornering.landing_stability_cap);
    return rider;
}

// Replay the source driver's recorded actions independently of the native driver.
// Report deviations even if both riders still reach the same gate on the same tick.
void compare(const CustomRoute& route, const JsonValue& fixture, VehicleId vehicle, const SimParams& params,
             MapWorldQuery& world, const std::string& save_root) {
    const auto key = route.route_code + "." + vehicle_id_name(vehicle);
    std::ifstream trace("build/official-courses/" + key + ".txt");
    std::string rules, revision;
    int ticks;
    double finish;
    if (!(trace >> rules >> revision >> ticks >> finish) || rules != "ride-controls-v8" || revision != route.map_revision)
        throw std::runtime_error(key + " missing or mismatched FORZERO 6 reference");
    auto rider = stock_rider(route, vehicle, params, world);
    TimeTrialSession session;
    session.set_vehicle(vehicle);
    session.set_save_root(save_root);
    session.start_route(route, BudgetClass::Open, "day", {}, 0);
    Driver driver(fixture);
    double worst = 0;
    bool divergence = false, different_input = false;
    for (int i = 0; i < ticks; ++i) {
        DriveInput input;
        input.has_steering = false;
        Vec3 expected;
        double speed, heading;
        if (!(trace >> input.gas >> input.brake >> input.left >> input.right
                    >> expected.x >> expected.y >> expected.z >> speed >> heading))
            throw std::runtime_error(key + " truncated reference");
        const auto native = driver.actions(rider);
        if (!different_input && (native.gas != input.gas || native.brake != input.brake
            || native.left != input.left || native.right != input.right)) {
            std::cout << key << " first driver disagreement at tick " << i << '\n';
            different_input = true;
        }
        const auto prev = rider.position;
        move_cyclist(rider, input, params.clock.physics_step, false, i * params.clock.physics_step,
            i * params.clock.step_ms, params.weather_for("day"), RideMode::Standard, true, world, params);
        session.step(prev, rider, world, params.clock.step_ms);
        const double d = std::hypot(expected.x - rider.position.x, expected.y - rider.position.y, expected.z - rider.position.z);
        if (!divergence && !(d <= 1e-9 && std::abs(rider.speed-speed)<=1e-9 && std::abs(rider.heading-heading)<=1e-9)) {
            std::cout << key << " first deviation at tick " << i << ", " << d << " m, "
                      << rider.speed - speed << " m/s, " << rider.heading - heading << " rad\n";
            divergence = true;
        }
        worst = std::max(worst, d);
    }
    if (!session.last_record()) throw std::runtime_error(key + " did not finish with the reference input");
    std::cout << key << " max position error " << worst << " m, finish delta "
              << session.last_record()->time_ms - finish << " ms\n";
    if (different_input || divergence) throw std::runtime_error(key+" v8 ride mismatch");
}

void ride(const OfficialCourse& course, const JsonValue& fixture, VehicleId vehicle,
          const SimParams& params, MapWorldQuery& world, const std::string& save_root) {
    const auto& route = course.route;
    const auto& weather = params.weather_for("day");
    const auto& targets = course.targets(vehicle);
    const auto label = route.id + " " + vehicle_id_name(vehicle);
    const BikeParts parts{};
    TimeTrialSession session;
    session.set_save_root(save_root);
    session.set_vehicle(vehicle);
    session.start_route(route, BudgetClass::Open, "day", parts, 360);
    RouteStore store(save_root);
    for (int attempt = 1; attempt <= 2; ++attempt) {
        if (attempt == 2) session.retry(BudgetClass::Open, "day", parts, 360);
        if (session.phase() != TrialPhase::Countdown || session.elapsed_ms() != 0 || session.next_gate() != 0
            || session.active_route().id != route.id || session.pb_record().has_value() != (attempt == 2))
            throw std::runtime_error(label + " incorrect initial state or PB collision");
        auto rider = stock_rider(route, vehicle, params, world);
        Driver driver(fixture);
        int crossed = 0;
        bool ghost = false;
        for (int tick = 0; session.phase() != TrialPhase::Finished; ++tick) {
            const auto prev = rider.position;
            if (session.phase() == TrialPhase::Racing) {
                if (session.elapsed_ms() > 1000 * (std::ceil(route.length_m / 5) + 40))
                    throw std::runtime_error(label + " timeout before gate " + std::to_string(session.next_gate())
                        + " at " + std::to_string(driver.path[driver.nearest].distance) + " m");
                move_cyclist(rider, driver.actions(rider), params.clock.physics_step, false,
                    tick * params.clock.physics_step, tick * params.clock.step_ms, weather, RideMode::Standard,
                    true, world, params);
            }
            const auto event = session.step(prev, rider, world, params.clock.step_ms);
            if (event.gate_crossed && event.gate_index != crossed++)
                throw std::runtime_error(label + " wrong gate order");
            if (attempt == 2 && crossed > 0 && !ghost) ghost = session.current_ghost(world).has_value();
        }
        const auto& run = session.last_record().value();
        if (run.splits_ms.size() != route.gates.size() || crossed != static_cast<int>(route.gates.size())
            || run.splits_ms.front() <= 0 || run.splits_ms.back() != run.time_ms || (attempt == 2 && !ghost)
            || !std::is_sorted(run.splits_ms.begin(), run.splits_ms.end()))
            throw std::runtime_error(label + " missing splits or retry ghost");
        const auto pb = store.load_best(route, BudgetClass::Open, "day", vehicle);
        if (!pb || pb->route_id != route.id || pb->vehicle != vehicle || pb->samples.empty()
            || pb->splits_ms.size() != route.gates.size() || std::abs(pb->time_ms - run.time_ms) > .0001
            || session.last_was_new_pb() != (attempt == 1))
            throw std::runtime_error(label + " PB or deterministic retry mismatch");
        const auto medal = targets.medal(run.time_ms);
        std::cout << label << " attempt " << attempt << ", " << crossed << " gates, " << run.time_ms
                  << " ms, " << (medal.empty() ? "no medal" : medal) << '\n';
        if (medal != targets.medal(pb->time_ms) || (!course.awards_medals() && !medal.empty())
            || (course.base_id == "pumping-station-flyover" && course.awards_medals()
                && medal != (vehicle == VehicleId::Bike ? "银牌" : "铜牌")))
            throw std::runtime_error(label + " medal mismatch");
    }
}
} // namespace

int main(int argc, char** argv) try {
    const bool reference = argc == 2 && std::string(argv[1]) == "--reference";
    if (argc != 1 && !reference) throw std::runtime_error("Usage: forzero_official_ride_check [--reference]");
    const auto params = load_sim_params("baselines/hk-dam-r5/params.json");
    if (params.clock.physics_step != 1. / 120.) throw std::runtime_error("Expected 120 Hz physics");
    const auto save_root = "build/official-courses/runs-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto fixtures = parse_json_file("build/official-courses/ride.json");
    std::set<std::string> tested;
    for (const auto& fixture : fixtures.as_array()) {
        const bool designed = fixture.at("designed").as_bool();
        if (reference && designed) continue;
        const auto dir = "assets/maps/" + fixture.at("campus").as_string() + "/";
        MapWorldQuery world(dir + "world.fzwq", params.flyover_clearance);
        const auto courses = designed ? load_designed_courses(world, dir + "designed.json")
                                      : load_official_courses(world, dir + "official.json");
        const auto* course = find_official_course(courses, fixture.at("id").as_string(),
            fixture.at("reverse").as_bool(), fixture.at("laps").as_int());
        if (!course || course->route.route_code != fixture.at("code").as_string()
            || !course->route.id.starts_with(designed ? "designed-" : "official-")
            || !tested.insert(course->route.id).second)
            throw std::runtime_error("Invalid driver fixture");
        for (const auto v : {VehicleId::Bike, VehicleId::Trail}) {
            if (reference) compare(course->route, fixture, v, params, world, save_root);
            else ride(*course, fixture, v, params, world, save_root);
        }
    }
    if (tested.size() != (reference ? 4u : 18u)) throw std::runtime_error("Missing official or designed ride fixtures");
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Official ride check failed: " << e.what() << '\n';
    return 1;
}
