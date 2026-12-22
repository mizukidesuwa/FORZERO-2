#pragma once

#include "sim/params.hpp"
#include "sim/terrain_contact.hpp"
#include "sim/world_query.hpp"

namespace forzero {

struct Rider;

double wheel_contact(
    Rider& rider,
    WorldQuery& query,
    const TerrainContact* contact,
    bool exploring,
    bool wet,
    double dt,
    const SimParams& params);

} // namespace forzero
