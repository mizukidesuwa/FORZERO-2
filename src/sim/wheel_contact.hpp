#pragma once

#include "sim/params.hpp"
#include "sim/terrain_contact.hpp"
#include "sim/road_query.hpp"

namespace forzero {

struct RiderMotion;

double wheel_contact(
    RiderMotion& rider,
    RoadQuery& query,
    const TerrainContact* contact,
    bool exploring,
    bool wet,
    double dt,
    const SimParams& params);

} // namespace forzero
