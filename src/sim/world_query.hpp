#pragma once

#include "core/math.hpp"
#include "sim/road_query.hpp"

#include <string>

namespace forzero {

// The map supplies a road-relative start. Test roads default to their origin.
struct RideStart {
    Vec3 spawn{0, kRoadY, 0};
    double heading{};
    double speed{};
    bool flyover{};
};

class WorldQuery : public RoadQuery {
public:
    virtual ~WorldQuery() = default;

    virtual const std::string& campus() const = 0;
    virtual const std::string& map_revision() const = 0;

    virtual RideStart default_start() const { return {}; }
    virtual Vec3 course_ground(bool flyover, const Vec3& spawn) = 0;
    virtual std::string course_surface_kind(bool flyover, const Vec3& pos) = 0;
    // True only if the map can exclude a carriageway, including side
    // streets and unpaved crossings. Walking paths do not count as roads.
    virtual bool outside_carriageway(double, double) const { return false; }
    virtual bool sidewalk_at(double, double) const { return false; }
};

struct PuddleSite {
    double x = 0.0;
    double z = 0.0;
    double r2 = 0.0;
};

} // namespace forzero
