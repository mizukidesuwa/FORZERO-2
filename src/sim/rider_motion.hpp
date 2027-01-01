#pragma once

#include "core/math.hpp"
#include "sim/dynamics.hpp"
#include "sim/input.hpp"
#include "sim/params.hpp"
#include "sim/terrain_contact.hpp"
#include "sim/road_query.hpp"
#include <functional>

#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace forzero {

struct RiderMotion {
    VehicleId vehicle = VehicleId::Bike;
    BikeTuning bike;
    Vec3 position;
    double heading = 0.0;
    double speed = 0.0;
    double lateral_speed = 0.0;
    double lateral_force = 0.0;
    double steering = 0.0;
    double travel = 0.0;
    bool paved = true;
    double energy = 1.0;
    bool sprinting = false;
    bool sprint_locked = false;
    double throttle = 0.0;
    double brake = 0.0;
    bool brake_held_from_motion = false;
    std::optional<int> brake_press;
    double brake_deceleration = 0.0;
    double stationary_brake = 0.0;
    double yaw_rate = 0.0;
    double lean = 0.0;
    double slip = 0.0;
    double grip_load = 0.0;
    double dynamic_load = 0.0;
    double front_load = 0.0;
    bool has_front_load = false;

    double front_grip = 0.0;
    double rear_grip = 0.0;
    double front_slip = 0.0;
    double rear_slip = 0.0;
    double front_slip_angle = 0.0;
    double rear_slip_angle = 0.0;
    double slide_angle = 0.0;
    double brake_lock = 0.0;
    double accel = 0.0;
    double pivot_time = 0.0;
    double foot_step = 0.0;
    double front_lift = 0.0;
    double rear_lift = 0.0;
    double fall_side = 0.0;
    double fall_roll = 0.0;
    double crash_time = 0.0;
    double airtime = 0.0;
    double air_pitch = 0.0;
    double air_yaw = 0.0;
    bool held_gas = false;
    bool held_brake = false;
    double held_turn = 0.0;
    double lift_velocity = 0.0;

    std::string surface_kind = "paved";
    std::string last_road_surface = "paved";
    std::optional<std::string> hazard;
    bool drafting = false;
    double offroad_time = 0.0;
    double offroad_dist = 0.0;
    double paved_stable_time = 0.0;
    bool in_puddle = false;
    double puddle_depth = 0.0;
    double landing_recovery = 0.0;
    double power_slip = 0.0;
    double boost_bonus = 0.0;
    bool boost_locked = false;

    // Powered vehicle & gearbox state (used by trail motorcycle)
    int gear = 0;
    double shift = 0.0;
    double rpm = 1300.0;
    std::string skill; // "", "downshift", or "rocket"
    bool skill_held = false;
    double skill_force = 1.0;
    double skill_limit = 1.0;
    double skill_yaw = 1.0;
    double regen_drag = 0.0;
    std::string traction_part;
    bool has_traction_part = false;
    double rocket_time = 0.0;

    // Posture
    std::string posture = "seated";
    double tuck = 0.0;
    double stand = 0.0;
    double cadence = 0.0;
    double pedal_phase = 0.0;

    // Wheel contact
    bool has_wheel_materials = false;
    std::vector<std::optional<std::string>> wheel_materials;
    double front_material_grip = 1.0;
    double rear_material_grip = 1.0;
    double contact_rolling = 1.0;
    double split_grip = 0.0;
    double roughness = 0.0;
    double edge_roll = 0.0;

    // Suspension & terrain contact
    bool has_suspension = false;
    SuspensionState suspension;
    bool has_terrain_contact = false;
    TerrainContact terrain_contact;

    // Misc state
    double wind_exposure = 1.0;
    bool downwind_descent = false;
    double wall_until = -std::numeric_limits<double>::infinity();
    std::optional<Vec3> drop_origin;
    std::optional<Vec3> recovery_origin;
    double previous_rise = 0.0;
    double contact_impulse = 0.0;
    double landing_impulse = 0.0;
    double traffic_radius() const { return vehicle == VehicleId::Trail ? .52 : .46; }
};

// Two coarse cross sections above the tyre contact. Offsets are in world
// axes, relative to the chassis origin. Skins and animation never set them.
struct RiderSection { Vec3 offset; double radius; };
inline std::array<RiderSection,2> rider_sections(VehicleId vehicle,double heading,double lean,
                                                  double stand,double tuck,double pitch=0) {
    const bool trail=vehicle==VehicleId::Trail;
    const double c=std::cos(heading),s=std::sin(heading),bank=std::sin(lean),up=std::cos(lean);
    const double cp=std::cos(pitch),sp=std::sin(pitch);
    auto section=[&](double height,double reach,double radius) {
        const double along=reach*cp-height*sp, vertical=height*cp+reach*sp;
        return RiderSection{{c*along-s*bank*vertical,up*vertical,s*along+c*bank*vertical},radius};
    };
    return {section(trail?.95:.91,.25,trail?.21:.18),
            section((trail?1.49:1.43)+.10*stand-.21*tuck,.16+.14*tuck,trail?.20:.18)};
}
inline auto rider_sections(const RiderMotion& r) {
    return rider_sections(r.vehicle,r.heading+r.air_yaw,r.lean,r.stand,r.tuck,
                          (r.has_terrain_contact?r.terrain_contact.pitch:0)+r.air_pitch+r.front_lift-r.rear_lift);
}

struct DraftEffect {
    double limit = 1, drag = 1, thrust = 0;
};

// The game holds contact state. These callbacks borrow it for one fixed
// step, at the same points where tyre forces and motion need the results.
struct MotionContacts {
    using PathTest = std::function<bool(double, double)>;
    struct Correction {
        Vec2 position;
        bool constrained = false;
    };
    virtual ~MotionContacts() = default;
    virtual DraftEffect draft(bool eligible) = 0;
    // Optional extra ground resistance (m/s²). The adapter owns any history.
    // Called once per supported step with available drive acceleration.
    virtual double rolling_resistance(double /*drive*/) { return 0; }
    virtual bool consume_drive_block() = 0;
    virtual Vec2 displacement(Vec2 delta, bool grounded) = 0;
    virtual void blocked() = 0;
    virtual bool enabled() const = 0;
    virtual Correction resolve(Vec2 target, const PathTest& clear) = 0;
    virtual bool consume_landing() = 0;
};

void update_bicycle_posture(RiderMotion& rider, const DriveInput& input, double grade, double dt, const SimParams& params);
void update_vehicle_skill(RiderMotion& rider, const DriveInput& input, double dt, bool grounded, const SimParams& params);

Vec3 integrate_rider(
    RiderMotion& rider,
    const DriveInput& input_in,
    double dt,
    bool exploring,
    double clock_sec,
    double now_ms,
    const WeatherParams& weather,
    RideMode ride_mode,
    bool collision,
    RoadQuery& query,
    const SimParams& params,
    MotionContacts* contacts = nullptr);

} // namespace forzero
