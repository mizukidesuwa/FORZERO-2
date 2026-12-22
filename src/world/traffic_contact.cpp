#include "sim/rider.hpp"
#include "world/map_world_query.hpp"
#include "world/traffic.hpp"

namespace forzero {

double traffic_elevation(WorldQuery& query, const TrafficPose& pose) {
    auto [x, y, z] = pose.point;
    if (query.campus() == "whut" || query.campus() == "gdut" || query.campus() == "zzu") {
        auto* map = dynamic_cast<MapWorldQuery*>(&query);
        if (map && map->course_deck_at(x, z, pose.forward)) return 0;
    }
    return query.ride_elevation(x, z);
}

// src/data/traffic.js impact.mass and onlineContactRules.bodies
static double mass(const std::string& kind) {
    if (kind == "bike") return 1;
    if (kind == "shared") return 1.05;
    if (kind == "ebike") return 1.35;
    if (kind == "service") return 4;
    if (kind == "shuttle") return 7;
    if (kind == "bus") return 38;
    if (kind == "cab") return 14;
    return 13;
}

bool traffic_impact(Rider& r, const std::string& kind, double vx, double vz, double nx, double nz, bool supported) {
    auto& s = r.traffic;
    double fx = std::cos(r.heading), fz = std::sin(r.heading);
    double dx = vx - r.speed * fx - s.kick_x, dz = vz - r.speed * fz - s.kick_z;
    double closing = dx * nx + dz * nz;
    if (closing < .25) return false;
    double other = mass(kind), self = r.vehicle == VehicleId::Trail ? 1.6 : 1;
    double normal = closing * 1.12 * other / (self + other);
    double friction = clamp(dz * nx - dx * nz, -normal * .17, normal * .17);
    double ux = s.kick_x + normal * nx - friction * nz, uz = s.kick_z + normal * nz + friction * nx;
    double rolling = clamp(r.speed + (ux * fx + uz * fz), std::min(0., r.speed), std::max(r.speed, 15.));
    double x = ux - (rolling - r.speed) * fx, z = uz - (rolling - r.speed) * fz;
    r.speed = rolling;
    double factor = std::min(1., 9 / std::max(.001, std::hypot(x, z)));
    s.kick_x = x * factor;
    s.kick_z = z * factor;
    if (supported && normal >= 6.1) {
        r.lift_velocity = std::max(r.lift_velocity, std::min(4.2, 1.55 + (normal - 6.1) * .27));
        s.landing = true;
    }
    return true;
}

void advance_traffic_impact(Rider& rider, double& dx, double& dz, double dt, bool grounded) {
    auto& s = rider.traffic;
    if (!s.kick_x && !s.kick_z) return;
    dx += s.kick_x * dt;
    dz += s.kick_z * dt;
    double decay = std::exp(-(grounded ? 4.8 : .85) * dt);
    s.kick_x *= decay;
    s.kick_z *= decay;
    if (std::hypot(s.kick_x, s.kick_z) < .04) s.kick_x = s.kick_z = 0;
}

namespace {
struct Box {
    double x, z, fx, fz, ex, ez;
    Box(const TrafficActor& a, const TrafficPose& p, double radius)
        : x(p.point.x), z(p.point.z), fx(p.forward.x * a.direction), fz(p.forward.z * a.direction),
          ex(a.half_l + radius), ez(a.half_w + radius) {}
    double front(double px, double pz) const { return (px - x) * fx + (pz - z) * fz; }
    double side(double px, double pz) const { return -(px - x) * fz + (pz - z) * fx; }
    bool overlaps(double px, double pz) const { return std::abs(front(px, pz)) < ex && std::abs(side(px, pz)) < ez; }
};
} // namespace

void TrafficSystem::resolve(Rider& rider, double& x, double& z, double time, WorldQuery& query,
                            const SimParams& params, const std::function<bool(double, double)>& may_ride) const {
    auto& s = rider.traffic;
    const auto previous = rider.position;
    const double radius = rider.vehicle == VehicleId::Trail ? .52 : .46, now = time * 1000;
    bool blocked = false;
    for (std::size_t i = 0; i < actors_.size(); i++) {
        const auto& a = actors_[i];
        auto p = traffic_position(a, time);
        if (!p || p->entering || p->opacity < a.collision_opacity || std::abs(p->point.x - x) > 10 ||
            std::abs(p->point.z - z) > 10)
            continue;
        Box b(a, *p, radius);
        if (!b.overlaps(x, z) || std::abs(traffic_elevation(query, *p) - previous.y) > 2.2) continue;
        double lf = b.front(x, z), lr = b.side(x, z), pen_f = b.ex - std::abs(lf), pen_r = b.ez - std::abs(lr);
        bool side = pen_r <= pen_f;
        double sign = (side ? lr : lf) >= 0 ? 1 : -1;
        double nx = sign * (side ? -b.fz : b.fx), nz = sign * (side ? b.fx : b.fz);
        // Separate inbound riders only to the surface. Reapplying a 6 cm
        // impact offset every step made a stationary contact oscillate.
        const double hx=std::cos(rider.heading), hz=std::sin(rider.heading);
        const bool inward=rider.speed*(nx*hx+nz*hz)<0;
        double push = std::min(pen_f, pen_r) + (inward?1e-9:.06);
        double px = x + nx * push, pz = z + nz * push;
        if (lf > 0 && !side && a.speed > 0) {
            if (s.bumper != int(i) || now - s.last > 220 || now < s.last) {
                s.bumper = int(i);
                s.since = now;
                s.side = lr < 0 ? -1 : 1;
            } else if (now - s.since >= 1700) {
                for (int attempt = 0; attempt < 2; attempt++) {
                    double sx = px - b.fz * s.side * .046, sz = pz + b.fx * s.side * .046;
                    if (may_ride(sx, sz)) {
                        px = sx;
                        pz = sz;
                        break;
                    }
                    if (!attempt) s.side = -s.side;
                }
            }
            s.last = now;
        }
        if (may_ride(px, pz) && !b.overlaps(px, pz)) {
            x = px;
            z = pz;
        } else {
            blocked = true;
            if (may_ride(previous.x, previous.z)) {
                x = previous.x;
                z = previous.z;
            }
        }
        if (s.vehicle_until.size() != actors_.size()) s.vehicle_until.assign(actors_.size(), -INFINITY);
        if (now < s.vehicle_until[i]) {
            s.vehicle_until[i] = now + 780;
        } else if (now >= s.global_until) {
            double speed = a.speed;
            if (a.schedule) {
                double before = traffic_distance(a, time - .015), after = traffic_distance(a, time + .015);
                if (std::isfinite(before) && std::isfinite(after)) speed = std::abs(after - before) / .03;
            }
            auto deck = query.flyover_at(x, z);
            bool room = !deck || (rider.has_terrain_contact && rider.terrain_contact.over_deck) ||
                        *deck - previous.y > 1.9 + 4.2 * 4.2 / (2 * params.terrain_contact.gravity);
            bool launch = !blocked && room && (!rider.has_terrain_contact || rider.terrain_contact.grounded_support);
            if (traffic_impact(rider, a.kind, b.fx * speed, b.fz * speed, nx, nz, launch)) {
                s.global_until = now + (rider.lift_velocity > 0 ? 1100 : 160);
                s.vehicle_until[i] = now + 780;
                ++s.impacts;
            }
        }
        break;
    }
    if (!blocked) {
        s.blocked_since = -1;
        return;
    }
    if (std::hypot(x - previous.x, z - previous.z) >= .04) return;
    if (s.blocked_since < 0) s.blocked_since = now;
    if (now - s.blocked_since < 960) return;
    // The native query exposes indexed centreline segments. Recover only to a
    // traversable point free of every vehicle, including fading ones.
    auto* map = dynamic_cast<MapWorldQuery*>(&query);
    if (!map) return;
    double best = INFINITY, px = x, pz = z, heading = rider.heading;
    for (auto road : map->nearby_roads(x, z, 10)) {
        double dx = road.end_x - road.x, dz = road.end_z - road.z;
        double t = clamp(((x - road.x) * dx + (z - road.z) * dz) / std::max(1e-8, dx * dx + dz * dz), 0, 1);
        double tx = road.x + t * dx, tz = road.z + t * dz, d = std::hypot(tx - x, tz - z);
        if (d < best) {
            best = d;
            px = tx;
            pz = tz;
            heading = std::atan2(dz, dx);
        }
    }
    if (!std::isfinite(best) || !may_ride(px, pz)) return;
    for (auto& a : actors_) {
        auto p = traffic_position(a, time);
        if (p && Box(a, *p, radius).overlaps(px, pz)) return;
    }
    x = px;
    z = pz;
    rider.heading = heading;
    rider.speed = 0;
    clear_motion(rider, params);
    s.kick_x = s.kick_z = 0;
    s.blocked_since = -1;
    s.global_until = now + 160;
}

} // namespace forzero
