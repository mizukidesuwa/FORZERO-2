#include "sim/params.hpp"

#include "core/json.hpp"

#include <cmath>
#include <stdexcept>

namespace forzero {

namespace {

RideAssistParams parse_assist(const JsonValue& j) {
    RideAssistParams a;
    a.air_return = j.at("airReturn").as_number();
    a.brake_lock = j.at("brakeLock").as_number();
    a.slip_rate = j.at("slipRate").as_number();
    a.yaw_gain = j.at("yawGain").as_number();
    a.self_align = j.at("selfAlign").as_number();
    a.damping = j.at("damping").as_number();
    a.loose = j.at("loose").as_number();
    a.power_slide = j.at("powerSlide").as_number();
    a.tip_angle = j.at("tipAngle").as_number();
    a.grip_blend = j.at("gripBlend").as_number();
    return a;
}

} // namespace

SimParams load_sim_params(const std::string& params_json_path) {
    JsonValue root = parse_json_file(params_json_path);
    SimParams p;

    // clock
    const auto& clock = root.at("clock");
    p.clock.physics_step = clock.at("PHYSICS_STEP").as_number();
    p.clock.step_ms = clock.at("STEP_MS").as_number();
    p.clock.countdown_ticks = clock.at("COUNTDOWN_TICKS").as_int();

    // course
    const auto& course = root.at("course");
    p.course.id = course.at("id").as_string();
    p.course.name = course.at("name").as_string();
    p.course.campus = course.at("campus").as_string();
    p.course.map_revision = course.at("mapRevision").as_string();
    const auto& sp = course.at("spawn").as_array();
    p.course.spawn = {sp[0].as_number(), sp[1].as_number(), sp[2].as_number()};
    p.course.heading = course.at("heading").as_number();
    p.course.length = course.at("length").as_number();
    p.course.start_distance = course.at("startDistance").as_number();
    p.course.flyover = course.bool_or("flyover", false);

    // stockBike
    const auto& b = root.at("stockBike");
    p.stock_bike.tyres = b.at("tyres").as_string();
    p.stock_bike.gears = b.at("gears").as_string();
    p.stock_bike.brakes = b.at("brakes").as_string();
    p.stock_bike.frame = b.at("frame").as_string();
    p.stock_bike.sprint = b.at("sprint").as_string();
    p.stock_bike.tyre_road_scale = b.number_or("tyreRoadScale", 1.0);
    p.stock_bike.road_speed = b.at("roadSpeed").as_number();
    p.stock_bike.uphill_loss_scale = b.at("uphillLossScale").as_number();
    p.stock_bike.sprint_speed = b.at("sprintSpeed").as_number();
    p.stock_bike.grass_speed = b.at("grassSpeed").as_number();
    p.stock_bike.force = b.at("force").as_number();
    p.stock_bike.high_force = b.at("highForce").as_number();
    p.stock_bike.road_grip = b.at("roadGrip").as_number();
    p.stock_bike.high_road_grip_scale = b.number_or("highRoadGripScale", 1.0);
    p.stock_bike.grass_grip = b.at("grassGrip").as_number();
    p.stock_bike.corner_pace = b.at("cornerPace").as_number();
    p.stock_bike.rolling = b.at("rolling").as_number();
    p.stock_bike.grass_rolling = b.at("grassRolling").as_number();
    p.stock_bike.grass_slowdown = b.at("grassSlowdown").as_number();
    p.stock_bike.brake_power = b.at("brakePower").as_number();
    p.stock_bike.brake_turn_loss = b.at("brakeTurnLoss").as_number();
    p.stock_bike.steer_scale = b.at("steerScale").as_number();
    p.stock_bike.high_steer_scale = b.number_or("highSteerScale", p.stock_bike.steer_scale);
    p.stock_bike.sprint_force = b.at("sprintForce").as_number();
    p.stock_bike.sprint_drain = b.at("sprintDrain").as_number();
    p.stock_bike.sprint_recover = b.at("sprintRecover").as_number();
    p.stock_bike.wet_mitigate = b.at("wetMitigate").as_number();
    p.stock_bike.wet_brake_mitigate = b.at("wetBrakeMitigate").as_number();
    p.stock_bike.rain_grip = b.at("rainGrip").as_number();
    p.stock_bike.gravel_ratio = b.at("gravelRatio").as_number();
    p.stock_bike.puddle_mitigate = b.at("puddleMitigate").as_number();
    p.stock_bike.landing_stability = b.at("landingStability").as_number();
    p.stock_bike.offroad_recovery_scale = b.at("offroadRecoveryScale").as_number();
    p.stock_bike.illegal = b.at("illegal").as_bool();
    p.stock_bike.magic_grip = b.at("magicGrip").as_bool();
    p.stock_bike.rocket_boost = b.at("rocketBoost").as_bool();
    p.stock_bike.magic_gravity = b.at("magicGravity").as_bool();
    p.stock_bike.magic_energy = b.at("magicEnergy").as_bool();
    p.stock_bike.side_wind = b.at("sideWind").as_bool();

    // controls
    const auto& ctrl = root.at("controls");
    auto parse_handling = [](const JsonValue& h) {
        VehicleHandling vh;
        vh.speed_norm = h.at("speedNorm").as_number();
        vh.steer_rate_low = h.at("steerRateLow").as_number();
        vh.steer_rate_high = h.at("steerRateHigh").as_number();
        vh.center_rate_low = h.at("centerRateLow").as_number();
        vh.center_rate_high = h.at("centerRateHigh").as_number();
        vh.yaw_low = h.at("yawLow").as_number();
        vh.yaw_high = h.at("yawHigh").as_number();
        vh.yaw_gain = h.at("yawGain").as_number();
        vh.lean_gain = h.at("leanGain").as_number();
        vh.max_lean = h.at("maxLean").as_number();
        vh.lean_gravity = h.at("leanGravity").as_number();
        vh.brake_base = h.at("brakeBase").as_number();
        vh.wind_gust_scale = h.at("windGustScale").as_number();
        vh.flip_yaw_scale = h.at("flipYawScale").as_number();
        vh.flip_lean_scale = h.at("flipLeanScale").as_number();
        return vh;
    };
    const auto& vh_map = ctrl.at("vehicleHandling");
    p.bike_handling = parse_handling(vh_map.at("bike"));
    if (vh_map.has("trail")) {
        p.trail_handling = parse_handling(vh_map.at("trail"));
    } else {
        p.trail_handling = {23.0, 14.8, 8.2, 19.0, 14.8, 1.82, 1.12, 12.8, 7.4, 0.628, 12.5, 8.8, 0.80, 0.62, 0.70};
    }

    const auto& cp = ctrl.at("corneringPhysics");
    p.cornering.flip_lean_floor = cp.at("flipLeanFloor").as_number();
    p.cornering.flip_lean_full = cp.at("flipLeanFull").as_number();
    p.cornering.saturation_start = cp.at("saturationStart").as_number();
    p.cornering.saturation_span = cp.at("saturationSpan").as_number();
    p.cornering.saturation_cap_gain = cp.at("saturationCapGain").as_number();
    p.cornering.understeer_start = cp.at("understeerStart").as_number();
    p.cornering.understeer_slope = cp.at("understeerSlope").as_number();
    p.cornering.understeer_floor = cp.at("understeerFloor").as_number();
    p.cornering.over_limit_scrub = cp.at("overLimitScrub").as_number();
    p.cornering.chair_over_limit_scrub = cp.at("chairOverLimitScrub").as_number();
    p.cornering.trail_brake_min = cp.at("trailBrakeMin").as_number();
    p.cornering.trail_brake_peak = cp.at("trailBrakePeak").as_number();
    p.cornering.trail_brake_max = cp.at("trailBrakeMax").as_number();
    p.cornering.trail_lean_fade = cp.at("trailLeanFade").as_number();
    p.cornering.trail_turn_in_bonus = cp.at("trailTurnInBonus").as_number();
    p.cornering.high_lean_brake_start = cp.at("highLeanBrakeStart").as_number();
    p.cornering.high_lean_brake_penalty = cp.at("highLeanBrakePenalty").as_number();
    p.cornering.high_lean_brake_slip = cp.at("highLeanBrakeSlip").as_number();
    p.cornering.pedal_pulse_amp = cp.at("pedalPulseAmp").as_number();
    p.cornering.wet_combined_start = cp.at("wetCombinedStart").as_number();
    p.cornering.wet_combined_grip_loss = cp.at("wetCombinedGripLoss").as_number();
    p.cornering.wet_combined_slip_gain = cp.at("wetCombinedSlipGain").as_number();
    p.cornering.landing_stability_cap = cp.at("landingStabilityCap").as_number();

    const auto& br = ctrl.at("brakingControls");
    p.braking.engage_rate = br.at("engageRate").as_number();
    p.braking.digital_light_rate = br.at("digitalLightRate").as_number();
    p.braking.digital_firm_rate = br.at("digitalFirmRate").as_number();
    p.braking.digital_threshold_rate = br.at("digitalThresholdRate").as_number();
    p.braking.digital_light_end = br.at("digitalLightEnd").as_number();
    p.braking.digital_firm_end = br.at("digitalFirmEnd").as_number();
    p.braking.digital_threshold_end = br.at("digitalThresholdEnd").as_number();
    p.braking.release_rate = br.at("releaseRate").as_number();
    p.braking.initial_bite = br.at("initialBite").as_number();
    p.braking.forward_stop_speed = br.at("forwardStopSpeed").as_number();
    p.braking.reverse_hold_seconds = br.at("reverseHoldSeconds").as_number();
    p.braking.max_reverse_speed = br.at("maxReverseSpeed").as_number();
    p.braking.reverse_acceleration = br.at("reverseAcceleration").as_number();

    const auto& ws = ctrl.at("wallSlidePhysics");
    p.wall_slide.dead_stop_impact = ws.at("deadStopImpact").as_number();
    p.wall_slide.frontal_threshold = ws.at("frontalThreshold").as_number();
    p.wall_slide.scrape_drag = ws.at("scrapeDrag").as_number();
    p.wall_slide.frontal_min_scale = ws.at("frontalMinScale").as_number();
    p.wall_slide.frontal_max_scale = ws.at("frontalMaxScale").as_number();
    p.wall_slide.impact_cooldown_ms = ws.at("impactCooldownMs").as_number();

    const auto& ks = ctrl.at("keyboardSteering");
    p.keyboard_steering.precision_ms = ks.at("precisionMs").as_number();
    p.keyboard_steering.precision_steer = ks.at("precisionSteer").as_number();
    p.keyboard_steering.full_steer_ms = ks.at("fullSteerMs").as_number();

    const auto& steer = ctrl.at("touchSteering");
    const auto& pedals = ctrl.at("touchPedals");
    p.touch_buttons = {steer.at("fullMs").as_number(), steer.at("reverseMs").as_number(),
                       steer.at("reverseWindowMs").as_number(), steer.at("driftPx").as_number(),
                       steer.at("transitionRatio").as_number(), pedals.at("switchInset").as_number(),
                       pedals.at("releaseMargin").as_number()};
    const auto& stick = steer.at("stick");
    p.touch_stick = {stick.at("deadZone").as_number(), stick.at("horizontal").as_number(), stick.at("vertical").as_number()};
    const auto& gp = ctrl.at("gamepadControls");
    p.gamepad_controls.dead_zone = gp.at("deadZone").as_number();
    p.gamepad_controls.trigger_threshold = gp.at("triggerThreshold").as_number();

    const auto& feedback = ctrl.at("rideFeedback");
    const auto& load_response = feedback.at("loadResponse");
    p.rider_pitch = {feedback.at("brakePitchRate").as_number(), feedback.at("brakePitchMax").as_number(),
                     feedback.at("brakeDecelerationAtFullPitch").as_number(),
                     load_response.at("deadBand").as_number(), load_response.at("fullDive").as_number(),
                     load_response.at("fullDrive").as_number(), load_response.at("driveLimit").as_number(),
                     load_response.at("moving").as_number()};
    const auto& ti = feedback.at("terrainImpact");
    p.terrain_impact.decay_rate = ti.at("decayRate").as_number();
    p.terrain_impact.edge_impulse = ti.at("edgeImpulse").as_number();
    p.terrain_impact.minimum_speed = ti.at("minimumSpeed").as_number();

    // dynamics
    const auto& dyn = root.at("dynamics");
    auto parse_chassis = [](const JsonValue& ch) {
        ChassisParams out;
        out.mass = ch.at("mass").as_number();
        out.front = ch.at("front").as_number();
        out.cog = ch.at("cog").as_number();
        out.pivot = ch.at("pivot").as_number();
        out.response = ch.at("response").as_number();
        out.slide = ch.at("slide").as_number();
        out.wheelie = ch.at("wheelie").as_number();
        out.stop = ch.at("stop").as_number();
        return out;
    };
    const auto& ch_map = dyn.at("chassis");
    p.bike_chassis = parse_chassis(ch_map.at("bike"));
    if (ch_map.has("trail")) {
        p.trail_chassis = parse_chassis(ch_map.at("trail"));
    } else {
        p.trail_chassis = {168.0, 0.46, 0.72, 0.52, 12.0, 1.0, 7.6, 8.3};
    }

    auto parse_suspension = [](const JsonValue& su) {
        SuspensionParams out;
        out.travel = su.at("travel").as_number();
        out.omega = su.at("omega").as_number();
        out.damping = su.at("damping").as_number();
        out.brake_bias = su.at("brakeBias").as_number();
        return out;
    };
    const auto& su_map = dyn.at("suspension");
    p.bike_suspension = parse_suspension(su_map.at("bike"));
    if (su_map.has("trail")) {
        p.trail_suspension = parse_suspension(su_map.at("trail"));
    } else {
        p.trail_suspension = {0.165, 25.0, 0.64, 0.73};
    }

    const auto& ra = dyn.at("rideAssists");
    p.assist_standard = parse_assist(ra.at("standard"));
    p.assist_advanced = parse_assist(ra.at("advanced"));
    p.assist_pro = parse_assist(ra.at("pro"));

    const auto& ar = dyn.at("axleRules");
    p.axle_rules.manual_brake_ratio = ar.at("manualBrakeRatio").as_number();
    p.axle_rules.balance_limit = ar.at("balanceLimit").as_number();
    p.axle_rules.load_sensitivity = ar.at("loadSensitivity").as_number();
    p.axle_rules.brake_slip = ar.at("brakeSlip").as_number();
    p.axle_rules.grass_resistance = ar.at("grassResistance").as_number();
    p.axle_rules.steer_response = ar.at("steerResponse").as_number();
    p.axle_rules.force_response = ar.at("forceResponse").as_number();
    p.axle_rules.sliding_loss = ar.at("slidingLoss").as_number();
    p.axle_rules.load_drag = ar.at("loadDrag").as_number();
    p.axle_rules.slide_drag = ar.at("slideDrag").as_number();
    p.axle_rules.standing_rise = ar.at("standingRise").as_number();
    p.axle_rules.tucked_drop = ar.at("tuckedDrop").as_number();
    p.axle_rules.stiff_rate = ar.at("stiffRate").as_number();
    p.axle_rules.soft_rate = ar.at("softRate").as_number();
    p.axle_rules.braking_stiffness = ar.at("brakingStiffness").as_number();
    p.axle_rules.brake_slide_loss = ar.at("brakeSlideLoss").as_number();
    p.axle_rules.lock_threshold = ar.at("lockThreshold").as_number();
    p.axle_rules.travel_loss = ar.at("travelLoss").as_number();
    p.axle_rules.max_damping_loss = ar.at("maxDampingLoss").as_number();
    p.axle_rules.max_compression_gain = ar.at("maxCompressionGain").as_number();

    const auto& tr = dyn.at("traction");
    p.traction.walk_delay = tr.at("walkDelay").as_number();
    p.traction.walk_speed = tr.at("walkSpeed").as_number();
    p.traction.track = tr.at("track").as_number();
    p.traction.road_drag = tr.at("roadDrag").as_number();
    p.traction.glue_grip = tr.at("glueGrip").as_number();
    p.traction.glue_wet = tr.at("glueWet").as_number();
    p.traction.glue_rolling = tr.at("glueRolling").as_number();
    p.traction.capacitor_charge = tr.at("capacitorCharge").as_number();
    p.traction.gravity_lift = tr.at("gravityLift").as_number();
    p.traction.engine_brake = tr.at("engineBrake").as_number();
    if (tr.has("gears")) {
        const auto& ga = tr.at("gears").as_array();
        for (std::size_t i = 0; i < std::min<std::size_t>(ga.size(), p.traction.gears.size()); ++i) {
            p.traction.gears[i] = ga[i].as_number();
        }
    }
    p.traction.shift_time = tr.number_or("shiftTime", p.traction.shift_time);
    p.traction.downshift_gap = tr.number_or("downshiftGap", p.traction.downshift_gap);
    p.traction.wind_push = tr.at("windPush").as_number();
    p.traction.reverse_response = tr.at("reverseResponse").as_number();
    p.traction.max_slide = tr.at("maxSlide").as_number();
    p.traction.recovery = tr.at("recovery").as_number();
    p.traction.tip_time = tr.at("tipTime").as_number();
    p.traction.pro_two_wheel_tip_angle = tr.at("proTwoWheelTipAngle").as_number();
    p.traction.steering_recovery = tr.at("steeringRecovery").as_number();
    p.traction.recovery_drag = tr.at("recoveryDrag").as_number();
    p.traction.slide_retention = tr.at("slideRetention").as_number();
    p.traction.landing_retention = tr.at("landingRetention").as_number();
    p.traction.landing_min_retention = tr.at("landingMinRetention").as_number();
    p.traction.trim_pitch = tr.at("trimPitch").as_number();
    p.traction.trim_yaw = tr.at("trimYaw").as_number();
    p.traction.trim_response = tr.at("trimResponse").as_number();
    p.traction.trick_ramp = tr.at("trickRamp").as_number();
    p.traction.trick_delay = tr.at("trickDelay").as_number();
    p.traction.air_pitch = tr.at("airPitch").as_number();
    p.traction.air_yaw = tr.at("airYaw").as_number();
    p.traction.crash_angle = tr.at("crashAngle").as_number();
    p.traction.collision_speed = tr.at("collisionSpeed").as_number();
    p.traction.rebound = tr.at("rebound").as_number();
    p.traction.landing_speed = tr.at("landingSpeed").as_number();

    for (const auto& [name, val] : dyn.at("contactMaterials").as_object()) {
        ContactMaterial m;
        m.grip = val.at("grip").as_number();
        m.wet = val.at("wet").as_number();
        m.rolling = val.at("rolling").as_number();
        m.bump = val.at("bump").as_number();
        m.vibration = val.at("vibration").as_number();
        p.contact_materials[name] = m;
    }

    // surfaces
    const auto& surf = root.at("surfaces");
    const auto& sp2 = surf.at("surfacePhysics");
    p.surface_physics.uphill_loss_per_grade = sp2.at("uphill").at("lossPerGrade").as_number();
    p.surface_physics.uphill_max_loss = sp2.at("uphill").at("maxLoss").as_number();
    p.surface_physics.paved_force = sp2.at("paved").at("force").as_number();
    p.surface_physics.paved_overspeed_slowdown = sp2.at("paved").at("overspeedSlowdown").as_number();
    p.surface_physics.grass_bicycle_force = sp2.at("grass").at("bicycleForce").as_number();
    p.surface_physics.grass_powered_force = sp2.at("grass").at("poweredForce").as_number();

    const auto& gs = sp2.at("grassShoulder");
    p.surface_physics.shoulder_grace_seconds = gs.at("graceSeconds").as_number();
    p.surface_physics.shoulder_grace_distance = gs.at("graceDistance").as_number();
    p.surface_physics.shoulder_min_penalty = gs.at("minPenalty").as_number();
    p.surface_physics.shoulder_recovery_delay = gs.at("recoveryDelay").as_number();
    p.surface_physics.shoulder_recovery_rate = gs.at("recoveryRate").as_number();
    p.surface_physics.shoulder_slowdown_scale = gs.at("slowdownScale").as_number();
    p.surface_physics.shoulder_cut_start_meters = gs.at("cutStartMeters").as_number();
    p.surface_physics.shoulder_cut_full_meters = gs.at("cutFullMeters").as_number();
    p.surface_physics.shoulder_reference_speed = gs.at("referenceSpeed").as_number();
    p.surface_physics.shoulder_extra_slowdown = gs.at("extraSlowdown").as_number();
    p.surface_physics.shoulder_max_extra_slowdown = gs.at("maxExtraSlowdown").as_number();

    const auto& bg = sp2.at("bicycleGravel");
    p.surface_physics.gravel_sprint_speed_scale = bg.at("sprintSpeedScale").as_number();
    p.surface_physics.gravel_rolling_blend = bg.at("rollingBlend").as_number();
    p.surface_physics.gravel_grip_blend = bg.at("gripBlend").as_number();
    p.surface_physics.gravel_force = bg.at("force").as_number();
    p.surface_physics.gravel_slowdown_min = bg.at("slowdownMin").as_number();
    p.surface_physics.gravel_slowdown_max = bg.at("slowdownMax").as_number();
    p.surface_physics.gravel_grass_slowdown_min = bg.at("grassSlowdownMin").as_number();
    p.surface_physics.gravel_grass_slowdown_range = bg.at("grassSlowdownRange").as_number();
    p.surface_physics.gravel_sprint_force_scale = bg.at("sprintForceScale").as_number();
    p.surface_physics.gravel_sprint_drain_scale = bg.at("sprintDrainScale").as_number();

    const auto& pd = sp2.at("puddle");
    p.surface_physics.puddle_grip_scale = pd.at("gripScale").as_number();
    p.surface_physics.puddle_slip_added = pd.at("slipAdded").as_number();
    p.surface_physics.puddle_splash_min_speed = pd.at("splashMinSpeed").as_number();
    p.surface_physics.puddle_entry_time = pd.at("entryTime").as_number();
    p.surface_physics.puddle_exit_time = pd.at("exitTime").as_number();

    const auto& ts = surf.at("terrainStepRules");
    p.terrain_step.max_step_up = ts.at("maxStepUp").as_number();
    p.terrain_step.probe_spacing = ts.at("probeSpacing").as_number();
    p.terrain_step.refinement_spacing = ts.at("refinementSpacing").as_number();
    p.terrain_step.max_grass_uphill_grade = ts.at("maxGrassUphillGrade").as_number();

    const auto& tc = surf.at("terrainContactRules");
    const auto& axles_map = tc.at("axles");
    const auto& ba = axles_map.at("bike").as_array();
    p.terrain_contact.bike_axles = {ba[0].as_number(), ba[1].as_number()};
    if (axles_map.has("trail")) {
        const auto& ta = axles_map.at("trail").as_array();
        p.terrain_contact.trail_axles = {ta[0].as_number(), ta[1].as_number()};
    }
    p.terrain_contact.gravity = tc.at("gravity").as_number();
    p.terrain_contact.pitch_rate = tc.at("pitchRate").as_number();
    p.terrain_contact.max_pitch = tc.at("maxPitch").as_number();
    p.terrain_contact.contact_travel = tc.at("contactTravel").as_number();
    p.terrain_contact.contact_slop = tc.at("contactSlop").as_number();
    p.terrain_contact.rest_height_epsilon = tc.at("restHeightEpsilon").as_number();
    p.terrain_contact.paved_offset = tc.at("pavedOffset").as_number();
    p.terrain_contact.loose_offset = tc.at("looseOffset").as_number();
    p.terrain_contact.offset_rate = tc.at("offsetRate").as_number();
    p.terrain_contact.chassis_clearance = tc.at("chassisClearance").as_number();
    p.terrain_contact.support_velocity_rate = tc.at("supportVelocityRate").as_number();
    p.terrain_contact.max_support_speed = tc.at("maxSupportSpeed").as_number();
    p.terrain_contact.landing_speed = tc.at("landingSpeed").as_number();
    p.terrain_contact.air_drag = tc.at("airDrag").as_number();
    p.terrain_contact.one_wheel_grip = tc.at("oneWheelGrip").as_number();
    p.terrain_contact.slope_window_meters = tc.at("slopeWindowMeters").as_number();
    p.terrain_contact.crest_max_up_speed = tc.at("crestMaxUpSpeed").as_number();
    p.terrain_contact.lip_min_grade = tc.at("lipMinGrade").as_number();
    p.terrain_contact.lip_min_span = tc.at("lipMinSpan").as_number();
    p.terrain_contact.lip_speed_scale = tc.at("lipSpeedScale").as_number();
    p.terrain_contact.lip_max_up_speed = tc.at("lipMaxUpSpeed").as_number();
    p.terrain_contact.air_pitch_rate = tc.at("airPitchRate").as_number();
    p.terrain_contact.air_pitch_max_rate = tc.at("airPitchMaxRate").as_number();
    p.terrain_contact.landing_speed_loss = tc.at("landingSpeedLoss").as_number();
    p.terrain_contact.landing_recovery_time = tc.at("landingRecoveryTime").as_number();

    // skillPhysics
    const auto& sk = root.at("skillPhysics");
    if (sk.has("rocket")) {
        const auto& rk = sk.at("rocket");
        p.rocket_skill.boost_time = rk.at("boostTime").as_number();
        p.rocket_skill.cooldown_time = rk.at("cooldownTime").as_number();
        p.rocket_skill.force = rk.at("force").as_number();
        p.rocket_skill.limit = rk.at("limit").as_number();
    }
    if (sk.has("trail")) {
        const auto& tk = sk.at("trail");
        p.trail_skill.min_speed = tk.at("minSpeed").as_number();
        p.trail_skill.min_energy = tk.at("minEnergy").as_number();
        p.trail_skill.rearm_energy = tk.at("rearmEnergy").as_number();
        p.trail_skill.drain = tk.at("drain").as_number();
        p.trail_skill.recovery = tk.at("recovery").as_number();
        p.trail_skill.mid_force = tk.at("midForce").as_number();
        p.trail_skill.high_force = tk.at("highForce").as_number();
        p.trail_skill.mid_band_start = tk.at("midBandStart").as_number();
        p.trail_skill.mid_band_end = tk.at("midBandEnd").as_number();
        p.trail_skill.boost_limit_bonus = tk.at("boostLimitBonus").as_number();
        p.trail_skill.boost_decay_rate = tk.at("boostDecayRate").as_number();
        p.trail_skill.lateral_load_start = tk.at("lateralLoadStart").as_number();
        p.trail_skill.lateral_load_full = tk.at("lateralLoadFull").as_number();
        p.trail_skill.power_slip_max = tk.at("powerSlipMax").as_number();
    }
    const auto& bs = sk.at("bicycleSprint");
    p.bicycle_sprint.min_speed = bs.at("minSpeed").as_number();
    p.bicycle_sprint.min_energy = bs.at("minEnergy").as_number();
    p.bicycle_sprint.drain = bs.at("drain").as_number();
    p.bicycle_sprint.stand_drain = bs.at("standDrain").as_number();
    p.bicycle_sprint.drafting_recovery = bs.at("draftingRecovery").as_number();
    p.bicycle_sprint.paved_recovery = bs.at("pavedRecovery").as_number();
    p.bicycle_sprint.gravel_recovery = bs.at("gravelRecovery").as_number();
    p.bicycle_sprint.grass_recovery = bs.at("grassRecovery").as_number();
    p.bicycle_sprint.force = bs.at("force").as_number();
    p.bicycle_sprint.agile_stand_force = bs.at("agileStandForce").as_number();
    p.bicycle_sprint.stand_force = bs.at("standForce").as_number();
    p.magic_energy_recovery = sk.at("magicEnergyRecovery").as_number();
    p.magic_uphill_grade_scale = sk.at("magicUphillGradeScale").as_number();

    // weather
    for (const auto& [name, val] : root.at("weather").as_object()) {
        WeatherParams w;
        w.wetness = val.at("wetness").as_number();
        w.grip_scale = val.at("gripScale").as_number();
        w.brake_scale = val.at("brakeScale").as_number();
        w.rain = val.at("rain").as_bool();
        p.weathers[name] = w;
    }

    return p;
}

double uphill_speed_scale(const SimParams& p, double grade, double loss_scale) {
    return 1.0 - clamp(grade * p.surface_physics.uphill_loss_per_grade, 0.0, p.surface_physics.uphill_max_loss) * loss_scale;
}

double grass_slowdown_scale(const SimParams& p, double speed, double distance) {
    const auto& s = p.surface_physics;
    const double t = clamp((distance - s.shoulder_cut_start_meters) / (s.shoulder_cut_full_meters - s.shoulder_cut_start_meters), 0.0, 1.0);
    const double progress = t * t * (3.0 - 2.0 * t);
    const double ratio = speed / s.shoulder_reference_speed;
    const double extra = std::min(s.shoulder_max_extra_slowdown, s.shoulder_extra_slowdown * ratio * ratio);
    return s.shoulder_slowdown_scale * (1.0 + progress * extra);
}

double wet_grip_scale(const SimParams& p, const TyreGrip& bike, double weather_grip) {
    return mix(weather_grip, 1.0, bike.magic_grip ? p.traction.glue_wet : bike.wet_mitigate);
}

double wet_brake_scale(const BikeTuning& bike, double weather_brake) {
    return mix(weather_brake, 1.0, bike.wet_brake_mitigate);
}

double bicycle_gravel_speed(const BikeTuning& bike) {
    if (bike.rear_grip_profile().magic_grip) return bike.road_speed;
    const double nominal_road = bike.road_speed / (bike.tyre_road_scale > 0.0 ? bike.tyre_road_scale : 1.0);
    return std::min(bike.road_speed, nominal_road * bike.gravel_ratio);
}

} // namespace forzero
