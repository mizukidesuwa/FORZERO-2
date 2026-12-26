#include "core/json.hpp"
#include "sim/params.hpp"
#include "world/map_world_query.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using namespace forzero;

namespace {
struct QueryAuditStats {
    std::size_t total_calls = 0;
    double max_num_err = 0.0;
};

QueryAuditStats audit_map_queries(MapWorldQuery& world, const CourseParams& course, const std::string& queries_path) {
    QueryAuditStats stats;
    for_each_jsonl_line(queries_path, [&](JsonValue&& row, std::size_t index) {
        const int tick = row.at("tick").as_int();
        const auto& calls = row.at("calls").as_array();
        // The initialization record is tick -1. A gap drops an entire group of checks.
        if (tick != static_cast<int>(index) - 1 || calls.empty())
            throw std::runtime_error("Incomplete query record in " + queries_path + " at row " + std::to_string(index + 1));
        for (std::size_t ci = 0; ci < calls.size(); ++ci) {
            const auto& c = calls[ci];
            const std::string& fn = c.at("fn").as_string();
            const auto& args = c.at("args").as_array();
            const JsonValue* ret = c.find("ret");
            if (!ret && fn != "flyoverAt" && fn != "terrainMeshHeight" && fn != "detailAt")
                throw std::runtime_error("Missing query result for " + fn + " at tick " + std::to_string(tick));
            ++stats.total_calls;

            auto check_num = [&](double actual, double expected) {
                const double err = std::abs(actual - expected);
                if (err > stats.max_num_err) stats.max_num_err = err;
                if (!std::isfinite(err) || err > 1e-12) {
                    std::ostringstream oss;
                    oss << "Query audit numeric mismatch at tick " << tick << " call #" << ci
                        << " (" << fn << "): actual=" << std::setprecision(17) << actual
                        << " expected=" << expected << " err=" << err;
                    throw std::runtime_error(oss.str());
                }
            };
            auto check_bool = [&](bool actual, bool expected) {
                if (actual != expected) {
                    std::ostringstream oss;
                    oss << "Query audit bool mismatch at tick " << tick << " call #" << ci
                        << " (" << fn << "): actual=" << actual << " expected=" << expected;
                    throw std::runtime_error(oss.str());
                }
            };
            auto check_str = [&](const std::string& actual, const std::string& expected) {
                if (actual != expected) {
                    std::ostringstream oss;
                    oss << "Query audit string mismatch at tick " << tick << " call #" << ci
                        << " (" << fn << "): actual=" << actual << " expected=" << expected;
                    throw std::runtime_error(oss.str());
                }
            };

            if (fn == "courseGround") {
                const auto& sp = args.at(1).as_array();
                Vec3 v = world.course_ground(course, {sp.at(0).as_number(), sp.at(1).as_number(), sp.at(2).as_number()});
                const auto& exp = ret->as_array();
                check_num(v.x, exp.at(0).as_number());
                check_num(v.y, exp.at(1).as_number());
                check_num(v.z, exp.at(2).as_number());
            } else if (fn == "courseSurfaceKind") {
                const auto& pt = args.at(1).as_array();
                check_str(world.course_surface_kind(course, {pt.at(0).as_number(), pt.at(1).as_number(), pt.at(2).as_number()}), ret->as_string());
            } else if (fn == "flyoverAt") {
                auto actual = world.flyover_at(args.at(0).as_number(), args.at(1).as_number());
                if (!ret || ret->is_null()) {
                    if (actual.has_value()) throw std::runtime_error("flyoverAt expected null at tick " + std::to_string(tick));
                } else {
                    if (!actual.has_value()) throw std::runtime_error("flyoverAt expected number at tick " + std::to_string(tick));
                    check_num(*actual, ret->as_number());
                }
            } else if (fn == "rideElevation") {
                check_num(world.ride_elevation(args.at(0).as_number(), args.at(1).as_number()), ret->as_number());
            } else if (fn == "terrainMeshHeight") {
                auto actual = world.terrain_mesh_height(args.at(0).as_number(), args.at(1).as_number());
                if (!ret || ret->is_null()) {
                    if (actual.has_value()) throw std::runtime_error("terrainMeshHeight expected null at tick " + std::to_string(tick));
                } else {
                    if (!actual.has_value()) throw std::runtime_error("terrainMeshHeight expected number at tick " + std::to_string(tick));
                    check_num(*actual, ret->as_number());
                }
            } else if (fn == "surfaceKindAt") {
                const bool exploring = args.size() > 2 ? args.at(2).as_bool() : false;
                const bool on_deck = args.size() > 3 ? args.at(3).as_bool() : false;
                check_str(world.surface_kind_at(args.at(0).as_number(), args.at(1).as_number(), exploring, on_deck), ret->as_string());
            } else if (fn == "detailAt") {
                auto actual = world.detail_at(args.at(0).as_number(), args.at(1).as_number(), args.at(2).as_string(), args.at(3).as_bool());
                if (!ret || ret->is_null()) {
                    if (actual.has_value()) throw std::runtime_error("detailAt expected undefined/null at tick " + std::to_string(tick));
                } else {
                    if (!actual.has_value()) throw std::runtime_error("detailAt expected string at tick " + std::to_string(tick));
                    check_str(*actual, ret->as_string());
                }
            } else if (fn == "riderGrade") {
                const auto& pt = args.at(0).as_array();
                check_num(world.rider_grade({pt.at(0).as_number(), pt.at(1).as_number(), pt.at(2).as_number()}, args.at(1).as_number()), ret->as_number());
            } else if (fn == "inBounds") {
                check_bool(world.in_bounds(args.at(0).as_number(), args.at(1).as_number()), ret->as_bool());
            } else if (fn == "waterHazardAt") {
                std::optional<double> deck;
                if (args.size() > 2 && args.at(2).is_number()) deck = args.at(2).as_number();
                check_bool(world.water_hazard_at(args.at(0).as_number(), args.at(1).as_number(), deck), ret->as_bool());
            } else if (fn == "cliffHazardAt") {
                std::optional<double> deck;
                if (args.size() > 3 && args.at(3).is_number()) deck = args.at(3).as_number();
                check_bool(world.cliff_hazard_at(args.at(0).as_number(), args.at(1).as_number(), args.at(2).as_number(), deck), ret->as_bool());
            } else if (fn == "safeToRide") {
                const bool exploring = args.size() > 2 ? args.at(2).as_bool() : false;
                const bool skip_hazard = args.size() > 3 ? args.at(3).as_bool() : false;
                check_bool(world.safe_to_ride(args.at(0).as_number(), args.at(1).as_number(), exploring, skip_hazard), ret->as_bool());
            } else {
                throw std::runtime_error("Unhandled query function in audit: " + fn);
            }
        }
    });
    if (stats.total_calls == 0) throw std::runtime_error("Empty world query file: " + queries_path);
    return stats;
}

void check_world_queries(MapWorldQuery& world, const CourseParams& course) {
    CourseParams fly_course = course;
    fly_course.flyover = true;
    const Vec3 deck_pt = world.course_ground(fly_course, {114.0, kRoadY, 94.0});
    if (std::abs(deck_pt.y - 6.341) > 1e-6) {
        throw std::runtime_error("MapWorldQuery::course_ground flyover deck height mismatch");
    }
    if (world.course_surface_kind(fly_course, {114.0, 6.341, 94.0}) != "paved") {
        throw std::runtime_error("MapWorldQuery::course_surface_kind flyover expected paved");
    }

    // Dynamic obstacle footprint injection & cleanup check
    const double obs_x = 44.0, obs_z = 155.9;
    if (!world.safe_to_ride(obs_x, obs_z, false, true)) {
        throw std::runtime_error("Expected dam road point (44.0, 155.9) to be clear before obstacle");
    }
    const double obs_top = world.ride_elevation(obs_x, obs_z) + 1.2;
    world.add_obstacle_footprint(obs_x, obs_z, 2.2, 0.85, 0.56, obs_top);
    if (world.safe_to_ride(obs_x, obs_z, false, true)) {
        throw std::runtime_error("MapWorldQuery::add_obstacle_footprint failed to block obstacle center");
    }
    if (!world.safe_to_ride(obs_x + 3.0, obs_z + 3.0, false, true)) {
        throw std::runtime_error("MapWorldQuery::add_obstacle_footprint unexpectedly blocked clear point 3m away");
    }
    world.clear_dynamic_obstacles();
    if (!world.safe_to_ride(obs_x, obs_z, false, true)) {
        throw std::runtime_error("MapWorldQuery::clear_dynamic_obstacles failed to restore clear road");
    }
    std::cout << "[OK] World self-test passed: flyover courseGround and dynamic obstacles\n";
}

} // namespace

int main(int argc, char** argv) try {
    fs::path baseline = "baselines/hk-dam-r5";
    fs::path world_path;
    bool self_test = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg.starts_with("--baseline-dir=")) baseline = arg.substr(15);
        else if (arg.starts_with("--world=")) world_path = arg.substr(8);
        else if (arg == "--self-test") self_test = true;
        else if (arg != "--verify-queries") {
            std::cerr << "Unsupported option " << arg << ". Use forzero_replay --verify-queries --self-test "
                         "for map queries or ctest -R ^drive$ for current driving physics.\n";
            return 2;
        }
    }
    if (world_path.empty()) world_path = baseline / "world-tai-tam-tuk-r5.json";
    const auto params = load_sim_params((baseline / "params.json").string());
    MapWorldQuery world(world_path.string(), params.flyover_clearance);
    if (world.campus() != params.course.campus || world.map_revision() != params.course.map_revision)
        throw std::runtime_error("World query fixture and map revision differ");

    QueryAuditStats total;
    for (const char* file : {"queries-standard-day.jsonl", "queries-standard-rain.jsonl",
                             "queries-advanced-day.jsonl", "queries-advanced-rain.jsonl"}) {
        const auto stats = audit_map_queries(world, params.course, (baseline / file).string());
        total.total_calls += stats.total_calls;
        total.max_num_err = std::max(total.max_num_err, stats.max_num_err);
    }
    if (self_test) check_world_queries(world, params.course);
    std::cout << "[OK] " << total.total_calls << " map queries, max numeric error "
              << std::scientific << std::setprecision(2) << total.max_num_err << '\n';
    return 0;
} catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
}
