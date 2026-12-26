#pragma once

#include "core/math.hpp"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace forzero {

// Steeper faces are barriers, not surfaces supporting a pair of wheels.
inline constexpr double kMaxRampGrade = 2.0;

struct TerrainStepRules {
    double max_step_up = 0.0;
    double probe_spacing = 0.0;
    double refinement_spacing = 0.0;
    double max_grass_uphill_grade = 0.0;
};

struct TerrainContactRules {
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

// References are borrowed for one synchronous integration step.
struct TerrainSettings {
    const TerrainStepRules& terrain_step;
    const TerrainContactRules& terrain_contact;
    const std::array<double, 2>& axles; // rear then front, in metres
};

struct SupportSample {
    double x = 0.0;
    double z = 0.0;
    double height = 0.0;
    double dist = 0.0;
};

struct SupportPoint {
    std::optional<double> deck;
    double clearance = 0.0;
    bool use_deck = false;
    double height = 0.0;
};

struct TerrainContact {
    Vec3 position;
    double pitch = 0.0;
    double vertical_speed = 0.0;
    double floor = 0.0;
    bool front = true;
    bool rear = true;
    bool over_deck = false;
    double offset = 0.0;
    double front_gap = 0.0;
    double rear_gap = 0.0;
    std::string center_surface;
    std::optional<std::string> front_surface;
    std::optional<std::string> rear_surface;
    bool awaiting_landing = false;
    double landing = 0.0;
    bool grounded_support = true;
    std::vector<SupportSample> support_history;
    bool history_over_deck = false;
};

bool crosses_terrain_step(
    double distance,
    double start_height,
    double end_height,
    const std::function<double(double)>& height_at,
    const TerrainStepRules& step_rules);

struct TerrainContactStepInput {
    const TerrainContact* previous = nullptr;
    Vec3 position;
    double x = 0.0;
    double z = 0.0;
    double heading = 0.0;
    double speed = 0.0;
    double center = 0.0;
    double initial_offset = 0.0;
    bool over_deck = false;
    std::string center_surface;
    bool held = false;
    double lift = 0.0;
    double dt = 0.0;
    std::function<SupportPoint(double, double)> support_at;
    std::function<std::string(double, double, bool)> material_at;
};

TerrainContact step_terrain_contact(const TerrainContactStepInput& step, const TerrainSettings& params);

} // namespace forzero
