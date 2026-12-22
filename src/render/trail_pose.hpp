#pragma once

#include "render/camera.hpp"
#include <algorithm>
#include <cmath>

namespace forzero {

// FORZERO-6 riderContacts.trail.sole. Rotate about the line through the two footrests.
inline Mat4 trail_support_pitch(double pitch) {
    return mat4_multiply(mat4_placement({-.183, .412, .158}, 0, 0, pitch),
                         mat4_placement({.183, -.412, -.158}));
}

// ride-feedback.js loadResponse. This is visual feedback only, never a force on the vehicle.
inline double trail_load_response(const Rider& rider, const SimParams& params) {
    const auto& p = params.rider_pitch;
    if (!rider.has_front_load || !rider.has_terrain_contact)
        return clamp(rider.brake_deceleration / p.full_decel, 0., 1.);
    const auto& contact = rider.terrain_contact;
    if (rider.speed <= 0 || rider.crash_time || !contact.front || !contact.rear) return 0.;
    const auto& car = params.trail_chassis;
    const auto& axles = params.axles_for(VehicleId::Trail);
    const double shift = rider.front_load - car.front - car.cog * std::tan(contact.pitch) / (axles[1] - axles[0]);
    const double dive = clamp((shift - p.dead_band) / (p.full_dive - p.dead_band), 0., 1.);
    const double drive = clamp((-shift - p.dead_band) / (p.full_drive - p.dead_band), 0., 1.);
    return (dive - p.drive_limit * drive) * std::min(1., rider.speed / p.moving);
}

inline double trail_brake_pitch(const Rider& rider, const SimParams& params, double prior, double dt) {
    if (rider.vehicle != VehicleId::Trail) return 0;
    const auto& p = params.rider_pitch;
    const double stroke = rider.has_suspension ? rider.suspension.front.travel - rider.suspension.rear.travel : 0.;
    const double response = clamp(trail_load_response(rider, params) + stroke * 3., -.78, 1.);
    return mix(prior, response * p.maximum, 1. - std::exp(-p.rate * dt));
}

} // namespace forzero
