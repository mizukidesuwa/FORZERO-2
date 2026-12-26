#pragma once

#include "sim/params.hpp"
#include "sim/terrain_contact.hpp"

#include <string>

namespace forzero {

struct RiderMotion;

struct AxleState {
    double travel = 0.0;
    double rate = 0.0;
    double contact = 1.0;
    double brake_use = 0.0;
};

struct SuspensionState {
    AxleState front;
    AxleState rear;
};

struct WheelDynamicsStep {
    double yaw = 0.0;
    double requested_yaw = 0.0; // before grip limiting and reversing
    double cross_accel = 0.0;   // downhill acceleration left after lateral grip
    double slope_load = 0.0;    // gravity opposed by the tyres, positive uphill
    double steer = 0.0;
    double dt = 0.0;
    double velocity = 0.0;
    bool grounded = true;
    RideMode ride_mode = RideMode::Standard;
    double front = 0.0;
    double rear = 0.0;
    double previous_speed = 0.0;
    double asymmetry = 0.0;
    bool brake = false;
    bool gas = false;
    bool drive_blocked = false;
    double loose = 0.0; // 0 on dry pavement, 1 on loose or fully flooded ground
    double grass = 0.0;
    bool gravity = false;
    double wheel_load = 1.0;
    bool boosting = false;
};

// A manual request is accepted once per shift, before the next fixed step.
bool shift_trail(RiderMotion& rider, int direction, const SimParams& params);
double trail_gear_speed(const BikeTuning& bike, int gear, const SimParams& params);
double transmission(RiderMotion& rider, double dt, const SimParams& params);
void begin_flight(RiderMotion& rider, bool gas, bool brake, double steer);
void recover_impact(RiderMotion& rider, double retained, const SimParams& params);
void clear_motion(RiderMotion& rider, const SimParams& params);
SuspensionState& update_suspension(RiderMotion& rider, double dt, const std::string& spring_type, const TerrainContact* contact, const SimParams& params);
double axle_braking(
    const RiderMotion& rider,
    SuspensionState& state,
    RideMode mode,
    double front_demand,
    double rear_demand,
    double front_grip,
    double rear_grip,
    bool front_loaded,
    bool rear_loaded,
    const SimParams& params);
void wheel_dynamics(RiderMotion& rider, const WheelDynamicsStep& s, const SimParams& params);
void settle_flight(RiderMotion& rider, double stability, double impact, const SimParams& params,
                   const TerrainContact& landing, RideMode mode);

} // namespace forzero
