#pragma once

#include "world/traffic.hpp"
#include "sim/traffic_clearance.hpp"
#include "sim/rider.hpp"

namespace forzero {

enum class WorkType : std::uint8_t { Panel=1, Ballast=2 };

// Pose samples are presentation data only. Never feed a recording back to
// the contact integrator. Playback copies share this history from the start.
struct TrafficResponses {
    struct Pose {
        int tick, cycle;
        Vec3 origin;
        rigid::Frame orientation;
        bool sleeping, hidden;
    };
    // Keep the pose immediately before the rewind window, even when it
    // was the last sample before a long sleep. Only inactive tracks expire.
    template<class P> static void trim(std::vector<P>& h,int tick,bool alive,int& last) {
        while (!h.empty() && h.back().tick>=tick) h.pop_back();
        if (alive) last=tick;
        const int cutoff=tick-32*hz;
        if (!alive && (h.empty() || last<cutoff)) {
            if (h.capacity()) std::vector<P>().swap(h);
        } else if (h.size()>hz && h[hz].tick<cutoff) {
            auto it=std::lower_bound(h.begin(),h.end(),cutoff,[](const auto& p,int t){return p.tick<t;});
            h.erase(h.begin(),it-1);
        }
    }
    struct Track {
        int id;
        std::vector<Pose> poses;
        int last=0;
    };
    struct WorkPose {
        int tick,cycle;
        Vec3 centers[2];
        rigid::Frame axes[2];
        bool hidden, sleeping, broken;
    };
    struct WorkTrack {
        int id;
        std::vector<WorkPose> poses;
        WorkType first=WorkType::Panel;
        int last=0;
        WorkType type(int cycle) const {
            return cycle%2==0 ? first : first==WorkType::Panel ? WorkType::Ballast : WorkType::Panel;
        }
    };
    std::vector<WorkTrack> works;
    std::vector<Track> objects;
    const Pose* object_at(const TrafficActor&, double time) const;
    struct Sample {
        int tick, id;
        double x, z, yaw, vx, vz;
    };
    static constexpr int hz = 120;
    static constexpr std::size_t capacity = 40000;
    std::vector<Sample> samples;
    std::vector<bool> affected;
    bool truncated = false;
    explicit TrafficResponses(std::size_t count) : affected(count) { samples.reserve(capacity); }
    const Sample* at(int id, double time) const;
    void record(double time, const TrafficContact&);
};

// Race time remains the single query axis for physics, drawing, hints and
// scrubbing. Copies taken by Playback share this append-only speed history.
// Re-forming a race creates new tracks, including on an immediate retry.
struct TrafficMotion {
    static constexpr int hz = 5;
    struct Key {
        int tick, phase, rate; // phase in hundredths of a decision interval
    };
    std::vector<Key> changes;
    int cruise = 100;
    double headway = 1;
    // Hold a fixed place on the approach instead of chasing an intersection
    // that moves as the other driver steers. Only needed for live decisions.
    double wait_at = 0;
    int wait_until = std::numeric_limits<int>::min();
    bool turning_signal = false;
    int waiting_for = -2; // -1 rider, -2 none, otherwise fleet index
    const char* reason = "cruise";
    // Live same-lane observations. Only the resulting speeds go into a race record.
    struct Occupancy { int first,last; };
    std::vector<Occupancy> rider_ahead;
    // Local-only steering and junction memory. Never serialized in race plans.
    struct Steering { int tick,until; double from,to,stop; };
    std::vector<Steering> steering;
    double shift(double time) const;
    void steer(int tick,double target);
    void truncate(int tick);
    double global(double local) const;
    double local(double time) const;
    void change(int tick, int rate);
    int rate() const { return changes.empty() ? cruise : changes.back().rate; }
};

struct RaceFlow {
    Vec3 spawn;
    double heading;
    std::uint32_t seed, revision;
    int version = 3;
    int next = -3 * TrafficMotion::hz;
    std::size_t changes = 0;
    struct Agent {
        std::size_t id;
        TrafficPose pose;
        double fx, fz, speed, limit, base;
        double progress, elevation, distance;
    };
    std::vector<Agent> nearby;
};

struct FreeTraffic {
    RaceFlow decisions{};
    int last_step=std::numeric_limits<int>::min();
    std::vector<clearance::Obstacle> obstacles;
    struct Block { Vec3 center,half; rigid::Frame axes; int id; };
    std::vector<Block> blocks;
    std::vector<int> gates;
    std::vector<Vec3> admitted;
    struct Guest {
        int seat=-1;
        Rider rider;
        std::vector<TrafficMotion::Occupancy> seen;
        TrafficVisitor observed{};
        std::optional<TrafficVisitor> before_hit;
    };
    std::vector<Guest> guests;
    bool replica=false;
    double last_snapshot=-INFINITY;
    double nearest(Vec3 p,Vec3 host) const {
        auto square=[&](Vec3 q){ double x=p.x-q.x,z=p.z-q.z; return x*x+z*z; };
        double d=square(host);
        for (auto& g:guests) d=std::min(d,square(g.rider.position));
        return d;
    }
};

} // namespace forzero
