#pragma once

#include "core/math.hpp"
#include "world/cell_index.hpp"
#include "world/map_features.hpp"
#include "sim/params.hpp"
#include "sim/world_query.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <iosfwd>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace forzero {

struct MapSpawnPoint {
    std::string id;
    std::string name;
    double x = 0.0;
    double z = 0.0;
    double heading = 0.0;
};

class MapWorldQuery : public WorldQuery {
public:
    // Read only the published identity, never the terrain or road tables.
    // A preview or unknown file is not an official map revision.
    static std::string published_revision(const std::string& path,const std::string& id);
    explicit MapWorldQuery(
        const std::string& world_path,
        FlyoverClearance clearance = {},
        const std::atomic<bool>* cancel_flag = nullptr,
        double* out_read_ms = nullptr,
        double* out_decode_ms = nullptr);

    const std::string& campus() const override { return id_; }
    const std::string& map_revision() const override { return map_revision_; }
    const std::vector<MapSpawnPoint>& spawns() const { return spawns_; }
    std::vector<RoadLine> nearby_roads(double x, double z, double radius) const override;
    std::vector<RoadLine> road_overview() const;
    double road_elevation(double x, double z, Vec3 forward) override;
    MapFeatures features() const { return features_; }
    bool terrain_wind_shelter() const override { return features_.wind_shelter(); }
    RideStart default_start() const override;
    const MapSpawnPoint* find_spawn(const std::string& id) const;

    Vec3 course_ground(bool flyover, const Vec3& spawn) override;
    std::string course_surface_kind(bool flyover, const Vec3& pos) override;
    std::optional<double> flyover_at(double x, double z) override;
    std::optional<double> course_deck_at(double x, double z, Vec3 forward) const;
    double ride_elevation(double x, double z) override;
    std::string surface_kind_at(double x, double z, bool exploring, bool on_deck) override;
    std::optional<std::string> detail_at(double x, double z, const std::string& kind, bool deck) override;
    double rider_grade(const Vec3& pos, double heading) override;
    std::optional<double> terrain_mesh_height(double x, double z) override;
    bool in_bounds(double x, double z) override;
    bool water_hazard_at(double x, double z, std::optional<double> occupied_deck) override;
    bool cliff_hazard_at(double x, double z, double from_y, std::optional<double> occupied_deck) override;
    bool safe_to_ride(double x, double z, bool exploring, bool check_walls) override;
    bool deck_blocked(double x, double z, double surface_y) const override;
    bool rain_puddle_at(double x, double z, bool rain) override;
    bool is_camera_blocked(double x, double z, double margin, double y) const override;
    bool is_tree_blocked(double x, double z, double margin) const override;
    bool hits_trunk(const Vec3& from, const Vec3& to, double fx, double fz,
                    double rear, double front,
                    const TrunkEnvelope* env = nullptr) const override;
    std::optional<Vec2> obstacle_normal(
        const Vec3& from, const Vec3& to, double fx, double fz,
        double rear, double front, bool use_deck, bool flying,
        const TrunkEnvelope* env = nullptr) const override;
    std::optional<Vec2> section_normal(const Vec3& from,const Vec3& to,double ground,
                                       double radius,bool on_deck) const override;
    struct TreeCircle {
        double x = 0.0;
        double z = 0.0;
        double r = 0.31;
    };
    // Test helper / inspection hook for tilted/tapered trunk cross-section.
    std::optional<TreeCircle> tree_circle_at(double x, double z, double h, double search_r = 0.5) const;
    const std::vector<PuddleSite>& puddles() const { return puddles_; }
    std::size_t add_obstacle_footprint(double x, double z, double width, double depth, double yaw, double top_y);
    void clear_dynamic_obstacles();

    std::size_t file_bytes() const { return file_bytes_; }
    std::uint32_t crc32() const { return crc32_; }
    bool preview() const { return preview_; }
    const std::string& preview_name() const { return preview_name_; }
    double preview_rotation() const { return preview_rotation_; }
    std::array<double,4> map_bounds() const { return {min_x_,max_x_,min_z_,max_z_}; }
    bool matches_bounds(const float* b) const {
        return b[0]==float(min_x_) && b[1]==float(max_x_) && b[2]==float(min_z_) && b[3]==float(max_z_);
    }
    std::optional<MapSpawnPoint> road_recovery(Vec3 from);

    bool rival_paved(double x, double z, double margin) const { return is_paved(x,z,-margin); }
    bool outside_carriageway(double x,double z) const override { return !on_road(x,z,0,true,false); }
    bool sidewalk_at(double x,double z) const override;
    bool clear_of_roads(double x,double z,double margin) const {
        return margin>=0 && margin<=7.5 && !on_road(x,z,margin,true);
    }
private:
    std::optional<Vec2> indexed_normal(const Vec3&,const Vec3&,double,double,double,double,
                                       bool,bool,const TrunkEnvelope*,double) const;
    struct Box2D {
        double min_x = 0.0;
        double max_x = 0.0;
        double min_z = 0.0;
        double max_z = 0.0;
        double level = 0.0;
    };

    struct Point2D {
        double x = 0.0;
        double z = 0.0;
    };

    struct PolyRing {
        double x0 = 0.0;
        double x1 = 0.0;
        double z0 = 0.0;
        double z1 = 0.0;
        std::vector<Point2D> pts;
    };

    struct PavedTri {
        double ax = 0.0, az = 0.0;
        double bx = 0.0, bz = 0.0;
        double cx = 0.0, cz = 0.0;
    };

    struct RoadSegment {
        double x = 0.0;
        double z = 0.0;
        double dx = 0.0;
        double dz = 0.0;
        double ratio = 0.0;
        double half_width = 0.0;
        double half_width_sq = 0.0;
        std::string surface;
        double cliff_margin = 0;
        bool footpath = false;
        float sidewalk = 0;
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

    struct FlyoverDeckSeg {
        double ax = 0.0, az = 0.0;
        double bx = 0.0, bz = 0.0;
        double dx = 0.0, dz = 0.0;
        double ratio = 0.0;
        double half_width = 0.0;
        double y0 = 0.0, y1 = 0.0;
        double left_slope0 = 0.0, left_slope1 = 0.0;
        double right_slope0 = 0.0, right_slope1 = 0.0;
        double fx0 = 0.0, fz0 = 0.0;
        double fx1 = 0.0, fz1 = 0.0;
        std::uint8_t flags = 0; // bit0=is_start, bit1=is_end, bit2=fork_start
    };

    struct Footprint {
        double x = 0.0;
        double z = 0.0;
        double w = 0.0;
        double depth = 0.0;
        double yaw = 0.0;
        double low = -std::numeric_limits<double>::infinity();
        double height = std::numeric_limits<double>::infinity();
        double c = 1.0;
        double s = 0.0;
        int bridge_index = -1;
        bool round = false;
    };

    struct PolyLot {
        double x = 0.0;
        double z = 0.0;
        double w = 0.0;
        double depth = 0.0;
        double low = -std::numeric_limits<double>::infinity();
        double roof = std::numeric_limits<double>::infinity();
        std::vector<std::vector<Point2D>> rings;
    };

    struct TreeTrunk {
        double x = 0.0;
        double z = 0.0;
        double r = 0.31;
        double lean_x = 0.0;
        double lean_z = 0.0;
        double r_top = 0.31;
        double top_y = 1.5;

        TreeCircle circle_at(double h) const {
            const double t = top_y > 1e-6 ? clamp(h / top_y, 0.0, 1.0) : 0.0;
            return {x + lean_x * t, z + lean_z * t, r + (r_top - r) * t};
        }
    };

    struct UnderpassTunnel {
        double ax = 0.0, az = 0.0;
        double bx = 0.0, bz = 0.0;
        double dx = 1.0, dz = 0.0;
        double length = 0.0;
        double half = 0.0;
        double apron = 0.0;
        double ramp = 1.0;
        double drop = 0.0;
        double shoulder = 0.0;
        double wall = 0.0;
        double width = 0.0;
        double from = 0.0;
        double to = 0.0;

        double station(double px, double pz) const { return (px - ax) * dx + (pz - az) * dz; }
        double offset(double px, double pz) const { return (pz - az) * dx - (px - ax) * dz; }
        double grade(double d) const {
            const double t = clamp((std::min(d, length - d) - apron) / ramp, 0.0, 1.0);
            return -drop * t * t * (3.0 - 2.0 * t);
        }
        bool contains(double px, double pz, double margin = 0.0) const {
            const double d = station(px, pz);
            return d >= apron && d <= length - apron && std::abs(offset(px, pz)) <= width + margin;
        }
        std::optional<double> deck(double px, double pz) const {
            const double d = station(px, pz);
            if (d >= from && d <= to && std::abs(offset(px, pz)) <= width + wall + 1.0) {
                return kCityAsphalt;
            }
            return std::nullopt;
        }
    };

    bool preview_ = false;
    std::string preview_name_;
    double preview_rotation_ = 0;
    std::string id_;
    std::string map_revision_;
    FlyoverClearance clearance_;
    double map_collider_margin_ = 0.24;
    std::uint32_t terrain_interp_ = 0; // 0 = bilinear (HK), 1 = nw_se_diag (Bloomsbury/Yuehai)
    MapFeatures features_;
    std::size_t file_bytes_ = 0;
    std::uint32_t crc32_ = 0;

    std::vector<MapSpawnPoint> spawns_;

    double min_x_ = 0.0;
    double max_x_ = 0.0;
    double min_z_ = 0.0;
    double max_z_ = 0.0;
    double terrain_west_ = 0.0;
    double terrain_north_ = 0.0;
    int columns_ = 0;
    int rows_ = 0;
    double dx_ = 1.0;
    double dz_ = 1.0;
    double below_boundary_ = 0.0;
    std::vector<double> heights_;

    std::vector<RoadSegment> road_segments_;
    CellIndex road_grid_;

    std::vector<Box2D> water_;
    std::vector<PolyRing> water_polys_;
    std::vector<PolyRing> water_islands_;
    std::vector<PolyRing> grass_polys_;
    std::vector<PavedTri> paved_tris_;
    CellIndex paved_tri_grid_;

    std::vector<Box2D> cliffs_;
    std::vector<Bridge> bridges_;
    std::vector<FlyoverDeckSeg> deck_segs_;
    CellIndex deck_grid_;

    std::vector<Footprint> footprints_;
    std::size_t static_footprint_count_ = 0;
    CellIndex footprint_grid_;

    std::vector<PolyLot> poly_lots_;
    CellIndex poly_lot_grid_;

    std::vector<TreeTrunk> trees_;
    CellIndex tree_grid_;

    std::vector<PuddleSite> puddles_;
    std::vector<UnderpassTunnel> tunnels_;

    static constexpr double kRoadCell = 12.0;
    static std::int64_t pack_cell(int col, int row);
    static std::int64_t street_cell(double x, double z);
    static bool contains(const Box2D& box, double x, double z);
    static bool in_outline(double x, double z, const std::vector<Point2D>& ring);
    static bool near_ring_edge(double x, double z, double margin, const std::vector<Point2D>& ring);
    static bool point_in_tri(double x, double z, const PavedTri& tri);
    static bool close_to_block(double x, double z, double bx, double bz, double bw, double bd, double yaw, double c, double s, double padding);

    void load_fzwq_binary(
        std::istream& input,
        double& read_ms,
        const std::string& path,
        const std::atomic<bool>* cancel_flag);
    void build_indices(const std::atomic<bool>* cancel);
    CellIndex::Bounds road_cells(std::size_t idx) const;
    CellIndex::Bounds footprint_cells(std::size_t idx) const;
    CellIndex::Bounds poly_lot_cells(std::size_t idx) const;
    CellIndex::Bounds paved_tri_cells(std::size_t idx) const;
    CellIndex::Bounds deck_cells(std::size_t idx) const;
    CellIndex::Bounds tree_cells(std::size_t idx) const;

    double height_at_grid(int col, int row) const;
    double ride_elevation_inside(double x, double z) const;
    bool on_road(double x,double z,double extra,bool all_surfaces,bool include_footpaths=true) const;
    bool is_paved(double x, double z, double extra) const { return on_road(x,z,extra,false); }
    bool on_plaza(double x, double z) const;
    bool submerged(double x, double z) const;
    std::optional<double> sample_flyover_deck(double x, double z, const Vec3* forward = nullptr) const;
    bool tree_blocks(double x, double z) const;
    bool building_at(double x, double z, double margin, double y) const;
};

} // namespace forzero
