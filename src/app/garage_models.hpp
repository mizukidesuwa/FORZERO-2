#pragma once

#include "render/mesh_pack.hpp"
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
        const float origin[3]{};
        auto add = [&](const char *name, const float *offset) {
            auto *mesh = pack.find(prefix + name);
            if (!mesh)
                return;
            const auto &indices = mesh->indices;
            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                Triangle t{};
                for (int j = 0; j < 3; ++j) {
                    const float *v = mesh->vertices.data() + 11 * size_t(indices[i + j]);
                    const float x = v[0] + offset[0], y = v[1] + offset[1], z = v[2] + offset[2];
                    t.p[j] = side(x, y, z,angle);
                    t.depth += z*(std::cos(angle)+.205f*std::sin(angle))+
                               x*(std::sin(angle)-.205f*std::cos(angle))+.123f*y;
                    if (j != 0)
                        continue;
                    const float light = .85f + .32f * std::max(0.f, -.35f * v[3] + .67f * v[4] + .47f * v[5]);
                    // Match the frame tint mask in shaders/world.frag.glsl.
                    float mask = 0.f;
                    if (!colored && vehicle == VehicleId::Bike && name == std::string_view("frame")) {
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
        add(pack.find(prefix+"rear_wheel")?"rear_wheel":"wheel", pack.rear);
        add("wheel", pack.front);
        add("frame", origin);
        add("swing", origin);
        add("steering", pack.pivot);
        add("fork_lower", pack.pivot);
        std::stable_sort(model.begin(), model.end(),
                         [](const Triangle &a, const Triangle &b) { return a.depth < b.depth; });
    }
};
} // namespace forzero
