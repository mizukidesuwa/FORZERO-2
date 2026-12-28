#pragma once

#include "race/time_trial.hpp"
#include "render/camera.hpp"
#include "world/map_manager.hpp"

namespace forzero {
inline constexpr const char* kDefaultExternalGlb = "assets/external/dam-roadblock.glb";

struct ExternalPlacement {
    double x = 0.0;
    double z = 0.0;
    double yaw = 0.0;
    double scale = 1.0;
    bool custom_pos = false;
};

double percentile(std::vector<double> vals, double p);
std::string short_map_label(const std::string& id);
void spawn_rider_on_map(
    Rider& rider,
    RideCamera& camera,
    const SimParams& params,
    MapWorldQuery& world,
    const std::string& preset_name,
    const BikeParts& parts,
    const DrivingTuning& tuning = {},
    VehicleId vehicle = VehicleId::Bike);
void place_rider_at_route_start(
    Rider& rider,
    RideCamera& camera,
    const SimParams& params,
    MapWorldQuery& world,
    const CustomRoute& route,
    const BikeParts& parts,
    const DrivingTuning& tuning = {},
    VehicleId vehicle = VehicleId::Bike);
} // namespace forzero
