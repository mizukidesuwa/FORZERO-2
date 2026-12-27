#pragma once

#include "sim/rider.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace forzero {

struct RideAudioTargets {
    double wind_gain = 0.0;
    double wind_frequency = 0.0;
    double surface_gain = 0.0;
    double surface_frequency = 0.0;
    double grain_rate = 0.0;
    double grain_depth = 0.0;
    double slip_gain = 0.0;
    double paved_slip_gain = 0.0;
    double slip_frequency = 0.0;
    double edge_impulse = 0.0, landing_impulse = 0.0;
    // Original synthesis controls retained for the cross-generation reference probe.
    double thump = 0.0;
    double thump_frequency = 0.0;
    double landing_noise = 0.0;
    double motor_gain = 0.0;
    double motor_frequency = 0.0;
    double rolling_rate = 1, road_gain = 0, gravel_gain = 0, grass_gain = 0;
    double chain_gain = 0, chain_rate = 1;
    double revs = 0, load = 0;
    double braking = 0, spray = 0, closing = 0;
    int gear=0, impacts=0;
    bool motorcycle=false, shifting=false;
    bool running = false;
    double freewheel_rate = 0.0;
};

// FORZERO-6 src/ride/ride-feedback.js (rideAudioTargets) and src/ui/audio.js
// (updateRideAudio). Constants from rideFeedback and motorAudio.trail in
// src/data/ride-controls.js. See ride_audio in CTest for the frozen target samples.
inline RideAudioTargets ride_audio_targets(const Rider& rider) {
    struct Tone { double gain, frequency, frequency_at_speed; };
    static constexpr Tone paved{.035, 365, 10};
    static constexpr Tone gravel{.085, 500, 35};
    static constexpr Tone grass{.053, 225, 0};
    const auto& contact = rider.terrain_contact;
    const auto tone = [&](bool touching, const std::optional<std::string>& surface) -> const Tone* {
        if (rider.has_terrain_contact && !touching) return nullptr;
        const std::string_view material = rider.has_terrain_contact && surface ? *surface : rider.surface_kind;
        if (material == "gravel") return &gravel;
        if (material == "grass" || (material.empty() && !rider.paved)) return &grass;
        return &paved;
    };
    const Tone* front = tone(contact.front, contact.front_surface);
    const Tone* rear = tone(contact.rear, contact.rear_surface);
    // An unloaded wheel shares the other wheel's pitch but contributes no gain.
    const auto& fallback = front ? *front : rear ? *rear : paved;
    const auto& first = front ? *front : fallback;
    const auto& second = rear ? *rear : fallback;
    const double speed = std::abs(rider.speed);
    const double speed_scale = clamp((speed - 1.2) / 12, 0, 1);
    const double wheel_noise = front || rear ? speed_scale : 0;
    const double pavement = ((front == &paved) + (rear == &paved)) / 2.0;
    const double grit = ((front == &gravel) + (rear == &gravel)) / 2.0;

    RideAudioTargets targets;
    const double roll = std::sqrt(clamp((speed - .12) / 12, 0, 1)) * (1 + .25 * rider.roughness);
    targets.rolling_rate = clamp(.49 + speed * .046, .49, 1.36);
    targets.road_gain = roll * pavement * .030;
    targets.gravel_gain = roll * grit * .065;
    targets.grass_gain = roll * ((front == &grass) + (rear == &grass)) * .025;
    targets.impacts=rider.traffic.impacts+rider.rival_impacts;
    targets.closing=clamp(rider.traffic.constraint.approach/11,.28,1.);
    targets.braking=clamp(rider.brake,0,1)*clamp(speed/5,0,1)*(front||rear)*(1.-.75*clamp(rider.brake_lock,0,1));
    targets.spray=wheel_noise*clamp(rider.puddle_depth*10.,0.,1.);
    targets.motorcycle=rider.vehicle==VehicleId::Trail;
    if (rider.vehicle == VehicleId::Bike && rider.bike.drive_enabled) {
        targets.chain_gain = .011 * clamp(rider.cadence / 55, 0, 1) * clamp(rider.throttle, 0, 1);
        targets.chain_rate = clamp(.48 + rider.cadence / 180, .48, 1.28);
    } else if (rider.vehicle == VehicleId::Trail && rider.rpm > 0 && rider.bike.drive_enabled) {
        targets.gear=rider.gear;
        targets.shifting=rider.shift>0;
        targets.running = true;
        targets.revs = clamp((rider.rpm - TrailDrive::idle_rpm) /
                             (TrailDrive::redline_rpm - TrailDrive::idle_rpm), 0, 1);
        targets.load = clamp(rider.throttle, 0, 1) * (rider.shift > 0 ? .28 : 1);
    }
    const double wake = rider.draft_charge;
    targets.wind_gain = std::pow(std::min(speed / 17.5, 1.15), 1.6) * .11 * (1 + wake * .34);
    targets.wind_frequency = (260 + std::min(speed, 20.0) * 68) * (1 - wake * .38);
    targets.surface_gain = wheel_noise * (1 + rider.roughness * .36) *
                           ((front ? front->gain : 0) + (rear ? rear->gain : 0)) / 2;
    targets.surface_frequency = (first.frequency + second.frequency +
                                 speed * (first.frequency_at_speed + second.frequency_at_speed)) / 2;
    targets.grain_rate = 12 + speed * 3;
    targets.grain_depth = wheel_noise * grit * gravel.gain * .45;

    const double slip = clamp(rider.slip, 0, 1);
    const double load = std::max(rider.grip_load, rider.dynamic_load);
    const double warning = ramp_range(load, .72, .88);
    const double skid = std::max(slip, ramp_range(load, .90, 1));
    targets.slip_gain = wheel_noise * std::max(warning * .034, skid * .095);
    targets.paved_slip_gain = targets.slip_gain * pavement;
    targets.slip_frequency = mix(305, 760 + slip * 600, skid);

    const double landing = clamp(rider.landing_impulse, 0, 1);
    const double edge = std::max(0.0, rider.contact_impulse - landing);
    targets.edge_impulse = edge;
    targets.landing_impulse = landing;
    targets.thump = landing * .15 + edge * .043;
    targets.thump_frequency = landing ? mix(92, 61, landing) : 104;
    targets.landing_noise = landing * landing * .12;

    if (rider.vehicle == VehicleId::Trail) {
        targets.motor_frequency = 33 + (rider.rpm ? rider.rpm / 86 : speed * 4.2) +
                                  std::max(0.0, rider.skill_force - 1) * 18 + slip * 32;
        targets.motor_gain = .049 * std::max({speed_scale * .35, rider.throttle,
                                               rider.regen_drag ? speed_scale : 0.0});
    } else if (rider.vehicle == VehicleId::Bike && rider.speed > 2.8 &&
               rider.throttle < .08 && rider.brake < .1) {
        targets.freewheel_rate = std::min(16.0, 4 + speed * .72);
    }
    return targets;
}

} // namespace forzero
