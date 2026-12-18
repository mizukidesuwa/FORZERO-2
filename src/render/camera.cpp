#include "render/camera.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

namespace {

Vec3 v_add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 v_sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 v_scale(const Vec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
Vec3 v_lerp(const Vec3& a, const Vec3& b, double t) { return {mix(a.x, b.x, t), mix(a.y, b.y, t), mix(a.z, b.z, t)}; }
double v_dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 v_cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 v_norm(const Vec3& a) {
    const double len = std::max(std::hypot(a.x, a.y, a.z), 1e-8);
    return {a.x / len, a.y / len, a.z / len};
}

Mat4 view_at(const Vec3& eye, const Vec3& target, Vec3& out_right, Vec3& out_up, Vec3& out_back) {
    out_back = v_norm(v_sub(eye, target));
    out_right = v_norm(v_cross({0.0, 1.0, 0.0}, out_back));
    out_up = v_cross(out_back, out_right);
    Mat4 v;
    v.m = {
        static_cast<float>(out_right.x), static_cast<float>(out_up.x), static_cast<float>(out_back.x), 0.0f,
        static_cast<float>(out_right.y), static_cast<float>(out_up.y), static_cast<float>(out_back.y), 0.0f,
        static_cast<float>(out_right.z), static_cast<float>(out_up.z), static_cast<float>(out_back.z), 0.0f,
        static_cast<float>(-v_dot(out_right, eye)), static_cast<float>(-v_dot(out_up, eye)), static_cast<float>(-v_dot(out_back, eye)), 1.0f,
    };
    return v;
}

} // namespace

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

Mat4 mat4_placement(const Vec3& p, double rx, double ry, double rz) {
    const double sx = std::sin(rx), cx = std::cos(rx);
    const double sy = std::sin(ry), cy = std::cos(ry);
    const double sz = std::sin(rz), cz = std::cos(rz);
    Mat4 out;
    out.m = {
        static_cast<float>(cy * cz + sy * sx * sz), static_cast<float>(cx * sz), static_cast<float>(-sy * cz + cy * sx * sz), 0.0f,
        static_cast<float>(-cy * sz + sy * sx * cz), static_cast<float>(cx * cz), static_cast<float>(sy * sz + cy * sx * cz), 0.0f,
        static_cast<float>(sy * cx), static_cast<float>(-sx), static_cast<float>(cy * cx), 0.0f,
        static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z), 1.0f,
    };
    return out;
}

Mat4 mat4_scale(const Vec3& s) {
    Mat4 out;
    out.m[0] = static_cast<float>(s.x);
    out.m[5] = static_cast<float>(s.y);
    out.m[10] = static_cast<float>(s.z);
    return out;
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

Mat4 mat4_perspective_zo(double fov_rad, double aspect, double near_z, double far_z) {
    const double f = 1.0 / std::tan(fov_rad * 0.5);
    Mat4 out;
    out.m = {
        static_cast<float>(f / aspect), 0.0f, 0.0f, 0.0f,
        0.0f, static_cast<float>(f), 0.0f, 0.0f,
        0.0f, 0.0f, static_cast<float>(far_z / (near_z - far_z)), -1.0f,
        0.0f, 0.0f, static_cast<float>((far_z * near_z) / (near_z - far_z)), 0.0f,
    };
    return out;
}

Mat4 mat4_look_at(const Vec3& eye, const Vec3& target, const Vec3& up) {
    const Vec3 back = v_norm(v_sub(eye, target));
    Vec3 use_up = v_norm(up);
    if (std::abs(v_dot(back, use_up)) > 0.99) {
        use_up = {0.0, 0.0, 1.0};
    }
    const Vec3 right = v_norm(v_cross(use_up, back));
    const Vec3 ortho_up = v_cross(back, right);
    Mat4 v;
    v.m = {
        static_cast<float>(right.x), static_cast<float>(ortho_up.x), static_cast<float>(back.x), 0.0f,
        static_cast<float>(right.y), static_cast<float>(ortho_up.y), static_cast<float>(back.y), 0.0f,
        static_cast<float>(right.z), static_cast<float>(ortho_up.z), static_cast<float>(back.z), 0.0f,
        static_cast<float>(-v_dot(right, eye)), static_cast<float>(-v_dot(ortho_up, eye)), static_cast<float>(-v_dot(back, eye)), 1.0f,
    };
    return v;
}

Mat4 mat4_ortho_zo(double left, double right, double bottom, double top, double near_z, double far_z) {
    Mat4 out;
    out.m = {
        static_cast<float>(2.0 / (right - left)), 0.0f, 0.0f, 0.0f,
        0.0f, static_cast<float>(2.0 / (top - bottom)), 0.0f, 0.0f,
        0.0f, 0.0f, static_cast<float>(-1.0 / (far_z - near_z)), 0.0f,
        static_cast<float>(-(right + left) / (right - left)),
        static_cast<float>(-(top + bottom) / (top - bottom)),
        static_cast<float>(-near_z / (far_z - near_z)),
        1.0f,
    };
    return out;
}

const CameraFrame& RideCamera::update_third_person(const Rider& rider, WorldQuery& query, double aspect, double dt) {
    // Matches FORZERO-6 alternateCamera.third & ride-camera.js
    const double distance = aspect < 1.0 ? 6.7 : 6.3;
    const double shoulder = aspect < 1.0 ? 0.6 : 0.94;
    const double height = 3.05;
    const double look_ahead = 5.0;
    const double look_height = 1.82;

    const Vec3 f = {std::cos(rider.heading), 0.0, std::sin(rider.heading)};
    const Vec3 s = {-f.z, 0.0, f.x};
    const Vec3 p = rider.position;

    Vec3 eye = v_add(p, v_add(v_scale(f, -distance), v_add(v_scale(s, shoulder), {0.0, height, 0.0})));
    Vec3 target = v_add(p, v_add(v_scale(f, look_ahead + std::max(0.0, rider.speed) * 0.087), {0.0, look_height, 0.0}));

    if (rider.slide_angle != 0.0) {
        const double follow = clamp(rider.slide_angle * 0.52, -0.32, 0.32);
        eye = v_add(eye, v_scale(s, -distance * std::sin(follow)));
        target = v_add(target, v_scale(s, look_ahead * std::sin(follow)));
    }

    target.y += query.ride_elevation(target.x, target.z) - query.ride_elevation(p.x, p.z);

    auto ground_y = [&](double x, double z) {
        const double e = query.ride_elevation(x, z);
        const auto m = query.terrain_mesh_height(x, z);
        return m.has_value() ? std::max(e, *m) : e;
    };
    auto place_eye = [&](Vec3 pos) {
        pos.y = std::max(pos.y, ground_y(pos.x, pos.z) + 1.45);
        return pos;
    };

    eye = place_eye(eye);
    if (state_.initialized && dt > 0.0) {
        const double smooth = 1.0 - std::exp(-dt * 7.85);
        eye = place_eye(v_lerp(state_.eye, eye, smooth));
        target = v_lerp(state_.target, target, smooth);
    }

    const double fov = aspect < 1.0 ? 1.01 : 0.96;
    const double tan_y = std::tan(fov * 0.5);
    state_.eye = eye;
    state_.target = target;
    state_.tan_half_fov_x = tan_y * aspect;
    state_.tan_half_fov_y = tan_y;
    state_.near_z = 0.56;
    state_.far_z = 4200.0;
    state_.view = view_at(eye, target, state_.right, state_.up, state_.back);
    state_.vp = mat4_multiply(mat4_perspective_zo(fov, aspect, state_.near_z, state_.far_z), state_.view);
    state_.initialized = true;
    return state_;
}

} // namespace forzero
