#pragma once

#include "sim/bike_build.hpp"

namespace forzero {

// Negative values mean an invalid run or a target missed within its time limit.
struct BikeBenchResult {
    double accel_0_20_s = -1;
    double brake_30_m = -1;
    double flat_kmh = -1;
    double climb_8_kmh = -1;
    double wet_brake_30_m = -1;
    double sprint_peak_kmh = -1;

    bool operator==(const BikeBenchResult&) const = default;
};

// Advanced, paved, no wind/traffic/puddles. Fresh rider for each trial.
// Full gas from rest, no sprint: first tick at 20 km/h and mean speed over
// seconds 25–30 (level and +8%). Sprint: hold gas + sprint from rest for 10 s.
// Braking: start at 30 km/h and hold digital brake to zero, up to 10 s.
BikeBenchResult run_vehicle_bench(const SimParams& params, VehicleId vehicle, const BikeParts& parts,
                                  const DrivingTuning& tuning);
inline BikeBenchResult run_bike_bench(const SimParams& params, const BikeParts& parts, const DrivingTuning& tuning) {
    return run_vehicle_bench(params,VehicleId::Bike,parts,tuning);
}

} // namespace forzero
