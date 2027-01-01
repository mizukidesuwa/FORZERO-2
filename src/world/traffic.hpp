#pragma once

#include "core/math.hpp"
#include "engine/world_events.hpp"
#include "sim/light_body.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace forzero {

class WorldQuery;
struct Rider;
struct SimParams;
struct TrafficMotion;
struct RaceFlow;
struct FreeTraffic;
struct TrafficResponses;

struct TrafficSiteEvent {
    world_events::Footprint area;
    world_events::Preset preset;
    double epoch;
    world_events::Lease lease{};
    struct Visit { double from, until; int cycle; };
    std::vector<Visit> visits{};
    bool works=false;
    const Visit* retained(double time) const {
        for (auto i=visits.rbegin();i!=visits.rend();++i)
            if (i->from<=time) return time<i->until ? &*i : nullptr;
        return nullptr;
    }
    world_events::Lease sample(double time) const {
        if (auto v=retained(time)) return {area,epoch+v->cycle*preset.period,v->until};
        return world_events::evaluate(true,preset,epoch,time,area,lease,{}).lease;
    }
    void observe(double time,bool nearby);
};
// Only band transitions need recording. A vehicle keeps the band in which
// its trip departed, even while a rider rewinds over a clock adjustment.
struct TrafficCalendar {
    std::vector<world_events::Clock> changes;
    std::vector<TrafficSiteEvent> sites;
    bool truncated=false,local=false;
    static int band(double minute);
    int at(double seconds) const {
        if (truncated && (changes.empty() || seconds<changes.front().seconds)) return -1;
        return band(world_events::minute_at(changes,seconds));
    }
};

// A live body is part of the rewind snapshot. Its pose is relative to the
// route, but its velocity and spin are in the world frame.
struct TrafficBody {
    int id = -1;
    Vec2 offset, velocity;
    double yaw = 0, spin = 0, last_contact = -INFINITY;
    double last_reaction = -INFINITY, brake_until = -INFINITY;
    std::array<unsigned char,8> cooldown{}; // ticks remaining, indexed by peer slot
};

struct TrafficConstraint {
    int id = -1;
    Vec2 normal;
    double approach = 0, impulse = 0, tangent = 0, correction = 0;
};

// Rider-owned, so rewind and section practice include the throw and immunity windows.
struct WorkAssembly {
    int id,cycle;
    bool broken=false;
    rigid::Body bodies[2]{}; // welded COM in slot zero until release
    double last[2]={-INFINITY,-INFINITY};
};
struct WorkState {
    std::vector<WorkAssembly> groups; // reserve both fragments atomically
    static constexpr int capacity=1;
    std::vector<std::pair<int,int>> suppressed;
    int strikes=0,breaks=0,peak=0,rejected=0,retired=0,wakes=0;
    double load=0;
};
struct TrafficRegion {
    // Conservative route shortlist. Rebuilt after 12 ticks, a jump or a
    // branch. Overflow falls back to scanning the original rider list.
    std::array<int,48> ids{};
    Vec2 center;
    double since=-INFINITY;
    int size=0;
    bool overflow=false;
};
struct TrafficContact {
    TrafficRegion region;
    double roadside_meters = 0;
    bool sidewalk_load = false;
    int pair_peak=0, saturated=0, exchanges=0, object_hits=0;
    WorkState work;
    light::State objects;
    double kick_x = 0, kick_z = 0;
    bool landing = false;
    bool drive_blocked = false; // inward drive corrected on the last physics step
    bool replaying = false;
    std::array<TrafficBody,8> bodies;
    int active = 0, peak = 0, retired = 0, contacts = 0;
    TrafficConstraint constraint;
    bool touched() const { return contacts || work.strikes || objects.strikes || !vehicle_until.empty(); }
    double global_until = -std::numeric_limits<double>::infinity();
    double blocked_since = -1;
    int bumper = -1, side = 1, impacts = 0;
    double since = 0, last = 0;
    std::vector<double> vehicle_until;
    std::uint64_t generation = 0;
    void bind(std::uint64_t next) {
        if (generation==next) return;
        const bool replay=replaying;
        *this={};
        replaying=replay;
        generation=next;
    }
};

struct TrafficPath {
    struct Row {
        double distance;
        Vec3 point;
    };
    std::vector<Row> rows;
    double length, width;
    // Conservative bounds along arc length, including bends between knots.
    struct Bounds { double left, right, top, bottom; };
    static constexpr double block = 24;
    std::vector<Bounds> bounds;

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
    enum Role { None, Pilot, Pass, Through, Yield, Cone, Depart };
    Role role = None;
    double at = 0, shift = 0, advance = 0;
    std::shared_ptr<TrafficMotion> motion;
    std::shared_ptr<TrafficResponses> responses;
    int index = -1;
    bool barrier=false, ballast_first=false;
    std::shared_ptr<const TrafficCalendar> calendar{};
    int departure_band=-1,work_site=-1;
};

struct TrafficPose {
    Vec3 point, forward;
    double opacity = 0;
    bool entering = false, signal = false;
    int mesh = -1;
    std::optional<rigid::Frame> orientation = {};
};

std::optional<TrafficPose> traffic_position(const TrafficActor&, double time, const Vec3* nearby = nullptr);
std::optional<TrafficPose> traffic_route_pose(const TrafficActor&, double time, const Vec3* nearby = nullptr);
double traffic_distance(const TrafficActor&, double time);
double traffic_speed(const TrafficActor&, double time);
double traffic_elevation(WorldQuery&, const TrafficPose&);
rigid::Plane traffic_ground(WorldQuery&, Vec3);
bool traffic_impact(Rider&, const std::string& kind, double vx, double vz, double nx, double nz, bool supported);
void advance_traffic_impact(Rider&, double& dx, double& dz, double dt, bool grounded);

// Borrowed room observations. The host alone owns the traffic solver.
struct TrafficVisitor {
    int seat;
    Vec3 position;
    double heading, speed;
    bool moto;
    std::int64_t sample=0;
    int impacts=0;
    double lean=0, stand=0, tuck=0;
};
struct NearTraffic;
class TrafficSystem {
  public:
    static TrafficSystem from_map(const struct MapTraffic&);
    void load(const std::string& directory, const std::string& map_id);
    void reset(const std::string& mode, Vec3 spawn, bool racing, double heading = 0,
               const std::string& course_id = "course", double countdown = 3, std::optional<std::uint32_t> nonce = {},
               int tide = -1, const std::string& suffix = "forward:1:day:none", double free_clock = 0,
               std::optional<double> day_minute = {},bool local_ride=true);
    void sync_events(double time,double day_minute);
    int commute_band(double time) const { return calendar_ && !calendar_->changes.empty() ? calendar_->at(time) : -1; }
    std::span<const TrafficSiteEvent> site_events() const {
        if (calendar_) return calendar_->sites;
        return {};
    }
    void reset_race(int density, Vec3 spawn, double heading, const std::string& course,
                    const std::string& suffix, std::uint32_t nonce);
    void advance(double race_seconds, const Rider&, WorldQuery&);
    void advance_free(double seconds,const Rider&,WorldQuery&) const;
    void share_riders(std::span<const TrafficVisitor>);
    std::string free_snapshot(const Rider&,double seconds) const;
    bool apply_free_snapshot(Rider&,double seconds,std::string_view);
    // Race motion and contact samples can outlive the free-ride rewind
    // window. Local events and loose roadside props only retain 32 seconds.
    bool has_full_race_history() const;
    std::string race_record() const;
    bool restore_race(const std::string& data);
    void fork_contacts();
    bool dynamic() const { return bool(flow_); }
    const std::vector<TrafficActor>& actors() const { return actors_; }
    int density() const { return density_; } // 0 off, 1 sparse, 2 standard, 3 rush
    bool pitch() const { return pitch_; }
    std::uint64_t generation() const { return generation_; }
    bool following_roadside(Vec3 position, double heading, WorldQuery&) const;
    void step_objects(Rider&, double x, double z, double time, WorldQuery&, const SimParams&, bool collide,
                      NearTraffic* near_cars=nullptr) const;
    void resolve(Rider&, double& x, double& z, double time, WorldQuery&, const SimParams&,
                 const std::function<bool(double, double)>& may_ride) const;

  private:
    struct Scene;
    struct Roadside;
    std::shared_ptr<const Roadside> roadside_;
    void index_roadside();
    void enable_contacts();
    std::shared_ptr<TrafficResponses> responses_;
    std::shared_ptr<const Scene> scene_;
    std::shared_ptr<TrafficCalendar> calendar_;
    void form_race(int density, Vec3 spawn, double heading, std::uint32_t seed, int version);
    std::shared_ptr<RaceFlow> flow_;
    std::shared_ptr<FreeTraffic> free_;
    std::vector<TrafficActor> actors_;
    int density_=0;
    bool pitch_ = false;
    std::uint64_t generation_ = 0;
};
} // namespace forzero
