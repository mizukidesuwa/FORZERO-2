#pragma once

#include "render/mesh_pack.hpp"
#include "render/bike_motion.hpp"
#include "sim/params.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

// Project the same wheel, fork and frame meshes used by the ride renderer, once
// while loading the pack. No MeshPack pointers survive the load.
struct GarageModels {
    struct Point {
        float x, y;
    };
    struct Triangle {
        Point p[3];
        float depth, r, g, b, tint;
    };
    using Model = std::vector<Triangle>;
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

    void project(VehicleId vehicle, const MeshPack &pack,float angle=0,bool colored=false) {
        auto &model = vehicle == VehicleId::Bike ? bike : trail;
        model.clear();
        const auto prefix = vehicle_id_name(vehicle) + "_";
        auto draw = [&](const SubmeshData& mesh,Vec3 offset,double,double) {
            const auto &indices = mesh.indices;
            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                Triangle t{};
                for (int j = 0; j < 3; ++j) {
                    const float *v = mesh.vertices.data() + 11 * size_t(indices[i + j]);
                    const float x = v[0] + float(offset.x), y = v[1] + float(offset.y), z = v[2] + float(offset.z);
                    t.p[j] = side(x, y, z,angle);
                    t.depth += z*(std::cos(angle)+.205f*std::sin(angle))+
                               x*(std::sin(angle)-.205f*std::cos(angle))+.123f*y;
                    if (j != 0)
                        continue;
                    const float light = .85f + .32f * std::max(0.f, -.35f * v[3] + .67f * v[4] + .47f * v[5]);
                    // Match the frame tint mask in shaders/world.frag.glsl.
                    float mask = 0.f;
                    if (!colored && mesh.name=="bike_frame") {
                        const float d = std::hypot(v[6] - .161f, v[7] - .455f, v[8] - .427f);
                        const float m = std::clamp((.32f - d) / .18f, 0.f, 1.f);
                        mask = m * m * (3.f - 2.f * m);
                    }
                    const float lum = .299f * v[6] + .587f * v[7] + .114f * v[8];
                    constexpr float ref = .299f * .161f + .587f * .455f + .114f * .427f;
                    t.tint = light * mask * std::clamp(lum / ref, .65f, 1.35f);
                    t.r = light * v[6] * (1 - mask);
                    t.g = light * v[7] * (1 - mask);
                    t.b = light * v[8] * (1 - mask);
                }
                model.push_back(t);
            }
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
        std::stable_sort(model.begin(), model.end(),
                         [](const Triangle &a, const Triangle &b) { return a.depth < b.depth; });
    }
};
} // namespace forzero
