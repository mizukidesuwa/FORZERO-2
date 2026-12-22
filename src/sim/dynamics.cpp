#include "sim/dynamics.hpp"

#include "core/math.hpp"
#include "sim/rider.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

namespace {

void end_flight(Rider& b) {
    b.airtime = 0.0;
    b.air_pitch = 0.0;
    b.air_yaw = 0.0;
    b.held_turn = 0.0;
    b.held_gas = false;
    b.held_brake = false;
}

void release_grip(Rider& b, const SimParams& params) {
    b.lateral_speed = 0.0;
    b.lateral_force = 0.0;
    b.slide_angle = 0.0;
    b.front_slip = 0.0;
    b.rear_slip = 0.0;
    b.brake_lock = 0.0;
    // FORZERO-6 clears the suspension object on impact. Playback also samples the
    // axle travel on that tick, before update_suspension builds the next state.
    b.suspension = {};
    b.has_suspension = false;
    end_flight(b);
    b.tip_timer = 0.0;
    b.pivot_time = 0.0;
    b.foot_step = 0.0;
    b.accel = 0.0;
    b.slip = 0.0;
    b.yaw_rate = 0.0;
    b.grip_load = 0.0;
    b.front_load = params.chassis_for(b.vehicle).front;
    b.has_front_load = true;
}

void step_spring(
    AxleState& axle,
    double gap,
    double landing,
    double transfer,
    double stroke,
    double omega,
    double damping,
    double dt,
    const SimParams& params) {
    const auto& ar = params.axle_rules;
    const double extension = clamp(gap / params.terrain_contact.contact_travel, 0.0, 1.0);
    const double target = stroke * (transfer * ar.braking_stiffness - extension * 0.5);
    const double velocity = axle.rate + landing * omega * stroke;
    axle.rate = velocity + dt * (omega * omega * (target - axle.travel) - 2.0 * damping * omega * velocity);
    axle.travel = clamp(axle.travel + axle.rate * dt, -stroke * 0.5, stroke * 0.5);
    if (std::abs(axle.travel) == stroke * 0.5 && axle.rate * axle.travel > 0.0) axle.rate = 0.0;
    axle.contact = 1.0 - ar.travel_loss * extension +
                   clamp(axle.rate / (omega * stroke), -ar.max_damping_loss, ar.max_compression_gain);
    axle.brake_use = 0.0;
}

double brake_at_axle(
    AxleState& axle,
    double demand,
    double normal,
    double grip,
    double lateral,
    double lock,
    const AxleRules& ar) {
    if (normal == 0.0) return 0.0;
    const double limit = grip * axle.contact;
    const double available = normal * std::sqrt(std::max(0.05, limit * limit - lateral * lateral));
    axle.brake_use = demand / std::max(0.05, normal * limit);
    const double slip = clamp((demand / std::max(0.05, available) - ar.lock_threshold) * 2.0, 0.0, 1.0);
    return std::min(demand, available) * (1.0 - slip * lock * ar.brake_slide_loss);
}

double trail_power(const Rider& b, bool loose, double power) {
    const double throttle = b.throttle * clamp((std::abs(b.steering) - 0.27) * 1.65, 0.0, 1.0);
    const double boost = (b.skill == "rocket") ? 0.83 : (b.power_slip * 3.6);
    const double excess = (b.vehicle == VehicleId::Bike && !loose) ? 0.0 : clamp(power - 0.72, 0.0, 0.35);
    return throttle * clamp(boost + excess, 0.0, 1.0) * (loose ? 1.0 : 0.48);
}

double air_angle(double angle, double active, double held, double step, double limit, double assist, double dt, double trim_response) {
    if (active != 0.0) return wrap_angle(angle + active * step);
    if (held == 0.0) return wrap_angle(angle * std::exp(-assist * dt));
    const double trim = clamp(angle + held * step, -limit, limit);
    return std::abs(angle) <= limit ? trim : mix(angle, trim, blend_rate(trim_response, dt));
}

} // namespace

double trail_gear_speed(const BikeTuning& bike,int gear,const SimParams& params) {
    return params.traction.stock_redline_speed(gear)/bike.trail.reduction[gear];
}

bool shift_trail(Rider& rider,int direction,const SimParams& params) {
    if(rider.vehicle!=VehicleId::Trail || !rider.bike.trail.manual_start || !rider.bike.drive_enabled ||
       rider.shift>0 || (direction!=1 && direction!=-1)) return false;
    const int gear=rider.gear+direction;
    if(gear<0 || gear>=int(params.traction.gears.size())) return false;
    rider.gear=gear;
    rider.shift=params.traction.shift_time;
    return true;
}

double transmission(Rider& rider, double dt, const SimParams& params) {
    const double speed = std::abs(rider.speed);
    if (rider.vehicle == VehicleId::Bike) {
        return 1.0 - 0.12 * clamp((rider.cadence - 160.0) / 65.0, 0.0, 1.0);
    }
    const auto& bike=rider.bike;
    if(!bike.drive_enabled) {
        rider.gear=0;
        rider.shift=0;
        rider.rpm=0;
        return 0;
    }
    const auto& rules = params.traction;
    const auto& drive=bike.trail;
    const int gear = rider.gear;
    rider.shift = std::max(0.0, rider.shift - dt);
    if (!drive.manual_start && rider.shift == 0.0) {
        const bool up = gear+1<int(rules.gears.size()) && speed>trail_gear_speed(bike,gear,params);
        const bool down = gear>0 && speed<trail_gear_speed(bike,gear-1,params)-rules.downshift_gap;
        rider.gear = gear + (up ? 1 : 0) - (down ? 1 : 0);
        if (rider.gear != gear) rider.shift = rules.shift_time;
    }
    const double next_gear_speed=trail_gear_speed(bike,rider.gear,params);
    const double revs = clamp((speed + (rider.skill == "downshift" ? 2.2 : 0.0)) / next_gear_speed, 0.0, 1.0);
    rider.rpm = TrailDrive::idle_rpm + (TrailDrive::redline_rpm-TrailDrive::idle_rpm) * revs;
    double force=(1.0 - 0.12 * (1.0 - revs) * (1.0 - revs)) * (rider.shift > 0.0 ? 0.6 : 1.0);
    if(drive.low_torque!=1 || drive.high_torque!=1)
        force*=mix(drive.low_torque,drive.high_torque,revs*revs);
    if(drive.custom_ratios) force*=drive.reduction[rider.gear];
    if(drive.manual_start) {
        // No forced downshifts. A tall launch bogs, a short gear runs out
        // of thrust above redline. Neither directly clips downhill speed.
        if(rider.gear>0) {
            const double lower=trail_gear_speed(bike,rider.gear-1,params);
            force*=clamp((speed+rules.gears[1])/(lower+rules.gears[1]),.15,1.);
        }
        if(rider.gear+1<int(rules.gears.size()))
            force*=clamp(1.-(speed-next_gear_speed)/rules.downshift_gap,0.,1.);
    }
    return force;
}

void begin_flight(Rider& rider, bool gas, bool brake, double steer) {
    rider.held_gas = gas;
    rider.held_brake = brake;
    rider.held_turn = signum(steer);
}

void recover_impact(Rider& rider, double retained, const SimParams& params) {
    rider.speed = std::max(0.0, rider.speed) * retained;
    if (rider.crash_time != 0.0) return;
    release_grip(rider, params);
    rider.crash_time = params.traction.recovery;
}

void clear_motion(Rider& rider, const SimParams& params) {
    release_grip(rider, params);
    rider.front_lift = 0.0;
    rider.rear_lift = 0.0;
    rider.chair_roll = 0.0;
    rider.crash_time = 0.0;
    rider.lean = 0.0;
}

SuspensionState& update_suspension(
    Rider& rider,
    double dt,
    const std::string& spring_type,
    const TerrainContact* contact,
    const SimParams& params) {
    if (!rider.has_suspension) {
        rider.suspension = SuspensionState{};
        rider.has_suspension = true;
    }
    const auto& profile = params.suspension_for(rider.vehicle);
    const auto& car = params.chassis_for(rider.vehicle);
    const auto& ar = params.axle_rules;
    const auto& response=rider.bike.trail.suspension;
    const double scale=ar.spring_rate(spring_type)*response[0].frequency;
    const double current_front_load = rider.has_front_load ? rider.front_load : car.front;
    const double transfer = current_front_load - car.front;
    const double stroke = profile.travel / scale;
    const double omega = profile.omega * scale;
    step_spring(
        rider.suspension.front,
        contact ? contact->front_gap : 0.0,
        (contact && contact->front) ? contact->landing : 0.0,
        transfer, stroke, omega, profile.damping*response[0].damping, dt, params);
    const double rear_scale=ar.spring_rate(spring_type,rider.bike.trail.rear_spring)*response[1].frequency;
    step_spring(
        rider.suspension.rear,
        contact ? contact->rear_gap : 0.0,
        (contact && contact->rear) ? contact->landing : 0.0,
        -transfer, profile.travel/rear_scale, profile.omega*rear_scale, profile.damping*response[1].damping, dt, params);
    return rider.suspension;
}

double axle_braking(
    const Rider& rider,
    SuspensionState& state,
    RideMode mode,
    double front_demand,
    double rear_demand,
    double front_grip,
    double rear_grip,
    bool front_loaded,
    bool rear_loaded,
    const SimParams& params) {
    const auto& assist = params.assist_for(mode);
    const auto& ar = params.axle_rules;
    const double load = rider.has_front_load ? rider.front_load : params.chassis_for(rider.vehicle).front;
    const double lateral = std::abs(rider.lateral_force);
    const double balance = (front_loaded && rear_loaded && mode != RideMode::Standard)
        ? 1.0 - ramp_range(rider.brake, ar.balance_limit, 1.0)
        : 0.0;
    // Manual splits and independently fitted brakes use the same tyre limits
    // even in standard mode. A rear-only bike reserves zero share for the front.
    const auto& bike = rider.bike;
    const bool rear_only = bike.independent_brakes && bike.independent_brakes->front.power == 0;
    const double bias = bike.front_brake_share > 0.0 || rear_only ? bike.front_brake_share
        : mix(params.suspension_for(rider.vehicle).brake_bias, load, balance);
    const double front_request = front_demand * bias;
    const double rear_request = rear_demand * (1.0 - bias);
    const double front = brake_at_axle(state.front, front_request, front_loaded ? load : 0.0, front_grip, lateral, assist.brake_lock, ar);
    const double rear = brake_at_axle(state.rear, rear_request, rear_loaded ? (1.0 - load) : 0.0, rear_grip, lateral, assist.brake_lock, ar);
    // Keep the v8 rounding order for paired brakes. On a split build the
    // low-speed assist may only use requests from wheels touching ground.
    const double demand = bike.independent_brakes
        ? (front_loaded ? front_request : 0.0) + (rear_loaded ? rear_request : 0.0) : front_demand;
    return mix(demand, front + rear, (bike.uses_axle_brakes() ? 1.0 : assist.grip_blend) * clamp(rider.speed / 2.0, 0.0, 1.0));
}

void wheel_dynamics(Rider& b, const WheelDynamicsStep& s, const SimParams& params) {
    const double dt = s.dt;
    const double v = s.velocity;
    const auto& car = params.chassis_for(b.vehicle);
    const auto& assist = params.assist_for(s.ride_mode);
    const auto& ar = params.axle_rules;
    const auto& rules = params.traction;
    const auto& axles = params.axles_for(b.vehicle);
    const double back = axles[0];
    const double front = axles[1];
    const double wheelbase = front - back;

    if (b.crash_time != 0.0) {
        b.crash_time = (b.crash_time <= dt + 1e-9) ? 0.0 : (b.crash_time - dt);
        b.speed = s.previous_speed * std::exp(-rules.recovery_drag * dt);
        const double t = clamp((rules.recovery - b.crash_time) / rules.steering_recovery, 0.0, 1.0);
        const double rolling = s.grounded ? clamp(b.speed / rules.walk_speed, 0.0, 1.0) : 0.0;
        const double yaw = s.yaw * rolling * t * t * (3.0 - 2.0 * t);
        b.yaw_rate = rolling != 0.0 ? mix(b.yaw_rate, yaw, blend_rate(car.response, dt)) : 0.0;
        b.slip = 0.0;
        b.front_lift *= std::exp(-10.0 * dt);
        b.rear_lift *= std::exp(-12.0 * dt);
        return;
    }

    if (!s.grounded) {
        b.airtime += dt;
        const double authority = clamp((b.airtime - rules.trick_delay) * rules.trick_ramp, 0.0, 1.0);
        if (!s.gas) b.held_gas = false;
        if (!s.brake) b.held_brake = false;
        if (signum(s.steer) != b.held_turn) b.held_turn = 0.0;
        const double pitch = static_cast<double>((s.gas && !b.held_gas) ? 1 : 0) - static_cast<double>((s.brake && !b.held_brake) ? 1 : 0);
        const double trim = static_cast<double>(b.held_gas ? 1 : 0) - static_cast<double>(b.held_brake ? 1 : 0);
        b.air_pitch = air_angle(b.air_pitch, pitch, trim, authority * rules.air_pitch * dt, rules.trim_pitch, assist.air_return, dt, rules.trim_response);
        b.air_yaw = air_angle(b.air_yaw, b.held_turn != 0.0 ? 0.0 : s.steer, b.held_turn != 0.0 ? s.steer : 0.0,
                              authority * rules.air_yaw * dt, rules.trim_yaw, assist.air_return, dt, rules.trim_response);
        b.lateral_speed *= std::exp(-params.terrain_contact.air_drag * dt);
        b.yaw_rate *= std::exp(-16.0 * dt);
        b.grip_load = 0.0;
        return;
    }

    const double accel = (b.speed - s.previous_speed) / dt;
    b.accel = mix(b.accel, clamp(accel, -15.0, 13.0), blend_rate(17.0, dt));
    const double cog = car.cog + assist.grip_blend * (b.stand * ar.standing_rise - b.tuck * ar.tucked_drop);
    const double load = clamp(car.front - cog * b.accel / (9.81 * wheelbase), 0.045, 0.955);
    const double prev_front_load = b.has_front_load ? b.front_load : car.front;
    b.front_load = mix(prev_front_load, load, blend_rate(12.0, dt));
    b.has_front_load = true;

    const double brake_demand = b.brake * clamp(v / 2.0, 0.0, 1.0);
    const double angle = std::abs(b.lean);
    const double rear_power = b.throttle * std::max(0.0, b.accel) / std::max(3.0, s.rear);
    const bool manual = s.ride_mode != RideMode::Standard;
    const double transfer = b.front_load - car.front;
    const double front_scale = clamp(1.0 + transfer * 0.48, 0.72, 1.2);
    const double rear_scale = clamp(1.0 - transfer * (manual ? ar.load_sensitivity : 0.8), 0.6, 1.25);

    const double front_use = b.has_suspension ? b.suspension.front.brake_use : 0.0;
    const double rear_use = b.has_suspension ? b.suspension.rear.brake_use : 0.0;
    const double speed_blend = assist.grip_blend * clamp(v / 2.0, 0.0, 1.0);
    const double brake_blend = b.bike.uses_axle_brakes() && s.brake ? clamp(v / 2.0, 0.0, 1.0) : speed_blend;
    const double assisted_lock = clamp((brake_demand * 9.4 / std::max(1.0, s.front) - 0.86) * 1.6, 0.0, 1.0);
    const double lock = mix(assisted_lock, clamp((std::max(front_use, rear_use) - ar.lock_threshold) * 2.0, 0.0, 1.0), brake_blend);
    b.brake_lock = mix(b.brake_lock, lock * assist.brake_lock, blend_rate(21.0, dt));

    const auto& brakes = b.bike.independent_brakes;
    const double front_demand = brakes && !brakes->front.power ? 0.0
        : mix(brake_demand * (0.55 + angle * 0.45) + b.brake_lock * 0.16, front_use, brake_blend);
    const double drive_slip = trail_power(b, s.loose, rear_power);
    const double rear_brake = brakes && !brakes->rear.power ? 0.0
        : mix(brake_demand * (0.43 + b.front_load * 0.29), rear_use, brake_blend);
    const double rear_demand = rear_brake + rear_power * 0.62 +
                               b.power_slip + (s.boosting ? 0.19 * std::abs(b.steering) : 0.0);
    const double airborne_grip = s.gravity ? (1.0 - rules.gravity_lift) : 1.0;
    auto capacity = [](double longitudinal) {
        return std::sqrt(std::max(0.10, 1.0 - longitudinal * longitudinal));
    };
    const double front_contact = b.has_suspension ? b.suspension.front.contact : 1.0;
    const double rear_contact = b.has_suspension ? b.suspension.rear.contact : 1.0;
    b.front_grip = s.front * front_scale * capacity(front_demand) * airborne_grip * mix(1.0, front_contact, speed_blend);
    b.rear_grip = s.rear * rear_scale * capacity(rear_demand) * airborne_grip * mix(1.0, rear_contact, speed_blend);

    const double speed = std::max(2.0, v);
    const double side = b.lateral_speed;
    b.rear_slip_angle = std::atan2(side + back * b.yaw_rate, speed);
    b.front_slip_angle = std::atan2(side + front * b.yaw_rate, speed) - std::atan2(s.yaw * wheelbase, speed);

    const double desired = std::abs(s.yaw) * v;
    const double front_excess = clamp((desired / std::max(1.0, b.front_grip) - 0.90) * 1.3, 0.0, 1.0);
    const double braking_slip = manual ? std::max(0.0, transfer) * std::min(1.0, rear_use) * ar.brake_slip : 0.0;
    const double rear_excess = clamp(
        braking_slip + (desired / std::max(1.0, b.rear_grip) - 0.88) * 1.6 +
        b.power_slip + std::max(0.0, rear_demand - 0.91) +
        std::max(0.0, std::abs(b.rear_slip_angle) - std::abs(std::atan2(back * b.yaw_rate, speed)) - 0.05) * (s.loose ? 1.35 : 0.5) +
        drive_slip * 0.32,
        0.0, 1.0);
    b.front_slip = mix(b.front_slip, front_excess, blend_rate(15.0, dt));
    b.rear_slip = mix(b.rear_slip, rear_excess, blend_rate(assist.slip_rate, dt));

    const double weight = clamp((v - 1.4) / 4.2, 0.0, 1.0);
    const double overload = clamp(std::max(0.0, b.rear_slip - b.front_slip * 0.7) + drive_slip, 0.0, 1.0) * weight;
    const double turn = clamp(s.yaw, -b.front_grip / speed, b.front_grip / speed);
    const double steer_balance = mix(s.yaw, turn, weight) * (1.0 - 0.1 * b.front_slip + overload * car.slide * assist.yaw_gain);
    const bool counter = signum(side) == signum(s.steer);
    const double traction_align = (counter ? 1.45 : 1.0) * assist.self_align;
    const double correcting = clamp(side * traction_align * 0.20, -0.72, 0.72) * weight;
    const bool walking = v < 0.13 && !s.gas;
    b.pivot_time = (walking && s.steer != 0.0) ? (b.pivot_time + dt) : 0.0;
    const double pivot = clamp((b.pivot_time - rules.walk_delay) * 5.0, 0.0, 1.0);
    b.foot_step = pivot * (0.78 + 0.22 * std::sin(b.pivot_time * 12.0));
    const double low_yaw = walking
        ? car.pivot * s.steer * pivot * (0.38 + 0.62 * b.foot_step)
        : steer_balance * clamp(v / rules.walk_speed, 0.0, 1.0);
    const double yaw = low_yaw + correcting;
    const double response = car.response * (manual ? ar.steer_response : 1.0);
    b.yaw_rate = mix(b.yaw_rate, yaw, blend_rate(response * (1.0 - 0.22 * overload), dt));

    const double available = (b.front_grip * b.front_load + b.rear_grip * (1.0 - b.front_load)) * s.wheel_load;
    const double inertia = b.speed * b.yaw_rate;
    const double damp = (s.loose ? assist.loose : assist.damping) * (counter ? 1.55 : 1.0) *
                        (1.0 - overload * (manual ? ar.sliding_loss : 0.8));
    const double steer_scrub = clamp(b.front_slip_angle * signum(s.yaw) * -1.0, 0.0, 0.45);
    const double demand = manual ? mix(inertia, turn * b.speed, b.front_load) : inertia;
    const double rear_share = manual ? (1.0 - b.front_load) : 1.0;
    const double target = demand * (1.0 - overload * rear_share * 0.92 - steer_scrub * b.front_slip * 0.21) - side * damp;
    const double max_force = available * (1.0 - 0.23 * b.rear_slip * rear_share);
    const double rear_breakaway = drive_slip * signum(s.yaw) * weight * assist.power_slide;
    b.lateral_force = mix(b.lateral_force, clamp(target, -max_force, max_force), blend_rate(car.response * (manual ? ar.force_response : 0.89), dt));

    const double grass_drag = side * s.grass * ar.grass_resistance;
    const double lateral = side + dt * (b.lateral_force - inertia - rear_breakaway - grass_drag);
    const double max_side = v * std::sin(rules.max_slide);
    b.lateral_speed = clamp(lateral, -max_side, max_side) * mix(std::exp(-24.0 * dt), 1.0, weight);
    b.slide_angle = std::atan2(b.lateral_speed, speed);
    b.grip_load = std::abs(inertia) / std::max(0.1, available);
    b.slip = std::max({b.slip, std::abs(b.slide_angle), b.rear_slip * 0.73, b.front_slip * 0.72, b.brake_lock});
    b.front_lift = mix(b.front_lift, clamp((b.accel + (s.boosting ? 1.4 : 0.0) * clamp(1.0 - v / 8.0, 0.0, 1.0) - car.wheelie) * 0.085, 0.0, 0.44), blend_rate(10.0, dt));
    b.rear_lift = mix(b.rear_lift, clamp((-b.accel - car.stop) * 0.085, 0.0, 0.34), blend_rate(12.0, dt));
    b.chair_roll = mix(b.chair_roll, 0.0, blend_rate(7.0, dt));

    const double tip_angle = (s.ride_mode == RideMode::Pro) ? rules.pro_two_wheel_tip_angle : assist.tip_angle;
    const bool tipping = v > 5.0 && std::abs(b.slide_angle) > tip_angle;
    b.tip_timer = tipping ? (b.tip_timer + dt) : std::max(0.0, b.tip_timer - dt * 3.0);
    if (b.tip_timer >= rules.tip_time) {
        recover_impact(b, rules.slide_retention, params);
    }
}

void settle_flight(Rider& b, double stability, double impact, const SimParams& params) {
    if (b.airtime == 0.0) return;
    const auto& rules = params.traction;
    const double yaw = b.air_yaw;
    const double pitch = b.air_pitch;
    if (b.airtime > rules.trick_delay && b.speed > 2.0) {
        const double side = b.lateral_speed;
        const double error = std::max(std::abs(yaw), std::abs(pitch)) - rules.crash_angle - stability;
        if (error > 0.0) {
            b.heading = wrap_angle(b.heading + std::atan2(side, b.speed));
            recover_impact(b, mix(rules.landing_retention, rules.landing_min_retention, clamp(error / 2.0, 0.0, 1.0)), params);
        } else {
            b.heading = wrap_angle(b.heading + yaw);
            b.lateral_speed = side * std::cos(yaw) - b.speed * std::sin(yaw);
            b.speed = b.speed * std::cos(yaw) + side * std::sin(yaw);
            if (impact > rules.landing_speed) {
                b.lift_velocity = std::min(2.4, impact * rules.rebound * (1.0 - stability));
            }
        }
    }
    end_flight(b);
}

} // namespace forzero
