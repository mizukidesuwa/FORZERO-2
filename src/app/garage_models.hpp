#pragma once

#include "render/mesh_pack.hpp"
#include "render/garage_scene.hpp"
#include "render/bike_motion.hpp"
#include "sim/params.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

// Store only the names and mounts of installed hardware. Rotation is a
// uniform change, independent of the triangle count and the HUD mesh.
struct GarageModels {
    struct Point { float x, y; };
    using Model = GarageModel;
    Model bike, trail;
    bool front_tyre=false,rear_tyre=false,frame=false;
    bool trail_front=true,trail_rear=true,trail_frame=true;
    const Model &get(VehicleId v) const { return v == VehicleId::Bike ? bike : trail; }

    // FORZERO-6 src/ui/workshop-vehicle-view.js sideView
    static Point side(float x, float y, float z,float angle=0) {
        const float a=x*std::cos(angle)-z*std::sin(angle);
        z=x*std::sin(angle)+z*std::cos(angle);
        x=a;
        return {302 + 222 * (.975f * x + .2f * z), 257 - 203 * y - 5 * x + 24 * z};
    }

    void assemble(VehicleId vehicle, const MeshPack &pack, bool colored=false) {
        auto &model = vehicle == VehicleId::Bike ? bike : trail;
        model.parts.clear();
        model.stock_paint = !colored && vehicle == VehicleId::Bike;
        const auto prefix = vehicle_id_name(vehicle) + "_";
        auto draw = [&](const SubmeshData& mesh, Vec3 offset, double, double) {
            if (!mesh.indices.empty())
                model.parts.push_back({mesh.name, offset, std::uint32_t(mesh.indices.size())});
        };
        auto add=[&](const char* name,Vec3 offset) {
            if (auto mesh=pack.find(prefix+name)) draw(*mesh,offset,0,0);
        };
        if (vehicle==VehicleId::Bike) {
            front_tyre=pack.find("bike_wheel") || pack.find("bike_front_wheel");
            rear_tyre=pack.find("bike_wheel") || pack.find("bike_rear_wheel");
            frame=pack.find("bike_frame")!=nullptr;
            visit_bike_hardware([&](const char* name){return pack.find(name);},draw,
                                bike_mount(pack.rear),bike_mount(pack.front));
        } else {
            const bool paired=pack.find("trail_wheel")!=nullptr;
            trail_rear=paired || pack.find("trail_rear_wheel");
            trail_front=paired || pack.find("trail_front_wheel");
            trail_frame=pack.find("trail_frame")!=nullptr;
            add(paired?"wheel":"rear_wheel",bike_mount(pack.rear));
            add(paired?"wheel":"front_wheel",bike_mount(pack.front));
        }
        add("frame", {});
        add("swing", {});
        add("steering", bike_mount(pack.pivot));
        add("fork_lower", bike_mount(pack.pivot));
    }
};
} // namespace forzero
