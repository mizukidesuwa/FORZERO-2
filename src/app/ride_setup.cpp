#include "app/ride_setup.hpp"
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
    if (id == "bloomsbury") return "伦敦布卢姆斯伯里";
    if (id == "yuehai") return "深圳大学粤海校区";
    if (id == "shunde") return "顺峰山公园";
    if (id == "shunde2") return "栖霭湖";
    if (id == "gdut") return "广东工业大学";
    if (id == "zzu") return "郑州大学";
    if (id == "whut") return "武汉理工大学";
    return "香港大潭水坝";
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
    if (world.campus() == "tai-tam-tuk") {
        rider = make_vehicle_rider(vehicle, params.stock_bike, params, world);
        if (preset_name == "bend") {
            relocate_rider(rider, kBendEntryPos, kBendEntryHeading, params);
            rider.speed = 8.5;
        } else if (preset_name == "ridge") {
            const Vec3 rground = world.course_ground(params.course, kRidgeCanopySpawn);
            relocate_rider(rider, rground, kRidgeCanopyHeading, params);
            rider.speed = 0.0;
        }
    } else {
        const MapSpawnPoint* sp = world.find_spawn(preset_name);
        if (!sp && !world.spawns().empty()) sp = &world.spawns().front();
        const double sx = sp ? sp->x : 0.0;
        const double sz = sp ? sp->z : 0.0;
        const double hdg = sp ? sp->heading : 0.0;
        const double sy = world.ride_elevation(sx, sz) + params.course.spawn.y;
        rider = make_vehicle_rider(vehicle, params.stock_bike, params, world);
        relocate_rider(rider, {sx, sy, sz}, hdg, params);
        rider.speed = 0.0;
        rider.travel = 0.0;
    }
    rider.bike = build_tuned_vehicle(vehicle, parts, tuning, params.cornering.landing_stability_cap);
    rider.gear = std::max(0,rider.bike.trail.manual_start-1);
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
    rider = make_vehicle_rider(vehicle, params.stock_bike, params, world);
    const double sx = route.start_pos.x;
    const double sz = route.start_pos.z;
    const double sy = route.starts_before_gate ? route.start_pos.y : world.ride_elevation(sx, sz) + params.course.spawn.y;
    relocate_rider(rider, {sx, sy, sz}, route.start_heading, params);
    rider.speed = 0.0;
    rider.travel = 0.0;
    rider.bike = build_tuned_vehicle(vehicle, parts, tuning, params.cornering.landing_stability_cap);
    rider.gear = std::max(0,rider.bike.trail.manual_start-1);
    camera.reset();
}

} // namespace forzero
