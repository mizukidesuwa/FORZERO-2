#pragma once
#include "render/camera.hpp"
#include <cmath>

namespace forzero {

struct FrustumPlane {
    double a = 0.0, b = 0.0, c = 0.0, d = 0.0;
};

using FrustumPlanes = std::array<FrustumPlane, 6>;

inline FrustumPlanes extract_frustum_planes_zo(const Mat4& vp) {
    auto r = [&](int row) -> std::array<double, 4> {
        return {vp.m[row], vp.m[4 + row], vp.m[8 + row], vp.m[12 + row]};
    };
    const auto r0 = r(0), r1 = r(1), r2 = r(2), r3 = r(3);
    auto make_plane = [](double a, double b, double c, double d) -> FrustumPlane {
        const double len = std::hypot(a, b, c);
        if (len > 1e-12) return {a / len, b / len, c / len, d / len};
        return {a, b, c, d};
    };
    return {
        make_plane(r3[0] + r0[0], r3[1] + r0[1], r3[2] + r0[2], r3[3] + r0[3]),
        make_plane(r3[0] - r0[0], r3[1] - r0[1], r3[2] - r0[2], r3[3] - r0[3]),
        make_plane(r3[0] + r1[0], r3[1] + r1[1], r3[2] + r1[2], r3[3] + r1[3]),
        make_plane(r3[0] - r1[0], r3[1] - r1[1], r3[2] - r1[2], r3[3] - r1[3]),
        make_plane(r2[0],         r2[1],         r2[2],         r2[3]),
        make_plane(r3[0] - r2[0], r3[1] - r2[1], r3[2] - r2[2], r3[3] - r2[3]),
    };
}

inline bool aabb_intersects_frustum(const FrustumPlanes& planes, const Vec3& lo, const Vec3& hi) {
    for (const auto& p : planes) {
        const double px = (p.a >= 0.0) ? hi.x : lo.x;
        const double py = (p.b >= 0.0) ? hi.y : lo.y;
        const double pz = (p.c >= 0.0) ? hi.z : lo.z;
        if (p.a * px + p.b * py + p.c * pz + p.d < -0.05) {
            return false;
        }
    }
    return true;
}

inline double aabb_horiz_dist_sq(const Vec3& eye, const Vec3& lo, const Vec3& hi) {
    const double dx = eye.x < lo.x ? (lo.x - eye.x) : (eye.x > hi.x ? (eye.x - hi.x) : 0.0);
    const double dz = eye.z < lo.z ? (lo.z - eye.z) : (eye.z > hi.z ? (eye.z - hi.z) : 0.0);
    return dx * dx + dz * dz;
}

} // namespace forzero
