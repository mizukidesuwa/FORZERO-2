#pragma once

#include "core/math.hpp"

#include <array>
#include <optional>
#include <string>
#include <unordered_map>

namespace forzero {

enum class RideMode { Standard, Advanced, Pro };

inline RideMode parse_ride_mode(const std::string& s) {
    if (s == "advanced") return RideMode::Advanced;
    if (s == "pro") return RideMode::Pro;
    return RideMode::Standard;
}

inline std::string ride_mode_name(RideMode m) {
    switch (m) {
        case RideMode::Advanced: return "advanced";
        case RideMode::Pro: return "pro";
        default: return "standard";
    }
}

struct ClockParams {
    double physics_step = 1.0 / 120.0;
    double step_ms = 1000.0 / 120.0;
    int countdown_ticks = 360;
};

struct CourseParams {
    std::string id;
    std::string name;
    std::string campus;
    std::string map_revision;
    Vec3 spawn;
    double heading = 0.0;
    double length = 0.0;
    double start_distance = 0.0;
    bool flyover = false;
};

enum class VehicleId { Bike, Trail };

inline VehicleId parse_vehicle_id(const std::string& s) {
    if (s == "trail") return VehicleId::Trail;
    return VehicleId::Bike;
}

inline std::string vehicle_id_name(VehicleId v) {
    return (v == VehicleId::Trail) ? "trail" : "bike";
}

inline const char* vehicle_display_name(VehicleId v) {
    return (v == VehicleId::Trail) ? "TRAIL MOTO" : "BICYCLE";
}

struct SkillTuning {
    double mid_force = 1.0;
    double drain = 1.0;
    double recovery = 1.0;
    double slip_scale = 1.0;
};

// v8 uses the same tyre for both contacts unless a separate rear is fitted.
struct TyreGrip {
    double road_grip = 0.0;
    double high_road_grip_scale = 1.0;
    double grass_grip = 0.0;
    double gravel_grip = 0.0;
    double wet_mitigate = 0.0;
    double rain_grip = 0.0;
    double puddle_mitigate = 0.0;
    bool magic_grip = false;
};

inline constexpr double kWheelTeethRatio = 2.14;
inline double gear_ratio_scale(const std::string& gears) {
    return gears == "short" ? 0.88 : (gears == "long" ? 1.12 : 1.0);
}

struct AxleBrake {
    double power = 0.0;
    double wet_mitigate = 0.0;
};

struct IndependentBrakes {
    AxleBrake front;
    AxleBrake rear;
};

// Baked once on install. The simulation never looks up assembly components.
struct TrailDrive {
    static constexpr double idle_rpm=1300., redline_rpm=9500.;
    std::array<double,5> reduction{1,1,1,1,1};
    int manual_start=0;
    double low_torque=1, high_torque=1;
    bool custom_ratios=false;
    enum Spring { Paired, Stock, Soft, Stiff } rear_spring=Paired;
    struct Response { double frequency=1, damping=1; };
    std::array<Response,2> suspension{};
};

struct BikeTuning : TyreGrip {
    std::string tyres;
    std::string gears;
    std::string brakes;
    std::string frame;
    std::string sprint;
    std::string suspension_part = "stock";
    std::string traction_part = "stock";
    double tyre_road_scale = 1.0;
    double road_speed = 0.0;
    double uphill_loss_scale = 0.0;
    double sprint_speed = 0.0;
    double grass_speed = 0.0;
    double gravel_speed = 0.0;
    double force = 0.0;
    double high_force = 0.0;
    double corner_pace = 0.0;
    double rolling = 0.0;
    double grass_rolling = 0.0;
    double gravel_rolling = 0.0;
    double grass_slowdown = 0.0;
    double gravel_force = 5.05;
    double gravel_slowdown = 1.55;
    double gravel_brake = 0.92;
    double brake_power = 0.0;
    double brake_turn_loss = 0.0;
    double steer_scale = 0.0;
    double high_steer_scale = 0.0;
    double sprint_force = 0.0;
    double sprint_drain = 0.0;
    double sprint_recover = 0.0;
    double wet_brake_mitigate = 0.0;
    double gravel_ratio = 0.0;
    double landing_stability = 0.0;
    double offroad_recovery_scale = 0.0;
    SkillTuning skill_tuning;
    bool illegal = false;
    bool rocket_boost = false;
    bool magic_gravity = false;
    bool magic_energy = false;
    bool side_wind = false;
    std::optional<TyreGrip> rear_tyre;
    double front_brake_share = 0.0;
    double drive_ratio = 0.0;
    std::optional<IndependentBrakes> independent_brakes;
    TrailDrive trail{};
    bool drive_enabled = true;
    bool sprint_enabled = true;

    bool uses_axle_brakes() const {
        return independent_brakes.has_value() || front_brake_share > 0.0;
    }

    bool has_brakes() const {
        return !independent_brakes || independent_brakes->front.power > 0 || independent_brakes->rear.power > 0;
    }

    const TyreGrip& rear_grip_profile() const {
        if (rear_tyre) return *rear_tyre;
        return *this;
    }
};

struct VehicleHandling {
    double speed_norm = 0.0;
    double steer_rate_low = 0.0;
    double steer_rate_high = 0.0;
    double center_rate_low = 0.0;
    double center_rate_high = 0.0;
    double yaw_low = 0.0;
    double yaw_high = 0.0;
    double yaw_gain = 0.0;
    double lean_gain = 0.0;
    double max_lean = 0.0;
    double lean_gravity = 0.0;
    double brake_base = 0.0;
    double wind_gust_scale = 0.0;
    double flip_yaw_scale = 0.0;
    double flip_lean_scale = 0.0;
};

struct CorneringPhysics {
    double flip_lean_floor = 0.0;
    double flip_lean_full = 0.0;
    double saturation_start = 0.0;
    double saturation_span = 0.0;
    double saturation_cap_gain = 0.0;
    double understeer_start = 0.0;
    double understeer_slope = 0.0;
    double understeer_floor = 0.0;
    double over_limit_scrub = 0.0;
    double chair_over_limit_scrub = 0.0;
    double trail_brake_min = 0.0;
    double trail_brake_peak = 0.0;
    double trail_brake_max = 0.0;
    double trail_lean_fade = 0.0;
    double trail_turn_in_bonus = 0.0;
    double high_lean_brake_start = 0.0;
    double high_lean_brake_penalty = 0.0;
    double high_lean_brake_slip = 0.0;
    double pedal_pulse_amp = 0.0;
    double wet_combined_start = 0.0;
    double wet_combined_grip_loss = 0.0;
    double wet_combined_slip_gain = 0.0;
    double landing_stability_cap = 0.0;
};

struct BrakingControls {
    double engage_rate = 0.0;
    double digital_light_rate = 0.0;
    double digital_firm_rate = 0.0;
    double digital_threshold_rate = 0.0;
    double digital_light_end = 0.0;
    double digital_firm_end = 0.0;
    double digital_threshold_end = 0.0;
    double release_rate = 0.0;
    double initial_bite = 0.0;
    double forward_stop_speed = 0.0;
    double reverse_hold_seconds = 0.0;
    double max_reverse_speed = 0.0;
    double reverse_acceleration = 0.0;
};

struct WallSlidePhysics {
    double dead_stop_impact = 0.0;
    double frontal_threshold = 0.0;
    double scrape_drag = 0.0;
    double frontal_min_scale = 0.0;
    double frontal_max_scale = 0.0;
    double impact_cooldown_ms = 0.0;
};

struct KeyboardSteering {
    double precision_ms = 0.0;
    double precision_steer = 0.0;
    double full_steer_ms = 0.0;
};

struct TouchStick {
    double dead_zone, horizontal, vertical;
};

struct TouchButtons {
    double full_ms, reverse_ms, reverse_window_ms, drift_px, transition_ratio;
    double switch_inset, release_margin;
};

struct RiderPitchParams {
    double rate, maximum, full_decel;
    double dead_band, full_dive, full_drive, drive_limit, moving;
};

struct GamepadControls {
    double dead_zone = 0.0;
    double trigger_threshold = 0.0;
};

struct TerrainImpactFeedback {
    double decay_rate = 0.0;
    double edge_impulse = 0.0;
    double minimum_speed = 0.0;
};

struct ChassisParams {
    double mass = 0.0;
    double front = 0.0;
    double cog = 0.0;
    double pivot = 0.0;
    double response = 0.0;
    double slide = 0.0;
    double wheelie = 0.0;
    double stop = 0.0;
};

struct SuspensionParams {
    double travel = 0.0;
    double omega = 0.0;
    double damping = 0.0;
    double brake_bias = 0.0;
};

struct RideAssistParams {
    double air_return = 0.0;
    double brake_lock = 0.0;
    double slip_rate = 0.0;
    double yaw_gain = 0.0;
    double self_align = 0.0;
    double damping = 0.0;
    double loose = 0.0;
    double power_slide = 0.0;
    double tip_angle = 0.0;
    double grip_blend = 0.0;
};

struct AxleRules {
    double manual_brake_ratio = 0.0;
    double balance_limit = 0.0;
    double load_sensitivity = 0.0;
    double brake_slip = 0.0;
    double grass_resistance = 0.0;
    double steer_response = 0.0;
    double force_response = 0.0;
    double sliding_loss = 0.0;
    double load_drag = 0.0;
    double slide_drag = 0.0;
    double standing_rise = 0.0;
    double tucked_drop = 0.0;
    double stiff_rate = 0.0;
    double soft_rate = 0.0;
    double spring_rate(const std::string& spring,TrailDrive::Spring override_rate=TrailDrive::Paired) const {
        if(override_rate!=TrailDrive::Paired)
            return override_rate==TrailDrive::Soft?soft_rate:override_rate==TrailDrive::Stiff?stiff_rate:1.;
        return spring=="soft"?soft_rate:spring=="stiff"?stiff_rate:1.;
    }
    double braking_stiffness = 0.0;
    double brake_slide_loss = 0.0;
    double lock_threshold = 0.0;
    double travel_loss = 0.0;
    double max_damping_loss = 0.0;
    double max_compression_gain = 0.0;
};

struct TractionRules {
    double walk_delay = 0.0;
    double walk_speed = 0.0;
    double track = 0.0;
    double road_drag = 0.0;
    double glue_grip = 0.0;
    double glue_wet = 0.0;
    double glue_rolling = 0.0;
    double capacitor_charge = 0.0;
    double gravity_lift = 0.0;
    double engine_brake = 0.0;
    std::array<double, 5> gears = {0.0, 6.0, 10.5, 15.0, 19.0};
    double stock_redline_speed(int gear) const {
        return gear+1<int(gears.size())?gears[gear+1]:23.;
    }
    double shift_time = 0.115;
    double downshift_gap = 1.4;
    double wind_push = 0.0;
    double reverse_response = 0.0;
    double max_slide = 0.0;
    double recovery = 0.0;
    double tip_time = 0.0;
    double pro_two_wheel_tip_angle = 0.0;
    double steering_recovery = 0.0;
    double recovery_drag = 0.0;
    double slide_retention = 0.0;
    double landing_retention = 0.0;
    double landing_min_retention = 0.0;
    double trim_pitch = 0.0;
    double trim_yaw = 0.0;
    double trim_response = 0.0;
    double trick_ramp = 0.0;
    double trick_delay = 0.0;
    double air_pitch = 0.0;
    double air_yaw = 0.0;
    double crash_angle = 0.0;
    double collision_speed = 0.0;
    double rebound = 0.0;
    double landing_speed = 0.0;
};

struct ContactMaterial {
    double grip = 0.0;
    double wet = 0.0;
    double rolling = 0.0;
    double bump = 0.0;
    double vibration = 0.0;
};

struct SurfacePhysics {
    double uphill_loss_per_grade = 0.0;
    double uphill_max_loss = 0.0;
    double paved_force = 0.0;
    double paved_overspeed_slowdown = 0.0;
    double grass_bicycle_force = 0.0;
    double grass_powered_force = 0.0;

    double shoulder_grace_seconds = 0.0;
    double shoulder_grace_distance = 0.0;
    double shoulder_min_penalty = 0.0;
    double shoulder_recovery_delay = 0.0;
    double shoulder_recovery_rate = 0.0;
    double shoulder_slowdown_scale = 0.0;
    double shoulder_cut_start_meters = 0.0;
    double shoulder_cut_full_meters = 0.0;
    double shoulder_reference_speed = 0.0;
    double shoulder_extra_slowdown = 0.0;
    double shoulder_max_extra_slowdown = 0.0;

    double gravel_sprint_speed_scale = 0.0;
    double gravel_rolling_blend = 0.0;
    double gravel_grip_blend = 0.0;
    double gravel_force = 0.0;
    double gravel_slowdown_min = 0.0;
    double gravel_slowdown_max = 0.0;
    double gravel_grass_slowdown_min = 0.0;
    double gravel_grass_slowdown_range = 0.0;
    double gravel_sprint_force_scale = 0.0;
    double gravel_sprint_drain_scale = 0.0;

    double puddle_grip_scale = 0.0;
    double puddle_slip_added = 0.0;
    double puddle_splash_min_speed = 0.0;
    double puddle_entry_time = 0.0;
    double puddle_exit_time = 0.0;
};

struct TerrainStepRules {
    double max_step_up = 0.0;
    double probe_spacing = 0.0;
    double refinement_spacing = 0.0;
    double max_grass_uphill_grade = 0.0;
};

struct TerrainContactRules {
    std::array<double, 2> bike_axles = {0.0, 0.0};
    std::array<double, 2> trail_axles = {-0.68, 0.751};
    double gravity = 0.0;
    double pitch_rate = 0.0;
    double max_pitch = 0.0;
    double contact_travel = 0.0;
    double contact_slop = 0.0;
    double rest_height_epsilon = 0.0;
    double paved_offset = 0.0;
    double loose_offset = 0.0;
    double offset_rate = 0.0;
    double chassis_clearance = 0.0;
    double support_velocity_rate = 0.0;
    double max_support_speed = 0.0;
    double landing_speed = 0.0;
    double air_drag = 0.0;
    double one_wheel_grip = 0.0;
    double slope_window_meters = 0.0;
    double crest_max_up_speed = 0.0;
    double lip_min_grade = 0.0;
    double lip_min_span = 0.0;
    double lip_speed_scale = 0.0;
    double lip_max_up_speed = 0.0;
    double air_pitch_rate = 0.0;
    double air_pitch_max_rate = 0.0;
    double landing_speed_loss = 0.0;
    double landing_recovery_time = 0.0;
};

struct RocketSkillParams {
    double boost_time = 2.0;
    double cooldown_time = 8.0;
    double force = 1.45;
    double limit = 1.25;
};

struct TrailSkillParams {
    double min_speed = 2.0;
    double min_energy = 0.03;
    double rearm_energy = 0.25;
    double drain = 1.0 / 2.2;
    double recovery = 1.0 / 5.2;
    double mid_force = 1.25;
    double high_force = 1.12;
    double mid_band_start = 30.0 / 3.6;
    double mid_band_end = 68.0 / 3.6;
    double boost_limit_bonus = 6.0 / 3.6;
    double boost_decay_rate = 6.5;
    double lateral_load_start = 0.55;
    double lateral_load_full = 0.80;
    double power_slip_max = 0.22;
};

struct BicycleSprintParams {
    double min_speed = 0.0;
    double min_energy = 0.0;
    double drain = 0.0;
    double stand_drain = 0.0;
    double drafting_recovery = 0.0;
    double paved_recovery = 0.0;
    double gravel_recovery = 0.0;
    double grass_recovery = 0.0;
    double force = 0.0;
    double agile_stand_force = 0.0;
    double stand_force = 0.0;
};

struct WindSample {
    double x=0, z=0; // metres per second, positive x points east
};

struct WeatherParams {
    double wetness = 0.0;
    double grip_scale = 1.0;
    double brake_scale = 1.0;
    bool rain = false;
    WindSample wind{};
};

struct FlyoverClearance {
    double access_height = 0.40;
    double obstruction_height = 2.78;
    double deck_tolerance = 0.34;
};

struct SimParams {
    ClockParams clock;
    CourseParams course;
    BikeTuning stock_bike;
    VehicleHandling bike_handling;
    VehicleHandling trail_handling;
    CorneringPhysics cornering;
    BrakingControls braking;
    WallSlidePhysics wall_slide;
    KeyboardSteering keyboard_steering;
    GamepadControls gamepad_controls;
    TouchStick touch_stick{};
    TouchButtons touch_buttons{};
    RiderPitchParams rider_pitch{};
    TerrainImpactFeedback terrain_impact;
    ChassisParams bike_chassis;
    ChassisParams trail_chassis;
    SuspensionParams bike_suspension;
    SuspensionParams trail_suspension;
    RideAssistParams assist_standard;
    RideAssistParams assist_advanced;
    RideAssistParams assist_pro;
    AxleRules axle_rules;
    TractionRules traction;
    std::unordered_map<std::string, ContactMaterial> contact_materials;
    SurfacePhysics surface_physics;
    TerrainStepRules terrain_step;
    TerrainContactRules terrain_contact;
    RocketSkillParams rocket_skill;
    TrailSkillParams trail_skill;
    BicycleSprintParams bicycle_sprint;
    double magic_energy_recovery = 0.14;
    double magic_uphill_grade_scale = 0.25;
    std::unordered_map<std::string, WeatherParams> weathers;

    // Static constants from FORZERO-6/src/data/vehicles.js & traffic.js
    double tyre_radius = 0.347;
    double trail_tyre_radius = 0.317; // assets/vehicles/trail.fzmesh
    double wheel_teeth_ratio = kWheelTeethRatio;
    FlyoverClearance flyover_clearance;
    double powered_default_grass_rolling = 2.15;
    double powered_default_grass_slowdown = 3.25;
    double powered_default_brake_turn_loss = 0.145;

    const VehicleHandling& handling_for(VehicleId v) const {
        return (v == VehicleId::Trail) ? trail_handling : bike_handling;
    }

    const ChassisParams& chassis_for(VehicleId v) const {
        return (v == VehicleId::Trail) ? trail_chassis : bike_chassis;
    }

    const SuspensionParams& suspension_for(VehicleId v) const {
        return (v == VehicleId::Trail) ? trail_suspension : bike_suspension;
    }

    const std::array<double, 2>& axles_for(VehicleId v) const {
        return (v == VehicleId::Trail) ? terrain_contact.trail_axles : terrain_contact.bike_axles;
    }

    const RideAssistParams& assist_for(RideMode mode) const {
        switch (mode) {
            case RideMode::Advanced: return assist_advanced;
            case RideMode::Pro: return assist_pro;
            default: return assist_standard;
        }
    }

    const ContactMaterial& material_for(const std::string& name) const {
        auto it = contact_materials.find(name);
        if (it != contact_materials.end()) return it->second;
        return contact_materials.at("road");
    }

    const WeatherParams& weather_for(const std::string& name) const {
        auto it = weathers.find(name);
        if (it != weathers.end()) return it->second;
        return weathers.at("day");
    }
};

SimParams load_sim_params(const std::string& params_json_path);

double uphill_speed_scale(const SimParams& p, double grade, double loss_scale = 1.0);
double grass_slowdown_scale(const SimParams& p, double speed, double distance);
double wet_grip_scale(const SimParams& p, const TyreGrip& bike, double weather_grip);
double wet_brake_scale(const BikeTuning& bike, double weather_brake);
double bicycle_gravel_speed(const BikeTuning& bike);

} // namespace forzero
