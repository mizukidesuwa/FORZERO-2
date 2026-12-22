#pragma once

#include "race/time_trial.hpp"
#include "render/camera.hpp"
#include "world/map_manager.hpp"

namespace forzero {
inline constexpr Vec3 kBendEntryPos = {44.01181980057087, 8.043, 155.92305033593516};
inline constexpr double kBendEntryHeading = 0.6383393881110514;
inline constexpr Vec3 kRidgeCanopySpawn = {-183.91276346157375, 0.041, -180.2608588223959};
inline constexpr double kRidgeCanopyHeading = 1.6083649067782826;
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
