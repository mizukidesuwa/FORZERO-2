#include "race/route_store.hpp"
#include "world/official_maps.hpp"
#include "core/atomic_file.hpp"
#include "world/map_library.hpp"

#include "race/player_profile.hpp"
#include "race/tuning_io.hpp"
#include "sim/bike_build.hpp"
#include "world/map_world_query.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <limits>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>

namespace forzero {
namespace {
namespace fs = std::filesystem;
using J = JsonValue;
const auto str = J::make_string;
const auto num = J::make_number;

constexpr std::size_t kMaxSharedText = 512 * 1024;

struct CatalogLayout {
    std::string_view campus, revision, code, course, layout, suffix, name, direction;
    int laps;
    std::size_t gate_count;
    bool unversioned_ghost;
    std::uint32_t gate_hash;

    constexpr std::string_view archived_code() const {
        return code.find(".n.") == code.npos ? std::string_view{} : code;
    }
};
constexpr CatalogLayout kCatalogLayouts[]{
#include "race/course_layouts.inc"
};

void require_route(bool ok, const std::string& message) {
    if (!ok) throw RouteError(message);
}

std::string require_text(const J& value, const char* key) {
    const auto s = value.string_or(key, "");
    require_route(!s.empty() && static_cast<unsigned char>(s.front()) > ' ' &&
                      static_cast<unsigned char>(s.back()) > ' ' && s.find_first_of("\r\n\t") == s.npos,
                  "文件字段无效，请检查 " + std::string(key));
    return s;
}

std::string hex32(std::uint32_t n) {
    std::ostringstream out;
    out << std::hex << std::setw(8) << std::setfill('0') << n;
    return out.str();
}

struct Fingerprint {
    std::uint32_t hash = 2166136261u;
    void add(double n) {
        auto rounded = static_cast<std::int64_t>(std::floor(n * 100 + .5));
        hash = (hash ^ static_cast<std::uint32_t>(rounded)) * 16777619u;
    }
    void gate(const RouteGate& g) {
        add(g.pos.x);
        add(g.pos.z);
        add(g.forward.x);
        add(g.forward.z);
        add(g.rise);
    }
};

std::uint32_t timing_hash(const CustomRoute& route) {
    Fingerprint fp;
    fp.add(route.length_m);
    for (const auto& gate : route.gates) {
        fp.gate(gate);
        fp.add(gate.half_width);
    }
    return fp.hash;
}

// route-layout.js hashes full geometry, including every intermediate vertex.
std::string workshop_layout_hash(const WorkshopRoute& w, const CustomRoute& r) {
    Fingerprint fp;
    fp.add(r.length_m);
    fp.add((w.path.size() - 1) * r.laps + 1);
    for (int lap = 0; lap < r.laps; ++lap) {
        for (std::size_t i = lap ? 1 : 0; i < w.path.size(); ++i) {
            auto p = w.path[r.reversed ? w.path.size() - 1 - i : i].p;
            fp.add(p.x);
            fp.add(p.z);
        }
    }
    const auto& gates = r.reversed ? w.reverse_gates : w.gates;
    std::size_t next = 0;
    for (int lap = 0; lap < r.laps; ++lap) {
        for (std::size_t i = lap ? 1 : 0; i < gates.size(); ++i) {
            const auto& g = r.gates.at(next++);
            fp.add(gates[i].distance + lap * w.path.back().distance);
            fp.gate(g);
            fp.add(-g.half_width);
            fp.add(g.half_width);
        }
    }
    return hex32(fp.hash);
}

std::vector<std::string> split_fields(const std::string& value, char separator) {
    std::istringstream stream(value);
    std::vector<std::string> result;
    for (std::string item; std::getline(stream, item, separator);) result.push_back(item);
    return result;
}

WorkshopRoute build_workshop_from_ref(const J& ref, const std::string& campus, const std::string& revision) {
    const auto& edges = ref.at("edges").as_array();
    require_route(!edges.empty() && edges.size() <= 1024, "工坊路线长度不符");
    auto data = parse_json_file("assets/maps/" + campus + "/workshop.json");
    require_route(require_text(data, "revision") == require_text(ref, "networkRevision") &&
                      require_text(data, "mapRevision") == revision,
                  "工坊路网版本不同");
    std::unordered_map<std::string, const J*> roads;
    for (const auto& e : data.at("edges").as_array()) roads.emplace(require_text(e, "id"), &e);
    std::vector<std::string> nodes, ids;
    for (const auto& edge : edges) {
        auto id = require_text(edge, "id");
        const auto& road = *roads.at(id);
        if (nodes.empty()) nodes.push_back(require_text(road, "from"));
        require_route(nodes.back() == require_text(road, "from"), "路线中有未连接的道路");
        nodes.push_back(require_text(road, "to"));
        ids.push_back(id);
    }
    auto workshop = WorkshopNetwork(data).build(nodes);
    require_route(workshop.status == WorkshopRoute::Status::Ready && ids == workshop.edges, "无法按原来的顺序还原道路");
    return workshop;
}

std::string record_stem(const std::string& campus,const std::string& revision) {
    if (const auto* map=official_map(campus,revision); map && !map->storage_key.empty())
        return std::string(map->storage_key);
    return campus;
}

bool safe_route_id(std::string_view id) {
    if (id.empty()) return false;
    if (id.find('/') != std::string_view::npos || id.find('\\') != std::string_view::npos ||
        id.find('\0') != std::string_view::npos || id.find("..") != std::string_view::npos) {
        return false;
    }
    return true;
}

// The Windows CRT can reject a path of 260 UTF-16 units even when the
// directory exists. A record's temporary sibling needs four more units.
// Keep the stored path and filename unchanged; extend only the I/O spelling.
fs::path record_io_path(const fs::path& path, std::size_t suffix = 0) {
#ifdef _WIN32
    if (path.native().starts_with(L"\\\\?\\") || path.native().starts_with(L"\\\\.\\")) return path;
    std::error_code ec;
    auto full = fs::absolute(path, ec);
    if (!ec) {
        full = full.lexically_normal().make_preferred();
        const auto& native = full.native();
        if (native.size() + suffix >= 260 && full.is_absolute()) {
            if (native.starts_with(L"\\\\"))
                return fs::path(L"\\\\?\\UNC\\" + native.substr(2));
            return fs::path(L"\\\\?\\" + native);
        }
    }
#else
    (void)suffix;
#endif
    return path;
}

bool atomic_write_text(const fs::path& path, const std::string& content, bool overwrite) {
    std::error_code ec;
    if (!overwrite && (fs::exists(path, ec) || ec)) return false;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec) return false;
    }
    AtomicFile file(path);
    file.stream() << content;
    return file.commit(&ec);
}

std::string serialize_route_json(const CustomRoute& route) {
    std::ostringstream ofs;
    ofs << std::fixed << std::setprecision(6);
    ofs << "{\n"
        << "  \"schema\": \"forzero-route-v1\",\n"
        << "  \"id\": \"" << json_escape(route.id) << "\",\n"
        << "  \"name\": \"" << json_escape(route.name) << "\",\n"
        << "  \"campus\": \"" << json_escape(route.campus) << "\",\n"
        << "  \"mapRevision\": \"" << json_escape(route.map_revision) << "\",\n"
        << "  \"startPos\": [" << route.start_pos.x << ", " << route.start_pos.y << ", " << route.start_pos.z << "],\n"
        << "  \"startHeading\": " << route.start_heading << ",\n"
        << "  \"startsBeforeGate\": " << (route.starts_before_gate ? "true" : "false") << ",\n"
        << "  \"length\": " << route.length_m << ",\n"
        << "  \"routeCode\": \"" << json_escape(route.route_code) << "\",\n"
        << "  \"waypoints\": [";
    for (std::size_t i = 0; i < route.waypoints.size(); ++i)
        ofs << (i ? "," : "") << "\"" << json_escape(route.waypoints[i]) << "\"";
    ofs << "],\n  \"gateNames\": [";
    for (std::size_t i = 0; i < route.gate_names.size(); ++i)
        ofs << (i ? "," : "") << "\"" << json_escape(route.gate_names[i]) << "\"";
    ofs << "],\n  \"preview\": [";
    for (std::size_t i = 0; i < route.preview.size(); ++i)
        ofs << (i ? "," : "") << "[" << route.preview[i].x << "," << route.preview[i].z << "]";
    ofs << "],\n  \"gates\": [\n";
    for (std::size_t i = 0; i < route.gates.size(); ++i) {
        const auto& g = route.gates[i];
        ofs << "    {\"pos\": [" << g.pos.x << ", " << g.pos.y << ", " << g.pos.z << "], "
            << "\"forward\": [" << g.forward.x << ", " << g.forward.y << ", " << g.forward.z << "], "
            << "\"side\": [" << g.side.x << ", " << g.side.y << ", " << g.side.z << "], "
            << "\"halfWidth\": " << g.half_width << ", \"rise\": " << g.rise << "}"
            << (i + 1 < route.gates.size() ? "," : "") << "\n";
    }
    ofs << "  ]\n}\n";
    return ofs.str();
}

std::string serialize_record_json(const RunRecord& rec) {
    std::ostringstream ofs;
    ofs << std::fixed << std::setprecision(4);
    ofs << "{\n"
        << "  \"schema\": \"forzero-record-v1\",\n"
        << "  \"routeId\": \"" << json_escape(rec.route_id) << "\",\n"
        << "  \"campus\": \"" << json_escape(rec.campus) << "\",\n"
        << "  \"mapRevision\": \"" << json_escape(rec.map_revision) << "\",\n"
        << "  \"budgetClass\": \"" << json_escape(rec.budget_class) << "\",\n"
        << "  \"weather\": \"" << json_escape(rec.weather) << "\",\n"
        << "  \"vehicle\": \"" << vehicle_id_name(rec.vehicle) << "\",\n"
        << "  \"tuning\": " << to_json_string(write_tuning(rec.tuning)) << ",\n"
        << "  \"parts\": {\"tyres\":\"" << json_escape(rec.parts.tyres)
        << "\",\"gears\":\"" << json_escape(rec.parts.gears)
        << "\",\"brakes\":\"" << json_escape(rec.parts.brakes)
        << "\",\"frame\":\"" << json_escape(rec.parts.frame)
        << "\",\"sprint\":\"" << json_escape(rec.parts.sprint) << "\"},\n"
        << "  \"timeMs\": " << rec.time_ms << ",\n"
        << "  \"splitsMs\": [";
    for (std::size_t i = 0; i < rec.splits_ms.size(); ++i) {
        ofs << rec.splits_ms[i] << (i + 1 < rec.splits_ms.size() ? "," : "");
    }
    ofs << "],\n  \"samples\": [\n";
    for (std::size_t i = 0; i < rec.samples.size(); ++i) {
        const auto& s = rec.samples[i];
        ofs << "    [" << s.t_ms << "," << s.x << "," << s.y_rel << "," << s.z << ","
            << s.heading << "," << s.speed << "," << s.travel << "," << s.steering
            << "," << s.motion.lean << "," << s.motion.pitch << "," << s.motion.stand << "," << s.motion.tuck
            << "," << s.motion.pedal << "," << s.motion.front << "," << s.motion.rear << "," << s.motion.foot << "]"
            << (i + 1 < rec.samples.size() ? "," : "") << "\n";
    }
    ofs << "  ]\n}\n";
    return ofs.str();
}

RouteImport fail_import(std::string message) {
    return {"", false, 1, std::move(message)};
}

RouteImport select_import(const CustomRoute& route) {
    return {route.id, route.reversed, route.laps, "已找到路线，确认方向和圈数后出发"};
}

bool same_gates(const CustomRoute& a, const CustomRoute& b) {
    if (a.starts_before_gate || b.starts_before_gate || a.gates.size() != b.gates.size()) return false;
    // Native route files round each coordinate and normal to six decimals.
    for (std::size_t i = 0; i < a.gates.size(); ++i) {
        const auto& x = a.gates[i];
        const auto& y = b.gates[i];
        if (std::hypot(x.pos.x - y.pos.x, x.pos.y - y.pos.y, x.pos.z - y.pos.z) > 2.e-6 ||
            std::hypot(x.forward.x - y.forward.x, x.forward.z - y.forward.z) > 2.e-6) {
            return false;
        }
    }
    return true;
}

std::optional<CustomRoute> manual_course_from_json(const J& input, MapWorldQuery& world) {
    const auto& points = input.at("gates").as_array();
    if (points.size() < 2) return {};
    CustomRoute result;
    result.campus = world.campus();
    result.map_revision = world.map_revision();
    result.name = clean_loadout_name(input.at("name").as_string());
    if (result.name.empty()) result.name = "好友实骑路线";
    for (const auto& item : points) {
        const auto& values = item.as_array();
        if (values.size() != 4) return {};
        const Vec3 pos{values[0].as_number(), values[1].as_number(), values[2].as_number()};
        const double heading = values[3].as_number();
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z) ||
            !std::isfinite(heading) || !world.in_bounds(pos.x, pos.z)) {
            return {};
        }
        const auto bridge = world.flyover_at(pos.x, pos.z);
        const auto ground = world.ride_elevation(pos.x, pos.z);
        // Keep the original deck of a bridge crossing. A ground gate is
        // distinct from the elevated gate sharing its XZ coordinates.
        if (std::abs(pos.y - ground) > 3 && (!bridge || std::abs(pos.y - *bridge) > 3)) return {};
        if (result.gates.empty()) {
            if (!world.safe_to_ride(pos.x, pos.z, false, true)) return {};
            result.start_pos = pos;
            result.start_heading = heading;
        } else {
            const auto last = result.gates.back().pos;
            const double distance = std::hypot(pos.x - last.x, pos.z - last.z);
            if (distance < .01) return {};
            result.length_m += distance;
        }
        result.gates.push_back(make_gate_from_pose(pos, heading));
        result.preview.push_back(pos);
    }
    return result;
}
} // namespace

bool RouteStore::is_builtin_route_id(std::string_view route_id) {
    if (route_id.starts_with("official-") || route_id.starts_with("designed-")) return true;
    for (const auto& map : official_maps) if (route_id == map.sprint_id) return true;
    return false;
}

std::string RouteStore::variant_code(const CustomRoute& selected) {
    auto code = selected.route_code;
    if (!selected.official && code.find(".n.") != std::string::npos) {
        constexpr std::string_view base = ".forward.1.";
        const auto pos = code.find(base);
        if (pos != std::string::npos) {
            code.replace(pos, base.size(),
                         std::string(selected.reversed ? ".reverse." : ".forward.") +
                             std::to_string(selected.laps) + ".");
        }
    }
    return code;
}

JsonValue RouteStore::parse_route_ref(const std::string& code, const std::string& revision) {
    const auto tokens = split_fields(code, '.');
    const bool network = tokens.size() == 7 && tokens[2] == "n";
    require_route(code.size() <= 12288 && (network || (tokens.size() == 6 && tokens[2] == "f")) &&
                      tokens[0] == "R1" && tokens[5].size() == 1 && tokens[5][0] >= '1' && tokens[5][0] <= '3',
                  "请先选择内置赛道或工坊路线");
    J edges = J::make_array();
    if (network) {
        for (auto item : split_fields(tokens[6], ',')) {
            require_route(item.ends_with("~1"), "不支持这段道路的方向");
            item.resize(item.size() - 2);
            for (auto i = item.find("%2E"); i != item.npos; i = item.find("%2E")) item.replace(i, 3, ".");
            edges.arr_val.push_back(J::make_object({{"id", str(item)}, {"direction", num(1)}}));
        }
    }
    return J::make_object({
        {"schemaVersion", num(1)},
        {"campus", str(tokens[1])},
        {"source", str(network ? "network" : "fixed")},
        {"id", network ? J{} : str(tokens[3])},
        {"seed", J{}},
        {"networkRevision", network ? str(tokens[3]) : J{}},
        {"edges", std::move(edges)},
        {"variant", J::make_object({{"direction", str(tokens[4])}, {"laps", num(tokens[5][0] - '0')}})},
        {"mapRevision", str(revision)},
    });
}

std::string RouteStore::route_key(const JsonValue& ref, bool base) {
    const auto& variant = ref.at("variant");
    const auto laps = variant.at("laps").as_number();
    require_route(laps == 1 || laps == 2 || laps == 3, "圈数不正确");
    const bool fixed = ref.at("source").as_string() == "fixed";
    const auto direction = base ? "forward" : require_text(variant, "direction");
    std::string key = "1|" + require_text(ref, "campus") + "|" + require_text(ref, "source") + "|" +
                      require_text(ref, fixed ? "id" : "networkRevision") + "|" + direction + "|" +
                      (base ? "1" : std::to_string(static_cast<int>(laps))) + "|";
    bool first = true;
    for (const auto& edge : ref.at("edges").as_array()) {
        require_route(edge.at("direction").as_number() == 1, "请检查道路方向");
        if (!first) key += ',';
        first = false;
        key += require_text(edge, "id") + ":1";
    }
    return key;
}

bool RouteStore::route_available(const std::string& code, const std::string& campus, const std::string& revision) {
    if (!code.starts_with("R1." + campus + ".") || campus.empty() ||
        campus.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != campus.npos) {
        return false;
    }
    if(auto map=installed_map(campus,revision))
        return std::any_of(map->courses.begin(),map->courses.end(),[&](auto& c){return c.route.route_code==code;});
    for (const auto& entry : kCatalogLayouts) {
        if (entry.code == code && entry.revision == revision) return true;
    }
    try {
        const auto ref = parse_route_ref(code, revision);
        if (require_text(ref, "source") != "network") return false;
        const auto& variant = ref.at("variant");
        const auto dir = require_text(variant, "direction");
        if (dir != "forward" && dir != "reverse") return false;
        const auto w = build_workshop_from_ref(ref, campus, revision);
        return w.loop || variant.at("laps").as_number() == 1;
    } catch (const std::exception&) {
        return false;
    }
}

ResolvedRoute RouteStore::resolve_route_ref(const JsonValue& ref, MapWorldQuery& world,
                                            const std::vector<OfficialCourse>& courses) {
    const auto& campus = world.campus();
    const auto& revision = world.map_revision();
    require_route(ref.at("schemaVersion").as_number() == 1 && require_text(ref, "campus") == campus,
                  "请先前往挑战单指定的地图 " + require_text(ref, "campus"));
    require_route(require_text(ref, "mapRevision") == revision, "挑战所需的地图版本不同");
    const auto& variant = ref.at("variant");
    const auto direction = require_text(variant, "direction");
    const bool reverse = direction == "reverse";
    const double laps = variant.at("laps").as_number();
    require_route((reverse || direction == "forward") && (laps == 1 || laps == 2 || laps == 3), "方向或圈数不正确");
    const auto& source = ref.at("source").as_string();
    const auto& edges = ref.at("edges").as_array();
    require_route((source == "fixed" && edges.empty()) || (source == "network" && !edges.empty() && edges.size() <= 1024),
                  "无法重建这条路线");
    for (const auto& c : courses) {
        if (c.laps != laps || c.reverse != reverse) continue;
        auto local = parse_route_ref(c.route.route_code, revision);
        if (route_key(local) != route_key(ref)) continue;
        if(!c.route.package_distances.empty()) return {c.route,hex32(timing_hash(c.route)),c.base_id,direction+":1:day:none"};
        for (const auto& entry : kCatalogLayouts) {
            if (entry.code != c.route.route_code || entry.revision != revision) continue;
            require_route(entry.gate_hash == timing_hash(c.route), "计时门与原赛道不符");
            return {c.route, std::string(entry.layout), std::string(entry.course), std::string(entry.suffix)};
        }
    }
    require_route(source == "network", "当前地图找不到指定赛道");
    auto workshop = build_workshop_from_ref(ref, campus, revision);
    std::uint32_t hash = 2166136261u;
    for (unsigned char ch : route_key(ref, true)) hash = (hash ^ ch) * 16777619u;
    auto course = "network-" + hex32(hash);
    auto route = workshop.make_trial(world, course, "工坊挑战", reverse, static_cast<int>(laps));
    return {route, workshop_layout_hash(workshop, route), course,
            direction + ":" + std::to_string(route.laps) + ":day:none"};
}

std::optional<ResolvedRoute> RouteStore::resolve_route_code(const std::string& code, MapWorldQuery& world,
                                                            const std::vector<OfficialCourse>& courses) {
    try {
        return resolve_route_ref(parse_route_ref(code, world.map_revision()), world, courses);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::optional<ArchivedCourseMatch> RouteStore::match_archived_course(const JsonValue& course, std::size_t split_count,
                                                                     MapWorldQuery& world) {
    try {
        const auto& id = course.at("id").as_string();
        const auto& hash = course.at("layout").as_string();
        const auto& campus = course.at("campus").as_string();
        const auto* rev = course.find("mapRevision");
        // Historical presentation tracks must still match the full current
        // layout. The playback reader additionally checks the sampled area.
        const auto* map = official_map(campus, world.map_revision());
        const bool revision_matches = rev && (rev->as_string() == world.map_revision() ||
            (map && !map->previous_ghost_revision.empty() && rev->as_string() == map->previous_ghost_revision));
        const auto code = course.has("routeCode") ? course.at("routeCode").as_string() : "";
        const auto* variant = course.find("variant");
        const auto direction = variant ? variant->at("direction").as_string() : "forward";
        const auto laps = variant ? variant->at("laps").as_number() : 1.;
        if ((course.has("seed") && !course.at("seed").is_null()) || campus != world.campus()) {
            return std::nullopt;
        }
        const auto* layout = std::find_if(std::begin(kCatalogLayouts), std::end(kCatalogLayouts), [&](const auto& row) {
            return row.campus == campus && row.revision == world.map_revision() && row.course == id &&
                   row.layout == hash && row.gate_count == split_count && row.archived_code() == code &&
                   row.direction == direction && row.laps == laps &&
                   (rev ? revision_matches : row.unversioned_ghost);
        });
        if (layout != std::end(kCatalogLayouts)) {
            return ArchivedCourseMatch{std::string(layout->name)};
        }
        // Verify the original R1 edge sequence and full geometry, even for
        // routes that have never been installed in the local workshop.
        const std::string prefix = "R1." + campus + ".n.";
        const bool revision_ok = rev
            ? revision_matches
            : std::any_of(std::begin(kCatalogLayouts), std::end(kCatalogLayouts), [&](const auto& row) {
                  return row.unversioned_ghost && row.campus == campus && row.revision == world.map_revision();
              });
        if (!code.starts_with(prefix) || code.size() > 12288 || split_count == 0 || !revision_ok) {
            return std::nullopt;
        }
        const auto resolved = resolve_route_code(code, world, {});
        if (!resolved || resolved->route.id != id || resolved->layout != hash ||
            resolved->route.gates.size() != split_count || variant_code(resolved->route) != code) {
            return std::nullopt;
        }
        if (variant && (direction != (resolved->route.reversed ? "reverse" : "forward") ||
                        resolved->route.laps != laps)) {
            return std::nullopt;
        }
        return ArchivedCourseMatch{
            "工坊路线" + std::string(resolved->route.reversed ? "  反向" : "") + "  " +
            std::to_string(resolved->route.laps) + " 圈"};
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::string RouteStore::route_path(const std::string& campus, const std::string& route_id) const {
    return (fs::path(save_root_) / "routes" / (campus + "_" + route_id + ".json")).string();
}

std::string RouteStore::route_path(const CustomRoute& route) const {
    return route_path(route.campus, route.id);
}

std::string RouteStore::record_path(const CustomRoute& route, BudgetClass budget, const std::string& weather,
                                    VehicleId vehicle, int traffic_density) const {
    const int density = std::clamp(traffic_density, 0, 3);
    const std::string vtag = (vehicle == VehicleId::Trail) ? "_trail_" : "_";
    // Local fixed IDs repeat the campus. Keep paths short and isolate revisions.
    auto prefix=record_stem(route.campus,route.map_revision)+"_"+route.id;
    if(!route.package_distances.empty()) {
        const auto base=route.id.substr(10+route.campus.size());
        std::uint64_t key=14695981039346656037ull;
        for(unsigned char ch:route.map_revision) key=(key^ch)*1099511628211ull;
        prefix=route.campus+"_official-"+base+"_"+std::to_string(key);
    }
    const std::string fname =
        prefix +
        (route.official ? ""
                        : std::string(route.reversed ? "_rev" : "") +
                              (route.laps > 1 ? "_" + std::to_string(route.laps) + "lap" : "")) +
        vtag + budget_class_name(budget) + "_" + weather +
        // Old traffic PBs do not say how far the rider travelled on a
        // footway. Keep those files untouched, with no added path length.
        (density ? "_flowv2_" + std::to_string(density) : "") + ".json";
    return (fs::path(save_root_) / "records" / fname).string();
}

bool RouteStore::save_route_file(const CustomRoute& route, const std::string& path) {
    return atomic_write_text(fs::path(path), serialize_route_json(route), true);
}

std::optional<CustomRoute> RouteStore::load_route_file(const std::string& path) {
    if (!fs::exists(path)) return std::nullopt;
    try {
        const JsonValue root = parse_json_file(path);
        CustomRoute r;
        r.id = root.at("id").as_string();
        r.name = root.at("name").as_string();
        r.campus = root.at("campus").as_string();
        r.map_revision = root.at("mapRevision").as_string();
        const auto& sp = root.at("startPos").as_array();
        r.start_pos = {sp.at(0).as_number(), sp.at(1).as_number(), sp.at(2).as_number()};
        r.start_heading = root.at("startHeading").as_number();
        r.starts_before_gate = root.bool_or("startsBeforeGate", false);
        r.length_m = root.number_or("length", 0);
        r.route_code = root.string_or("routeCode", "");
        if (auto names = root.find("gateNames"))
            for (const auto& name : names->as_array()) r.gate_names.push_back(name.as_string());
        if (auto points = root.find("waypoints"))
            for (const auto& id : points->as_array()) r.waypoints.push_back(id.as_string());
        if (auto preview = root.find("preview"))
            for (const auto& row : preview->as_array())
                r.preview.push_back({row.as_array().at(0).as_number(), 0, row.as_array().at(1).as_number()});
        for (const auto& gj : root.at("gates").as_array()) {
            RouteGate g;
            const auto& p = gj.at("pos").as_array();
            const auto& f = gj.at("forward").as_array();
            const auto& s = gj.at("side").as_array();
            if (p.size() != 3 || f.size() != 3 || s.size() != 3) return std::nullopt;
            g.pos = {p[0].as_number(), p[1].as_number(), p[2].as_number()};
            g.forward = {f[0].as_number(), f[1].as_number(), f[2].as_number()};
            g.side = {s[0].as_number(), s[1].as_number(), s[2].as_number()};
            g.half_width = gj.number_or("halfWidth", 5.5);
            g.rise = gj.number_or("rise", 0.0);
            r.gates.push_back(g);
        }
        if (r.gates.size() < 2) return std::nullopt;
        return r;
    } catch (...) {
        return std::nullopt;
    }
}

bool RouteStore::save_route(const CustomRoute& route, bool overwrite) const {
    if (!safe_route_id(route.id) || route.campus.empty()) return false;
    return atomic_write_text(fs::path(route_path(route)), serialize_route_json(route), overwrite);
}

std::optional<CustomRoute> RouteStore::load_route(const std::string& campus, const std::string& route_id) const {
    if (!safe_route_id(route_id) || campus.empty()) return std::nullopt;
    return load_route_file(route_path(campus, route_id));
}

std::optional<CustomRoute> RouteStore::create_manual_route(const std::string& campus, const std::string& map_revision,
                                                           const Vec3& start_pos, double start_heading,
                                                           const std::vector<RouteGate>& gates) const {
    if (campus.empty() || gates.size() < 2) return std::nullopt;
    // Routes use the campus ID. Records may additionally use a revision-specific
    // storage key. Keep deleted IDs reserved under both names, including variants.
    const auto prefix=campus+"_custom-";
    const auto current=record_stem(campus,map_revision)+"_custom-";
    std::uint64_t next_num=1;
    auto scan=[&](const char* folder,bool records) {
        std::error_code ec;
        const auto dir=fs::path(save_root_)/folder;
        if (!fs::exists(dir,ec)) return !ec;
        for (fs::directory_iterator it(dir,ec),end;!ec && it!=end;it.increment(ec)) {
            const auto& path=it->path();
            if (path.extension()!=".json") continue;
            const auto utf8=path.stem().generic_u8string();
            const std::string file(utf8.begin(),utf8.end());
            std::string_view number=file;
            if (file.starts_with(prefix)) number.remove_prefix(prefix.size());
            else if (records && file.starts_with(current)) number.remove_prefix(current.size());
            else continue;
            if (records) {
                const auto suffix=number.find('_');
                if (suffix==number.npos) continue;
                number=number.substr(0,suffix);
            }
            std::uint64_t n=0;
            const auto last=number.data()+number.size();
            auto [pos,error]=std::from_chars(number.data(),last,n);
            if (error!=std::errc{} || pos!=last) continue;
            if (n==std::numeric_limits<std::uint64_t>::max()) return false;
            next_num=std::max(next_num,n+1);
        }
        return !ec;
    };
    if (!scan("routes",false) || !scan("records",true)) return std::nullopt;

    CustomRoute r;
    r.id = "custom-" + std::to_string(next_num);
    r.name = "实骑路线 " + std::to_string(next_num);
    r.campus = campus;
    r.map_revision = map_revision;
    r.start_pos = start_pos;
    r.start_heading = start_heading;
    r.gates = gates;
    if (!save_route(r, false)) return std::nullopt;
    return r;
}

std::optional<CustomRoute> RouteStore::save_workshop_draft(const WorkshopRoute& draft, MapWorldQuery& world,
                                                           const std::vector<RouteLibraryEntry>& library,
                                                           bool* reused_existing) const {
    if (reused_existing) *reused_existing = false;
    for (const auto& entry : library) {
        if (!draft.code.empty() && entry.route.route_code == draft.code) {
            if (reused_existing) *reused_existing = true;
            return entry.route;
        }
    }
    const auto stamp =
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();
    const auto id = "network-" + std::to_string(stamp);
    const auto base = std::string(draft.loop ? "自绘环线 " : "自绘路线 ");
    int number = 1;
    while (std::any_of(library.begin(), library.end(),
                       [&](const auto& row) { return row.route.name == base + std::to_string(number); })) {
        ++number;
    }
    const auto title = base + std::to_string(number);
    auto route = draft.make_trial(world, id, title);
    if (!save_route(route, false)) return std::nullopt;
    return route;
}

bool RouteStore::rename_route(CustomRoute& route, std::string_view new_name) const {
    while (!new_name.empty() && new_name.back() == ' ') new_name.remove_suffix(1);
    if (new_name.empty() || is_builtin_route_id(route.id) || !safe_route_id(route.id)) return false;
    // A rename must not replace the saved forward layout with an active race variant.
    auto base = load_route(route.campus, route.id);
    if (!base) return false;
    base->name = std::string(new_name);
    if (!save_route(*base, true)) return false;
    route.name = base->name;
    return true;
}

bool RouteStore::delete_route(const std::string& campus, const std::string& route_id) const {
    if (is_builtin_route_id(route_id) || !safe_route_id(route_id) || campus.empty()) return false;
    const fs::path rpath = route_path(campus, route_id);
    std::error_code ec;
    if (!fs::exists(rpath, ec)) return false;
    return fs::remove(rpath, ec);
}

std::vector<RouteLibraryEntry> RouteStore::list_routes(MapWorldQuery& world,
                                                       BudgetClass budget, const std::string& weather,
                                                       VehicleId vehicle, int traffic_density) const {
    std::vector<RouteLibraryEntry> out;
    const auto starter = make_starter_route(world);
    if (!starter.gates.empty()) {
        RouteLibraryEntry entry;
        entry.route = starter;
        entry.builtin = true;
        refresh_best(entry, budget, weather, vehicle, traffic_density);
        out.push_back(std::move(entry));
    }

    std::vector<RouteLibraryEntry> customs;
    const fs::path routes_dir = fs::path(save_root_) / "routes";
    const std::string prefix = world.campus() + "_";
    std::error_code ec;
    if (fs::exists(routes_dir, ec)) {
        for (const auto& entry : fs::directory_iterator(routes_dir, ec)) {
            if (!entry.is_regular_file()) continue;
            const std::string fname = entry.path().filename().string();
            if (fname.rfind(prefix, 0) != 0 || entry.path().extension() != ".json") continue;
            if (auto loaded = load_route_file(entry.path().string())) {
                if (loaded->campus != world.campus() || loaded->id == starter.id) continue;
                if (loaded->map_revision != world.map_revision() || fname != prefix + loaded->id + ".json") continue;
                for (auto& gate : loaded->gates) gate.sample_cross_slope(world);
                RouteLibraryEntry item;
                item.route = std::move(*loaded);
                refresh_best(item, budget, weather, vehicle, traffic_density);
                item.builtin = false;
                customs.push_back(std::move(item));
            }
        }
    }
    std::sort(customs.begin(), customs.end(), [](const RouteLibraryEntry& a, const RouteLibraryEntry& b) {
        return a.route.id < b.route.id;
    });
    for (auto& c : customs) out.push_back(std::move(c));
    return out;
}

std::string RouteStore::share_route(const RouteLibraryEntry& entry) {
    const auto& route = entry.route;
    if (!route.route_code.empty()) return variant_code(route);
    J out = J::make_object({{"schema", str("forzero-gates-v1")},
                            {"campus", str(route.campus)},
                            {"mapRevision", str(route.map_revision)}});
    if (entry.builtin) {
        out.set("starter", str(route.id));
    } else {
        J gates = J::make_array();
        for (const auto& g : route.gates) {
            gates.arr_val.push_back(J::make_array(
                {num(g.pos.x), num(g.pos.y), num(g.pos.z), num(std::atan2(g.forward.z, g.forward.x))}));
        }
        out.set("name", str(route.name));
        out.set("gates", std::move(gates));
    }
    auto data = to_json_string(out);
    return data.size() > kMaxSharedText ? std::string{} : data;
}

RouteImport RouteStore::collect_route(std::string_view text, MapWorldQuery& world,
                                      const std::vector<OfficialCourse>& courses,
                                      const std::vector<RouteLibraryEntry>& library) const {
    constexpr auto white = " \r\n\t";
    const auto start = text.find_first_not_of(white);
    if (start == text.npos || text.size() > kMaxSharedText) return fail_import("请先复制一条完整路线");
    text = text.substr(start, text.find_last_not_of(white) - start + 1);
    CustomRoute route;
    bool reverse = false;
    int laps = 1;
    try {
        if (text.starts_with("R1.")) {
            if (!text.starts_with("R1." + world.campus() + ".")) return fail_import("请先切换到路线所在地图");
            for (const auto& c : courses)
                if (c.route.route_code == text) return select_import(c.route);
            if (text.size() > 12288) return fail_import("路线码超出路网长度限制");
            auto resolved = resolve_route_code(std::string(text), world, courses);
            if (!resolved || resolved->route.waypoints.empty() || variant_code(resolved->route) != text)
                return fail_import("无法还原这条路线，请核对地图版本和路线码");
            reverse = resolved->route.reversed;
            laps = resolved->route.laps;
            for (const auto& entry : library) {
                const auto& base = entry.route;
                if (!entry.builtin && base.route_code == resolved->route.route_code)
                    return {base.id, reverse, laps, "已选中配套的本地路线"};
            }
            // Save one forward lap. Requested direction and laps belong to
            // the current selection and are re-applied by RacePrep.
            if (reverse || laps != 1) resolved = resolve_route_code(resolved->route.route_code, world, courses);
            if (!resolved || resolved->route.official || resolved->route.waypoints.empty())
                return fail_import("缺少正向路网");
            route = std::move(resolved->route);
            route.name = "好友路线 " +
                         std::to_string(1 + std::count_if(library.begin(), library.end(), [](const auto& entry) {
                                            return entry.route.name.starts_with("好友路线 ");
                                        }));
        } else {
            auto input = parse_json(text);
            if (input.at("schema").as_string() != "forzero-gates-v1") return fail_import("请复制路线码或实骑路线");
            if (input.at("campus").as_string() != world.campus()) return fail_import("请先切换到路线所在地图");
            if (input.at("mapRevision").as_string() != world.map_revision()) return fail_import("路线所属地图版本不同");
            if (auto* starter = input.find("starter")) {
                for (const auto& entry : library)
                    if (entry.builtin && entry.route.id == starter->as_string()) return select_import(entry.route);
                return fail_import("本图没有这条内置路线");
            }
            auto manual = manual_course_from_json(input, world);
            if (!manual) return fail_import("检查门无效，已保留原来的路线");
            for (const auto& entry : library)
                if (!entry.builtin && same_gates(*manual, entry.route)) return select_import(entry.route);
            route = std::move(*manual);
        }
    } catch (const std::exception&) {
        return fail_import("没有读到完整的路线");
    }
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    route.id = "shared-" + std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(now).count());
    try {
        if (save_route(route, false)) return {route.id, reverse, laps, "已收藏  " + route.name};
    } catch (const fs::filesystem_error&) {
    }
    return fail_import("未能写入路线库，请检查设备存储");
}

bool RouteStore::save_record_file(const RunRecord& rec, const std::string& path) {
    try {
        return atomic_write_text(record_io_path(path, 4), serialize_record_json(rec), true);
    } catch (const fs::filesystem_error&) {
        return false;
    }
}

std::optional<RunRecord> RouteStore::load_record_file(const std::string& path) {
    try {
        const auto file = record_io_path(path);
        std::error_code ec;
        if (!fs::exists(file, ec) || ec) return std::nullopt;
#ifdef _WIN32
        // Open the native wide path. A narrow stream may interpret UTF-8
        // according to the process code page, even for a short filename.
        std::ifstream input(file, std::ios::binary);
        if (!input) return std::nullopt;
        std::ostringstream text;
        text << input.rdbuf();
        const JsonValue root = parse_json(text.str());
#else
        const JsonValue root = parse_json_file(path);
#endif
        RunRecord rec;
        rec.route_id = root.at("routeId").as_string();
        rec.campus = root.at("campus").as_string();
        rec.map_revision = root.string_or("mapRevision", "");
        rec.budget_class = root.at("budgetClass").as_string();
        rec.weather = root.at("weather").as_string();
        rec.vehicle = parse_vehicle_id(root.string_or("vehicle", "bike"));
        rec.tuning = read_tuning(root, rec.vehicle);
        if (const auto* t = root.find("tuning"); t && t->is_object() && t->has("assembly") && !rec.tuning.assembly)
            return std::nullopt;
        const auto& pj = root.at("parts");
        rec.parts.tyres = pj.at("tyres").as_string();
        rec.parts.gears = pj.at("gears").as_string();
        rec.parts.brakes = pj.at("brakes").as_string();
        rec.parts.frame = pj.at("frame").as_string();
        rec.parts.sprint = pj.at("sprint").as_string();
        if (rec.tuning.assembly) {
            if (!resolve_assembly(*rec.tuning.assembly).rideable) return std::nullopt;
            rec.parts = project_assembly(rec.tuning);
        }
        rec.time_ms = root.at("timeMs").as_number();
        for (const auto& sv : root.at("splitsMs").as_array()) {
            rec.splits_ms.push_back(sv.as_number());
        }
        for (const auto& row : root.at("samples").as_array()) {
            const auto& arr = row.as_array();
            if (arr.size() < 8) continue;
            rec.samples.push_back({
                arr[0].as_number(),
                arr[1].as_number(),
                arr[2].as_number(),
                arr[3].as_number(),
                arr[4].as_number(),
                arr[5].as_number(),
                arr[6].as_number(),
                arr[7].as_number(),
            });
            // Older personal bests have only position and steering.
            if (arr.size() >= 16) {
                rec.samples.back().motion = {
                    arr[8].as_number(),  arr[9].as_number(),  arr[10].as_number(), arr[11].as_number(),
                    arr[12].as_number(), arr[13].as_number(), arr[14].as_number(), arr[15].as_number()};
            }
        }
        if (rec.time_ms <= 0.0 || rec.samples.size() < 2) return std::nullopt;
        return rec;
    } catch (...) {
        return std::nullopt;
    }
}

bool RouteStore::can_replay_record(const RunRecord& rec, const CustomRoute& route, VehicleId vehicle) {
    if (rec.route_id != route.id || rec.campus != route.campus || rec.vehicle != vehicle ||
        rec.map_revision.empty() || rec.map_revision != route.map_revision ||
        rec.samples.size() < 2 || rec.samples.size() > RunRecord::max_samples || !(rec.time_ms > 0) ||
        rec.splits_ms.size() != route.gates.size() || !valid_split_times(rec.splits_ms, rec.time_ms) ||
        rec.samples.front().t_ms != 0 || std::abs(rec.samples.back().t_ms - rec.time_ms) > .001) {
        return false;
    }
    double previous = -1;
    for (const auto& s : rec.samples) {
        if (!(s.t_ms > previous) || std::abs(s.x) > 1e6 || std::abs(s.z) > 1e6 || std::abs(s.y_rel) > 1e4) {
            return false;
        }
        previous = s.t_ms;
    }
    return true;
}

bool RouteStore::can_replay_record(const RunRecord& rec, const CustomRoute& route, VehicleId vehicle,
                                   const MapWorldQuery& world) {
    return rec.campus == world.campus() && rec.map_revision == world.map_revision() &&
           can_replay_record(rec, route, vehicle);
}

std::optional<RunRecord> RouteStore::load_best(const CustomRoute& route, BudgetClass budget, const std::string& weather,
                                               VehicleId vehicle, int traffic_density) const {
    auto record=load_record_file(record_path(route, budget, weather, vehicle, traffic_density));
    if(record && !route.package_distances.empty() && (record->map_revision!=route.map_revision ||
        record->campus!=route.campus || record->route_id!=route.id)) return {};
    return record;
}

bool RouteStore::save_best(const CustomRoute& route, const RunRecord& record, BudgetClass budget,
                           const std::string& weather, VehicleId vehicle, int traffic_density) const {
    try {
        const auto file = record_path(route, budget, weather, vehicle, traffic_density);
        if (!route.package_distances.empty()) {
            std::error_code ec;
            const bool exists = fs::exists(record_io_path(file), ec);
            if (ec || (exists && !load_best(route, budget, weather, vehicle, traffic_density))) return false;
        }
        return save_record_file(record, file);
    } catch (const fs::filesystem_error&) {
        return false;
    }
}

void RouteStore::refresh_best(RouteLibraryEntry& entry, BudgetClass budget, const std::string& weather,
                              VehicleId vehicle, int traffic_density) const {
    entry.pb_ms.reset();
    entry.pb_ranked=false;
    entry.best_parts.reset();
    entry.best_tuning.reset();
    entry.pb_build_summary.clear();
    if (const auto rec = load_best(entry.route, budget, weather, vehicle, traffic_density)) {
        entry.pb_ms = rec->time_ms;
        const auto cost = build_cost(vehicle, rec->parts, budget, rec->tuning);
        entry.pb_ranked=!cost.illegal && cost.valid && rec->vehicle==vehicle &&
            rec->campus==entry.route.campus && rec->map_revision==entry.route.map_revision &&
            rec->route_id==entry.route.id && rec->budget_class==budget_class_name(budget) && rec->weather==weather;
        if (cost.valid && rec->vehicle == vehicle) {
            entry.best_parts = rec->parts;
            entry.best_tuning = rec->tuning;
        }
        entry.pb_build_summary = "Y" + std::to_string(cost.total_price);
    }
}

} // namespace forzero
