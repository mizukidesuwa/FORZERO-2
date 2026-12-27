#pragma once

#include "race/time_trial.hpp"

namespace forzero {

struct MedalTargets {
    double benchmark_ms, author_ms, gold_ms, silver_ms, bronze_ms;
    std::vector<double> splits_ms; // Cumulative, including the initial run-up.
    bool eligible;
    bool accepts(double ms) const;
    std::string medal(double ms) const;
    std::optional<double> next_medal_ms(double ms) const;
};

struct OfficialCourse {
    CustomRoute route;
    std::string base_id;
    bool reverse, loop, supports_reverse;
    int laps;
    MedalTargets bike, trail;

    bool awards_medals() const { return !reverse && laps == 1; }

    const MedalTargets& targets(VehicleId vehicle) const {
        return vehicle == VehicleId::Trail ? trail : bike;
    }
};

// A snapshot belongs to one map revision. Unsupported combinations are absent.
std::vector<OfficialCourse> load_official_courses(MapWorldQuery& world, const std::string& path);
std::vector<OfficialCourse> load_designed_courses(MapWorldQuery& world, const std::string& path);
const OfficialCourse* find_official_course(const std::vector<OfficialCourse>& courses,
                                         const std::string& base_id, bool reverse, int laps);

} // namespace forzero
