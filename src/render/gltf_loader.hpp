#pragma once

#include "core/math.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <span>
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

// Desktop and mobile use the same bounded, embedded-buffer GLB subset.
inline constexpr std::size_t max_model_bytes=32u*1024*1024;
inline constexpr std::size_t max_model_geometry=96u*1024*1024;
ExternalModel parse_glb_model(std::span<const std::uint8_t> bytes,const std::string& path,double uniform_scale=1.);
ExternalModel load_glb_model(const std::string& path, double uniform_scale = 1.0);

} // namespace forzero
