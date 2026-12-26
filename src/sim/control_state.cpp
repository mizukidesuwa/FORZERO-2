#include "sim/control_state.hpp"

#include "core/math.hpp"
#include "sim/rider_motion.hpp"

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

void update_brake_pressure(RiderMotion& rider, const DriveInput& input, double dt, RideMode mode, const SimParams& params) {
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
    // Once reverse was requested from rest, keep the same press in reverse.
    // A fresh press while rolling backwards must brake instead.
    const bool reversing = rider.stationary_brake > br.reverse_hold_seconds;
    if (input.brake && !rider.brake_held_from_motion &&
        (input.gas || rider.speed > br.forward_stop_speed ||
         (!reversing && (rider.speed < 0.0 || std::abs(rider.lateral_speed) > br.forward_stop_speed)))) {
        rider.brake_held_from_motion = true;
        rider.brake = std::max(br.initial_bite * pressure, rider.brake);
    }
}

double integrate_rolling(double speed, double acceleration, double resistance, double dt) {
    // Friction opposes motion in either direction. At zero speed it can
    // balance an external force, but never start motion on its own.
    if (speed != 0.0) {
        const double net = acceleration - signum(speed) * resistance;
        const double next = speed + net * dt;
        if (next * speed > 0.0) return next;
        dt += speed / net;
    }
    return signum(acceleration) * std::max(0.0, std::abs(acceleration) - resistance) * dt;
}

void apply_braking(RiderMotion& rider, double acceleration, double resistance, double grass_brake,
                   bool can_reverse, double dt, const SimParams& params) {
    const auto& br = params.braking;
    const double previous = rider.speed;
    if (!rider.brake_held_from_motion && can_reverse) {
        rider.stationary_brake += dt;
        if (rider.stationary_brake > br.reverse_hold_seconds) {
            // Only the powered reverse request is speed-limited. Gravity can
            // carry the bike faster and a new press then brakes the roll.
            const double reverse = rider.brake * br.reverse_acceleration;
            const double push = std::min(reverse, std::max(0.0, (previous + br.max_reverse_speed) / dt));
            rider.speed = std::min(0.0, previous + (acceleration - push) * dt);
            return;
        }
    }
    rider.speed = integrate_rolling(previous, acceleration, resistance, dt);
    if (grass_brake > 0.0 && previous > 0.0)
        rider.speed = std::min(rider.speed, previous - grass_brake * dt);
    if (std::abs(rider.speed) <= br.forward_stop_speed && std::abs(acceleration) <= resistance)
        rider.speed = 0.0;
    rider.brake_deceleration = std::max(0.0, (std::abs(previous) - std::abs(rider.speed)) / dt);
}

} // namespace forzero
