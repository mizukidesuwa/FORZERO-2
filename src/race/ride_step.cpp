#include "race/rivals.hpp"
#include "sim/rider.hpp"
#include "sim/bike_build.hpp"

namespace forzero {

Rider make_cyclist(WorldQuery& query) {
    return make_vehicle_rider(VehicleId::Bike, build_vehicle_tuning(VehicleId::Bike, {}), query);
}

Rider make_vehicle_rider(VehicleId vehicle, const BikeTuning& tuning, WorldQuery& query, const RideStart& start) {
    Rider r;
    r.vehicle = vehicle;
    r.bike = tuning;
    r.gear = std::max(0,tuning.trail.manual_start-1);
    r.position = query.course_ground(start.flyover, start.spawn);
    r.surface_kind = query.course_surface_kind(start.flyover, r.position);
    r.heading = start.heading;
    r.speed = start.speed;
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
        rider.traffic.sidewalk_load=false;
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

    double rolling_resistance(double drive) override {
        auto& meters=rider.traffic.roadside_meters;
        if (!traffic || !collision || !traffic->density()) {
            meters=0;
            return 0;
        }
        const auto& surface=params.surface_physics;
        const double speed=std::abs(rider.speed);
        if ((!rider.paved && !query.sidewalk_at(rider.position.x,rider.position.z)) ||
            (rider.has_terrain_contact && rider.terrain_contact.over_deck) ||
            !traffic->following_roadside(rider.position,rider.heading,query)) {
            // A momentary weave across the edge cannot buy a fresh grace
            // distance. Back on a road there is no extra force, even then.
            meters=std::max(0.,meters-std::max(2.,speed)*dt);
            return 0;
        }
        const double full=surface.shoulder_cut_full_meters;
        meters=std::min(full,meters+speed*dt);
        const double use=ramp_range(meters,surface.shoulder_grace_distance,full);
        // Keep low-speed access and short evasive moves. Weight the extra
        // load by drive effort so a boost cannot turn a footway into a lane.
        // Carrying speed in from the road must also cost speed. Fade the
        // coasting part out under braking instead of doubling full braking.
        const double coast=(3.+4.*ramp_range(speed,6.,13.))*(1.-clamp(rider.brake,0.,1.));
        const double load=use*ramp_range(speed,3.5,7.)*(drive+coast);
        rider.traffic.sidewalk_load=load>0;
        return load;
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
        rider.rival_approach=0;
        if (traffic) traffic->resolve(rider, x, z, time, query, params, clear);
        if (target.x == x && target.z == z && impacts == rider.traffic.impacts) {
            if (peers && peers->collision) peers->resolve(rider, x, z, now_ms, clear);
            else if (rivals) rivals->resolve(rider, x, z, std::isfinite(time) ? time * 1000 : now_ms, clear);
        }
        if (rider.rival_approach>params.traction.collision_speed) recover_impact(rider,.25,params);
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

} // namespace forzero
