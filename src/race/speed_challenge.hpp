#pragma once

#include "engine/segments.hpp"
#include "sim/params.hpp"

#include <string>

namespace forzero {
struct CustomRoute;
struct ActivityProgress;

enum class SpeedVerdict { Pending, Passed, Slow, Interrupted, Incomplete };

// Local attempt serial or host-issued round version. The serial isn't used
// as a persistent counter: a course + ruleset + vehicle unlocks only once.
struct SpeedResult {
    static constexpr unsigned version = 1;
    unsigned rules = version;
    std::uint64_t attempt{};
    std::string section;
    segments::Metrics metrics;
    SpeedVerdict verdict = SpeedVerdict::Pending;
    // Local feedback only. The network verdict still uses the interval metrics.
    int first_slow_from = 0; // one-based gate, zero if no loss observed
};
inline int speed_target(VehicleId vehicle) { return vehicle == VehicleId::Bike ? 10 : 20; }
std::string speed_section(const CustomRoute&, VehicleId);
SpeedVerdict judge_speed(const SpeedResult&, const CustomRoute&, VehicleId, std::uint64_t expected);
std::string speed_caption(const SpeedResult&, VehicleId, bool unranked=false);
std::string speed_progress(const SpeedResult&, VehicleId, double forward_mps, bool started);
bool collect_speed(ActivityProgress&, const SpeedResult&, bool shared);

struct SpeedChallenge {
    segments::Interval interval;
    SpeedResult result;
    std::uint64_t tick{};
    void begin(const CustomRoute&, VehicleId, std::uint64_t attempt);
    void step(const CustomRoute&, VehicleId, Vec3 before, Vec3 after, double speed,
              double step_ms, std::optional<segments::Hit> hit);
    void interrupt() {
        interval.interrupt();
        result.verdict = SpeedVerdict::Interrupted;
    }
};
} // namespace forzero
