#pragma once

#include "render/camera.hpp"
#include "world/traffic.hpp"

namespace forzero {
class MapWorldQuery;
struct TrafficDraw {
    std::size_t mesh;
    Mat4 model;
    float opacity;
    float detail;
};
std::vector<TrafficDraw> prepare_traffic(const TrafficSystem&, double time, MapWorldQuery&, const CameraFrame&,
                                         const Rider&, bool hints = true, const Vec3* shuttle = nullptr, double bus_half_length = 0);
} // namespace forzero
