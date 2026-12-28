#pragma once

#include "core/math.hpp"
#include <optional>
#include <string>
#include <vector>

namespace forzero {

// Spatial data for one moving body. No course identity or asset provider.
class RoadQuery {
public:
    virtual ~RoadQuery() = default;
    virtual std::optional<double> flyover_at(double x, double z) = 0;
    virtual double ride_elevation(double x, double z) = 0;
    // Ground by default. Maps with a level crossing over a tunnel can
    // distinguish the layers using the lane direction.
    virtual double road_elevation(double x, double z, Vec3) { return ride_elevation(x, z); }
    struct RoadLine { double x, z, end_x, end_z; };
    virtual std::vector<RoadLine> nearby_roads(double, double, double) const { return {}; }
    virtual bool terrain_wind_shelter() const { return false; }
    virtual std::string surface_kind_at(double x, double z, bool exploring, bool on_deck) = 0;
    virtual std::optional<std::string> detail_at(double x, double z, const std::string& kind, bool deck) = 0;
    virtual double rider_grade(const Vec3& pos, double heading) = 0;
    // Positive when the ground rises to the rider's right.
    virtual double cross_grade(const Vec3& pos, double heading) {
        return rider_grade(pos, heading + kTau * 0.25);
    }
    virtual std::optional<double> terrain_mesh_height(double x, double z) = 0;
    virtual bool in_bounds(double x, double z) = 0;
    virtual bool water_hazard_at(double x, double z, std::optional<double> occupied_deck) = 0;
    virtual bool cliff_hazard_at(double x, double z, double from_y, std::optional<double> occupied_deck) = 0;
    virtual bool safe_to_ride(double x, double z, bool exploring, bool check_walls) = 0;
    // Only obstacles on the occupied upper surface. Lower traffic and
    // terrain are handled independently. Providers without deck solids opt out.
    virtual bool deck_blocked(double, double, double) const { return false; }
    virtual bool rain_puddle_at(double x, double z, bool rain) {
        (void)x; (void)z; (void)rain;
        return false;
    }
    virtual bool is_camera_blocked(double x, double z, double margin, double y) const {
        (void)x; (void)z; (void)margin; (void)y;
        return false;
    }
    virtual bool is_tree_blocked(double x, double z, double margin) const {
        (void)x; (void)z; (void)margin;
        return false;
    }
    // Height-sliced vehicle envelope for tilted/tapered tree trunk collision.
    struct TrunkEnvelope {
        double wheel_y = 0.35;
        double wheel_half_w = 0.0;
        double body_y = 1.05;
        double body_rear = 0.0;
        double body_front = 0.0;
        double body_half_w = 0.0;
        bool two_slice = false;
    };
    // Ground projection from the rear to the front edge of the tyres.
    virtual bool hits_trunk(const Vec3&, const Vec3&, double, double, double, double,
                            const TrunkEnvelope* = nullptr) const {
        return false;
    }
    // Exact outward unit normal (pointing from obstacle toward approaching rider `from`)
    // when the step from `from` to `to` collides with an indexed PolyLot, Footprint, or
    // TreeTrunk. Returns std::nullopt when no analytical obstacle normal applies.
    virtual std::optional<Vec2> obstacle_normal(
        const Vec3&, const Vec3&, double, double, double, double, bool, bool,
        const TrunkEnvelope* = nullptr) const {
        return std::nullopt;
    }
    // Optional height-aware solids. Both section centres are in world space.
    // The ground reference is used for tapered trunks, not the body height.
    virtual std::optional<Vec2> section_normal(const Vec3&,const Vec3&,double /*ground*/,
                                               double /*radius*/,bool /*on_deck*/) const {
        return std::nullopt;
    }
};

} // namespace forzero
