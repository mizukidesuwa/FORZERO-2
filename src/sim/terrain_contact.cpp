#include "sim/terrain_contact.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

namespace {

// Probe from the centre to a wheel or to the last centre. A large total
// height change is fine as long as no single interval is a step or deck edge.
bool continuous_ramp(
    const TerrainContactStepInput& step,
    double end_x,
    double end_z,
    double end_height,
    const SimParams& params) {
    const auto& rules = params.terrain_step;
    const double epsilon = params.terrain_contact.rest_height_epsilon;
    const double length = std::hypot(end_x - step.x, end_z - step.z);
    if (std::abs(end_height - step.center) > kMaxRampGrade * length + epsilon || rules.probe_spacing <= 0.0) return false;
    const int count = std::max(1, static_cast<int>(std::ceil(length / rules.probe_spacing)));
    const double max_change = std::min(rules.max_step_up, kMaxRampGrade * length / count + epsilon);
    double height = step.center;
    for (int i = 1; i < count; ++i) {
        const double t = static_cast<double>(i) / count;
        const auto sample = step.support_at(mix(step.x, end_x, t), mix(step.z, end_z, t));
        if (sample.use_deck != step.over_deck || std::abs(sample.height - height) > max_change)
            return false;
        height = sample.height;
    }
    return std::abs(end_height - height) <= max_change;
}

bool has_step_recursive(
    double from,
    double to,
    double from_height,
    double to_height,
    double distance,
    const std::function<double(double)>& height_at,
    const TerrainStepRules& rules) {
    if (to_height <= from_height + rules.max_step_up) return false;
    if ((to - from) * distance <= rules.refinement_spacing) return true;
    const double middle = (from + to) * 0.5;
    const double height = height_at(middle);
    return has_step_recursive(from, middle, from_height, height, distance, height_at, rules) ||
           has_step_recursive(middle, to, height, to_height, distance, height_at, rules);
}

struct SupportGradeResult {
    double grade = 0.0;
    double approach_grade = 0.0;
    double span = 0.0;
};

SupportGradeResult recent_support_grade(
    const std::vector<SupportSample>& history,
    double x,
    double z,
    double center,
    double fallback_grade,
    const TerrainContactRules& rules) {
    if (history.empty()) return {fallback_grade, fallback_grade, 0.0};
    const auto& last = history.back();
    const double step_dist = std::hypot(x - last.x, z - last.z);
    const double total_dist = last.dist + step_dist;

    const SupportSample* anchor = &history.front();
    for (int i = static_cast<int>(history.size()) - 1; i >= 0; --i) {
        if (total_dist - history[static_cast<std::size_t>(i)].dist >= rules.slope_window_meters) {
            anchor = &history[static_cast<std::size_t>(i)];
            break;
        }
    }
    const double span = total_dist - anchor->dist;
    const double max_slope = std::tan(rules.max_pitch);
    const double grade = span >= 0.25
        ? clamp((center - anchor->height) / span, -max_slope, max_slope)
        : fallback_grade;

    std::size_t peak_index = history.size() - 1;
    for (int i = static_cast<int>(history.size()) - 2; i >= 0; --i) {
        if (history[static_cast<std::size_t>(i)].height > history[peak_index].height) {
            peak_index = static_cast<std::size_t>(i);
        }
    }
    const auto& peak = history[peak_index];
    const SupportSample* approach_anchor = &history.front();
    for (int i = static_cast<int>(peak_index) - 1; i >= 0; --i) {
        if (peak.dist - history[static_cast<std::size_t>(i)].dist >= rules.slope_window_meters) {
            approach_anchor = &history[static_cast<std::size_t>(i)];
            break;
        }
    }
    const double approach_span = peak.dist - approach_anchor->dist;
    const double approach_grade = approach_span >= rules.lip_min_span
        ? clamp((peak.height - approach_anchor->height) / approach_span, -max_slope, max_slope)
        : grade;
    return {grade, approach_grade, std::max(span, approach_span)};
}

} // namespace

bool crosses_terrain_step(
    double distance,
    double start_height,
    double end_height,
    const std::function<double(double)>& height_at,
    const TerrainStepRules& step_rules) {
    if (distance == 0.0) return false;
    const int probes = static_cast<int>(std::ceil(distance / step_rules.probe_spacing));
    double from = 0.0;
    double from_height = start_height;
    for (int probe = 1; probe <= probes; ++probe) {
        const double to = static_cast<double>(probe) / static_cast<double>(probes);
        const double to_height = (probe == probes) ? end_height : height_at(to);
        if (has_step_recursive(from, to, from_height, to_height, distance, height_at, step_rules)) {
            return true;
        }
        from = to;
        from_height = to_height;
    }
    return false;
}

TerrainContact step_terrain_contact(const TerrainContactStepInput& step, const SimParams& params) {
    const auto& rules = params.terrain_contact;
    const auto& axles = params.axles_for(step.vehicle);
    const double rear_axle = axles[0];
    const double front_axle = axles[1];
    const double dx = std::cos(step.heading);
    const double dz = std::sin(step.heading);
    const double rear_x = step.x + dx * rear_axle;
    const double rear_z = step.z + dz * rear_axle;
    const double front_x = step.x + dx * front_axle;
    const double front_z = step.z + dz * front_axle;

    const SupportPoint rear = step.support_at(rear_x, rear_z);
    const SupportPoint front = step.support_at(front_x, front_z);

    const double max_rise = step.center + params.terrain_step.max_step_up;
    const double wheelbase = front_axle - rear_axle;
    const double pitch_grade = std::tan(rules.max_pitch);
    const bool same_layer = rear.use_deck == step.over_deck && front.use_deck == step.over_deck;
    const double ramp_grade = (front.height - rear.height) / wheelbase;
    const bool on_plane = std::abs(front.height - front_axle * ramp_grade - step.center) <= rules.contact_travel;
    const bool ramp = (rear.height > max_rise || front.height > max_rise ||
                       std::abs(ramp_grade) > pitch_grade) && same_layer && on_plane &&
                      continuous_ramp(step, rear_x, rear_z, rear.height, params) &&
                      continuous_ramp(step, front_x, front_z, front.height, params);
    const bool rear_valid = ramp || rear.height <= max_rise;
    const bool front_valid = ramp || front.height <= max_rise;
    const double rear_height = rear_valid ? rear.height : step.center;
    const double front_height = front_valid ? front.height : step.center;
    const double axle_grade = (front_height - rear_height) / wheelbase;
    const double target_pitch = ramp ? std::atan(axle_grade) : clamp(std::atan(axle_grade), -rules.max_pitch, rules.max_pitch);

    const bool was_supported = !step.previous || step.previous->front || step.previous->rear;
    const bool was_grounded = !step.previous || step.previous->grounded_support;

    const std::vector<SupportSample> empty_history;
    const std::vector<SupportSample>& base_history =
        (step.previous && step.previous->history_over_deck == step.over_deck)
            ? step.previous->support_history
            : empty_history;

    const auto [window_grade, approach_grade, window_span] =
        recent_support_grade(base_history, step.x, step.z, step.center, axle_grade, rules);

    const double prev_offset = step.previous
        ? step.previous->offset
        : clamp(step.initial_offset, rules.loose_offset, rules.paved_offset);
    const double offset = step.held
        ? (step.previous ? step.previous->offset : step.initial_offset)
        : mix(prev_offset,
              step.center_surface == "paved" ? rules.paved_offset : rules.loose_offset,
              1.0 - std::exp(-rules.offset_rate * step.dt));

    const double frame_pitch = step.previous ? step.previous->pitch : target_pitch;
    const double grounded_pitch = mix(frame_pitch, target_pitch, 1.0 - std::exp(-rules.pitch_rate * step.dt));
    const double check_tangent = std::tan(was_supported ? grounded_pitch : frame_pitch);
    const double rear_floor_check = rear_height - rear_axle * check_tangent + offset;
    const double front_floor_check = front_height - front_axle * check_tangent + offset;
    const double floor_check = std::max({front_floor_check, rear_floor_check, step.center + offset - rules.chassis_clearance});

    // The vertical velocity cap is for take-off. A grounded descent can be
    // faster than that without the wheels leaving a straight incline.
    // Both wheels can be level when sliding down a bank. Subtract the
    // longitudinal rise to isolate the drop due to lateral motion.
    const double move_x = step.x - step.position.x;
    const double move_z = step.z - step.position.z;
    const double previous_center = step.position.y - step.initial_offset;
    const double across = std::abs(dx * move_z - dz * move_x);
    const double side_drop = previous_center - step.center + axle_grade * (dx * move_x + dz * move_z);
    const bool bank = across > rules.contact_slop && side_drop > pitch_grade * across;
    const bool on_incline = (ramp || bank) && same_layer && rear_valid && front_valid && on_plane &&
        continuous_ramp(step, step.position.x, step.position.z, previous_center, params);
    const bool follow_incline = on_incline && step.lift == 0.0 && was_grounded &&
        (step.previous ? step.previous->over_deck == step.over_deck
                       : step.initial_offset <= offset + rules.contact_slop);
    const double prev_air_speed = step.previous
        ? step.previous->vertical_speed
        : clamp(window_grade * step.speed, -rules.max_support_speed, rules.max_support_speed);
    double air_speed = prev_air_speed;
    const bool leaving_floor = !follow_incline && was_grounded && (step.position.y + prev_air_speed * step.dt > floor_check + rules.contact_slop);
    const bool front_over_crest = front.height < step.center - 0.02 || axle_grade <= approach_grade - 0.04;
    if (leaving_floor && (front_over_crest || !was_supported)) {
        const bool is_real_lip = window_span >= rules.lip_min_span && approach_grade >= rules.lip_min_grade && front_over_crest;
        air_speed = is_real_lip
            ? clamp(rules.lip_speed_scale * step.speed * approach_grade, 0.0, rules.lip_max_up_speed)
            : clamp(window_grade * step.speed, -rules.max_support_speed, rules.crest_max_up_speed);
    }

    if (step.lift > 0.0 && was_supported) {
        air_speed = std::max(0.0, air_speed) + step.lift;
    }

    const double gravity_speed = air_speed - rules.gravity * step.dt;
    const double predicted = step.position.y + (air_speed + gravity_speed) * 0.5 * step.dt;
    const double ballistic_pitch = clamp(std::atan2(gravity_speed, std::max(std::abs(step.speed), 4.0)), -rules.max_pitch, rules.max_pitch);
    const double pitch_delta = mix(frame_pitch, ballistic_pitch, 1.0 - std::exp(-rules.air_pitch_rate * step.dt)) - frame_pitch;
    const double max_step_pitch = rules.air_pitch_max_rate * step.dt;
    const double airborne_pitch = frame_pitch + clamp(pitch_delta, -max_step_pitch, max_step_pitch);
    const double pitch = was_supported ? grounded_pitch : airborne_pitch;

    const double tangent = std::tan(pitch);
    const double rear_floor = rear_height - rear_axle * tangent + offset;
    const double front_floor = front_height - front_axle * tangent + offset;
    const double floor = std::max({front_floor, rear_floor, step.center + offset - rules.chassis_clearance});
    const bool touching = follow_incline || predicted <= floor + rules.contact_slop;

    const bool parked = step.held && step.lift == 0.0 && touching &&
                        step.previous && step.previous->grounded_support &&
                        step.previous->over_deck == step.over_deck &&
                        std::abs(floor - step.position.y) <= rules.rest_height_epsilon;
    const double y = parked ? step.position.y : (touching ? floor : predicted);
    const bool rear_loaded = (y - rear_floor) <= rules.contact_travel;
    const bool front_loaded = (y - front_floor) <= rules.contact_travel;
    const bool land = !follow_incline && touching &&
        ((step.previous && step.previous->awaiting_landing) || gravity_speed < -rules.landing_speed);
    const double prev_floor = step.previous ? step.previous->floor : step.position.y;
    const double floor_speed = (floor - prev_floor) / step.dt;
    const double support_speed = clamp(floor_speed, -rules.max_support_speed, rules.max_support_speed);
    const double clean_support_speed = support_speed > rules.crest_max_up_speed
        ? std::min(support_speed, std::max(0.0, window_grade * step.speed))
        : support_speed;
    const double loaded_velocity = step.held
        ? 0.0
        : mix((was_supported && !land) ? air_speed : 0.0,
              clean_support_speed,
              1.0 - std::exp(-rules.support_velocity_rate * step.dt));

    std::vector<SupportSample> support_history = base_history;
    if (touching || front_loaded || rear_loaded) {
        const SupportSample* prev_sample = base_history.empty() ? nullptr : &base_history.back();
        const double move = prev_sample ? std::hypot(step.x - prev_sample->x, step.z - prev_sample->z) : 0.0;
        if (!prev_sample || move >= 0.04) {
            const double next_dist = prev_sample ? (prev_sample->dist + move) : 0.0;
            std::size_t first = base_history.size() > 23 ? base_history.size() - 23 : 0;
            while (first < base_history.size() && next_dist - base_history[first].dist > 1.85) {
                ++first;
            }
            std::vector<SupportSample> trimmed;
            trimmed.reserve(base_history.size() - first + 1);
            for (std::size_t i = first; i < base_history.size(); ++i) {
                trimmed.push_back(base_history[i]);
            }
            trimmed.push_back({step.x, step.z, step.center, next_dist});
            support_history = std::move(trimmed);
        }
    }

    // Preserve exact JS order: frontSurface queried BEFORE rearSurface
    std::optional<std::string> front_surface;
    if (front_loaded) {
        front_surface = front_valid
            ? step.material_at(front_x, front_z, front.use_deck)
            : step.center_surface;
    }
    std::optional<std::string> rear_surface;
    if (rear_loaded) {
        rear_surface = rear_valid
            ? step.material_at(rear_x, rear_z, rear.use_deck)
            : step.center_surface;
    }

    TerrainContact out;
    out.position = {step.x, y, step.z};
    out.pitch = pitch;
    out.offset = offset;
    out.floor = floor;
    out.over_deck = step.over_deck;
    out.front = front_loaded;
    out.rear = rear_loaded;
    out.front_gap = std::max(0.0, y - front_floor);
    out.rear_gap = std::max(0.0, y - rear_floor);
    out.center_surface = step.center_surface;
    out.front_surface = std::move(front_surface);
    out.rear_surface = std::move(rear_surface);
    out.vertical_speed = touching ? loaded_velocity : gravity_speed;
    out.awaiting_landing = !touching && ((!rear_loaded && !front_loaded) || (step.previous && step.previous->awaiting_landing));
    const double impact_speed = (on_incline ? floor_speed : support_speed) - gravity_speed;
    out.landing = land ? clamp(impact_speed / rules.landing_speed, 0.0, 1.0) : 0.0;
    out.grounded_support = touching;
    out.support_history = std::move(support_history);
    out.history_over_deck = step.over_deck;
    return out;
}

} // namespace forzero
