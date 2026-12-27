#include "app/ride_setup.hpp"
#include "world/official_maps.hpp"
#include "sim/bike_build.hpp"
#include "sim/rider.hpp"
#include <algorithm>
#include <cmath>

namespace forzero {
double percentile(std::vector<double> vals, double p) {
    if (vals.empty()) return 0.0;
    std::sort(vals.begin(), vals.end());
    const double idx = clamp(p, 0.0, 1.0) * static_cast<double>(vals.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(std::floor(idx));
    const std::size_t hi = std::min(vals.size() - 1, lo + 1);
    return mix(vals[lo], vals[hi], idx - static_cast<double>(lo));
}

std::string short_map_label(const std::string& id) {
    const auto* map = official_map(id);
    return map ? std::string(map->label) : id;
}

void spawn_rider_on_map(
    Rider& rider,
    RideCamera& camera,
    const SimParams& params,
    MapWorldQuery& world,
    const std::string& preset_name,
    const BikeParts& parts,
    const DrivingTuning& tuning,
    VehicleId vehicle) {
    auto start = world.default_start();
    if (const auto* sp = world.find_spawn(preset_name)) {
        start = {{sp->x, kRoadY, sp->z}, sp->heading};
        const auto* map = official_map(world.campus(),world.map_revision());
        if (map && map->start_speed > 0 && preset_name == map->rolling_start) {
            start.spawn.y = params.terrain_contact.paved_offset;
            start.speed = map->start_speed;
        }
    }
    const auto bike = build_tuned_vehicle(vehicle, parts, tuning, params.cornering.landing_stability_cap);
    rider = make_vehicle_rider(vehicle, bike, world, start);
    camera.reset();
}

void place_rider_at_route_start(
    Rider& rider,
    RideCamera& camera,
    const SimParams& params,
    MapWorldQuery& world,
    const CustomRoute& route,
    const BikeParts& parts,
    const DrivingTuning& tuning,
    VehicleId vehicle) {
    const auto bike = build_tuned_vehicle(vehicle, parts, tuning, params.cornering.landing_stability_cap);
    rider = make_vehicle_rider(vehicle, bike, world);
    const double sx = route.start_pos.x;
    const double sz = route.start_pos.z;
    const double sy = route.starts_before_gate ? route.start_pos.y : world.ride_elevation(sx, sz) + kRoadY;
    relocate_rider(rider, {sx, sy, sz}, route.start_heading, params);
    rider.speed = 0.0;
    rider.travel = 0.0;
    camera.reset();
}

} // namespace forzero
