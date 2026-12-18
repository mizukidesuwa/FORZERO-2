#pragma once

#include "core/math.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace forzero {

struct ExternalSubmesh {
    std::string name;
    std::vector<float> vertices; // 11-float interleaved: pos3, norm3, col3 (sRGB), uv2
    std::vector<std::uint32_t> indices;
    float roughness = 0.65f;
    float metallic = 0.0f;
};

struct ExternalModel {
    std::string path;
    std::vector<ExternalSubmesh> submeshes;
    Vec3 bounds_min{0.0, 0.0, 0.0};
    Vec3 bounds_max{0.0, 0.0, 0.0};

    double width() const { return std::max(0.1, bounds_max.x - bounds_min.x); }
    double height() const { return std::max(0.1, bounds_max.y - bounds_min.y); }
    double depth() const { return std::max(0.1, bounds_max.z - bounds_min.z); }
};

ExternalModel load_glb_model(const std::string& path, double uniform_scale = 1.0);

} // namespace forzero
