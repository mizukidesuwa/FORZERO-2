#pragma once

#include "render/camera.hpp"

#include <cmath>

namespace forzero {

// FORZERO-6 rider-view.js rideTransform. Body, tyre spray and skid marks
// use the same pose, including deliberate pitch and roll while airborne.
inline Mat4 ride_transform(const Rider& rider, bool is_trail) {
    const double pitch = rider.has_terrain_contact ? rider.terrain_contact.pitch : 0.0;
    const double lift = rider.front_lift - rider.rear_lift;
    const double pedal = (!is_trail && rider.speed > 3.0) ? (rider.stand * std::sin(rider.pedal_phase) * 0.048) : 0.0;
    const double roll = rider.edge_roll + rider.chair_roll;
    const double heave = std::abs(lift) * 0.53 + std::abs(roll) * 0.24;
    const Vec3 pos = {rider.position.x, rider.position.y + 0.004 + heave, rider.position.z};
    return mat4_placement(pos, rider.lean + roll + pedal, -rider.heading - rider.air_yaw, pitch + lift + rider.air_pitch);
}

} // namespace forzero
