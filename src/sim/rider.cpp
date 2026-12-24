#include "sim/rider.hpp"
#include "sim/wind.hpp"
#include "sim/ride_heading.hpp"

#include "race/rivals.hpp"
#include "sim/control_state.hpp"
#include "sim/wheel_contact.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

Rider make_cyclist(const SimParams& params, WorldQuery& query) {
    return make_vehicle_rider(VehicleId::Bike, params.stock_bike, params, query);
}

Rider make_vehicle_rider(VehicleId vehicle, const BikeTuning& tuning, const SimParams& params, WorldQuery& query) {
    Rider r;
    r.vehicle = vehicle;
    r.bike = tuning;
    r.gear = std::max(0,tuning.trail.manual_start-1);
    r.position = query.course_ground(params.course, params.course.spawn);
    r.surface_kind = query.course_surface_kind(params.course, r.position);
    r.heading = params.course.heading;
    r.paved = (r.surface_kind == "paved");
    r.last_road_surface = r.surface_kind;
    r.energy = 1.0;
    return r;
}

void relocate_rider(Rider& rider, const Vec3& position, double heading, const SimParams& params) {
    rider.traffic = {};
    rider.position = position;
    rider.heading = heading;
    rider.drafting = false;
    rider.draft_charge = rider.draft_burst = 0;
    rider.rival_drift = {};
    rider.has_terrain_contact = false;
    rider.has_wheel_materials = false;
    rider.wheel_materials.clear();
    rider.drop_origin = std::nullopt;
    rider.recovery_origin = std::nullopt;
    rider.gear = std::max(0,rider.bike.trail.manual_start-1);
    rider.shift = 0.0;
    rider.rpm = 1300.0;
    rider.skill.clear();
    rider.skill_held = false;
    rider.skill_force = 1.0;
    rider.skill_limit = 1.0;
    rider.skill_yaw = 1.0;
    rider.regen_drag = 0.0;
    rider.power_slip = 0.0;
    rider.boost_bonus = 0.0;
    rider.boost_locked = false;
    rider.rocket_time = 0.0;
    rider.has_traction_part = false;
    rider.traction_part.clear();
    clear_motion(rider, params);
}

void update_vehicle_skill(Rider& rider, const DriveInput& input, double dt, bool grounded, const SimParams& params) {
    const bool held = input.sprint;
    const double speed = std::max(0.0, rider.speed);
    rider.skill.clear();
    rider.skill_force = 1.0;
    rider.skill_limit = 1.0;
    rider.skill_yaw = 1.0;
    rider.power_slip = 0.0;
    rider.regen_drag = 0.0;

    if (rider.vehicle == VehicleId::Trail) {
        const std::string tp = rider.bike.rocket_boost ? "rocket" : rider.bike.traction_part;
        if (rider.has_traction_part && rider.traction_part != tp) {
            rider.boost_bonus = 0.0;
        }
        rider.traction_part = tp;
        rider.has_traction_part = true;
    }

    if (!rider.bike.sprint_enabled) {
        rider.boost_bonus=rider.rocket_time=0;
        rider.skill_held=false;
        return;
    }
    if (rider.bike.rocket_boost) {
        const auto& rk = params.rocket_skill;
        rider.boost_bonus = 0.0;
        double remaining = rider.rocket_time;
        if (remaining == 0.0 && held && !rider.skill_held && input.gas && !input.brake) {
            remaining = rk.boost_time + rk.cooldown_time;
        }
        if (remaining - dt * 0.5 > rk.cooldown_time) {
            rider.skill = "rocket";
            rider.skill_force = rk.force;
            rider.skill_limit = rk.limit;
        }
        remaining -= dt;
        rider.rocket_time = (remaining > dt * 0.5) ? remaining : 0.0;
        rider.energy = std::max(0.0, 1.0 - rider.rocket_time / rk.cooldown_time);
    } else if (rider.vehicle == VehicleId::Trail) {
        const auto& tk = params.trail_skill;
        const auto& st = rider.bike.skill_tuning;
        if (rider.energy <= tk.min_energy) rider.boost_locked = true;
        if (!held && rider.energy >= tk.rearm_energy) rider.boost_locked = false;
        const bool active = !rider.boost_locked && held && input.gas && !input.brake &&
                            grounded && speed >= tk.min_speed && rider.energy > tk.min_energy;
        if (active) {
            rider.skill = "downshift";
            const double mid_factor = 1.0 - clamp((speed - tk.mid_band_start) / (tk.mid_band_end - tk.mid_band_start), 0.0, 1.0);
            const double raw_force = mix(tk.high_force, tk.mid_force * st.mid_force, mid_factor);
            const double lat_load = clamp(rider.grip_load, 0.0, 1.2);
            const double traction_avail = 1.0 - clamp((lat_load - tk.lateral_load_start) / (tk.lateral_load_full - tk.lateral_load_start), 0.0, 1.0);
            rider.skill_force = mix(1.0, raw_force, traction_avail);
            rider.power_slip = (1.0 - traction_avail) * tk.power_slip_max * st.slip_scale;
            rider.boost_bonus = tk.boost_limit_bonus;
            rider.energy -= tk.drain * st.drain * dt;
            if (rider.energy <= tk.min_energy) rider.boost_locked = true;
        } else {
            rider.boost_bonus = std::max(0.0, rider.boost_bonus - tk.boost_decay_rate * dt);
            rider.energy += tk.recovery * st.recovery * dt;
        }
    }
    rider.skill_held = held;
    rider.energy = clamp(rider.energy, 0.0, 1.0);
}

void update_bicycle_posture(Rider& rider, const DriveInput& input, double grade, double dt, const SimParams& params) {
    const double speed = rider.speed;
    const bool turn = steering_axis(input) != 0.0;
    const bool braking = input.brake || rider.brake > 0.2;
    const bool stand = rider.sprinting && !braking && speed < 9.5 && (grade > 0.025 || speed < 6.2 || turn);
    const bool already_low = (rider.posture == "tuck");
    const bool tuck = rider.paved && !stand && !braking && !turn && std::abs(rider.steering) < 0.25 &&
                      speed > (already_low ? 8.1 : 9.1) &&
                      ((grade < -0.018 && !input.gas) || (grade < 0.022 && (input.gas || rider.sprinting)));
    const double blend = 1.0 - std::exp(-9.0 * dt);
    rider.posture = stand ? "stand" : (tuck ? "tuck" : "seated");
    rider.tuck = mix(rider.tuck, tuck ? 1.0 : 0.0, blend);
    rider.stand = mix(rider.stand, stand ? 1.0 : 0.0, blend);
    const double ratio = rider.bike.drive_ratio > 0.0 ? rider.bike.drive_ratio :
                         params.wheel_teeth_ratio * gear_ratio_scale(rider.bike.gears);
    const double cadence = (input.gas && !braking) ? (60.0 * std::max(0.0, speed) / (kTau * params.tyre_radius * ratio)) : 0.0;
    rider.cadence = mix(rider.cadence, cadence, blend);
    rider.pedal_phase = std::fmod(rider.pedal_phase - rider.cadence * (kTau / 60.0) * dt, kTau);
}

Vec3 move_cyclist(
    Rider& rider,
    const DriveInput& input_in,
    double dt,
    bool exploring,
    double clock_sec,
    double now_ms,
    const WeatherParams& weather,
    RideMode ride_mode,
    bool collision,
    WorldQuery& query,
    const SimParams& params,
    const TrafficSystem* traffic,
    std::optional<double> traffic_clock,
    RivalRace* rivals, PeerRide* peers) {
    if (traffic && rider.traffic.generation != traffic->generation()) {
        rider.traffic = {};
        rider.traffic.generation = traffic->generation();
    }
    const Vec3 p = rider.position;
    const TerrainContact* contact = rider.has_terrain_contact ? &rider.terrain_contact : nullptr;
    const double previous_speed = rider.speed;
    if (!contact) {
        rider.has_wheel_materials = false;
        rider.wheel_materials.clear();
    }
    const bool recovering = rider.crash_time > 0.0;
    const BikeTuning& bike = rider.bike;
    const bool held_brake = recovering && input_in.brake && bike.has_brakes();
    const auto brake_press = input_in.brake_press;

    DriveInput input = input_in;
    if (recovering) {
        DriveInput rec;
        rec.steering = steering_axis(input_in);
        rec.has_steering = true;
        input = rec;
    }

    const bool rear_loaded = (contact ? contact->rear : true) && !(rider.rear_lift > 0.12);
    const bool front_loaded = (contact ? contact->front : true) && !(rider.front_lift > 0.17);
    const bool grounded = rear_loaded || front_loaded;
    const bool bottomed = !grounded && contact && contact->grounded_support;
    const double wheel_grip = (rear_loaded && front_loaded) ? 1.0 : params.terrain_contact.one_wheel_grip;
    const bool cycling = (rider.vehicle == VehicleId::Bike);
    const bool had_puddle = rider.in_puddle;
    const auto& rear_tyre = bike.rear_grip_profile();
    // Filter unavailable controls before v8 pressure, reverse, posture and
    // sprint handling. Clear stored torque when swapping a moving bike.
    if (!bike.drive_enabled) {
        input.gas = false;
        rider.throttle = 0;
    }
    if (!bike.sprint_enabled) input.sprint = false;
    if (const auto& brakes = bike.independent_brakes) {
        if (!(front_loaded && brakes->front.power > 0) && !(rear_loaded && brakes->rear.power > 0))
            input.brake = false;
        if (!bike.has_brakes()) rider.brake = rider.brake_lock = 0;
    }

    const auto on_deck = query.flyover_at(p.x, p.z);
    const double ground_before = query.ride_elevation(p.x, p.z);
    const bool follows_deck = on_deck.has_value() && (*on_deck - kCityAsphalt >= ground_before) &&
                              ((contact && contact->over_deck) || std::abs(p.y - *on_deck) <= params.flyover_clearance.deck_tolerance);
    const std::string surface_kind = contact
        ? contact->center_surface
        : query.surface_kind_at(p.x, p.z, exploring, follows_deck);
    const std::string drive_surface = (contact && contact->rear_surface.has_value())
        ? *contact->rear_surface
        : ((contact && contact->front_surface.has_value()) ? *contact->front_surface : surface_kind);
    const std::string turn_surface = (contact && contact->front_surface.has_value())
        ? *contact->front_surface
        : drive_surface;
    const bool paved = (drive_surface == "paved");
    const bool gravel = (drive_surface == "gravel");
    const bool powered_on_gravel = gravel && !cycling;
    const auto& sp = params.surface_physics;
    const auto& sprint = params.bicycle_sprint;
    const auto& handling = params.handling_for(rider.vehicle);
    const auto& cp = params.cornering;
    const auto& ar = params.axle_rules;
    const auto& tr = params.traction;
    const auto& tcr = params.terrain_contact;

    rider.surface_kind = surface_kind;
    rider.paved = (surface_kind == "paved");

    const double wheel_impulse = wheel_contact(rider, query, contact, exploring, weather.rain, dt, params);
    SuspensionState& susp = update_suspension(rider, dt, cycling ? "" : bike.suspension_part, contact, params);

    const double gas_target = input.gas ? clamp(input.gas_pressure.value_or(1.0), 0.0, 1.0) : 0.0;
    rider.throttle = mix(rider.throttle, gas_target, 1.0 - std::exp(-12.6 * dt));
    update_brake_pressure(rider, input, dt, ride_mode, params);
    if (held_brake) {
        rider.brake_held_from_motion = true;
        rider.brake_press = brake_press;
    }

    if (!input.sprint) rider.sprint_locked = false;
    rider.sprinting = rear_loaded && cycling && (paved || gravel || rear_tyre.magic_grip) && !input.brake && input.sprint &&
                      !rider.sprint_locked && rider.speed > sprint.min_speed && rider.energy > sprint.min_energy;

    const double raw_grade = (bottomed || (rear_loaded && front_loaded)) ? query.rider_grade(p, rider.heading)
        : (grounded && contact ? std::tan(contact->pitch) : 0.0);
    const double cross_grade = grounded || bottomed ? query.cross_grade(p, rider.heading) : 0.0;
    const double grade = (bike.magic_gravity && raw_grade > 0.0) ? (raw_grade * params.magic_uphill_grade_scale) : raw_grade;
    // Speed and displacement use horizontal metres. Project gravity onto the
    // tangent plane, then back onto XZ. Blend out the small-grade approximation
    // above road grades to keep normal road handling continuous.
    const double slope = std::hypot(raw_grade, cross_grade);
    const double steep = ramp_range(slope, std::tan(tcr.max_pitch), params.terrain_step.max_grass_uphill_grade);
    const double projection = mix(1.0, 1.0 / (1.0 + slope * slope), steep);
    if (cycling) update_bicycle_posture(rider, input, grade, dt, params);
    const double tuck = cycling ? rider.tuck : 0.0;
    const double stand = cycling ? rider.stand : 0.0;

    if (rider.sprinting) {
        rider.energy = std::max(0.0, rider.energy - dt * sprint.drain * bike.sprint_drain *
                                (1.0 + sprint.stand_drain * stand) * (gravel ? sp.gravel_sprint_drain_scale : 1.0));
        if (rider.energy <= sprint.min_energy) rider.sprint_locked = true;
    } else if (cycling) {
        const double rec_rate = rider.drafting ? sprint.drafting_recovery
            : (paved ? sprint.paved_recovery : (gravel ? sprint.gravel_recovery : sprint.grass_recovery));
        rider.energy = std::min(1.0, rider.energy + dt * rec_rate * bike.sprint_recover);
    }

    if (!cycling) update_vehicle_skill(rider, input, dt, grounded, params);
    if (bike.magic_energy) {
        rider.energy = std::min(1.0, rider.energy + (input.sprint ? tr.capacitor_charge : params.magic_energy_recovery) * dt);
    }

    const bool wet = (paved || powered_on_gravel) && weather.wetness > 0.0;
    const bool puddle = grounded && !follows_deck && query.rain_puddle_at(p.x, p.z, weather.rain);
    rider.in_puddle = puddle;
    rider.puddle_depth = clamp(rider.puddle_depth + (puddle ? dt / sp.puddle_entry_time : -dt / sp.puddle_exit_time), 0.0, 1.0);
    rider.landing_recovery = std::max(0.0, rider.landing_recovery - dt);
    const auto wind=ride_wind(query,weather.wind,p,rider.heading,dt,handling.wind_gust_scale,
                               bike.side_wind,rider.wind_exposure);

    const bool wet_steering = (turn_surface == "paved" || (turn_surface == "gravel" && !cycling)) && weather.wetness > 0.0;
    const double wet_grip = wet_steering ? wet_grip_scale(params, bike, weather.grip_scale) : 1.0;
    const double wet_brake = wet ? wet_brake_scale(bike, weather.brake_scale) : 1.0;
    const bool eligible = rear_loaded && paved && !input.brake && !rider.hazard;
    const auto wake = peers ? peers->player_draft(rider,dt,eligible) : rivals ? rivals->player_draft(rider, dt, eligible) : DraftEffect{};
    if (!rivals && !peers) {
        rider.drafting = false;
        rider.draft_charge = rider.draft_burst = 0;
    }

    const double hill_acceleration = grade * tcr.gravity * projection;
    if (paved || gravel) {
        rider.last_road_surface = drive_surface;
        rider.paved_stable_time += dt;
        if (rider.paved_stable_time >= sp.shoulder_recovery_delay) {
            const double recovery = dt * sp.shoulder_recovery_rate * bike.offroad_recovery_scale;
            const double prev_time = rider.offroad_time;
            const double next_time = std::max(0.0, prev_time - recovery);
            const double ratio = prev_time > 1e-6 ? next_time / prev_time : 0.0;
            rider.offroad_time = next_time;
            rider.offroad_dist = std::max(0.0, rider.offroad_dist * ratio);
        }
    } else {
        rider.paved_stable_time = 0.0;
        rider.offroad_time = std::min(2.0, rider.offroad_time + dt);
        rider.offroad_dist = std::min(20.0, rider.offroad_dist + std::abs(rider.speed) * dt);
    }

    const double shoulder_usage = std::max(rider.offroad_time / sp.shoulder_grace_seconds,
                                           rider.offroad_dist / sp.shoulder_grace_distance);
    const double grass_factor = mix(sp.shoulder_min_penalty, 1.0, clamp(shoulder_usage, 0.0, 1.0));
    const double gravel_base = cycling ? bicycle_gravel_speed(bike) : bike.gravel_speed;
    const double approach_limit = (rider.last_road_surface == "gravel") ? gravel_base : bike.road_speed;
    const double grass_limit = mix(approach_limit, bike.grass_speed, grass_factor);
    const double gravel_sprint = std::min(bike.sprint_speed, gravel_base * sp.gravel_sprint_speed_scale);
    const double flat_limit = paved
        ? (rider.sprinting ? bike.sprint_speed : bike.road_speed)
        : (gravel ? (rider.sprinting ? gravel_sprint : gravel_base) : grass_limit);
    const double top_speed_effect = uphill_speed_scale(params, grade, (paved || gravel) ? bike.uphill_loss_scale : 1.0) +
                                    (((paved || gravel) && cycling) ? clamp(-grade * (paved ? 0.92 : 0.55), 0.0, paved ? 0.12 : 0.07) : 0.0);
    rider.downwind_descent = grade < -.025 && wind.along > .25;
    const double limit = (flat_limit + (rider.vehicle == VehicleId::Trail ? rider.boost_bonus : 0.0)) *
                         (top_speed_effect + tuck * clamp(-grade * 0.27, 0.0, 0.032)) * wake.limit * wind.top_speed * rider.skill_limit;

    const double steer = steering_axis(input);
    const bool manual = (ride_mode != RideMode::Standard);
    const double transmission_force = transmission(rider, dt, params);
    const double gravel_drag = cycling ? mix(bike.rolling, bike.grass_rolling, sp.gravel_rolling_blend) : bike.gravel_rolling;
    const double grass_drag = mix(bike.rolling, bike.grass_rolling, grass_factor);
    const double rolling_drag = (0.48 + std::abs(rider.speed) * 0.047) *
                                (paved ? bike.rolling : (gravel ? gravel_drag : grass_drag)) *
                                wake.drag * (1.0 - tuck * 0.36) * wind.drag + rider.regen_drag;
    const double engine_drag = (rider.vehicle == VehicleId::Trail && bike.drive_enabled && !input.gas && !input.brake)
        ? tr.engine_brake * clamp(rider.speed / 6.0, 0.0, 1.0)
        : 0.0;
    const double overspeed_term = std::max(0.0, std::abs(rider.speed) - 12.0);
    const double glue_drag = bike.magic_grip == rear_tyre.magic_grip ? (bike.magic_grip ? tr.glue_rolling : 1.0)
                                                                    : (tr.glue_rolling + 1.0) * 0.5;
    const double drag = rolling_drag * glue_drag * rider.contact_rolling +
                        tr.road_drag * overspeed_term * overspeed_term + engine_drag;
    const double grass_slowdown = (!paved && !gravel && rider.speed > limit)
        ? bike.grass_slowdown * grass_factor * grass_slowdown_scale(params, rider.speed, rider.offroad_dist)
        : 0.0;

    auto tyre_grip = [&](const std::string& surface, const TyreGrip& tyre) {
        if (surface == "paved") return tyre.road_grip * wet_grip_scale(params, tyre, weather.grip_scale);
        if (surface == "gravel") {
            return cycling ? mix(tyre.grass_grip, tyre.road_grip, sp.gravel_grip_blend)
                           : (tyre.gravel_grip * wet_grip_scale(params, tyre, weather.grip_scale));
        }
        return tyre.grass_grip;
    };
    const double front_limit = tyre_grip(turn_surface, bike) * rider.front_material_grip;
    const double rear_limit = tyre_grip(drive_surface, rear_tyre) * rider.rear_material_grip;
    const double friction = bottomed ? 0.0 : wheel_grip * (front_loaded && rear_loaded
        ? (front_limit + rear_limit) * 0.5 : (front_loaded ? front_limit : rear_limit));
    const double cross_force = tcr.gravity * cross_grade;
    const double cross_accel = -signum(cross_force) * std::max(0.0, std::abs(cross_force) - friction) * projection;
    const double along_grip = std::sqrt(std::max(0.0, friction * friction - cross_force * cross_force)) * projection;
    double stopping = 0.0;
    if (grounded && input.brake) {
        const bool custom_split = bike.uses_axle_brakes();
        const double assisted_lock = custom_split ? 0.0 : rider.brake_lock * (1.0 - params.assist_for(ride_mode).grip_blend);
        const double material = custom_split
            ? rider.front_material_grip * bike.front_brake_share + rider.rear_material_grip * (1.0 - bike.front_brake_share)
            : rider.front_material_grip * 0.69 + rider.rear_material_grip * 0.31;
        const double pressure = wheel_grip * (1.0 - 0.12 * assisted_lock) * rider.brake * (manual ? ar.manual_brake_ratio : 1.0);
        double front_demand, rear_demand;
        if (const auto& brakes = bike.independent_brakes) {
            auto demand = [&](const AxleBrake& brake, double grip, bool rainy) {
                const double weather_scale = rainy ? mix(weather.brake_scale, 1.0, brake.wet_mitigate) : 1.0;
                return pressure * grip * handling.brake_base * brake.power * weather_scale;
            };
            front_demand = demand(brakes->front, rider.front_material_grip, wet_steering);
            rear_demand = demand(brakes->rear, rider.rear_material_grip, wet);
            if (!cycling && turn_surface=="gravel") front_demand*=bike.gravel_brake;
            if (powered_on_gravel) rear_demand*=bike.gravel_brake;
        } else {
            front_demand = rear_demand = pressure * material * handling.brake_base *
                bike.brake_power * wet_brake * (powered_on_gravel ? bike.gravel_brake : 1.0);
        }
        stopping = (ride_mode == RideMode::Standard && !custom_split)
            ? front_demand
            : axle_braking(rider, susp, ride_mode, front_demand, rear_demand,
                           front_limit, rear_limit, front_loaded, rear_loaded, params);
    }
    const double fast = clamp((rider.speed / std::max(1.0, limit) - 0.42) / 0.56, 0.0, 1.0);
    const double gearing = mix(bike.force, bike.high_force, fast);
    const double ground_force = paved
        ? sp.paved_force
        : (gravel ? (cycling ? sp.gravel_force : bike.gravel_force)
                  : (cycling ? sp.grass_bicycle_force : sp.grass_powered_force));
    const double pedal_pulse = (cycling && rider.sprinting && stand > 0.1 && (std::abs(rider.speed) < 3.4 || std::abs(rider.steering) > 0.05))
        ? (1.0 + stand * cp.pedal_pulse_amp * std::sin(2.0 * rider.pedal_phase))
        : 1.0;
    const double stand_mul = 1.0 + stand * (bike.frame == "agile" ? sprint.agile_stand_force : sprint.stand_force);
    const double base_force = rider.sprinting
        ? sprint.force * bike.sprint_force * stand_mul * (gravel ? sp.gravel_sprint_force_scale : 1.0)
        : ground_force;
    const double force = (rear_loaded ? rider.throttle : 0.0) * base_force * gearing * transmission_force *
                         rider.skill_force * pedal_pulse + rider.throttle * wake.thrust;
    // On a steep grade a wheel cannot push harder than its remaining
    // contact patch permits. Excess torque spins the tyre, not the bike.
    const double drive = std::min(force * std::sqrt(projection),
        mix(force, std::min({force, rear_limit * projection, along_grip}), steep));
    const double rolling = drag * projection;
    const double thrust = (input.brake && !input.gas) || rider.speed > limit ? 0.0 : drive;
    const double free_accel = thrust - hill_acceleration;
    if (bottomed) {
        // The frame is touching terrain but neither wheel can transmit torque.
        rider.speed = integrate_rolling(rider.speed, -hill_acceleration, rolling, dt);
        rider.lateral_speed += cross_accel * dt;
    } else if (!grounded) {
        rider.speed *= std::exp(-tcr.air_drag * dt);
    } else if (input.brake) {
        const double grass_brake = grass_slowdown > 0.0 ? std::min(grass_slowdown, (rider.speed - limit) / dt) : 0.0;
        const double braking = mix(stopping, std::min(stopping, along_grip), steep);
        apply_braking(rider, free_accel, braking + rolling, grass_brake, rear_loaded, dt, params);
    } else if (rider.speed < 0.0 || steep > 0.0) {
        // The drivetrain speed limit cannot cancel downhill momentum.
        rider.speed = integrate_rolling(rider.speed, free_accel, rolling, dt);
    } else {
        const double gravel_slowdown = cycling
            ? mix(sp.gravel_slowdown_min, sp.gravel_slowdown_max,
                  clamp((bike.grass_slowdown - sp.gravel_grass_slowdown_min) / sp.gravel_grass_slowdown_range, 0.0, 1.0))
            : bike.gravel_slowdown;
        const double extra_wind = std::max(0., wind.drive - rider.speed);
        const double free_force = -hill_acceleration - drag + tr.wind_push*extra_wind*extra_wind;
        if (paved && rider.speed >= limit && free_force > 0.0) {
            rider.speed += dt * free_force;
        } else if (paved && rider.speed > limit && grade < 0.0) {
            rider.speed = std::max(limit, rider.speed + dt * free_force);
        } else if (rider.speed > limit) {
            rider.speed = std::max(limit, rider.speed - dt * (paved ? sp.paved_overspeed_slowdown : (gravel ? gravel_slowdown : grass_slowdown)));
        } else if (grade != 0.0) {
            rider.speed = std::min(limit, integrate_rolling(rider.speed, free_accel, drag, dt));
        } else if (force > drag) {
            rider.speed = std::min(limit, rider.speed + dt * (force - drag));
        } else {
            rider.speed = signum(rider.speed) * std::max(0.0, std::abs(rider.speed) - (drag - force) * dt);
        }
    }

    const double forward = rider.speed < -0.04 ? -1.0 : 1.0;
    const double velocity = std::abs(rider.speed);
    const double speed_factor = clamp(velocity / handling.speed_norm, 0.0, 1.0);
    const double speed_steer_scale = mix(bike.steer_scale, bike.high_steer_scale, speed_factor);
    const double steering_rate = (steer == 0.0
        ? mix(handling.center_rate_low, handling.center_rate_high, speed_factor)
        : mix(handling.steer_rate_low, handling.steer_rate_high, speed_factor)) *
        speed_steer_scale * (1.0 - 0.14 * tuck);
    const double reverse_rate = (steer * rider.steering < 0.0) ? tr.reverse_response : 1.0;
    rider.steering = mix(rider.steering, steer, 1.0 - std::exp(-steering_rate * reverse_rate * (manual ? ar.steer_response : 1.0) * dt));

    const double low = mix(0.55, 1.0, clamp(velocity / 2.1, 0.0, 1.0));
    const double wanted = rider.steering * low * mix(handling.yaw_low, handling.yaw_high, speed_factor) * rider.skill_yaw;
    const double lean_ratio = clamp(std::abs(rider.lean) / cp.trail_lean_fade, 0.0, 1.0);
    double trail_span = 0.0;
    if (rider.brake > cp.trail_brake_min && rider.brake <= cp.trail_brake_max) {
        trail_span = (rider.brake <= cp.trail_brake_peak)
            ? (rider.brake - cp.trail_brake_min) / (cp.trail_brake_peak - cp.trail_brake_min)
            : (cp.trail_brake_max - rider.brake) / (cp.trail_brake_max - cp.trail_brake_peak);
    }
    const double trail_grip_boost = manual ? 1.0 : (1.0 + clamp(trail_span, 0.0, 1.0) * (1.0 - lean_ratio) * cp.trail_turn_in_bonus);
    const double heavy_brake = clamp((rider.brake - cp.high_lean_brake_start) / (1.0 - cp.high_lean_brake_start), 0.0, 1.0);
    const double brake_turn_loss = bike.brake_turn_loss * (1.0 + cp.high_lean_brake_penalty * lean_ratio * heavy_brake);
    const double puddle_mitigate = bike.magic_grip ? tr.glue_wet : bike.puddle_mitigate;
    const double puddle_water = rider.puddle_depth * weather.wetness;
    const double effective_puddle_grip = mix(1.0, mix(sp.puddle_grip_scale, 1.0, puddle_mitigate), puddle_water);
    const double effective_puddle_slip = sp.puddle_slip_added * (1.0 - puddle_mitigate) * puddle_water;
    const double stability = clamp(bike.landing_stability, 0.0, cp.landing_stability_cap);
    const double landing_dip = (rider.landing_recovery > 0.0)
        ? (1.0 - 0.14 * (1.0 - stability) * (rider.landing_recovery / tcr.landing_recovery_time))
        : 1.0;

    auto grip_at = [&](const std::string& surface, const TyreGrip& tyre, double wet_scale) {
        double base = tyre.grass_grip;
        if (surface == "paved") base = tyre.road_grip * wet_scale * mix(1.0, tyre.high_road_grip_scale, speed_factor);
        if (surface == "gravel") base = cycling ? mix(tyre.grass_grip, tyre.road_grip, sp.gravel_grip_blend)
                                                : tyre.gravel_grip * wet_scale;
        return tyre.magic_grip ? std::min(base, tr.glue_grip * (surface == "paved" ? 11.0 : 8.0)) : base;
    };

    const double base_grip = grip_at(turn_surface, bike, wet_grip) * rider.front_material_grip * trail_grip_boost *
                             (1.0 - brake_turn_loss * rider.brake) * effective_puddle_grip *
                             std::lerp(1.0, bike.rain_grip, weather.wetness) * landing_dip * wind.lateral_grip;
    const double turn_speed = std::max(2.75, velocity);
    const bool wet_active = (wet_steering || rider.puddle_depth > 0.01) && grounded;
    const double long_demand = !wet_active
        ? 0.0
        : (input.brake
            ? clamp(rider.brake * (0.95 - 0.25 * bike.wet_brake_mitigate), 0.0, 1.0)
            : (input.gas ? clamp(rider.throttle * (rider.skill == "downshift" ? 0.82 : 0.42), 0.0, 1.0) : 0.0));
    const double available_grip = wheel_grip * base_grip;
    const double lat_demand = clamp(std::abs(wanted) / std::max(1e-4, available_grip / turn_speed), 0.0, 1.35);
    const double combined_load = wet_active ? std::hypot(long_demand * 0.78, lat_demand) : 0.0;
    // A thin film costs little below the tyre limit. Standing water brings
    // the combined braking and cornering penalty in earlier.
    const double film = std::lerp(weather.wetness, 1.0, puddle_water);
    const double onset = std::lerp(1.0, cp.wet_combined_start, film);
    const double combined_excess = std::max(0.0, combined_load - onset) * film;
    const double wet_circle_grip = 1.0 - clamp(combined_excess * cp.wet_combined_grip_loss, 0.0, 0.35);
    const double wet_circle_slip = clamp(combined_excess * cp.wet_combined_slip_gain, 0.0, 0.35);
    const double turn_grip = available_grip * wet_circle_grip;
    const double max_turn = turn_grip / turn_speed;
    const double load = grounded ? (std::abs(wanted) / max_turn) : 0.0;
    const bool flip_lean = grounded && (!recovering || velocity > 0.0) && handling.max_lean > 0.0 &&
                           std::abs(rider.lean) > cp.flip_lean_floor && wanted * rider.lean < 0.0;
    const double flip_amount = flip_lean ? clamp(std::abs(rider.lean) / cp.flip_lean_full, 0.0, 1.0) : 0.0;
    const double sat_start = cp.saturation_start;
    const double turn_ratio = (load <= sat_start)
        ? load
        : std::max(cp.understeer_floor,
                   sat_start + cp.saturation_cap_gain * (1.0 - std::exp(-(load - sat_start) / cp.saturation_span)) -
                   std::max(0.0, load - cp.understeer_start) * cp.understeer_slope * (manual ? ar.sliding_loss : 1.0));
    const double target_yaw = signum(wanted) * max_turn * turn_ratio * forward;
    const double yaw_rate_gain = manual ? handling.yaw_gain : (handling.yaw_gain * mix(1.0, handling.flip_yaw_scale, flip_amount));
    const double lean_rate_gain = handling.lean_gain * mix(1.0, handling.flip_lean_scale, flip_amount);
    const double target_slip = grounded
        ? clamp((load - 0.88) * 0.92 + rider.power_slip + effective_puddle_slip + wet_circle_slip +
                cp.high_lean_brake_slip * lean_ratio * heavy_brake, 0.0, 1.0)
        : 0.0;
    rider.slip = mix(rider.slip, target_slip, 1.0 - std::exp(-8.6 * dt));

    WheelDynamicsStep wstep;
    wstep.dt = dt;
    wstep.velocity = velocity;
    wstep.previous_speed = previous_speed;
    wstep.grounded = grounded;
    wstep.steer = steer;
    wstep.requested_yaw = wanted;
    wstep.cross_accel = cross_accel;
    wstep.slope_load = hill_acceleration * steep;
    wstep.yaw = target_yaw * yaw_rate_gain / handling.yaw_gain;
    wstep.ride_mode = ride_mode;
    wstep.grass = (manual && !paved && !gravel) ? grass_factor : 0.0;
    wstep.front = turn_grip;
    // v8 shares steering wetness across both wheels, even at a road edge.
    // Only a distinct rear tyre samples the drive surface independently.
    const double rear_wet = bike.rear_tyre ? (wet ? wet_grip_scale(params, rear_tyre, weather.grip_scale) : 1.0) : wet_grip;
    const double rear_mitigate = rear_tyre.magic_grip ? tr.glue_wet : rear_tyre.puddle_mitigate;
    const double rear_puddle = mix(1.0, mix(sp.puddle_grip_scale, 1.0, rear_mitigate), puddle_water);
    wstep.rear = grip_at(drive_surface, rear_tyre, rear_wet) * rider.rear_material_grip * rear_puddle * landing_dip;
    wstep.gravity = bike.magic_gravity;
    wstep.wheel_load = wheel_grip;
    wstep.boosting = (rider.skill == "rocket") || rider.sprinting;
    wstep.asymmetry = rider.split_grip;
    wstep.gas = input.gas;
    wstep.brake = input.brake;
    wstep.loose = paved ? film : 1.0;
    wheel_dynamics(rider, wstep, params);

    rider.dynamic_load = rider.grip_load;
    rider.grip_load = grounded ? (std::abs(rider.yaw_rate) * turn_speed / turn_grip) : 0.0;
    if (grounded) rider.heading += rider.yaw_rate * dt;
    rider.heading = ride_math::wrap(rider.heading);

    const double over_scrub = std::max(0.0, load - cp.understeer_start) * cp.over_limit_scrub;
    const double ground_speed = std::hypot(rider.speed, rider.lateral_speed);
    const double slip_angle = std::min(std::abs(rider.slide_angle), kPi - std::abs(rider.slide_angle));
    if (grounded && (velocity > 4.2 || std::abs(rider.lateral_speed) > 4.2) && (rider.slip > 0.04 || over_scrub > 0.0)) {
        const double steer_loss = manual
            ? (rider.slip * ar.load_drag + slip_angle * ar.slide_drag)
            : (rider.slip * 2.30 + over_scrub);
        const double transferred = params.assist_for(ride_mode).grip_blend * rider.brake;
        const double loss = steer_loss * (1.0 - transferred) * dt;
        if (std::abs(rider.slide_angle) > 0.25 || rider.speed * forward < 0.0) {
            const double retain = 1.0 - clamp(loss / std::max(ground_speed, 1e-6), 0.0, 1.0);
            rider.speed *= retain;
            rider.lateral_speed *= retain;
        } else {
            rider.speed -= forward * loss;
        }
    }

    const double bank = (handling.max_lean <= 0.0)
        ? 0.0
        : clamp(std::atan2(std::max(0.0, rider.speed) * rider.yaw_rate, handling.lean_gravity), -handling.max_lean, handling.max_lean);
    rider.lean = mix(rider.lean, bank, 1.0 - std::exp(-lean_rate_gain * dt));

    const double rotated = ramp_range(std::abs(rider.slide_angle), manual ? 0.12 : 0.16, 0.46);
    const double motion_heading = rider.heading - (grounded ? rider.yaw_rate * dt * 0.5 * (1.0 - rotated) : 0.0);
    const double cosine = std::cos(motion_heading);
    const double sine = std::sin(motion_heading);
    const double travel = rider.speed * dt;
    double step_x = cosine * travel - sine * rider.lateral_speed * dt;
    double step_z = sine * travel + cosine * rider.lateral_speed * dt;
    if (rider.rival_drift.x || rider.rival_drift.z) {
        auto& drift = rider.rival_drift;
        step_x += drift.x * dt;
        step_z += drift.z * dt;
        const double decay = std::exp(-5 * dt);
        drift.x *= decay;
        drift.z *= decay;
        if (std::hypot(drift.x, drift.z) < .04) drift = {};
    }
    if (traffic) advance_traffic_impact(rider, step_x, step_z, dt, grounded);

    const double target_x = p.x + step_x;
    const double target_z = p.z + step_z;
    double x = target_x;
    double z = target_z;

    const bool needs_deck = follows_deck && (*on_deck - ground_before > params.flyover_clearance.access_height);
    const double height_before = follows_deck ? (*on_deck - kCityAsphalt) : ground_before;
    const double cliff_from_y = contact ? (height_before + contact->offset) : p.y;

    auto support_at = [&](double px, double pz) -> SupportPoint {
        const double ground = query.ride_elevation(px, pz);
        const auto deck = query.flyover_at(px, pz);
        const double clearance = deck.has_value() ? (*deck - ground) : std::numeric_limits<double>::infinity();
        const bool use_deck = deck.has_value() && (*deck - kCityAsphalt >= ground) &&
                              (follows_deck || clearance <= params.flyover_clearance.access_height);
        return {deck, clearance, use_deck, use_deck ? (*deck - kCityAsphalt) : ground};
    };

    const double max_grass_uphill_grade = params.terrain_step.max_grass_uphill_grade;
    const double max_step_up = params.terrain_step.max_step_up;
    auto terrain_overlap = [&](double px, double pz, double height) {
        return query.terrain_mesh_height(px, pz).value_or(height) - height;
    };
    const double overlap_limit = std::max(max_step_up, terrain_overlap(p.x, p.z, height_before));

    const auto& axles = params.axles_for(rider.vehicle);
    const double tyre_radius = rider.vehicle == VehicleId::Trail ? params.trail_tyre_radius : params.tyre_radius;
    const double trunk_rear = axles[0] - tyre_radius;
    const double trunk_front = axles[1] + tyre_radius;
    const bool is_trail = (rider.vehicle == VehicleId::Trail);
    const WorldQuery::TrunkEnvelope trunk_env{
        is_trail ? 0.32 : 0.35,
        is_trail ? 0.04 : 0.025,
        1.05,
        -0.38,
        0.52,
        is_trail ? 0.10 : 0.08,
        true,
    };

    auto movement_at = [&](double px, double pz, const SupportPoint& support) -> std::string {
        if (!query.in_bounds(px, pz)) return "boundary";
        const double dx = px - p.x;
        const double dz = pz - p.z;
        const double distance = std::hypot(dx, dz);
        const double rise = support.height - height_before;
        auto height_at = [&](double t) {
            return support_at(p.x + dx * t, p.z + dz * t).height;
        };
        if (crosses_terrain_step(distance, height_before, support.height, height_at, params.terrain_step)) {
            return "blocked";
        }
        const std::optional<double> occupied_deck = support.use_deck ? support.deck : std::nullopt;
        const bool flying = !needs_deck && (p.y - support.height > max_step_up || (contact && contact->awaiting_landing));
        // Preserve JS left-to-right evaluation: waterHazardAt called BEFORE !flying check!
        if (query.water_hazard_at(px, pz, occupied_deck) && !flying) return "water";
        if (query.cliff_hazard_at(px, pz, cliff_from_y, occupied_deck)) {
            if (!flying) return rise > 0.0 ? "blocked" : "cliff";
            if (!query.safe_to_ride(px, pz, exploring, true)) return "blocked";
            return "cliff";
        }
        if (needs_deck && !support.deck.has_value()) return "blocked";
        if (needs_deck && support.use_deck) return "clear";
        if (!follows_deck && support.clearance > params.flyover_clearance.access_height &&
            support.clearance < params.flyover_clearance.obstruction_height) {
            return "blocked";
        }
        if (!support.use_deck && terrain_overlap(px, pz, support.height) > overlap_limit) return "blocked";
        if (!support.use_deck && distance > 0.0 && rise > distance * max_grass_uphill_grade &&
            (surface_kind == "grass" || query.surface_kind_at(px, pz, exploring, false) == "grass")) {
            const double probe = max_step_up / (distance * max_grass_uphill_grade);
            if (probe <= 1.0 || height_at(probe) - height_before > max_step_up) {
                // A continuous ramp can spend existing kinetic energy, but a
                // throttle press against a wall cannot start a climb. Check
                // both the local face and the approach so a step stays solid.
                const bool climbing = previous_speed * raw_grade + rider.lateral_speed * cross_grade > 0.0;
                if (!climbing || slope <= max_grass_uphill_grade ||
                    slope > kMaxRampGrade || rise > distance * kMaxRampGrade) return "blocked";
            }
        }
        if (!query.safe_to_ride(px, pz, exploring, true)) return "blocked";
        if (!support.use_deck && !flying) {
            if (query.hits_trunk(p, {px, support.height, pz}, cosine, sine,
                                 trunk_rear, trunk_front, &trunk_env)) return "blocked";
        }
        return "clear";
    };

    const SupportPoint target_support = support_at(x, z);
    std::string movement = movement_at(x, z, target_support);
    double wall_impulse = 0.0;

    if (movement == "blocked") {
        rider.traffic.kick_x = rider.traffic.kick_z = 0;
        const double step_len = std::hypot(step_x, step_z);
        bool slid = false;
        double front_impact = 1.0;
        if (step_len > 1e-5) {
            auto try_slide = [&](double cx, double cz) {
                const SupportPoint cand_support = support_at(cx, cz);
                const std::string probe = movement_at(cx, cz, cand_support);
                if (probe == "blocked") return false;
                x = cx;
                z = cz;
                movement = probe;
                slid = true;
                return true;
            };
            const bool flying_target = !needs_deck && (p.y - target_support.height > max_step_up || (contact && contact->awaiting_landing));
            const auto analytical_n = query.obstacle_normal(
                p, {x, target_support.height, z}, cosine, sine,
                trunk_rear, trunk_front, target_support.use_deck, flying_target, &trunk_env);
            if (analytical_n.has_value()) {
                const double nx = analytical_n->x;
                const double nz_v = analytical_n->z;
                const double dot_into = -(step_x * nx + step_z * nz_v);
                const double impact = dot_into / step_len;
                if (impact > 0.0 && impact < params.wall_slide.dead_stop_impact) {
                    const double tx = step_x + dot_into * nx;
                    const double tz = step_z + dot_into * nz_v;
                    if (std::hypot(tx, tz) > 1e-6 &&
                        (try_slide(p.x + tx, p.z + tz) ||
                         try_slide(p.x + tx + nx * step_len * 0.05, p.z + tz + nz_v * step_len * 0.05))) {
                        front_impact = impact;
                    }
                }
            } else {
                const double axis_ratio = std::sqrt(1.0 - params.wall_slide.dead_stop_impact * params.wall_slide.dead_stop_impact);
                struct AxisCand { double cx, cz, along, perp; };
                std::array<AxisCand, 2> axes = (std::abs(step_x) >= std::abs(step_z))
                    ? std::array<AxisCand, 2>{{{x, p.z, std::abs(step_x), std::abs(step_z)}, {p.x, z, std::abs(step_z), std::abs(step_x)}}}
                    : std::array<AxisCand, 2>{{{p.x, z, std::abs(step_z), std::abs(step_x)}, {x, p.z, std::abs(step_x), std::abs(step_z)}}};
                for (const auto& ax : axes) {
                    if (ax.along > step_len * axis_ratio && try_slide(ax.cx, ax.cz)) {
                        front_impact = ax.perp / step_len;
                        break;
                    }
                }
                if (!slid) {
                    auto blocked_at = [&](double px, double pz) {
                        return movement_at(px, pz, support_at(px, pz)) == "blocked" ? 1.0 : 0.0;
                    };
                    const double eps = std::max(step_len * 1.25, 0.08);
                    const double gx = blocked_at(x + eps, z) - blocked_at(x - eps, z);
                    const double gz = blocked_at(x, z + eps) - blocked_at(x, z - eps);
                    const double g_len = std::hypot(gx, gz);
                    if (g_len > 0.0) {
                        const double nx = gx / g_len;
                        const double nz_v = gz / g_len;
                        const double dot_v = step_x * nx + step_z * nz_v;
                        const double impact = dot_v / step_len;
                        if (impact > 0.0 && impact < params.wall_slide.dead_stop_impact) {
                            const double tx = step_x - dot_v * nx;
                            const double tz = step_z - dot_v * nz_v;
                            if (std::hypot(tx, tz) > 1e-6 &&
                                (try_slide(p.x + tx, p.z + tz) || try_slide(p.x + tx - nx * step_len * 0.05, p.z + tz - nz_v * step_len * 0.05))) {
                                front_impact = impact;
                            }
                        }
                    }
                }
            }
        }
        const double timeline = std::isfinite(clock_sec) ? (clock_sec * 1000.0) : now_ms;
        if (slid) {
            wall_impulse = clamp(front_impact, 0.12, 1.0);
            if (front_impact < params.wall_slide.frontal_threshold) {
                rider.speed *= std::exp(-params.wall_slide.scrape_drag * front_impact * dt);
            } else if (timeline >= rider.wall_until) {
                const double hit_scale = mix(
                    params.wall_slide.frontal_max_scale,
                    params.wall_slide.frontal_min_scale,
                    clamp((front_impact - params.wall_slide.frontal_threshold) / (1.0 - params.wall_slide.frontal_threshold), 0.0, 1.0));
                rider.speed *= hit_scale;
                rider.wall_until = timeline + params.wall_slide.impact_cooldown_ms;
            }
        } else {
            x = p.x;
            z = p.z;
            wall_impulse = 1.0;
            rider.speed = 0.0;
            rider.lateral_speed = 0.0;
            if (ground_speed * std::sqrt(params.chassis_for(rider.vehicle).mass / 110.0) > tr.collision_speed) {
                recover_impact(rider, 0.0, params);
            }
        }
    }

    if (movement == "water" || movement == "cliff") {
        rider.hazard = movement;
    } else {
        rider.hazard = std::nullopt;
    }
    if (movement == "boundary") {
        rider.hazard = "cliff";
        rider.recovery_origin = rider.drop_origin.has_value() ? rider.drop_origin : std::optional<Vec3>(p);
        rider.drop_origin = std::nullopt;
        x = p.x;
        z = p.z;
    }

    double ride_limit=INFINITY;
    if ((traffic || rivals || peers) && collision && !rider.hazard) {
        const auto clear = [&](double px, double pz) { return movement_at(px, pz, support_at(px, pz)) == "clear"; };
        const double time = traffic_clock.value_or(clock_sec), before_x = x, before_z = z;
        const int impacts = rider.traffic.impacts;
        const auto rival_impacts=rider.rival_impacts;
        if (traffic) traffic->resolve(rider, x, z, time, query, params, clear);
        if (peers && peers->collision && before_x==x && before_z==z && impacts==rider.traffic.impacts)
            peers->resolve(rider,x,z,now_ms,clear);
        else if (rivals && before_x == x && before_z == z && impacts == rider.traffic.impacts)
            rivals->resolve(rider, x, z, std::isfinite(time) ? time * 1000 : now_ms, clear);
        // Impact immunity must not let the drivetrain store speed against
        // a vehicle. Limit only motion opposed by the position correction.
        if (dt>0 && (before_x!=x || before_z!=z)) {
            const double opposed=(before_x-x)*cosine+(before_z-z)*sine;
            if (rider.rival_impacts==rival_impacts && rider.speed*opposed>0) {
                const double achieved=((x-p.x)*cosine+(z-p.z)*sine)/dt;
                rider.speed=clamp(achieved,std::min(0.,rider.speed),std::max(0.,rider.speed));
                if (x==p.x && z==p.z) rider.lateral_speed=0;
            }
            // A shove or emergency placement is not wheel travel.
            ride_limit=std::hypot(before_x-p.x,before_z-p.z);
        }
    }
    const SupportPoint next_support = (x == target_x && z == target_z) ? target_support : support_at(x, z);
    rider.surface_kind = query.surface_kind_at(x, z, exploring, next_support.use_deck);
    rider.paved = (rider.surface_kind == "paved");
    const bool held = input.brake && rider.speed == 0.0 && x == p.x && z == p.z;
    const double height_after = next_support.height;

    TerrainContactStepInput tc_in;
    tc_in.previous = contact;
    tc_in.position = p;
    tc_in.x = x;
    tc_in.z = z;
    tc_in.heading = rider.heading;
    tc_in.speed = rider.speed;
    tc_in.center = height_after;
    tc_in.initial_offset = p.y - height_before;
    tc_in.over_deck = next_support.use_deck;
    tc_in.center_surface = rider.surface_kind;
    tc_in.held = held;
    tc_in.lift = rider.lift_velocity;
    tc_in.dt = dt;
    tc_in.vehicle = rider.vehicle;
    tc_in.support_at = [&](double px, double pz) -> SupportPoint {
        if (!needs_deck) return support_at(px, pz);
        SupportPoint s = support_at(px, pz);
        return s.use_deck ? s : next_support;
    };
    tc_in.material_at = [&](double px, double pz, bool use_deck) -> std::string {
        return query.surface_kind_at(px, pz, exploring, use_deck);
    };

    TerrainContact next_contact = step_terrain_contact(tc_in, params);

    if (movement == "cliff" && !rider.drop_origin.has_value() && p.y - height_after > max_step_up) {
        rider.drop_origin = p;
    }
    if (rider.drop_origin.has_value() && next_contact.grounded_support && next_contact.front && next_contact.rear) {
        if (rider.surface_kind == "grass" &&
            query.cliff_hazard_at(x, z, rider.drop_origin->y, next_support.use_deck ? next_support.deck : std::nullopt)) {
            rider.hazard = "cliff";
            rider.recovery_origin = rider.drop_origin;
        }
        rider.drop_origin = std::nullopt;
    }

    rider.lift_velocity = 0.0;
    if (next_contact.front || next_contact.rear) {
        settle_flight(rider, stability, -(contact ? contact->vertical_speed : 0.0), params, next_contact, ride_mode);
        if (next_contact.grounded_support && !rider.hazard.has_value() &&
            query.water_hazard_at(x, z, next_support.use_deck ? next_support.deck : std::nullopt)) {
            rider.hazard = "water";
        }
    } else if (grounded && rider.crash_time == 0.0) {
        begin_flight(rider, input.gas, input.brake, steer);
    }

    rider.terrain_contact = std::move(next_contact);
    rider.has_terrain_contact = true;
    rider.position = rider.terrain_contact.position;
    if (rider.traffic.landing && rider.terrain_contact.grounded_support) {
        rider.speed *= 1 - .24 * rider.terrain_contact.landing;
        rider.traffic.landing = false;
    }

    if (!rider.hazard.has_value() && rider.terrain_contact.landing > 0.15) {
        const double landing_mitigation = 1.0 - stability;
        if (!input.brake && rider.speed > 0.0) {
            rider.speed *= std::max(0.75, 1.0 - tcr.landing_speed_loss * rider.terrain_contact.landing * landing_mitigation);
        }
        rider.landing_recovery = tcr.landing_recovery_time * (1.0 - stability * 0.6);
    }

    const auto& impact = params.terrain_impact;
    const double rise = height_after - height_before;
    const bool edge = (rider.terrain_contact.front || rider.terrain_contact.rear) &&
                      (surface_kind != rider.surface_kind || (puddle && !had_puddle));
    const double surface_impulse = velocity < impact.minimum_speed
        ? 0.0
        : std::max({wheel_impulse, edge ? impact.edge_impulse : 0.0, wall_impulse});
    const bool hard_impact = !recovering && rider.crash_time > 0.0;
    const double impulse = rider.hazard.has_value()
        ? 0.0
        : std::max({rider.terrain_contact.landing, surface_impulse, hard_impact ? 1.0 : 0.0});
    const double impact_decay = std::exp(-impact.decay_rate * dt);
    rider.previous_rise = rise;
    rider.contact_impulse = std::max(impulse, rider.contact_impulse * impact_decay);
    rider.landing_impulse = std::max(rider.hazard.has_value() ? 0.0 : rider.terrain_contact.landing, rider.landing_impulse * impact_decay);
    rider.travel += forward * std::min(ride_limit,std::hypot(x - p.x, grounded ? rise : 0.0, z - p.z));
    return p;
}

JsonValue serialize_rider_step_json(int tick, double physics_step, const Rider& rider) {
    JsonValue obj = JsonValue::make_object();
    obj.set("tick", JsonValue::make_number(static_cast<double>(tick)));
    obj.set("t", JsonValue::make_number(nz(static_cast<double>(tick) * physics_step)));
    obj.set("position", JsonValue::make_array({
        JsonValue::make_number(nz(rider.position.x)),
        JsonValue::make_number(nz(rider.position.y)),
        JsonValue::make_number(nz(rider.position.z)),
    }));
    obj.set("speed", JsonValue::make_number(nz(rider.speed)));
    obj.set("lateralSpeed", JsonValue::make_number(nz(rider.lateral_speed)));
    obj.set("heading", JsonValue::make_number(nz(rider.heading)));
    obj.set("steering", JsonValue::make_number(nz(rider.steering)));
    obj.set("throttle", JsonValue::make_number(nz(rider.throttle)));
    obj.set("brake", JsonValue::make_number(nz(rider.brake)));
    obj.set("brakeHeldFromMotion", JsonValue::make_bool(rider.brake_held_from_motion));
    obj.set("stationaryBrake", JsonValue::make_number(nz(rider.stationary_brake)));
    obj.set("yawRate", JsonValue::make_number(nz(rider.yaw_rate)));
    obj.set("lean", JsonValue::make_number(nz(rider.lean)));
    obj.set("slip", JsonValue::make_number(nz(rider.slip)));
    obj.set("gripLoad", JsonValue::make_number(nz(rider.grip_load)));
    obj.set("dynamicLoad", JsonValue::make_number(nz(rider.dynamic_load)));
    obj.set("frontLoad", JsonValue::make_number(nz(rider.has_front_load ? rider.front_load : 0.0)));
    obj.set("rearLoad", JsonValue::make_number(nz(rider.rear_load)));
    obj.set("frontSlip", JsonValue::make_number(nz(rider.front_slip)));
    obj.set("rearSlip", JsonValue::make_number(nz(rider.rear_slip)));
    obj.set("slideAngle", JsonValue::make_number(nz(rider.slide_angle)));
    obj.set("surfaceKind", JsonValue::make_string(rider.surface_kind));
    obj.set("paved", JsonValue::make_bool(rider.paved));
    if (rider.has_wheel_materials) {
        JsonValue::Array wm;
        for (const auto& m : rider.wheel_materials) {
            wm.push_back(m.has_value() ? JsonValue::make_string(*m) : JsonValue::make_null());
        }
        obj.set("wheelMaterials", JsonValue::make_array(std::move(wm)));
    } else {
        obj.set("wheelMaterials", JsonValue::make_null());
    }
    obj.set("frontMaterialGrip", JsonValue::make_number(nz(rider.front_material_grip)));
    obj.set("rearMaterialGrip", JsonValue::make_number(nz(rider.rear_material_grip)));
    obj.set("inPuddle", JsonValue::make_bool(rider.in_puddle));
    obj.set("puddleDepth", JsonValue::make_number(nz(rider.puddle_depth)));
    obj.set("hazard", rider.hazard.has_value() ? JsonValue::make_string(*rider.hazard) : JsonValue::make_null());
    obj.set("crashTime", JsonValue::make_number(nz(rider.crash_time)));
    obj.set("travel", JsonValue::make_number(nz(rider.travel)));

    if (rider.has_terrain_contact) {
        const auto& c = rider.terrain_contact;
        JsonValue tc = JsonValue::make_object();
        tc.set("front", JsonValue::make_bool(c.front));
        tc.set("rear", JsonValue::make_bool(c.rear));
        tc.set("groundedSupport", JsonValue::make_bool(c.grounded_support));
        tc.set("overDeck", JsonValue::make_bool(c.over_deck));
        tc.set("pitch", JsonValue::make_number(nz(c.pitch)));
        tc.set("verticalSpeed", JsonValue::make_number(nz(c.vertical_speed)));
        tc.set("offset", JsonValue::make_number(nz(c.offset)));
        tc.set("frontGap", JsonValue::make_number(nz(c.front_gap)));
        tc.set("rearGap", JsonValue::make_number(nz(c.rear_gap)));
        tc.set("centerSurface", JsonValue::make_string(c.center_surface));
        tc.set("frontSurface", c.front_surface.has_value() ? JsonValue::make_string(*c.front_surface) : JsonValue::make_null());
        tc.set("rearSurface", c.rear_surface.has_value() ? JsonValue::make_string(*c.rear_surface) : JsonValue::make_null());
        tc.set("landing", JsonValue::make_number(nz(c.landing)));
        obj.set("terrainContact", std::move(tc));
    } else {
        obj.set("terrainContact", JsonValue::make_null());
    }
    return obj;
}

} // namespace forzero
