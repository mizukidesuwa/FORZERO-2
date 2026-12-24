#pragma once

#include "sim/input.hpp"
#include "sim/params.hpp"

namespace forzero {

struct Rider;

double ramp_keyboard_steering(const SimParams& params, double axis, double held_ms);
double steering_axis(const DriveInput& input);
void update_brake_pressure(Rider& rider, const DriveInput& input, double dt, RideMode mode, const SimParams& params);
double integrate_rolling(double speed, double acceleration, double resistance, double dt);
void apply_braking(Rider& rider, double acceleration, double resistance, double grass_brake,
                   bool can_reverse, double dt, const SimParams& params);

} // namespace forzero
