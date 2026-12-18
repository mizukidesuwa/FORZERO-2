#pragma once

#include "sim/input.hpp"
#include "sim/params.hpp"

namespace forzero {

struct Rider;

double ramp_keyboard_steering(const SimParams& params, double axis, double held_ms);
double steering_axis(const DriveInput& input);
void update_brake_pressure(Rider& rider, const DriveInput& input, double dt, RideMode mode, const SimParams& params);
void apply_braking(Rider& rider, double deceleration, double dt, const SimParams& params);

} // namespace forzero
