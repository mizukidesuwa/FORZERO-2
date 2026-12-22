#include "sim/control_state.hpp"

#include "core/math.hpp"
#include "sim/rider.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

double ramp_keyboard_steering(const SimParams& params, double axis, double held_ms) {
    const auto& ks = params.keyboard_steering;
    const double light = clamp(held_ms / ks.precision_ms, 0.0, 1.0) * ks.precision_steer;
    const double held = clamp((held_ms - ks.precision_ms) / (ks.full_steer_ms - ks.precision_ms), 0.0, 1.0);
    return axis * (light + (1.0 - ks.precision_steer) * held);
}

double steering_axis(const DriveInput& input) {
    if (input.has_steering && std::isfinite(input.steering)) {
        return clamp(input.steering, -1.0, 1.0);
    }
    return static_cast<double>(input.right ? 1 : 0) - static_cast<double>(input.left ? 1 : 0);
}

void update_brake_pressure(Rider& rider, const DriveInput& input, double dt, RideMode mode, const SimParams& params) {
    const auto& br = params.braking;
    if (!input.brake || (input.brake_press.has_value() && rider.brake_press != input.brake_press)) {
        rider.brake_held_from_motion = false;
        rider.stationary_brake = 0.0;
    }
    rider.brake_press = input.brake_press;
    rider.brake_deceleration = 0.0;
    const double pressure = input.brake ? clamp(input.brake_pressure.value_or(1.0), 0.0, 1.0) : 0.0;
    double rate = input.brake ? br.engage_rate : br.release_rate;
    if (mode != RideMode::Standard && input.brake && input.digital_brake && rider.speed > br.forward_stop_speed) {
        if (rider.brake < br.digital_light_end) rate = br.digital_light_rate;
        else if (rider.brake < br.digital_firm_end) rate = br.digital_firm_rate;
        else if (rider.brake < br.digital_threshold_end) rate = br.digital_threshold_rate;
    }
    rider.brake = mix(rider.brake, pressure, 1.0 - std::exp(-rate * dt));
    if (input.brake && rider.speed > br.forward_stop_speed && !rider.brake_held_from_motion) {
        rider.brake_held_from_motion = true;
        rider.brake = std::max(br.initial_bite * pressure, rider.brake);
    }
}

void apply_braking(Rider& rider, double deceleration, double dt, const SimParams& params) {
    const auto& br = params.braking;
    if (rider.brake_held_from_motion) {
        const double previous = rider.speed;
        rider.speed = std::max(0.0, previous - std::max(0.0, deceleration) * dt);
        if (rider.speed <= br.forward_stop_speed) rider.speed = 0.0;
        rider.brake_deceleration = std::max(0.0, (previous - rider.speed) / dt);
        return;
    }
    if (rider.speed > 0.0) rider.speed = 0.0;
    rider.stationary_brake += dt;
    if (rider.stationary_brake > br.reverse_hold_seconds) {
        rider.speed = std::max(-br.max_reverse_speed, rider.speed - rider.brake * br.reverse_acceleration * dt);
    }
}

} // namespace forzero
