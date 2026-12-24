#pragma once

#include "core/json.hpp"
#include "race/official_courses.hpp"
#include "race/workshop_network.hpp"

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace forzero {

struct RouteError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct ResolvedRoute {
    CustomRoute route;
    std::string layout;
    std::string course_id;
    std::string traffic_suffix;
};

struct ArchivedCourseMatch {
    std::string title;
};

struct RouteImport {
    std::string selected;
    bool reverse = false;
    int laps = 1;
    std::string message;
};

class RouteStore {
public:
    explicit RouteStore(std::string save_root = "saves") : save_root_(std::move(save_root)) {}

    const std::string& save_root() const { return save_root_; }
    void set_save_root(std::string root) { save_root_ = std::move(root); }

    // Built-in starter and catalog routes across all 8 maps cannot be deleted or renamed.
    static bool is_builtin_route_id(std::string_view route_id);

    // R1 route-code parsing, resolution, layout fingerprinting, and legacy archive matching.
    static std::string variant_code(const CustomRoute& selected);
    static JsonValue parse_route_ref(const std::string& code, const std::string& revision);
    static std::string route_key(const JsonValue& ref, bool base = false);
    static bool route_available(const std::string& code, const std::string& campus, const std::string& revision);
    static ResolvedRoute resolve_route_ref(const JsonValue& ref, MapWorldQuery& world,
                                           const std::vector<OfficialCourse>& courses);
    static std::optional<ResolvedRoute> resolve_route_code(const std::string& code, MapWorldQuery& world,
                                                           const std::vector<OfficialCourse>& courses = {});
    static std::optional<ArchivedCourseMatch> match_archived_course(const JsonValue& course, std::size_t split_count,
                                                                    MapWorldQuery& world);

    // Canonical path layout under save_root_.
    std::string route_path(const std::string& campus, const std::string& route_id) const;
    std::string route_path(const CustomRoute& route) const;
    std::string record_path(const CustomRoute& route, BudgetClass budget, const std::string& weather,
                            VehicleId vehicle, int traffic_density = 0) const;

    // Atomic route file and library CRUD.
    static bool save_route_file(const CustomRoute& route, const std::string& path);
    static std::optional<CustomRoute> load_route_file(const std::string& path);
    bool save_route(const CustomRoute& route, bool overwrite = true) const;
    std::optional<CustomRoute> load_route(const std::string& campus, const std::string& route_id) const;
    std::optional<CustomRoute> create_manual_route(const std::string& campus, const std::string& map_revision,
                                                   const Vec3& start_pos, double start_heading,
                                                   const std::vector<RouteGate>& gates) const;
    std::optional<CustomRoute> save_workshop_draft(const WorkshopRoute& draft, MapWorldQuery& world,
                                                   const std::vector<RouteLibraryEntry>& library,
                                                   bool* reused_existing = nullptr) const;
    bool rename_route(CustomRoute& route, std::string_view new_name) const;
    bool delete_route(const std::string& campus, const std::string& route_id) const;
    std::vector<RouteLibraryEntry> list_routes(MapWorldQuery& world, const SimParams& params,
                                               BudgetClass budget, const std::string& weather,
                                               VehicleId vehicle, int traffic_density = 0) const;

    // Route sharing and import deduplication.
    // The receiver rebuilds an R1 network route from its installed roads. Manual
    // gates transfer poses only. Asset paths, file names and PBs never travel.
    static std::string share_route(const RouteLibraryEntry& entry);
    RouteImport collect_route(std::string_view text, MapWorldQuery& world,
                              const std::vector<OfficialCourse>& courses,
                              const std::vector<RouteLibraryEntry>& library) const;

    // Personal best (RunRecord) persistence and map-revision replay validation.
    static bool save_record_file(const RunRecord& rec, const std::string& path);
    static std::optional<RunRecord> load_record_file(const std::string& path);
    static bool can_replay_record(const RunRecord& rec, const CustomRoute& route, VehicleId vehicle);
    static bool can_replay_record(const RunRecord& rec, const CustomRoute& route, VehicleId vehicle,
                                  const MapWorldQuery& world);
    std::optional<RunRecord> load_best(const CustomRoute& route, BudgetClass budget, const std::string& weather,
                                       VehicleId vehicle, int traffic_density = 0) const;
    bool save_best(const CustomRoute& route, const RunRecord& record, BudgetClass budget, const std::string& weather,
                   VehicleId vehicle, int traffic_density = 0) const;
    void refresh_best(RouteLibraryEntry& entry, BudgetClass budget, const std::string& weather,
                      VehicleId vehicle, int traffic_density = 0) const;

private:
    std::string save_root_ = "saves";
};

} // namespace forzero
