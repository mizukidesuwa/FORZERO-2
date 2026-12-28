#include "core/json.hpp"
#include "race/official_courses.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace forzero {
namespace {

void require(bool ok, const std::string& field) {
    if (!ok) throw std::runtime_error("Invalid official course " + field);
}

MedalTargets read_targets(const JsonValue& data, std::size_t count, bool eligible) {
    MedalTargets targets{data.at("benchmark").as_number(), data.at("author").as_number(),
        data.at("gold").as_number(), data.at("silver").as_number(), data.at("bronze").as_number(), {}, eligible};
    require(targets.author_ms > 0 && targets.author_ms < targets.gold_ms
        && targets.gold_ms < targets.silver_ms && targets.silver_ms < targets.bronze_ms, "medal times");
    for (const auto& value : data.at("splits").as_array()) {
        const double ms = value.as_number();
        require(ms > (targets.splits_ms.empty() ? 0.0 : targets.splits_ms.back()), "split order");
        targets.splits_ms.push_back(ms);
    }
    require(targets.splits_ms.size() == count && targets.splits_ms.back() == targets.benchmark_ms, "benchmark");
    return targets;
}

void read_gates(CustomRoute& route, MapWorldQuery& world, const JsonValue::Array& gates) {
    require(gates.size() >= 2 && gates.front().at("distance").as_number() == 0, "start line");
    double previous = -1;
    for (const auto& data : gates) {
        const double distance = data.at("distance").as_number();
        const double x = data.at("x").as_number(), z = data.at("z").as_number();
        const double fx = data.at("fx").as_number(), fz = data.at("fz").as_number();
        const double half = data.at("half").as_number(), rise = data.at("rise").as_number();
        require(distance > previous && std::abs(std::hypot(fx, fz) - 1) < 1e-9
            && half > 0 && rise >= 0, "gate geometry");
        // Preserve FORZERO 6's deck selection and ground the arch on the native terrain.
        route.gates.push_back({{x, world.ride_elevation(x, z) + kRoadY, z}, {fx, 0, fz}, {-fz, 0, fx}, half, rise});
        route.gates.back().sample_cross_slope(world);
        route.gate_names.push_back(data.at("name").as_string());
        previous = distance;
    }
    require(previous == route.length_m, "finish line");
}

} // namespace

bool MedalTargets::accepts(double ms) const {
    return eligible && std::isfinite(ms) && ms>4000;
}

std::string MedalTargets::medal(double ms) const {
    if (!accepts(ms)) return {};
    if (ms <= author_ms) return "紫牌";
    if (ms <= gold_ms) return "金牌";
    if (ms <= silver_ms) return "银牌";
    if (ms <= bronze_ms) return "铜牌";
    return {};
}

std::optional<double> MedalTargets::next_medal_ms(double ms) const {
    if (!accepts(ms)) return {};
    for(double target : {bronze_ms, silver_ms, gold_ms, author_ms})
        if(ms>target) return target;
    return {};
}

const OfficialCourse* find_official_course(const std::vector<OfficialCourse>& courses,
                                         const std::string& base_id, bool reverse, int laps) {
    for (const auto& course : courses) {
        if (course.base_id == base_id && course.reverse == reverse && course.laps == laps) return &course;
    }
    return nullptr;
}

static std::vector<OfficialCourse> load_catalog(MapWorldQuery& world, const std::string& path, bool designed) {
    const auto data = parse_json_file(path);
    require(data.at("version").as_number() == 1 && data.at("campus").as_string() == world.campus()
        && data.at("mapRevision").as_string() == world.map_revision(), "map revision");
    std::vector<OfficialCourse> courses;
    for (const auto& base : data.at("courses").as_array()) {
        const auto& id = base.at("id").as_string();
        require(!id.empty() && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos, "id");
        const bool loop = base.at("loop").as_bool(), reversible = base.at("supportsReverse").as_bool();
        const auto& variants = base.at("variants").as_array();
        require(variants.size() == (loop ? 3u : 1u) * (reversible ? 2u : 1u), "variant count");
        std::vector<Vec3> preview;
        for (const auto& point : base.at("preview").as_array()) {
            const auto& p = point.as_array();
            preview.push_back({p.at(0).as_number(), kRoadY, p.at(1).as_number()});
        }
        require(preview.size() >= 2, "preview");
        for (const auto& variant : variants) {
            const auto& direction = variant.at("direction").as_string();
            const bool reverse = direction == "reverse";
            const double laps = variant.at("laps").as_number();
            require(direction == "forward" || (reverse && reversible), "direction");
            require(laps == 1 || (loop && (laps == 2 || laps == 3)), "laps");
            const int count = static_cast<int>(laps);
            require(!find_official_course(courses, id, reverse, count), "duplicate variant");
            OfficialCourse course{{}, id, reverse, loop, reversible, count, {}, {}};
            auto& route = course.route;
            route.campus = world.campus();
            route.map_revision = world.map_revision();
            route.id = (designed ? "designed-" : "official-") + route.campus + "-" + id + "-" + direction + "-" + std::to_string(count);
            route.route_code = variant.at("code").as_string();
            const auto suffix = "." + direction + "." + std::to_string(count);
            const auto prefix = "R1." + route.campus;
            if (designed)
                require(route.route_code.starts_with(prefix + ".n." + route.campus + "-network-v1" + suffix + "."), "network code");
            else
                require(route.route_code == prefix + ".f." + id + suffix, "route code");
            route.name = variant.at("name").as_string();
            route.official = true;
            route.starts_before_gate = true;
            route.reversed = reverse;
            route.laps = count;
            route.length_m = variant.at("length").as_number();
            route.preview = preview;
            if (reverse) std::reverse(route.preview.begin(), route.preview.end());
            const auto& spawn = variant.at("spawn").as_array();
            route.start_pos = {spawn.at(0).as_number(), spawn.at(1).as_number(), spawn.at(2).as_number()};
            route.start_heading = variant.at("heading").as_number();
            read_gates(route, world, variant.at("gates").as_array());
            course.bike = read_targets(variant.at("bike"), route.gates.size(), course.awards_medals());
            course.trail = read_targets(variant.at("trail"), route.gates.size(), course.awards_medals());
            courses.push_back(std::move(course));
        }
    }
    require(!courses.empty(), "empty catalog");
    return courses;
}

std::vector<OfficialCourse> load_official_courses(MapWorldQuery& world, const std::string& path) {
    return load_catalog(world, path, false);
}

std::vector<OfficialCourse> load_designed_courses(MapWorldQuery& world, const std::string& path) {
    return load_catalog(world, path, true);
}

} // namespace forzero
