#pragma once

#include "core/math.hpp"
#include "sim/params.hpp"
#include "sim/world_query.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace forzero {

class MapWorldQuery : public WorldQuery {
public:
    explicit MapWorldQuery(const std::string& world_json_path, FlyoverClearance clearance = {});

    const std::string& campus() const override { return id_; }
    const std::string& map_revision() const override { return map_revision_; }

    Vec3 course_ground(const CourseParams& course, const Vec3& spawn) override;
    std::string course_surface_kind(const CourseParams& course, const Vec3& pos) override;
    std::optional<double> flyover_at(double x, double z) override;
    double ride_elevation(double x, double z) override;
    std::string surface_kind_at(double x, double z, bool exploring, bool on_deck) override;
    std::optional<std::string> detail_at(double x, double z, const std::string& kind, bool deck) override;
    double rider_grade(const Vec3& pos, double heading) override;
    std::optional<double> terrain_mesh_height(double x, double z) override;
    bool in_bounds(double x, double z) override;
    bool water_hazard_at(double x, double z, std::optional<double> occupied_deck) override;
    bool cliff_hazard_at(double x, double z, double from_y, std::optional<double> occupied_deck) override;
    bool safe_to_ride(double x, double z, bool exploring, bool check_walls) override;
    bool rain_puddle_at(double x, double z, bool rain) override;
    const std::vector<PuddleSite>& puddles() const { return puddles_; }
    std::size_t add_obstacle_footprint(double x, double z, double width, double depth, double yaw, double top_y);
    void clear_dynamic_obstacles();

private:
    struct Box2D {
        double min_x = 0.0;
        double max_x = 0.0;
        double min_z = 0.0;
        double max_z = 0.0;
        double level = 0.0;
    };

    struct RoadSegment {
        double x = 0.0;
        double z = 0.0;
        double dx = 0.0;
        double dz = 0.0;
        double ratio = 0.0;
        double half_width_sq = 0.0;
        std::string surface;
    };

    struct Bridge {
        double x = 0.0;
        double z = 0.0;
        double yaw = 0.0;
        double c = 1.0;
        double s = 0.0;
        double half = 0.0;
        double w = 0.0;
        double run = 0.0;
        double top = 0.0;
        double feet[2] = {0.0, 0.0};

        double height_at(double side, double v) const;
        std::optional<double> deck_at(double px, double pz, double margin = 0.0) const;
        bool landing_at(double px, double pz) const;
    };

    struct Footprint {
        double x = 0.0;
        double z = 0.0;
        double w = 0.0;
        double depth = 0.0;
        double yaw = 0.0;
        double height = 0.0;
        double c = 1.0;
        double s = 0.0;
        int bridge_index = -1;
    };

    std::string id_;
    std::string map_revision_;
    FlyoverClearance clearance_;
    double map_collider_margin_ = 0.24;

    double min_x_ = 0.0;
    double max_x_ = 0.0;
    double min_z_ = 0.0;
    double max_z_ = 0.0;
    int columns_ = 0;
    int rows_ = 0;
    double dx_ = 1.0;
    double dz_ = 1.0;
    double below_boundary_ = 0.0;
    std::vector<double> heights_;

    std::vector<RoadSegment> road_segments_;
    std::unordered_map<std::int64_t, std::vector<std::size_t>> road_grid_;

    std::vector<Box2D> water_;
    std::vector<Box2D> cliffs_;
    std::vector<Bridge> bridges_;

    std::vector<Footprint> footprints_;
    std::size_t static_footprint_count_ = 0;
    std::unordered_map<std::int64_t, std::vector<std::size_t>> footprint_grid_;

    std::vector<PuddleSite> puddles_;

    static constexpr double kRoadCell = 12.0;
    static std::int64_t pack_cell(int col, int row);
    static std::int64_t street_cell(double x, double z);
    static bool contains(const Box2D& box, double x, double z);
    static bool close_to_block(double x, double z, const Footprint& block, double padding);

    void index_footprint(std::size_t idx);
    double height_at_grid(int col, int row) const;
    double ride_elevation_inside(double x, double z) const;
    bool building_at(double x, double z, double margin, double y) const;
};

} // namespace forzero
