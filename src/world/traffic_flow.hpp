#pragma once

#include "world/traffic.hpp"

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
    struct Track {
        int id;
        std::vector<Pose> poses;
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

} // namespace forzero
