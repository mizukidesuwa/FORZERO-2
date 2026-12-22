#include "render/rider_limbs.hpp"
#include "render/trail_pose.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace forzero {

namespace {

// Exact constants from FORZERO-6/src/ride/models.js & src/data/ride-presentation.js
constexpr Vec3 kCrank = {-0.062, 0.374, 0.0};
constexpr double kCrankRadius = 0.158;
constexpr Vec3 kPedalSize = {0.108, 0.028, 0.106};
constexpr double kTyreRadius = 0.347;
constexpr double kLegacyVisualRatio = 2.6;

// trailKit sRGB palette from FORZERO-6/src/data/rider-skin-trail.js
constexpr float kColJersey[3]    = {0x27 / 255.0f, 0x6e / 255.0f, 0xac / 255.0f};
constexpr float kColShorts[3]    = {0x45 / 255.0f, 0x4e / 255.0f, 0x54 / 255.0f};
constexpr float kColGlove[3]     = {0x29 / 255.0f, 0x3b / 255.0f, 0x41 / 255.0f};
constexpr float kColSkin[3]      = {0xe0 / 255.0f, 0xa6 / 255.0f, 0x7e / 255.0f};
constexpr float kColSock[3]      = {0x3e / 255.0f, 0x53 / 255.0f, 0x5a / 255.0f};
constexpr float kColShoe[3]      = {0xcf / 255.0f, 0x9e / 255.0f, 0x43 / 255.0f};
constexpr float kColSole[3]      = {0x3a / 255.0f, 0x45 / 255.0f, 0x46 / 255.0f};
constexpr float kColCrankArm[3]  = {0xb4 / 255.0f, 0xba / 255.0f, 0xab / 255.0f};
constexpr float kColSpindle[3]   = {0x6b / 255.0f, 0x7c / 255.0f, 0x70 / 255.0f};
constexpr float kColPedal[3]     = {0x35 / 255.0f, 0x47 / 255.0f, 0x42 / 255.0f};
constexpr float kColReflector[3] = {0xd1 / 255.0f, 0xa0 / 255.0f, 0x5a / 255.0f};

Vec3 v_add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 v_lerp(const Vec3& a, const Vec3& b, double t) { return {mix(a.x, b.x, t), mix(a.y, b.y, t), mix(a.z, b.z, t)}; }
Vec3 v_sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 v_scale(const Vec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double v_dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 v_cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 v_unit(const Vec3& a) { return v_scale(a, 1.0 / std::max(std::hypot(a.x, a.y, a.z), 1e-8)); }

// FORZERO-6 models.js: vehicleSkinTransform('trail') has unit scale.
constexpr Vec3 kTrailMount{float(-0.270 + 0.222), float(0.843 - 0.990), 0.0};
struct TrailArm {
    Vec3 shoulder, cuff, elbow, wrist;
    double yaw;
};

// fitEverydayArm / fitArm. Solve in rider coordinates, preserving the offset
// of the sleeve cuff from the straight shoulder-to-elbow segment.
TrailArm fit_trail_arm(double side, const Mat4& grip_pose) {
    constexpr Vec3 waist{-0.193, 1.028, 0.0};
    static const Mat4 torso = mat4_multiply(mat4_placement(waist, 0, 0, 0.23), mat4_placement(v_scale(waist, -1)));
    const Vec3 shoulder{0.042, 1.302, side * 0.158};
    const Vec3 cuff{0.128, 1.205, side * 0.194};
    const Vec3 elbow{0.192, 1.133, side * 0.218};
    const Vec3 grip{0.429, 1.052, side * 0.277};
    const Vec3 upper = mat4_transform_point(torso, shoulder);
    const Vec3 wrist = v_sub(mat4_transform_point(grip_pose, grip), kTrailMount);
    const Vec3 delta = v_sub(wrist, upper);
    const double length = std::max(0.001, std::hypot(delta.x, delta.y, delta.z));
    const double reach = std::min(length, 0.30 + 0.32);
    const double mid = (0.30 * 0.30 - 0.32 * 0.32 + reach * reach) / (2 * reach);
    const double bend = std::sqrt(std::max(0.0, 0.30 * 0.30 - mid * mid));
    const Vec3 axis = v_scale(delta, 1 / length), pole{-0.4, -0.9, side * 0.35};
    const Vec3 projected = v_unit(v_sub(pole, v_scale(axis, v_dot(axis, pole))));
    const Vec3 joint = v_add(v_lerp(upper, wrist, clamp(mid / reach, 0, 1)), v_scale(projected, bend));
    const double t = (cuff.x - shoulder.x) / (elbow.x - shoulder.x);
    const Vec3 hem = v_add(v_lerp(upper, joint, t), v_sub(cuff, v_lerp(shoulder, elbow, t)));
    return {upper, hem, joint, wrist, std::atan2(grip.z - wrist.z, grip.x + 0.222)};
}

// core/shape.js beveledBoxFaces. Cache the glove's 18 panels and 8 corner triangles.
struct GloveFace {
    std::array<Vec3, 4> points;
    Vec3 normal;
    int count;
};
std::array<GloveFace, 26> glove_faces() {
    std::array<GloveFace, 26> faces{};
    std::size_t index = 0;
    const auto corner = [](std::array<int, 3> sign, int face) {
        constexpr double bevel = 0.060 * 0.16;
        return Vec3{sign[0] * (0.044 - (face == 0 ? 0 : bevel)),
                    sign[1] * (0.030 - (face == 1 ? 0 : bevel)),
                    sign[2] * (0.035 - (face == 2 ? 0 : bevel))};
    };
    const auto add = [&](std::array<Vec3, 4> points, int count = 4) {
        Vec3 n = v_unit(v_cross(v_sub(points[1], points[0]), v_sub(points[2], points[0])));
        if (v_dot(points[0], n) < 0) {
            std::reverse(points.begin(), points.begin() + count);
            n = v_scale(n, -1);
        }
        faces[index++] = {points, n, count};
    };
    for (int axis = 0; axis < 3; ++axis) {
        const int a = (axis + 1) % 3, b = (axis + 2) % 3;
        const auto p = [&](int along, int u, int v, int face) {
            std::array<int, 3> sign{};
            sign[axis] = along;
            sign[a] = u;
            sign[b] = v;
            return corner(sign, face);
        };
        for (int s : {-1, 1}) {
            add({p(s, -1, -1, axis), p(s, 1, -1, axis), p(s, 1, 1, axis), p(s, -1, 1, axis)});
        }
        for (int u : {-1, 1}) for (int v : {-1, 1}) {
            add({p(-1, u, v, a), p(1, u, v, a), p(1, u, v, b), p(-1, u, v, b)});
        }
    }
    for (int x : {-1, 1}) for (int y : {-1, 1}) for (int z : {-1, 1}) {
        const std::array<int, 3> sign{x, y, z};
        add({corner(sign, 0), corner(sign, 1), corner(sign, 2)}, 3);
    }
    return faces;
}

// everyday-rider-mesh.js createTrailTubes. A shared ring bisects the elbow.
using ArmRing = std::array<Vec3, 7>;
ArmRing arm_ring(const Vec3& center, const Vec3& axis, double radius) {
    static const auto circle = [] {
        ArmRing points;
        for (std::size_t i = 0; i < points.size(); ++i) {
            const double angle = kTau * i / points.size();
            points[i] = {std::cos(angle), std::sin(angle), 0};
        }
        return points;
    }();
    const Vec3 u = v_unit(v_cross(axis, std::abs(axis.z) > 0.9 ? Vec3{0, 1, 0} : Vec3{0, 0, 1}));
    const Vec3 v = v_cross(axis, u);
    ArmRing ring;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const Vec3 direction = v_add(v_scale(u, circle[i].x), v_scale(v, circle[i].y));
        ring[i] = v_add(center, v_scale(direction, radius));
    }
    return ring;
}

Vec3 bend_leg(const Vec3& hip, const Vec3& ankle) {
    constexpr double upper = 0.402;
    constexpr double lower = 0.405;
    const double dx = ankle.x - hip.x;
    const double dy = ankle.y - hip.y;
    const double raw_d = std::hypot(dx, dy);
    const double inv_d = 1.0 / std::max(raw_d, 1e-8);
    const double dir_x = dx * inv_d;
    const double dir_y = dy * inv_d;
    const double d = clamp(raw_d, 0.12, upper + lower - 0.004);
    const double along = (upper * upper - lower * lower + d * d) / (2.0 * d);
    const double bend = std::sqrt(std::max(0.0, upper * upper - along * along));
    const double fwd_x = -dir_y;
    const double fwd_y = dir_x;
    return {
        hip.x + dir_x * along + fwd_x * bend,
        hip.y + dir_y * along + fwd_y * bend,
        (hip.z + ankle.z) * 0.5 + signum(hip.z) * 0.018,
    };
}

Vec3 bicycle_pedal(double side, double angle) {
    return {
        kCrank.x + kCrankRadius * std::cos(angle),
        kCrank.y + kCrankRadius * std::sin(angle),
        side * 0.146,
    };
}

Vec3 bicycle_foot_target(const Vec3& pedal, double side, double foot, bool reversing, double stride) {
    if (foot <= 0.0) return pedal;
    Vec3 ground;
    if (!reversing) {
        ground = {-0.09, 0.0, side * 0.23};
    } else {
        ground = {
            -0.12 + side * 0.19 * std::sin(stride),
            0.095 * std::max(0.0, -side * std::cos(stride)) - kPedalSize.y * 0.5,
            side * 0.25,
        };
    }
    return v_lerp(pedal, ground, foot);
}

Mat4 bicycle_body_transform(double tuck, double stand, double bob, double body_roll) {
    constexpr Vec3 hip = {-0.222, 0.99, 0.0};
    constexpr double kTuckReach = 0.105;
    constexpr double kTuckPitch = -0.36;
    constexpr double kStandRise = 0.165;
    const Vec3 shift = {
        tuck * kTuckReach + stand * 0.070,
        bob + stand * kStandRise,
        0.0,
    };
    const double pitch = kTuckPitch * tuck + 0.055 * stand;
    return mat4_multiply(
        mat4_placement(v_add(hip, shift), body_roll, 0.0, pitch),
        mat4_placement({-hip.x, -hip.y, -hip.z}));
}

} // namespace

RiderLimbsBuilder::RiderLimbsBuilder() {
    out_.vertices.reserve(2400 * 11);
    out_.indices.reserve(4800);
}

void RiderLimbsBuilder::append_vertex(const Vec3& p, const Vec3& n, const float col[3], float u, float v) {
    out_.vertices.push_back(static_cast<float>(p.x));
    out_.vertices.push_back(static_cast<float>(p.y));
    out_.vertices.push_back(static_cast<float>(p.z));
    out_.vertices.push_back(static_cast<float>(n.x));
    out_.vertices.push_back(static_cast<float>(n.y));
    out_.vertices.push_back(static_cast<float>(n.z));
    out_.vertices.push_back(col[0]);
    out_.vertices.push_back(col[1]);
    out_.vertices.push_back(col[2]);
    out_.vertices.push_back(u);
    out_.vertices.push_back(v);
}

void RiderLimbsBuilder::append_tube(
    const Vec3& a, const Vec3& b, double r1, double r2, const float col[3], int sides, bool capped) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double dz = b.z - a.z;
    const double len = std::hypot(dx, dy, dz);
    const double inv = 1.0 / std::max(len, 1e-8);
    const double ax = dx * inv, ay = dy * inv, az = dz * inv;

    const bool vertical = std::abs(ay) > 0.85;
    const double sy = vertical ? 0.0 : 1.0;
    const double sz = vertical ? 1.0 : 0.0;
    const double x0 = ay * sz - az * sy;
    const double y0 = -ax * sz;
    const double z0 = ax * sy;
    const double s0 = 1.0 / std::max(std::hypot(x0, y0, z0), 1e-8);
    const double ux = x0 * s0, uy = y0 * s0, uz = z0 * s0;
    const double vx = ay * uz - az * uy;
    const double vy = az * ux - ax * uz;
    const double vz = ax * uy - ay * ux;
    const double taper = (r1 - r2) / std::max(len, 0.001);

    const std::uint32_t base = static_cast<std::uint32_t>(out_.vertices.size() / 11);
    for (int j = 0; j <= sides; ++j) {
        const double ang = kTau * static_cast<double>(j) / static_cast<double>(sides);
        const double c = std::cos(ang), s = std::sin(ang);
        const double rx = ux * c + vx * s;
        const double ry = uy * c + vy * s;
        const double rz = uz * c + vz * s;
        const double nx = rx + ax * taper;
        const double ny = ry + ay * taper;
        const double nz_ = rz + az * taper;
        const double ninv = 1.0 / std::max(std::hypot(nx, ny, nz_), 1e-8);
        const Vec3 nrm{nx * ninv, ny * ninv, nz_ * ninv};
        append_vertex({a.x + rx * r1, a.y + ry * r1, a.z + rz * r1}, nrm, col);
        append_vertex({b.x + rx * r2, b.y + ry * r2, b.z + rz * r2}, nrm, col);
    }
    for (int j = 0; j < sides; ++j) {
        const std::uint32_t v0 = base + static_cast<std::uint32_t>(j * 2);
        out_.indices.push_back(v0);
        out_.indices.push_back(v0 + 2);
        out_.indices.push_back(v0 + 3);
        out_.indices.push_back(v0);
        out_.indices.push_back(v0 + 3);
        out_.indices.push_back(v0 + 1);
    }

    if (capped) {
        const Vec3 n_a{-ax, -ay, -az};
        const Vec3 n_b{ax, ay, az};
        const std::uint32_t ca = static_cast<std::uint32_t>(out_.vertices.size() / 11);
        append_vertex(a, n_a, col);
        const std::uint32_t cb = static_cast<std::uint32_t>(out_.vertices.size() / 11);
        append_vertex(b, n_b, col);
        for (int j = 0; j < sides; ++j) {
            const double ang0 = kTau * static_cast<double>(j) / static_cast<double>(sides);
            const double ang1 = kTau * static_cast<double>(j + 1) / static_cast<double>(sides);
            const double c0 = std::cos(ang0), s0_ = std::sin(ang0);
            const double c1 = std::cos(ang1), s1_ = std::sin(ang1);
            const Vec3 p0a{a.x + (ux * c0 + vx * s0_) * r1, a.y + (uy * c0 + vy * s0_) * r1, a.z + (uz * c0 + vz * s0_) * r1};
            const Vec3 p1a{a.x + (ux * c1 + vx * s1_) * r1, a.y + (uy * c1 + vy * s1_) * r1, a.z + (uz * c1 + vz * s1_) * r1};
            const std::uint32_t va0 = static_cast<std::uint32_t>(out_.vertices.size() / 11);
            append_vertex(p0a, n_a, col);
            append_vertex(p1a, n_a, col);
            out_.indices.push_back(ca);
            out_.indices.push_back(va0 + 1);
            out_.indices.push_back(va0);

            const Vec3 p0b{b.x + (ux * c0 + vx * s0_) * r2, b.y + (uy * c0 + vy * s0_) * r2, b.z + (uz * c0 + vz * s0_) * r2};
            const Vec3 p1b{b.x + (ux * c1 + vx * s1_) * r2, b.y + (uy * c1 + vy * s1_) * r2, b.z + (uz * c1 + vz * s1_) * r2};
            const std::uint32_t vb0 = static_cast<std::uint32_t>(out_.vertices.size() / 11);
            append_vertex(p0b, n_b, col);
            append_vertex(p1b, n_b, col);
            out_.indices.push_back(cb);
            out_.indices.push_back(vb0);
            out_.indices.push_back(vb0 + 1);
        }
    }
}

void RiderLimbsBuilder::append_box(const Vec3& center, const Vec3& size, const float col[3], double yaw, double roll) {
    const Mat4 m = mat4_placement(center, 0.0, yaw, roll);
    const double hx = size.x * 0.5, hy = size.y * 0.5, hz = size.z * 0.5;
    struct Face { Vec3 n; Vec3 v[4]; };
    const Face faces[6] = {
        {{1, 0, 0},  {{hx, -hy, hz}, {hx, -hy, -hz}, {hx, hy, -hz}, {hx, hy, hz}}},
        {{-1, 0, 0}, {{-hx, -hy, -hz}, {-hx, -hy, hz}, {-hx, hy, hz}, {-hx, hy, -hz}}},
        {{0, 1, 0},  {{-hx, hy, hz}, {hx, hy, hz}, {hx, hy, -hz}, {-hx, hy, -hz}}},
        {{0, -1, 0}, {{-hx, -hy, -hz}, {hx, -hy, -hz}, {hx, -hy, hz}, {-hx, -hy, hz}}},
        {{0, 0, 1},  {{-hx, -hy, hz}, {hx, -hy, hz}, {hx, hy, hz}, {-hx, hy, hz}}},
        {{0, 0, -1}, {{hx, -hy, -hz}, {-hx, -hy, -hz}, {-hx, hy, -hz}, {hx, hy, -hz}}},
    };
    for (const auto& f : faces) {
        const Vec3 wn{
            m.m[0] * f.n.x + m.m[4] * f.n.y + m.m[8] * f.n.z,
            m.m[1] * f.n.x + m.m[5] * f.n.y + m.m[9] * f.n.z,
            m.m[2] * f.n.x + m.m[6] * f.n.y + m.m[10] * f.n.z,
        };
        const std::uint32_t base = static_cast<std::uint32_t>(out_.vertices.size() / 11);
        for (int k = 0; k < 4; ++k) {
            append_vertex(mat4_transform_point(m, f.v[k]), wn, col);
        }
        out_.indices.push_back(base);
        out_.indices.push_back(base + 1);
        out_.indices.push_back(base + 2);
        out_.indices.push_back(base);
        out_.indices.push_back(base + 2);
        out_.indices.push_back(base + 3);
    }
}

void RiderLimbsBuilder::append_ellipsoid(
    const Vec3& center, const Vec3& radii, const float col[3], int lon, int lat, double roll) {
    const Mat4 m = mat4_placement(center, 0.0, 0.0, roll);
    const std::uint32_t base = static_cast<std::uint32_t>(out_.vertices.size() / 11);
    for (int j = 0; j <= lat; ++j) {
        const double phi = kPi * static_cast<double>(j) / static_cast<double>(lat);
        const double y = std::cos(phi);
        const double r = std::sin(phi);
        for (int i = 0; i <= lon; ++i) {
            const double th = kTau * static_cast<double>(i) / static_cast<double>(lon);
            const double nx = std::cos(th) * r;
            const double ny = y;
            const double nz_ = std::sin(th) * r;
            const Vec3 local_p{nx * radii.x, ny * radii.y, nz_ * radii.z};
            const double inx = nx / std::max(radii.x, 1e-5);
            const double iny = ny / std::max(radii.y, 1e-5);
            const double inz = nz_ / std::max(radii.z, 1e-5);
            const double inv = 1.0 / std::max(std::hypot(inx, iny, inz), 1e-8);
            const Vec3 ln{inx * inv, iny * inv, inz * inv};
            const Vec3 wn{
                m.m[0] * ln.x + m.m[4] * ln.y + m.m[8] * ln.z,
                m.m[1] * ln.x + m.m[5] * ln.y + m.m[9] * ln.z,
                m.m[2] * ln.x + m.m[6] * ln.y + m.m[10] * ln.z,
            };
            append_vertex(mat4_transform_point(m, local_p), wn, col);
        }
    }
    const int ring = lon + 1;
    for (int j = 0; j < lat; ++j) {
        for (int i = 0; i < lon; ++i) {
            const std::uint32_t a = base + static_cast<std::uint32_t>(j * ring + i);
            const std::uint32_t b = a + static_cast<std::uint32_t>(ring);
            out_.indices.push_back(a);
            out_.indices.push_back(b);
            out_.indices.push_back(b + 1);
            out_.indices.push_back(a);
            out_.indices.push_back(b + 1);
            out_.indices.push_back(a + 1);
        }
    }
}

const RiderLimbsMesh& RiderLimbsBuilder::build_trail(const Mat4& steer_transform, double support_pitch) {
    out_.vertices.clear();
    out_.indices.clear();
    out_.body_pose = mat4_identity();

    // The renderer pitches the seated body about the footrests. Undo that
    // rotation at the grips so the hands follow the handlebar under braking.
    const Mat4 target = mat4_multiply(trail_support_pitch(support_pitch), steer_transform);
    const TrailArm arms[] = {fit_trail_arm(-1, target), fit_trail_arm(1, target)};
    const auto face = [&](const std::array<Vec3, 4>& points, int count, const Vec3& normal, const float* color) {
        const auto start = static_cast<std::uint32_t>(out_.vertices.size() / 11);
        for (int i = 0; i < count; ++i) {
            append_vertex(v_add(points[i], kTrailMount), normal, color,
                          count == 4 && (i == 1 || i == 2), count == 4 && i >= 2);
        }
        out_.indices.insert(out_.indices.end(), {start, start + 1, start + 2});
        if (count == 4) out_.indices.insert(out_.indices.end(), {start, start + 2, start + 3});
    };
    // movingPoweredSkinArms emits the two gloves before flushing the tube chains.
    static const auto glove = glove_faces();
    for (const auto& arm : arms) {
        const Mat4 pose = mat4_placement(arm.wrist, 0, arm.yaw, -0.13);
        const Mat4 rotation = mat4_placement({}, 0, arm.yaw, -0.13);
        for (const auto& panel : glove) {
            std::array<Vec3, 4> points{};
            for (int i = 0; i < panel.count; ++i) points[i] = mat4_transform_point(pose, panel.points[i]);
            face(points, panel.count, mat4_transform_point(rotation, panel.normal), kColGlove);
        }
    }
    const auto lid = [&](const ArmRing& ring, const float* color) {
        const Vec3 normal = v_unit(v_cross(v_sub(ring[1], ring[0]), v_sub(ring[2], ring[0])));
        for (std::size_t i = 1; i + 1 < ring.size(); ++i) {
            face({ring[0], ring[i], ring[i + 1]}, 3, normal, color);
        }
    };
    const auto join = [&](const ArmRing& a, const ArmRing& b, const float* color) {
        for (std::size_t i = 0; i < a.size(); ++i) {
            const auto k = (i + 1) % a.size();
            const Vec3 normal = v_unit(v_cross(v_sub(a[k], a[i]), v_sub(b[i], a[i])));
            face({a[i], a[k], b[k], b[i]}, 4, normal, color);
        }
    };
    for (const auto& arm : arms) {
        const Vec3 sleeve = v_unit(v_sub(arm.cuff, arm.shoulder));
        const Vec3 upper = v_unit(v_sub(arm.elbow, arm.cuff));
        const Vec3 forearm = v_unit(v_sub(arm.wrist, arm.elbow));
        const Vec3 cuff_axis = v_unit(v_add(sleeve, upper));
        const auto shoulder = arm_ring(arm.shoulder, sleeve, 0.091);
        const auto hem = arm_ring(arm.cuff, cuff_axis, 0.077);
        const auto cuff = arm_ring(arm.cuff, cuff_axis, 0.055);
        const auto elbow = arm_ring(arm.elbow, v_unit(v_add(upper, forearm)), 0.047);
        const auto wrist = arm_ring(arm.wrist, forearm, 0.032);
        auto back = shoulder;
        std::reverse(back.begin(), back.end());
        lid(back, kColJersey);
        join(shoulder, hem, kColJersey);
        join(hem, cuff, kColJersey);
        join(cuff, elbow, kColSkin);
        join(elbow, wrist, kColSkin);
        lid(wrist, kColSkin);
    }
    return out_;
}

const RiderLimbsMesh& RiderLimbsBuilder::build(const Rider& rider, const Mat4& steer_transform, const Vec3& grip) {
    out_.vertices.clear();
    out_.indices.clear();

    const double spin = (rider.pedal_phase != 0.0)
        ? rider.pedal_phase
        : (-rider.travel / kTyreRadius / kLegacyVisualRatio);
    const bool reversing = (rider.airtime == 0.0) && (rider.speed < -0.05);
    const double reverse_k = (rider.airtime > 0.0) ? 0.0 : clamp(-rider.speed / 0.4, 0.0, 1.0);
    const double foot = std::max(reverse_k, rider.foot_step);
    const double stride = -rider.travel * kTau / 1.2;
    const double tuck = rider.tuck;
    const double stand = rider.stand;
    const double bob = 0.009 * std::cos(spin * 2.0) + stand * 0.012 * std::sin(spin) +
        (reversing ? foot * (0.008 * std::cos(2.0 * stride) - 0.035) : 0.0);
    const double body_roll = clamp(rider.lean * 0.28, -0.22, 0.22);

    out_.body_pose = bicycle_body_transform(tuck, stand, bob, body_roll);

    for (double side : {-1.0, 1.0}) {
        const double a = spin + (side < 0.0 ? kPi : 0.0);
        const Vec3 pedal = bicycle_pedal(side, a);
        const double foot_angle = mix(0.12 * std::sin(a) - 0.07, 0.0, reversing ? foot : 0.0);
        const Vec3 target = bicycle_foot_target(pedal, side, foot, reversing, stride);
        const Mat4 shoe_place = mat4_placement(v_add(target, {0.037, 0.032, 0.0}), 0.0, 0.0, foot_angle);

        const Vec3 hip = mat4_transform_point(out_.body_pose, {-0.222, 0.990, side * 0.109});
        const Vec3 ankle = mat4_transform_point(shoe_place, {-0.076, 0.048, 0.0});
        const Vec3 knee = bend_leg(hip, ankle);
        const Vec3 cuff = v_lerp(hip, knee, 0.82);
        const Vec3 shoe_cuff = v_lerp(ankle, knee, 0.29);

        // Cranks, spindles, pedals & amber reflectors
        append_tube({kCrank.x, kCrank.y, side * 0.076}, {pedal.x, pedal.y, side * 0.103}, 0.020, 0.017, kColCrankArm, 7);
        append_tube({pedal.x, pedal.y, side * 0.095}, {pedal.x, pedal.y, side * 0.189}, 0.011, 0.011, kColSpindle, 7);
        append_box(pedal, kPedalSize, kColPedal);
        append_box({pedal.x, pedal.y, side * 0.20}, {0.068, 0.018, 0.010}, kColReflector);

        // Legs (shorts -> knee -> calf -> sock -> trail shoe)
        append_tube(hip, cuff, 0.080, 0.060, kColShorts, 9);
        append_tube(cuff, knee, 0.056, 0.050, kColSkin, 9, false);
        append_ellipsoid(knee, {0.053, 0.049, 0.054}, kColSkin, 8, 5);
        append_tube(knee, shoe_cuff, 0.050, 0.031, kColSkin, 9, false);
        append_tube(shoe_cuff, ankle, 0.033, 0.028, kColSock, 8);
        append_ellipsoid(mat4_transform_point(shoe_place, {0.0, 0.0, 0.0}), {0.115, 0.043, 0.050}, kColShoe, 10, 6, foot_angle);
        append_ellipsoid(mat4_transform_point(shoe_place, {0.010, -0.028, 0.0}), {0.118, 0.020, 0.051}, kColSole, 10, 5, foot_angle);

        // Arms (jersey sleeve -> forearm -> gloved hand gripping handlebar)
        const Vec3 shoulder = mat4_transform_point(out_.body_pose, {-0.02, 1.347, side * 0.143});
        const Vec3 hand = mat4_transform_point(steer_transform, {grip.x, grip.y + 0.016, side * grip.z});
        const Vec3 elbow = v_lerp(mat4_transform_point(out_.body_pose, {0.151, 1.136, side * 0.204}), hand, tuck * 0.25);
        const Vec3 hem = v_lerp(shoulder, elbow, 0.57);

        append_ellipsoid(shoulder, {0.067, 0.075, 0.071}, kColJersey, 10, 6, -0.22);
        append_tube(shoulder, hem, 0.070, 0.058, kColJersey, 9);
        append_tube(hem, elbow, 0.052, 0.041, kColSkin, 8, false);
        append_ellipsoid(elbow, {0.043, 0.048, 0.042}, kColSkin, 8, 5);
        append_tube(elbow, hand, 0.045, 0.028, kColSkin, 9);
        append_ellipsoid(hand, {0.048, 0.031, 0.040}, kColGlove, 9, 6, -0.12);
    }

    return out_;
}

} // namespace forzero
