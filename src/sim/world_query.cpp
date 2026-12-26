#include "sim/world_query.hpp"

#include <cmath>
#include <sstream>
#include <stdexcept>

namespace forzero {

namespace {

JsonValue make_event_ref(const CourseParams& course) {
    JsonValue obj = JsonValue::make_object();
    obj.set("_eventRef", JsonValue::make_bool(true));
    obj.set("id", JsonValue::make_string(course.id));
    obj.set("campus", JsonValue::make_string(course.campus));
    obj.set("mapRevision", JsonValue::make_string(course.map_revision));
    return obj;
}

JsonValue make_vec3_json(const Vec3& v) {
    return JsonValue::make_array({
        JsonValue::make_number(v.x),
        JsonValue::make_number(v.y),
        JsonValue::make_number(v.z),
    });
}

JsonValue make_opt_double(std::optional<double> v) {
    return v.has_value() ? JsonValue::make_number(*v) : JsonValue::make_null();
}

} // namespace

RecordedQueryOracle::RecordedQueryOracle(std::string campus, std::string map_revision, const std::string& queries_jsonl_path)
    : campus_(std::move(campus)), map_revision_(std::move(map_revision)) {
    for_each_jsonl_line(queries_jsonl_path, [&](JsonValue&& row, std::size_t) {
        const int tick = row.at("tick").as_int();
        const std::size_t idx = static_cast<std::size_t>(tick + 1);
        if (by_tick_.size() <= idx) by_tick_.resize(idx + 1);

        const auto& calls_json = row.at("calls").as_array();
        auto& bucket = by_tick_[idx];
        bucket.reserve(calls_json.size());
        for (const auto& c : calls_json) {
            RecordedQueryCall call;
            call.fn = c.at("fn").as_string();
            call.args = c.at("args").as_array();
            if (const JsonValue* r = c.find("ret")) {
                call.has_ret = true;
                call.ret = *r;
            }
            bucket.push_back(std::move(call));
        }
    });
}

void RecordedQueryOracle::set_tick(int tick) {
    if (current_tick_ != -2) {
        const std::size_t prev_idx = static_cast<std::size_t>(current_tick_ + 1);
        const std::size_t prev_count = prev_idx < by_tick_.size() ? by_tick_[prev_idx].size() : 0;
        if (cursor_ != prev_count) {
            std::ostringstream oss;
            oss << "Unconsumed query calls at tick " << current_tick_ << ": "
                << (prev_count - cursor_) << " left (next expected: "
                << by_tick_[prev_idx][cursor_].fn << ")";
            throw std::runtime_error(oss.str());
        }
    }
    current_tick_ = tick;
    cursor_ = 0;
}

void RecordedQueryOracle::assert_done() const {
    if (current_tick_ != -2) {
        const std::size_t prev_idx = static_cast<std::size_t>(current_tick_ + 1);
        const std::size_t prev_count = prev_idx < by_tick_.size() ? by_tick_[prev_idx].size() : 0;
        if (cursor_ != prev_count) {
            std::ostringstream oss;
            oss << "Unconsumed query calls at final tick " << current_tick_ << ": "
                << (prev_count - cursor_) << " left";
            throw std::runtime_error(oss.str());
        }
    }
}

bool RecordedQueryOracle::json_values_match(const JsonValue& actual, const JsonValue& expected) {
    if (actual.type != expected.type) return false;
    switch (actual.type) {
        case JsonValue::Type::Null:
            return true;
        case JsonValue::Type::Bool:
            return actual.bool_val == expected.bool_val;
        case JsonValue::Type::Number:
            if (std::isnan(actual.num_val) && std::isnan(expected.num_val)) return true;
            return std::abs(actual.num_val - expected.num_val) <= 1e-12;
        case JsonValue::Type::String:
            return actual.str_val == expected.str_val;
        case JsonValue::Type::Array:
            if (actual.arr_val.size() != expected.arr_val.size()) return false;
            for (std::size_t i = 0; i < actual.arr_val.size(); ++i) {
                if (!json_values_match(actual.arr_val[i], expected.arr_val[i])) return false;
            }
            return true;
        case JsonValue::Type::Object:
            if (expected.bool_or("_eventRef", false)) {
                return actual.string_or("id", "") == expected.string_or("id", "") &&
                       actual.string_or("campus", "") == expected.string_or("campus", "") &&
                       actual.string_or("mapRevision", "") == expected.string_or("mapRevision", "");
            }
            if (actual.obj_val.size() != expected.obj_val.size()) return false;
            for (const auto& [k, v] : actual.obj_val) {
                const JsonValue* ev = expected.find(k);
                if (!ev || !json_values_match(v, *ev)) return false;
            }
            return true;
    }
    return false;
}

const RecordedQueryCall& RecordedQueryOracle::consume(const char* fn, const JsonValue::Array& actual_args) {
    if (current_tick_ == -2) throw std::runtime_error("Oracle tick not initialized");
    const std::size_t idx = static_cast<std::size_t>(current_tick_ + 1);
    if (idx >= by_tick_.size() || cursor_ >= by_tick_[idx].size()) {
        std::ostringstream oss;
        oss << "Unexpected extra world.query." << fn << " call at tick " << current_tick_
            << " (cursor=" << cursor_ << ")";
        throw std::runtime_error(oss.str());
    }
    const RecordedQueryCall& expected = by_tick_[idx][cursor_++];
    ++total_consumed_;
    if (expected.fn != fn) {
        std::ostringstream oss;
        oss << "Query order mismatch at tick " << current_tick_ << " call #" << (cursor_ - 1)
            << ": got " << fn << ", expected " << expected.fn;
        throw std::runtime_error(oss.str());
    }
    if (actual_args.size() != expected.args.size()) {
        std::ostringstream oss;
        oss << "Query arg count mismatch at tick " << current_tick_ << " (" << fn << "): got "
            << actual_args.size() << ", expected " << expected.args.size();
        throw std::runtime_error(oss.str());
    }
    for (std::size_t i = 0; i < actual_args.size(); ++i) {
        if (!json_values_match(actual_args[i], expected.args[i])) {
            std::ostringstream oss;
            oss << "Query arg #" << i << " mismatch at tick " << current_tick_ << " (" << fn
                << "): got " << to_json_string(actual_args[i])
                << ", expected " << to_json_string(expected.args[i]);
            throw std::runtime_error(oss.str());
        }
    }
    return expected;
}

Vec3 RecordedQueryOracle::course_ground(const CourseParams& course, const Vec3& spawn) {
    const auto& c = consume("courseGround", {make_event_ref(course), make_vec3_json(spawn)});
    const auto& arr = c.ret.as_array();
    return {arr[0].as_number(), arr[1].as_number(), arr[2].as_number()};
}

std::string RecordedQueryOracle::course_surface_kind(const CourseParams& course, const Vec3& pos) {
    const auto& c = consume("courseSurfaceKind", {make_event_ref(course), make_vec3_json(pos)});
    return c.ret.as_string();
}

std::optional<double> RecordedQueryOracle::flyover_at(double x, double z) {
    const auto& c = consume("flyoverAt", {JsonValue::make_number(x), JsonValue::make_number(z)});
    if (!c.has_ret || c.ret.is_null()) return std::nullopt;
    return c.ret.as_number();
}

bool RecordedQueryOracle::terrain_wind_shelter() const {
    return campus_ == "shunde" || campus_ == "shunde2";
}

double RecordedQueryOracle::ride_elevation(double x, double z) {
    const auto& c = consume("rideElevation", {JsonValue::make_number(x), JsonValue::make_number(z)});
    return c.ret.as_number();
}

std::string RecordedQueryOracle::surface_kind_at(double x, double z, bool exploring, bool on_deck) {
    const auto& c = consume("surfaceKindAt", {
        JsonValue::make_number(x),
        JsonValue::make_number(z),
        JsonValue::make_bool(exploring),
        JsonValue::make_bool(on_deck),
    });
    return c.ret.as_string();
}

std::optional<std::string> RecordedQueryOracle::detail_at(double x, double z, const std::string& kind, bool deck) {
    const auto& c = consume("detailAt", {
        JsonValue::make_number(x),
        JsonValue::make_number(z),
        JsonValue::make_string(kind),
        JsonValue::make_bool(deck),
    });
    if (!c.has_ret || c.ret.is_null()) return std::nullopt;
    return c.ret.as_string();
}

double RecordedQueryOracle::rider_grade(const Vec3& pos, double heading) {
    const auto& c = consume("riderGrade", {make_vec3_json(pos), JsonValue::make_number(heading)});
    return c.ret.as_number();
}

std::optional<double> RecordedQueryOracle::terrain_mesh_height(double x, double z) {
    const auto& c = consume("terrainMeshHeight", {JsonValue::make_number(x), JsonValue::make_number(z)});
    if (!c.has_ret || c.ret.is_null()) return std::nullopt;
    return c.ret.as_number();
}

bool RecordedQueryOracle::in_bounds(double x, double z) {
    const auto& c = consume("inBounds", {JsonValue::make_number(x), JsonValue::make_number(z)});
    return c.ret.as_bool();
}

bool RecordedQueryOracle::water_hazard_at(double x, double z, std::optional<double> occupied_deck) {
    const auto& c = consume("waterHazardAt", {
        JsonValue::make_number(x),
        JsonValue::make_number(z),
        make_opt_double(occupied_deck),
    });
    return c.ret.as_bool();
}

bool RecordedQueryOracle::cliff_hazard_at(double x, double z, double from_y, std::optional<double> occupied_deck) {
    const auto& c = consume("cliffHazardAt", {
        JsonValue::make_number(x),
        JsonValue::make_number(z),
        JsonValue::make_number(from_y),
        make_opt_double(occupied_deck),
    });
    return c.ret.as_bool();
}

bool RecordedQueryOracle::safe_to_ride(double x, double z, bool exploring, bool check_walls) {
    const auto& c = consume("safeToRide", {
        JsonValue::make_number(x),
        JsonValue::make_number(z),
        JsonValue::make_bool(exploring),
        JsonValue::make_bool(check_walls),
    });
    return c.ret.as_bool();
}

bool RecordedQueryOracle::rain_puddle_at(double x, double z, bool rain) {
    if (!rain) return false;
    for (const auto& p : puddles_) {
        const double dx = x - p.x;
        const double dz = z - p.z;
        if (dx * dx + dz * dz <= p.r2) return true;
    }
    return false;
}

} // namespace forzero
