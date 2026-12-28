#pragma once

#include "sim/rider_motion.hpp"
#include "sim/world_query.hpp"
#include "world/traffic.hpp"

namespace forzero {

class RivalRace;
struct PeerRide;

// One game snapshot includes the vehicle and all locally owned responses.
struct Rider : RiderMotion {
    double draft_charge = 0, draft_burst = 0;
    Vec3 rival_drift;
    int rival_impacts = 0;
    double rival_approach = 0;
    TrafficContact traffic;
};

Rider make_cyclist(WorldQuery& query);
Rider make_vehicle_rider(VehicleId vehicle, const BikeTuning& tuning, WorldQuery& query, const RideStart& start);
inline Rider make_vehicle_rider(VehicleId vehicle, const BikeTuning& tuning, WorldQuery& query) {
    return make_vehicle_rider(vehicle, tuning, query, query.default_start());
}
void relocate_rider(Rider& rider, const Vec3& position, double heading, const SimParams& params);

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
    const TrafficSystem* traffic = nullptr,
    std::optional<double> traffic_clock = std::nullopt,
    RivalRace* rivals = nullptr, PeerRide* peers = nullptr);

} // namespace forzero
