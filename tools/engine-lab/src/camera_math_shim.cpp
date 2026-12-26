#include "render/camera.hpp"

#include <cmath>

// Minimal self-contained subset of math helpers required by src/render/gltf_loader.cpp.
// Avoids linking unrelated simulation/world/rendering units into the standalone GLB lab target.
namespace forzero {

Mat4 mat4_identity() {
    return Mat4{};
}

Mat4 mat4_multiply(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int col = 0; col < 16; col += 4) {
        for (int row = 0; row < 4; ++row) {
            r.m[static_cast<std::size_t>(col + row)] =
                a.m[static_cast<std::size_t>(row)] * b.m[static_cast<std::size_t>(col)] +
                a.m[static_cast<std::size_t>(row + 4)] * b.m[static_cast<std::size_t>(col + 1)] +
                a.m[static_cast<std::size_t>(row + 8)] * b.m[static_cast<std::size_t>(col + 2)] +
                a.m[static_cast<std::size_t>(row + 12)] * b.m[static_cast<std::size_t>(col + 3)];
        }
    }
    return r;
}

Mat4 mat4_from_trs(const Vec3& t, const std::array<double, 4>& q_xyzw, const Vec3& s) {
    double qx = q_xyzw[0], qy = q_xyzw[1], qz = q_xyzw[2], qw = q_xyzw[3];
    const double len = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
    if (len > 1e-12) {
        qx /= len; qy /= len; qz /= len; qw /= len;
    } else {
        qx = 0.0; qy = 0.0; qz = 0.0; qw = 1.0;
    }
    const double xx = qx * qx, yy = qy * qy, zz = qz * qz;
    const double xy = qx * qy, xz = qx * qz, yz = qy * qz;
    const double wx = qw * qx, wy = qw * qy, wz = qw * qz;

    Mat4 out;
    out.m = {
        static_cast<float>((1.0 - 2.0 * (yy + zz)) * s.x),
        static_cast<float>((2.0 * (xy + wz)) * s.x),
        static_cast<float>((2.0 * (xz - wy)) * s.x),
        0.0f,

        static_cast<float>((2.0 * (xy - wz)) * s.y),
        static_cast<float>((1.0 - 2.0 * (xx + zz)) * s.y),
        static_cast<float>((2.0 * (yz + wx)) * s.y),
        0.0f,

        static_cast<float>((2.0 * (xz + wy)) * s.z),
        static_cast<float>((2.0 * (yz - wx)) * s.z),
        static_cast<float>((1.0 - 2.0 * (xx + yy)) * s.z),
        0.0f,

        static_cast<float>(t.x),
        static_cast<float>(t.y),
        static_cast<float>(t.z),
        1.0f,
    };
    return out;
}

Vec3 mat4_transform_point(const Mat4& m, const Vec3& p) {
    return {
        m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
        m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
        m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14],
    };
}

} // namespace forzero
