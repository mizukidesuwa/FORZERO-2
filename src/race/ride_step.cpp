#include "race/rivals.hpp"
#include "sim/rider.hpp"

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
    auto work=std::move(rider.traffic.work);
    auto objects=std::move(rider.traffic.objects);
    const auto generation=rider.traffic.generation;
    const auto replaying=rider.traffic.replaying;
    rider.traffic = {};
    rider.traffic.work=std::move(work);
    rider.traffic.objects=std::move(objects);
    rider.traffic.generation=generation;
    rider.traffic.replaying=replaying;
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

namespace {

class RideContacts final : public MotionContacts {
    Rider& rider;
    const TrafficSystem* traffic;
    RivalRace* rivals;
    PeerRide* peers;
    WorldQuery& query;
    const SimParams& params;
    double time, now_ms, dt;
    bool collision;

public:
    RideContacts(Rider& r, const TrafficSystem* traffic, RivalRace* rivals, PeerRide* peers,
                 WorldQuery& query, const SimParams& params, double time, double now_ms,
                 double dt, bool collision)
        : rider(r), traffic(traffic), rivals(rivals), peers(peers), query(query), params(params),
          time(time), now_ms(now_ms), dt(dt), collision(collision) {
        if (traffic) {
            rider.traffic.bind(traffic->generation());
            traffic->advance_free(time-dt,rider,query);
        }
    }

    DraftEffect draft(bool eligible) override {
        if (peers) return peers->player_draft(rider, dt, eligible);
        if (rivals) return rivals->player_draft(rider, dt, eligible);
        rider.drafting = false;
        rider.draft_charge = rider.draft_burst = 0;
        return {};
    }

    bool consume_drive_block() override {
        const bool blocked = traffic && collision && rider.traffic.drive_blocked;
        rider.traffic.drive_blocked = false;
        rider.traffic.constraint = {};
        return blocked;
    }

    Vec2 displacement(Vec2 delta, bool grounded) override {
        auto& drift = rider.rival_drift;
        if (drift.x || drift.z) {
            delta.x += drift.x * dt;
            delta.z += drift.z * dt;
            const double decay = std::exp(-5 * dt);
            drift.x *= decay;
            drift.z *= decay;
            if (std::hypot(drift.x, drift.z) < .04) drift = {};
        }
        if (traffic) advance_traffic_impact(rider, delta.x, delta.z, dt, grounded);
        return delta;
    }

    void blocked() override { rider.traffic.kick_x = rider.traffic.kick_z = 0; }
    bool enabled() const override { return traffic || rivals || peers; }

    Correction resolve(Vec2 target, const PathTest& clear) override {
        auto [x, z] = target;
        if (rider.hazard) {
            if (traffic) traffic->step_objects(rider, x, z, time, query, params, false);
            return {target};
        }
        const int impacts = rider.traffic.impacts;
        const auto rival_impacts = rider.rival_impacts;
        if (traffic) traffic->resolve(rider, x, z, time, query, params, clear);
        if (target.x == x && target.z == z && impacts == rider.traffic.impacts) {
            if (peers && peers->collision) peers->resolve(rider, x, z, now_ms, clear);
            else if (rivals) rivals->resolve(rider, x, z, std::isfinite(time) ? time * 1000 : now_ms, clear);
        }
        return {{x, z}, rider.traffic.constraint.id >= 0 || rider.rival_impacts != rival_impacts};
    }

    bool consume_landing() override {
        if (!rider.traffic.landing) return false;
        rider.traffic.landing = false;
        return true;
    }
};

} // namespace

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
    RideContacts contacts(rider, traffic, rivals, peers, query, params,
                          traffic_clock.value_or(clock_sec), now_ms, dt, collision);
    return integrate_rider(rider, input_in, dt, exploring, clock_sec, now_ms, weather,
                           ride_mode, collision, query, params, &contacts);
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
