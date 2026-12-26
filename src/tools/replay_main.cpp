#include "core/json.hpp"
#include "core/math.hpp"
#include "sim/bike_build.hpp"
#include "sim/input.hpp"
#include "sim/params.hpp"
#include "sim/rider.hpp"
#include "sim/world_query.hpp"
#include "world/map_world_query.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace forzero;

namespace {

struct ToleranceSpec {
    const char* field;
    double limit;
    const char* unit;
};

constexpr ToleranceSpec kTolerances[] = {
    {"position", 1e-3, "m"},
    {"speed", 1e-3, "m/s"},
    {"lateralSpeed", 1e-3, "m/s"},
    {"heading", 1e-4, "rad"},
    {"steering", 1e-3, "norm"},
    {"throttle", 1e-3, "norm"},
    {"brake", 1e-3, "norm"},
    {"stationaryBrake", 1e-3, "s"},
    {"yawRate", 1e-3, "rad/s"},
    {"lean", 1e-3, "rad"},
    {"slip", 1e-3, "norm"},
    {"gripLoad", 1e-3, "norm"},
    {"dynamicLoad", 1e-3, "norm"},
    {"frontLoad", 1e-3, "norm"},
    {"rearLoad", 1e-3, "norm"},
    {"frontSlip", 1e-3, "norm"},
    {"rearSlip", 1e-3, "norm"},
    {"slideAngle", 1e-4, "rad"},
    {"frontMaterialGrip", 1e-3, "scale"},
    {"rearMaterialGrip", 1e-3, "scale"},
    {"puddleDepth", 1e-3, "norm"},
    {"crashTime", 1e-3, "s"},
    {"travel", 5e-3, "m"},
    {"terrainContact.pitch", 1e-3, "rad"},
    {"terrainContact.verticalSpeed", 1e-3, "m/s"},
    {"terrainContact.offset", 1e-3, "m"},
    {"terrainContact.frontGap", 1e-3, "m"},
    {"terrainContact.rearGap", 1e-3, "m"},
    {"terrainContact.landing", 1e-3, "norm"},
};

constexpr const char* kExactFields[] = {
    "brakeHeldFromMotion",
    "surfaceKind",
    "paved",
    "wheelMaterials",
    "inPuddle",
    "hazard",
    "terrainContact.front",
    "terrainContact.rear",
    "terrainContact.groundedSupport",
    "terrainContact.overDeck",
    "terrainContact.centerSurface",
    "terrainContact.frontSurface",
    "terrainContact.rearSurface",
};

const JsonValue* get_field(const JsonValue& obj, std::string_view path) {
    const std::size_t dot = path.find('.');
    if (dot == std::string_view::npos) {
        return obj.find(path);
    }
    const JsonValue* sub = obj.find(path.substr(0, dot));
    if (!sub || !sub->is_object()) return nullptr;
    return get_field(*sub, path.substr(dot + 1));
}

struct FieldDiff {
    std::string field;
    std::string expected;
    std::string actual;
    std::string error;
    std::string tolerance;
};

struct DivergenceReport {
    int tick = -1;
    double t_sec = 0.0;
    std::vector<FieldDiff> diffs;
};

struct MaxErrors {
    double pos = 0.0;
    double speed = 0.0;
    double heading = 0.0;
    double slip = 0.0;
};

std::optional<DivergenceReport> compare_traces(
    const std::vector<JsonValue>& candidate,
    const std::vector<JsonValue>& baseline,
    double physics_step,
    MaxErrors* max_err_out = nullptr) {
    MaxErrors max_err;
    const std::size_t len = std::min(candidate.size(), baseline.size());
    for (std::size_t i = 0; i < len; ++i) {
        const auto& c = candidate[i];
        const auto& b = baseline[i];
        std::vector<FieldDiff> diffs;

        for (const char* field : kExactFields) {
            const JsonValue* cv = get_field(c, field);
            const JsonValue* bv = get_field(b, field);
            const std::string cs = cv ? to_json_string(*cv) : "undefined";
            const std::string bs = bv ? to_json_string(*bv) : "undefined";
            if (cs != bs) {
                diffs.push_back({field, bs, cs, "discrete_mismatch", "exact match required"});
            }
        }

        for (const auto& spec : kTolerances) {
            const JsonValue* cv = get_field(c, spec.field);
            const JsonValue* bv = get_field(b, spec.field);
            if (std::string_view(spec.field) == "position") {
                if (!cv || !bv || !cv->is_array() || !bv->is_array() ||
                    cv->arr_val.size() != 3 || bv->arr_val.size() != 3) {
                    diffs.push_back({spec.field, bv ? to_json_string(*bv) : "undefined",
                                     cv ? to_json_string(*cv) : "undefined", "shape_mismatch", "1e-3 m"});
                    continue;
                }
                const double dist = std::hypot(
                    cv->arr_val[0].as_number() - bv->arr_val[0].as_number(),
                    cv->arr_val[1].as_number() - bv->arr_val[1].as_number(),
                    cv->arr_val[2].as_number() - bv->arr_val[2].as_number());
                if (dist > max_err.pos) max_err.pos = dist;
                if (!std::isfinite(dist) || dist > spec.limit) {
                    std::ostringstream es;
                    es << std::setprecision(6) << dist;
                    diffs.push_back({spec.field, to_json_string(*bv), to_json_string(*cv), es.str(),
                                     std::to_string(spec.limit) + " " + spec.unit});
                }
            } else {
                const double cn = (cv && cv->is_number()) ? cv->as_number() : std::numeric_limits<double>::quiet_NaN();
                const double bn = (bv && bv->is_number()) ? bv->as_number() : std::numeric_limits<double>::quiet_NaN();
                const double err = (std::string_view(spec.field) == "heading")
                    ? std::abs(wrap_angle(cn - bn))
                    : std::abs(cn - bn);
                if (std::string_view(spec.field) == "speed" && err > max_err.speed) max_err.speed = err;
                if (std::string_view(spec.field) == "heading" && err > max_err.heading) max_err.heading = err;
                if (std::string_view(spec.field) == "slip" && err > max_err.slip) max_err.slip = err;
                if (!std::isfinite(err) || err > spec.limit) {
                    std::ostringstream es;
                    es << std::setprecision(6) << err;
                    diffs.push_back({spec.field, bv ? to_json_string(*bv) : "undefined",
                                     cv ? to_json_string(*cv) : "undefined", es.str(),
                                     std::to_string(spec.limit) + " " + spec.unit});
                }
            }
        }

        if (!diffs.empty()) {
            DivergenceReport rep;
            rep.tick = static_cast<int>(i);
            rep.t_sec = b.number_or("t", static_cast<double>(i) * physics_step);
            rep.diffs = std::move(diffs);
            if (max_err_out) *max_err_out = max_err;
            return rep;
        }
    }

    if (candidate.size() != baseline.size()) {
        DivergenceReport rep;
        rep.tick = static_cast<int>(len);
        rep.t_sec = static_cast<double>(len) * physics_step;
        rep.diffs.push_back({"length", std::to_string(baseline.size()), std::to_string(candidate.size()),
                             std::to_string(std::abs(static_cast<long long>(candidate.size()) - static_cast<long long>(baseline.size()))),
                             "exact tick count match"});
        if (max_err_out) *max_err_out = max_err;
        return rep;
    }

    if (max_err_out) *max_err_out = max_err;
    return std::nullopt;
}

void verify_input_lowering(const std::string& label, const std::vector<DriveInput>& lowered, const std::vector<DriveInput>& recorded) {
    if (lowered.size() != recorded.size()) {
        throw std::runtime_error("Input lowering length mismatch for " + label);
    }
    for (std::size_t i = 0; i < lowered.size(); ++i) {
        const auto& a = lowered[i];
        const auto& b = recorded[i];
        if (a.tick != b.tick ||
            std::abs(a.t_ms - b.t_ms) > 1e-9 ||
            a.gas != b.gas ||
            std::abs(a.gas_pressure.value_or(1.0) - b.gas_pressure.value_or(1.0)) > 1e-12 ||
            a.brake != b.brake ||
            std::abs(a.brake_pressure.value_or(1.0) - b.brake_pressure.value_or(1.0)) > 1e-12 ||
            a.digital_brake != b.digital_brake ||
            std::abs(a.steering - b.steering) > 1e-12 ||
            a.left != b.left ||
            a.right != b.right ||
            a.sprint != b.sprint ||
            a.brake_press != b.brake_press) {
            std::ostringstream oss;
            oss << "Layer-A -> Layer-B mismatch for " << label << " at tick " << i
                << " (steering=" << a.steering << " vs " << b.steering << ")";
            throw std::runtime_error(oss.str());
        }
    }
}

struct ScenarioDef {
    const char* name;
    RideMode mode;
    const char* weather;
    const char* events_file;
    const char* inputs_file;
    const char* queries_file;
    const char* trace_file;
};

void print_input_summary(const char* tag, const DriveInput& in) {
    std::cerr << "  " << tag << ": tick=" << in.tick
              << " gas=" << in.gas << " brake=" << in.brake
              << " digitalBrake=" << in.digital_brake
              << " steer=" << in.steering
              << " brakePress=" << (in.brake_press ? std::to_string(*in.brake_press) : "none")
              << "\n";
}

void print_divergence(const char* tag, const char* sc_name, const DivergenceReport& diff, const std::vector<DriveInput>& inputs) {
    std::cerr << "[DIFF] (" << tag << ") " << sc_name << " diverged at tick " << diff.tick
              << " (t=" << diff.t_sec << "s):\n";
    if (diff.tick > 0 && static_cast<std::size_t>(diff.tick - 1) < inputs.size()) {
        print_input_summary("prevInput", inputs[static_cast<std::size_t>(diff.tick - 1)]);
    }
    if (diff.tick >= 0 && static_cast<std::size_t>(diff.tick) < inputs.size()) {
        print_input_summary("currInput", inputs[static_cast<std::size_t>(diff.tick)]);
    }
    for (const auto& fd : diff.diffs) {
        std::cerr << "  - " << fd.field << ": expected=" << fd.expected
                  << " actual=" << fd.actual << " err=" << fd.error
                  << " tol=" << fd.tolerance << "\n";
    }
}

struct QueryAuditStats {
    std::size_t total_calls = 0;
    double max_num_err = 0.0;
};

QueryAuditStats audit_map_queries(MapWorldQuery& world, const CourseParams& course, const std::string& queries_path) {
    QueryAuditStats stats;
    for_each_jsonl_line(queries_path, [&](JsonValue&& row, std::size_t) {
        const int tick = row.at("tick").as_int();
        const auto& calls = row.at("calls").as_array();
        for (std::size_t ci = 0; ci < calls.size(); ++ci) {
            const auto& c = calls[ci];
            const std::string& fn = c.at("fn").as_string();
            const auto& args = c.at("args").as_array();
            const JsonValue* ret = c.find("ret");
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
                const auto& sp = args[1].as_array();
                Vec3 v = world.course_ground(course, {sp[0].as_number(), sp[1].as_number(), sp[2].as_number()});
                const auto& exp = ret->as_array();
                check_num(v.x, exp[0].as_number());
                check_num(v.y, exp[1].as_number());
                check_num(v.z, exp[2].as_number());
            } else if (fn == "courseSurfaceKind") {
                const auto& pt = args[1].as_array();
                check_str(world.course_surface_kind(course, {pt[0].as_number(), pt[1].as_number(), pt[2].as_number()}), ret->as_string());
            } else if (fn == "flyoverAt") {
                auto actual = world.flyover_at(args[0].as_number(), args[1].as_number());
                if (!ret || ret->is_null()) {
                    if (actual.has_value()) throw std::runtime_error("flyoverAt expected null at tick " + std::to_string(tick));
                } else {
                    if (!actual.has_value()) throw std::runtime_error("flyoverAt expected number at tick " + std::to_string(tick));
                    check_num(*actual, ret->as_number());
                }
            } else if (fn == "rideElevation") {
                check_num(world.ride_elevation(args[0].as_number(), args[1].as_number()), ret->as_number());
            } else if (fn == "terrainMeshHeight") {
                auto actual = world.terrain_mesh_height(args[0].as_number(), args[1].as_number());
                if (!ret || ret->is_null()) {
                    if (actual.has_value()) throw std::runtime_error("terrainMeshHeight expected null at tick " + std::to_string(tick));
                } else {
                    if (!actual.has_value()) throw std::runtime_error("terrainMeshHeight expected number at tick " + std::to_string(tick));
                    check_num(*actual, ret->as_number());
                }
            } else if (fn == "surfaceKindAt") {
                const bool exploring = args.size() > 2 ? args[2].as_bool() : false;
                const bool on_deck = args.size() > 3 ? args[3].as_bool() : false;
                check_str(world.surface_kind_at(args[0].as_number(), args[1].as_number(), exploring, on_deck), ret->as_string());
            } else if (fn == "detailAt") {
                auto actual = world.detail_at(args[0].as_number(), args[1].as_number(), args[2].as_string(), args[3].as_bool());
                if (!ret || ret->is_null()) {
                    if (actual.has_value()) throw std::runtime_error("detailAt expected undefined/null at tick " + std::to_string(tick));
                } else {
                    if (!actual.has_value()) throw std::runtime_error("detailAt expected string at tick " + std::to_string(tick));
                    check_str(*actual, ret->as_string());
                }
            } else if (fn == "riderGrade") {
                const auto& pt = args[0].as_array();
                check_num(world.rider_grade({pt[0].as_number(), pt[1].as_number(), pt[2].as_number()}, args[1].as_number()), ret->as_number());
            } else if (fn == "inBounds") {
                check_bool(world.in_bounds(args[0].as_number(), args[1].as_number()), ret->as_bool());
            } else if (fn == "waterHazardAt") {
                std::optional<double> deck;
                if (args.size() > 2 && args[2].is_number()) deck = args[2].as_number();
                check_bool(world.water_hazard_at(args[0].as_number(), args[1].as_number(), deck), ret->as_bool());
            } else if (fn == "cliffHazardAt") {
                std::optional<double> deck;
                if (args.size() > 3 && args[3].is_number()) deck = args[3].as_number();
                check_bool(world.cliff_hazard_at(args[0].as_number(), args[1].as_number(), args[2].as_number(), deck), ret->as_bool());
            } else if (fn == "safeToRide") {
                const bool exploring = args.size() > 2 ? args[2].as_bool() : false;
                const bool skip_hazard = args.size() > 3 ? args[3].as_bool() : false;
                check_bool(world.safe_to_ride(args[0].as_number(), args[1].as_number(), exploring, skip_hazard), ret->as_bool());
            } else {
                throw std::runtime_error("Unhandled query function in audit: " + fn);
            }
        }
    });
    return stats;
}

void verify_trail_parity(const std::string& ref_path, const SimParams& params, MapWorldQuery& world) {
    const JsonValue ref = parse_json_file(ref_path);
    if (ref.string_or("schema", "") != "forzero-trail-parity-v1")
        throw std::runtime_error("Expected forzero-trail-parity-v1 from tools/verify-trail-parity.mjs");
    const auto& builds = ref.at("builds").as_array();
    const auto& traces = ref.at("traces").as_array();
    // Keep the v1 exporter coverage even if the input was truncated or duplicated.
    if (builds.size() < 6 || traces.size() < 2)
        throw std::runtime_error("Incomplete trail reference: expected at least 6 builds and 2 traces");
    const auto& course = ref.at("course");
    if (course.at("id").as_string() != params.course.id ||
        course.at("campus").as_string() != params.course.campus ||
        course.at("mapRevision").as_string() != params.course.map_revision)
        throw std::runtime_error("Trail reference does not match the baseline course or map revision");
    std::set<std::string> build_names, trace_names;
    const auto parse_parts = [](const JsonValue& jp) {
        BikeParts p;
        p.slot(0) = jp.at("tyres").as_string();
        p.slot(1) = jp.at("gears").as_string();
        p.slot(2) = jp.at("suspension").as_string();
        p.slot(3) = jp.at("brakes").as_string();
        p.slot(4) = jp.at("traction").as_string();
        return p;
    };

    // 1. Check 6 trail builds (< 1e-12)
    double max_build_err = 0.0;
    for (const auto& b : builds) {
        const std::string name = b.at("name").as_string();
        if (name.empty() || !build_names.insert(name).second)
            throw std::runtime_error("Missing or duplicate trail build name: " + name);
        const BikeParts parts = parse_parts(b.at("parts"));
        const BikeTuning actual = build_vehicle_tuning(VehicleId::Trail, parts);
        const auto& exp = b.at("expected");

        auto chk_num = [&](const char* field, double a, double e) {
            const double err = std::abs(a - e);
            if (err > max_build_err) max_build_err = err;
            if (err > 1e-12) {
                std::ostringstream oss;
                oss << "Trail build mismatch [" << name << "." << field << "]: actual="
                    << std::setprecision(16) << a << " expected=" << e << " err=" << err;
                throw std::runtime_error(oss.str());
            }
        };
        auto chk_bool = [&](const char* field, bool a, bool e) {
            if (a != e) {
                throw std::runtime_error(std::string("Trail build bool mismatch [") + name + "." + field + "]");
            }
        };

        chk_num("roadSpeed", actual.road_speed, exp.at("roadSpeed").as_number());
        chk_num("grassSpeed", actual.grass_speed, exp.at("grassSpeed").as_number());
        chk_num("gravelSpeed", actual.gravel_speed, exp.at("gravelSpeed").as_number());
        chk_num("force", actual.force, exp.at("force").as_number());
        chk_num("highForce", actual.high_force, exp.at("highForce").as_number());
        chk_num("uphillLossScale", actual.uphill_loss_scale, exp.at("uphillLossScale").as_number());
        chk_num("roadGrip", actual.road_grip, exp.at("roadGrip").as_number());
        chk_num("grassGrip", actual.grass_grip, exp.at("grassGrip").as_number());
        chk_num("gravelGrip", actual.gravel_grip, exp.at("gravelGrip").as_number());
        chk_num("rolling", actual.rolling, exp.at("rolling").as_number());
        chk_num("grassRolling", actual.grass_rolling, exp.at("grassRolling").as_number());
        chk_num("gravelRolling", actual.gravel_rolling, exp.at("gravelRolling").as_number());
        chk_num("grassSlowdown", actual.grass_slowdown, exp.at("grassSlowdown").as_number());
        chk_num("gravelForce", actual.gravel_force, exp.at("gravelForce").as_number());
        chk_num("gravelSlowdown", actual.gravel_slowdown, exp.at("gravelSlowdown").as_number());
        chk_num("gravelBrake", actual.gravel_brake, exp.at("gravelBrake").as_number());
        chk_num("brakePower", actual.brake_power, exp.at("brakePower").as_number());
        chk_num("brakeTurnLoss", actual.brake_turn_loss, exp.at("brakeTurnLoss").as_number());
        chk_num("steerScale", actual.steer_scale, exp.at("steerScale").as_number());
        chk_num("highSteerScale", actual.high_steer_scale, exp.at("highSteerScale").as_number());
        chk_num("wetMitigate", actual.wet_mitigate, exp.at("wetMitigate").as_number());
        chk_num("wetBrakeMitigate", actual.wet_brake_mitigate, exp.at("wetBrakeMitigate").as_number());
        chk_num("rainGrip", actual.rain_grip, exp.at("rainGrip").as_number());
        chk_num("puddleMitigate", actual.puddle_mitigate, exp.at("puddleMitigate").as_number());
        chk_num("landingStability", actual.landing_stability, exp.at("landingStability").as_number());
        chk_num("offroadRecoveryScale", actual.offroad_recovery_scale, exp.at("offroadRecoveryScale").as_number());
        chk_num("skillMidForce", actual.skill_tuning.mid_force, exp.at("skillMidForce").as_number());
        chk_num("skillDrain", actual.skill_tuning.drain, exp.at("skillDrain").as_number());
        chk_num("skillRecovery", actual.skill_tuning.recovery, exp.at("skillRecovery").as_number());
        chk_num("skillSlipScale", actual.skill_tuning.slip_scale, exp.at("skillSlipScale").as_number());
        chk_bool("illegal", actual.illegal, exp.at("illegal").as_bool());
        chk_bool("magicGrip", actual.magic_grip, exp.at("magicGrip").as_bool());
        chk_bool("rocketBoost", actual.rocket_boost, exp.at("rocketBoost").as_bool());
        chk_bool("magicGravity", actual.magic_gravity, exp.at("magicGravity").as_bool());
        chk_bool("magicEnergy", actual.magic_energy, exp.at("magicEnergy").as_bool());
        chk_bool("sideWind", actual.side_wind, exp.at("sideWind").as_bool());
    }
    std::cout << "[OK] Trail build parity (" << builds.size() << " builds): maxErr="
              << std::scientific << std::setprecision(3) << max_build_err << "\n";

    // 2. Replay JS reference traces
    for (const auto& tr : traces) {
        const std::string tname = tr.at("name").as_string();
        if (tname.empty() || !trace_names.insert(tname).second)
            throw std::runtime_error("Missing or duplicate trail trace name: " + tname);
        const auto& steps = tr.at("steps").as_array();
        if (steps.size() < 600 || tr.at("ticks").as_number() != static_cast<double>(steps.size()))
            throw std::runtime_error("Trail trace [" + tname + "] needs at least 600 steps matching ticks");
        const BikeParts parts = parse_parts(tr.at("parts"));
        const BikeTuning tuning = build_vehicle_tuning(VehicleId::Trail, parts);
        const RideMode rmode = parse_ride_mode(tr.at("rideMode").as_string());
        const WeatherParams weather = params.weather_for(tr.at("weather").as_string());

        Rider rider = make_vehicle_rider(VehicleId::Trail, tuning, params, world);
        double max_pos = 0.0, max_spd = 0.0, max_hdg = 0.0, max_lean = 0.0;
        double max_rpm = 0.0, max_energy = 0.0, max_boost = 0.0, max_pslip = 0.0, max_susp = 0.0;
        int max_gear = 0;

        for (std::size_t i = 0; i < steps.size(); ++i) {
            const auto& st = steps[i];
            if (st.at("tick").as_number() != static_cast<double>(i) || st.at("position").as_array().size() != 3)
                throw std::runtime_error("Invalid trail sample [" + tname + "] at tick " + std::to_string(i));
            const auto& ji = st.at("input");
            DriveInput in;
            in.tick = static_cast<int>(i);
            in.t_ms = static_cast<double>(i) * params.clock.step_ms;
            in.gas = ji.at("gas").as_bool();
            in.gas_pressure = in.gas ? 1.0 : 0.0;
            in.brake = ji.at("brake").as_bool();
            in.brake_pressure = in.brake ? 1.0 : 0.0;
            in.digital_brake = ji.at("digitalBrake").as_bool();
            in.brake_press = ji.at("brakePress").as_int();
            in.sprint = ji.at("sprint").as_bool();
            in.steering = ji.at("steering").as_number();
            in.has_steering = true;
            in.left = in.steering < 0.0;
            in.right = in.steering > 0.0;

            move_cyclist(rider, in, params.clock.physics_step, false,
                         static_cast<double>(i) * params.clock.physics_step, in.t_ms,
                         weather, rmode, true, world, params);

            const auto& ep = st.at("position").as_array();
            const double e_pos = std::max({
                std::abs(rider.position.x - ep[0].as_number()),
                std::abs(rider.position.y - ep[1].as_number()),
                std::abs(rider.position.z - ep[2].as_number()),
            });
            const double e_spd = std::abs(rider.speed - st.at("speed").as_number());
            const double e_hdg = std::abs(rider.heading - st.at("heading").as_number());
            const double e_lean = std::abs(rider.lean - st.at("lean").as_number());
            const int exp_gear = st.at("gear").as_int();
            const double e_rpm = std::abs(rider.rpm - st.at("rpm").as_number());
            const double e_energy = std::abs(rider.energy - st.at("energy").as_number());
            const double e_boost = std::abs(rider.boost_bonus - st.at("boostBonus").as_number());
            const double e_pslip = std::abs(rider.power_slip - st.at("powerSlip").as_number());
            const double e_susp = std::abs((rider.has_suspension ? rider.suspension.front.travel : 0.0) - st.at("frontTravel").as_number());
            const std::string exp_skill = st.at("skill").as_string();
            const std::string exp_surf = st.at("surfaceKind").as_string();

            max_pos = std::max(max_pos, e_pos);
            max_spd = std::max(max_spd, e_spd);
            max_hdg = std::max(max_hdg, e_hdg);
            max_lean = std::max(max_lean, e_lean);
            max_rpm = std::max(max_rpm, e_rpm);
            max_energy = std::max(max_energy, e_energy);
            max_boost = std::max(max_boost, e_boost);
            max_pslip = std::max(max_pslip, e_pslip);
            max_susp = std::max(max_susp, e_susp);
            max_gear = std::max(max_gear, rider.gear);

            auto fail_tick = [&](const std::string& msg) {
                std::ostringstream oss;
                oss << "Trail parity divergence in [" << tname << "] at tick " << i << ": " << msg;
                throw std::runtime_error(oss.str());
            };
            if (rider.gear != exp_gear) fail_tick("gear actual=" + std::to_string(rider.gear) + " expected=" + std::to_string(exp_gear));
            if (rider.skill != exp_skill) fail_tick("skill actual='" + rider.skill + "' expected='" + exp_skill + "'");
            if (rider.surface_kind != exp_surf) fail_tick("surface actual='" + rider.surface_kind + "' expected='" + exp_surf + "'");
            if (e_pos > 1e-11 || e_spd > 1e-11 || e_hdg > 1e-11 || e_lean > 1e-11 ||
                e_rpm > 1e-8 || e_energy > 1e-11 || e_boost > 1e-11 || e_pslip > 1e-11 || e_susp > 1e-11) {
                std::ostringstream m;
                m << std::scientific << std::setprecision(3)
                  << "posErr=" << e_pos << " spdErr=" << e_spd << " hdgErr=" << e_hdg
                  << " leanErr=" << e_lean << " rpmErr=" << e_rpm << " energyErr=" << e_energy
                  << " boostErr=" << e_boost << " pslipErr=" << e_pslip << " suspErr=" << e_susp;
                fail_tick(m.str());
            }
        }
        std::cout << "[OK] Trail trace [" << tname << "] (" << steps.size() << " ticks, maxG=" << (max_gear + 1) << "): "
                  << std::scientific << std::setprecision(3)
                  << "pos=" << max_pos << " spd=" << max_spd << " hdg=" << max_hdg
                  << " lean=" << max_lean << " rpm=" << max_rpm << " eng=" << max_energy
                  << " boost=" << max_boost << " pslip=" << max_pslip << " susp=" << max_susp << "\n";
    }
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::string baseline_dir = "baselines/hk-dam-r5";
        std::string world_path;
        std::string emit_dir;
        std::string mode = "both";
        std::string verify_trail_path;
        bool verify_queries = false;
        bool self_test = false;

        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg.rfind("--baseline-dir=", 0) == 0) {
                baseline_dir = arg.substr(15);
            } else if (arg.rfind("--world=", 0) == 0) {
                world_path = arg.substr(8);
            } else if (arg.rfind("--emit-dir=", 0) == 0) {
                emit_dir = arg.substr(11);
            } else if (arg.rfind("--mode=", 0) == 0) {
                mode = arg.substr(7);
            } else if (arg.rfind("--verify-trail=", 0) == 0) {
                verify_trail_path = arg.substr(15);
                if (verify_trail_path.empty()) throw std::runtime_error("--verify-trail requires a reference file");
            } else if (arg == "--verify-queries") {
                verify_queries = true;
            } else if (arg == "--self-test") {
                self_test = true;
            } else {
                std::cerr << "Unknown argument: " << arg << "\n";
                return 2;
            }
        }

        if (mode != "both" && mode != "oracle" && mode != "native") {
            std::cerr << "Invalid --mode (expected both|oracle|native): " << mode << "\n";
            return 2;
        }

        if (world_path.empty()) {
            world_path = (fs::path(baseline_dir) / "world-tai-tam-tuk-r5.json").string();
        }

        const bool run_oracle = (mode == "both" || mode == "oracle");
        const bool run_native = (mode == "both" || mode == "native");

        const SimParams params = load_sim_params((fs::path(baseline_dir) / "params.json").string());
        std::cout << "[OK] Loaded params.json (" << params.course.campus << "/" << params.course.id
                  << " rev " << params.course.map_revision << ", dt=" << params.clock.physics_step << "s)\n";

        std::optional<MapWorldQuery> native_world;
        if (run_native || verify_queries || !verify_trail_path.empty()) {
            const auto wt0 = std::chrono::steady_clock::now();
            native_world.emplace(world_path, params.flyover_clearance);
            const auto wt1 = std::chrono::steady_clock::now();
            const double load_ms = std::chrono::duration<double, std::milli>(wt1 - wt0).count();
            std::cout << "[OK] Loaded native MapWorldQuery (" << native_world->campus() << " rev "
                      << native_world->map_revision() << ") in " << std::fixed << std::setprecision(2) << load_ms << " ms\n";
        }

        if (!emit_dir.empty()) {
            fs::create_directories(emit_dir);
        }

        const ScenarioDef scenarios[] = {
            {"standard-day", RideMode::Standard, "day", "device_events.json", "drive_inputs.jsonl", "queries-standard-day.jsonl", "trace-standard-day.jsonl"},
            {"standard-rain", RideMode::Standard, "rain", "device_events.json", "drive_inputs.jsonl", "queries-standard-rain.jsonl", "trace-standard-rain.jsonl"},
            {"advanced-day", RideMode::Advanced, "day", "device_events-advanced.json", "drive_inputs-advanced.jsonl", "queries-advanced-day.jsonl", "trace-advanced-day.jsonl"},
            {"advanced-rain", RideMode::Advanced, "rain", "device_events-advanced.json", "drive_inputs-advanced.jsonl", "queries-advanced-rain.jsonl", "trace-advanced-rain.jsonl"},
        };

        std::vector<JsonValue> std_day_baseline;
        std::size_t total_oracle_ticks = 0;
        double total_oracle_ms = 0.0;
        std::size_t total_native_ticks = 0;
        double total_native_ms = 0.0;
        std::size_t total_audited_queries = 0;
        double max_audit_err = 0.0;

        for (const auto& sc : scenarios) {
            const auto dev_log = load_device_events((fs::path(baseline_dir) / sc.events_file).string());
            const auto lowered = lower_device_events(dev_log, params);
            const auto recorded_inputs = load_drive_inputs_jsonl((fs::path(baseline_dir) / sc.inputs_file).string());
            verify_input_lowering(sc.name, lowered, recorded_inputs);

            const auto baseline_trace = parse_jsonl_file((fs::path(baseline_dir) / sc.trace_file).string());
            const WeatherParams& weather = params.weather_for(sc.weather);

            if (verify_queries) {
                const auto st = audit_map_queries(*native_world, params.course, (fs::path(baseline_dir) / sc.queries_file).string());
                total_audited_queries += st.total_calls;
                if (st.max_num_err > max_audit_err) max_audit_err = st.max_num_err;
            }

            if (run_oracle) {
                RecordedQueryOracle oracle(
                    params.course.campus,
                    params.course.map_revision,
                    (fs::path(baseline_dir) / sc.queries_file).string());
                if (native_world.has_value()) {
                    oracle.set_puddles(native_world->puddles());
                }

                std::vector<JsonValue> cand_trace;
                cand_trace.reserve(lowered.size());

                const auto t0 = std::chrono::steady_clock::now();
                oracle.set_tick(-1);
                Rider rider = make_cyclist(params, oracle);
                for (std::size_t i = 0; i < lowered.size(); ++i) {
                    oracle.set_tick(static_cast<int>(i));
                    const double clock_sec = static_cast<double>(i) * params.clock.physics_step;
                    const double now_ms = static_cast<double>(i) * params.clock.step_ms;
                    move_cyclist(rider, lowered[i], params.clock.physics_step, false, clock_sec, now_ms, weather, sc.mode, true, oracle, params);
                    cand_trace.push_back(serialize_rider_step_json(static_cast<int>(i), params.clock.physics_step, rider));
                }
                oracle.assert_done();
                const auto t1 = std::chrono::steady_clock::now();

                const double sim_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
                const double us_per_tick = (sim_ms * 1000.0) / static_cast<double>(lowered.size());
                const double sim_duration_ms = static_cast<double>(lowered.size()) * params.clock.step_ms;
                const double realtime_x = sim_duration_ms / std::max(1e-6, sim_ms);
                total_oracle_ticks += lowered.size();
                total_oracle_ms += sim_ms;

                MaxErrors max_err;
                const auto diff = compare_traces(cand_trace, baseline_trace, params.clock.physics_step, &max_err);
                if (diff.has_value()) {
                    print_divergence("oracle", sc.name, *diff, lowered);
                    return 1;
                }

                if (!emit_dir.empty() && !run_native) {
                    std::ofstream ofs((fs::path(emit_dir) / sc.trace_file).string(), std::ios::binary);
                    for (const auto& row : cand_trace) ofs << to_json_string(row) << '\n';
                }

                std::cout << "[OK][oracle] " << std::left << std::setw(14) << sc.name
                          << " ticks=" << lowered.size()
                          << " maxPosErr=" << std::scientific << std::setprecision(2) << max_err.pos << "m"
                          << " maxSpdErr=" << max_err.speed << "m/s"
                          << " maxHdgErr=" << max_err.heading << "rad"
                          << " | " << std::fixed << std::setprecision(2) << sim_ms << " ms"
                          << " (" << us_per_tick << " us/tick, " << std::setprecision(0) << realtime_x << "x RT)\n";
            }

            if (run_native) {
                std::vector<JsonValue> cand_trace;
                cand_trace.reserve(lowered.size());

                const auto t0 = std::chrono::steady_clock::now();
                Rider rider = make_cyclist(params, *native_world);
                for (std::size_t i = 0; i < lowered.size(); ++i) {
                    const double clock_sec = static_cast<double>(i) * params.clock.physics_step;
                    const double now_ms = static_cast<double>(i) * params.clock.step_ms;
                    move_cyclist(rider, lowered[i], params.clock.physics_step, false, clock_sec, now_ms, weather, sc.mode, true, *native_world, params);
                    cand_trace.push_back(serialize_rider_step_json(static_cast<int>(i), params.clock.physics_step, rider));
                }
                const auto t1 = std::chrono::steady_clock::now();

                const double sim_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
                const double us_per_tick = (sim_ms * 1000.0) / static_cast<double>(lowered.size());
                const double sim_duration_ms = static_cast<double>(lowered.size()) * params.clock.step_ms;
                const double realtime_x = sim_duration_ms / std::max(1e-6, sim_ms);
                total_native_ticks += lowered.size();
                total_native_ms += sim_ms;

                if (!emit_dir.empty()) {
                    std::ofstream ofs((fs::path(emit_dir) / sc.trace_file).string(), std::ios::binary);
                    if (!ofs) throw std::runtime_error("Failed to open output trace file for " + std::string(sc.name));
                    for (const auto& row : cand_trace) ofs << to_json_string(row) << '\n';
                }

                MaxErrors max_err;
                const auto diff = compare_traces(cand_trace, baseline_trace, params.clock.physics_step, &max_err);
                if (diff.has_value()) {
                    print_divergence("native", sc.name, *diff, lowered);
                    return 1;
                }

                std::cout << "[OK][native] " << std::left << std::setw(14) << sc.name
                          << " ticks=" << lowered.size()
                          << " maxPosErr=" << std::scientific << std::setprecision(2) << max_err.pos << "m"
                          << " maxSpdErr=" << max_err.speed << "m/s"
                          << " maxHdgErr=" << max_err.heading << "rad"
                          << " maxSlipErr=" << max_err.slip
                          << " | " << std::fixed << std::setprecision(2) << sim_ms << " ms"
                          << " (" << us_per_tick << " us/tick, " << std::setprecision(0) << realtime_x << "x RT)\n";
            }

            if (std::string_view(sc.name) == "standard-day") {
                std_day_baseline = baseline_trace;
            }
        }

        if (verify_queries) {
            std::cout << "[OK] Audited " << total_audited_queries << " recorded FORZERO-6 world queries against native MapWorldQuery (max numeric err="
                      << std::scientific << std::setprecision(2) << max_audit_err << ")\n";
        }
        if (run_oracle) {
            std::cout << "[OK] Oracle mode passed all 4 scenarios (" << total_oracle_ticks << " ticks in "
                      << std::fixed << std::setprecision(2) << total_oracle_ms << " ms)\n";
        }
        if (run_native) {
            std::cout << "[OK] Native MapWorldQuery mode passed all 4 scenarios (" << total_native_ticks << " ticks in "
                      << std::fixed << std::setprecision(2) << total_native_ms << " ms, avg "
                      << (total_native_ms * 1000.0 / static_cast<double>(total_native_ticks)) << " us/tick)\n";
        }

        if (self_test) {
            if (std_day_baseline.size() <= 1700) {
                throw std::runtime_error("Self-test requires standard-day baseline with >1700 ticks");
            }
            auto perturbed_num = std_day_baseline;
            perturbed_num[512].set("speed", JsonValue::make_number(perturbed_num[512].at("speed").as_number() + 0.015));
            const auto d1 = compare_traces(perturbed_num, std_day_baseline, params.clock.physics_step);
            if (!d1.has_value() || d1->tick != 512) {
                throw std::runtime_error("C++ self-test failed to pinpoint numeric perturbation at tick 512");
            }

            auto perturbed_disc = std_day_baseline;
            perturbed_disc[1700].set("surfaceKind", JsonValue::make_string("grass"));
            const auto d2 = compare_traces(perturbed_disc, std_day_baseline, params.clock.physics_step);
            if (!d2.has_value() || d2->tick != 1700) {
                throw std::runtime_error("C++ self-test failed to pinpoint discrete perturbation at tick 1700");
            }

            // RFC 8259 strict JSON number rejection
            for (const char* bad : {"-inf", "-nan", "-01", "1.", "01"}) {
                bool threw = false;
                try { (void)parse_json(bad); } catch (const std::exception&) { threw = true; }
                if (!threw) throw std::runtime_error(std::string("JSON parser failed to reject invalid number: ") + bad);
            }

            std::cout << "[OK] C++ self-test passed: divergence (ticks 512/1700), RFC 8259 JSON\n";
            if (native_world.has_value()) {
                Rider probe = make_cyclist(params, *native_world);
                DriveInput gas_only;
                gas_only.gas = true;
                move_cyclist(probe, gas_only, params.clock.physics_step, false, 0.0, 0.0,
                             params.weather_for("day"), RideMode::Standard, true, *native_world, params);
                if (probe.throttle <= 0.0) throw std::runtime_error("DriveInput{.gas=true} failed to apply default pressure 1.0");

                DriveInput brake_only;
                brake_only.brake = true;
                move_cyclist(probe, brake_only, params.clock.physics_step, false, params.clock.physics_step, params.clock.step_ms,
                             params.weather_for("day"), RideMode::Standard, true, *native_world, params);
                if (probe.brake <= 0.0) throw std::runtime_error("DriveInput{.brake=true} failed to apply default pressure 1.0");

                probe.lateral_speed = 1.5;
                probe.drop_origin = Vec3{1.0, 2.0, 3.0};
                relocate_rider(probe, {10.0, 8.0, 20.0}, 0.5, params);
                if (probe.has_terrain_contact || probe.has_suspension || probe.lateral_speed != 0.0 || probe.drop_origin.has_value()) {
                    throw std::runtime_error("relocate_rider failed to clear motion/contact state");
                }

                CourseParams fly_course = params.course;
                fly_course.flyover = true;
                const Vec3 deck_pt = native_world->course_ground(fly_course, {114.0, kRoadY, 94.0});
                if (std::abs(deck_pt.y - 6.341) > 1e-6) {
                    throw std::runtime_error("MapWorldQuery::course_ground flyover deck height mismatch");
                }
                if (native_world->course_surface_kind(fly_course, {114.0, 6.341, 94.0}) != "paved") {
                    throw std::runtime_error("MapWorldQuery::course_surface_kind flyover expected paved");
                }

                // Dynamic obstacle footprint injection & cleanup check
                const double obs_x = 44.0, obs_z = 155.9;
                if (!native_world->safe_to_ride(obs_x, obs_z, false, true)) {
                    throw std::runtime_error("Expected dam road point (44.0, 155.9) to be clear before obstacle");
                }
                const double obs_top = native_world->ride_elevation(obs_x, obs_z) + 1.2;
                native_world->add_obstacle_footprint(obs_x, obs_z, 2.2, 0.85, 0.56, obs_top);
                if (native_world->safe_to_ride(obs_x, obs_z, false, true)) {
                    throw std::runtime_error("MapWorldQuery::add_obstacle_footprint failed to block obstacle center");
                }
                if (!native_world->safe_to_ride(obs_x + 3.0, obs_z + 3.0, false, true)) {
                    throw std::runtime_error("MapWorldQuery::add_obstacle_footprint unexpectedly blocked clear point 3m away");
                }
                native_world->clear_dynamic_obstacles();
                if (!native_world->safe_to_ride(obs_x, obs_z, false, true)) {
                    throw std::runtime_error("MapWorldQuery::clear_dynamic_obstacles failed to restore clear road");
                }
                std::cout << "[OK] Native self-test passed: default pressures, relocate_rider, flyover courseGround, and dynamic obstacles\n";
            } else {
                std::cout << "[SKIP] Native self-test: no native world loaded in oracle mode\n";
            }
        }

        if (!verify_trail_path.empty()) {
            verify_trail_parity(verify_trail_path, params, *native_world);
        }

        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        return 1;
    }
}
