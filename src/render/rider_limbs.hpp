#pragma once

#include "core/math.hpp"
#include "render/camera.hpp"
#include "sim/rider.hpp"

#include <cstdint>
#include <vector>

namespace forzero {

struct RiderLimbsMesh {
    Mat4 body_pose;
    std::vector<float> vertices; // 11-float interleaved: pos3, norm3, col3 (sRGB), uv2
    std::vector<std::uint32_t> indices;
};

class RiderLimbsBuilder {
public:
    RiderLimbsBuilder();

    const RiderLimbsMesh& build(
        const Rider& rider,
        const Mat4& steer_transform,
        const Vec3& grip = {0.43, 1.052, 0.238});

    // Arms in motorcycle coordinates. Draw with the same support pitch and chassis as the torso.
    const RiderLimbsMesh& build_trail(const Mat4& steer_transform, double support_pitch);

private:
    RiderLimbsMesh out_;

    void append_vertex(const Vec3& p, const Vec3& n, const float col[3], float u = 0, float v = 0);
    void append_tube(const Vec3& a, const Vec3& b, double r1, double r2, const float col[3], int sides = 9, bool capped = true);
    void append_box(const Vec3& center, const Vec3& size, const float col[3], double yaw = 0.0, double roll = 0.0);
    void append_ellipsoid(const Vec3& center, const Vec3& radii, const float col[3], int lon = 10, int lat = 6, double roll = 0.0);
};

} // namespace forzero
