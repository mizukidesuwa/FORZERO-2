#pragma once

#include "core/math.hpp"

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace forzero {

class WorldQuery;
struct Rider;
struct SimParams;

// Rider-owned, so rewind and section practice include the throw and immunity windows.
struct TrafficContact {
    double kick_x = 0, kick_z = 0;
    bool landing = false;
    double global_until = -std::numeric_limits<double>::infinity();
    double blocked_since = -1;
    int bumper = -1, side = 1, impacts = 0;
    double since = 0, last = 0;
    std::vector<double> vehicle_until;
    std::uint64_t generation = 0;
};

struct TrafficPath {
    struct Row {
        double distance;
        Vec3 point;
    };
    std::vector<Row> rows;
    double length, width;

    Vec3 along(double d) const {
        d = clamp(d, 0, length);
        const auto b = std::lower_bound(rows.begin() + 1, rows.end() - 1, d,
                                        [](const Row& r, double value) { return r.distance < value; });
        const auto& a = *(b - 1);
        double t = (d - a.distance) / std::max(.0001, b->distance - a.distance);
        return {mix(a.point.x, b->point.x, t), mix(a.point.y, b->point.y, t), mix(a.point.z, b->point.z, t)};
    }
    Vec3 forward(double d, bool loop = false) const {
        auto a = along(d - .67 + (loop && d < .67 ? length : 0));
        auto b = along(d + .67 - (loop && d + .67 > length ? length : 0));
        double x = b.x - a.x, y = b.y - a.y, z = b.z - a.z;
        double k = 1 / std::max(1e-8, std::hypot(x, y, z));
        return {x * k, y * k, z * k};
    }
};

struct TrafficSchedule {
    struct Row {
        double time, distance;
    };
    std::vector<Row> rows;
    double period;
    double duration() const { return rows.back().time; }
    double distance(double time) const {
        double t = std::fmod(std::fmod(time, period) + period, period);
        if (t > duration()) return INFINITY;
        auto b = std::lower_bound(rows.begin() + 1, rows.end() - 1, t, [](Row r, double v) { return r.time < v; });
        auto a = *(b - 1);
        return mix(a.distance, b->distance, (t - a.time) / (b->time - a.time));
    }
};
struct TrafficActor {
    std::string kind;
    double half_l = 2.15, half_w = .92, height = 0;
    int model = -1, lod = -1, pedal = -1, signal = -1;
    std::shared_ptr<const TrafficPath> path;
    std::shared_ptr<const TrafficSchedule> schedule;
    double start = 0, speed = 0, direction = 1, offset = 0;
    double reentry = 0, fade = 0, collision_opacity = 0;
    bool loop = false, grace = false;
    double reveal = -std::numeric_limits<double>::infinity();
    enum Role { None, Pilot, Pass, Through, Yield, Cone };
    Role role = None;
    double at = 0, shift = 0, advance = 0;
};

struct TrafficPose {
    Vec3 point, forward;
    double opacity = 0;
    bool entering = false, signal = false;
    int mesh = -1;
};

std::optional<TrafficPose> traffic_position(const TrafficActor&, double time);
double traffic_distance(const TrafficActor&, double time);
double traffic_elevation(WorldQuery&, const TrafficPose&);
bool traffic_impact(Rider&, const std::string& kind, double vx, double vz, double nx, double nz, bool supported);
void advance_traffic_impact(Rider&, double& dx, double& dz, double dt, bool grounded);

class TrafficSystem {
  public:
    void load(const std::string& directory, const std::string& map_id);
    void reset(const std::string& mode, Vec3 spawn, bool racing, double heading = 0,
               const std::string& course_id = "course", double countdown = 3, std::optional<std::uint32_t> nonce = {},
               int tide = -1, const std::string& suffix = "forward:1:day:none", double free_clock = 0);
    const std::vector<TrafficActor>& actors() const { return actors_; }
    int density() const { return density_; } // 0 off, 1 sparse, 2 standard, 3 rush
    bool pitch() const { return pitch_; }
    std::uint64_t generation() const { return generation_; }
    void resolve(Rider&, double& x, double& z, double time, WorldQuery&, const SimParams&,
                 const std::function<bool(double, double)>& may_ride) const;

  private:
    struct Scene;
    std::shared_ptr<const Scene> scene_;
    std::vector<TrafficActor> actors_;
    int density_=0;
    bool pitch_ = false;
    std::uint64_t generation_ = 0;
};
} // namespace forzero
