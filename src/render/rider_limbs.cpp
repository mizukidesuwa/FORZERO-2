#include "render/rider_limbs.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

namespace {

// Exact constants from FORZERO-6/src/ride/models.js & src/data/ride-presentation.js
constexpr Vec3 kCrank = {-0.062, 0.374, 0.0};
constexpr double kCrankRadius = 0.158;
constexpr Vec3 kPedalSize = {0.108, 0.028, 0.106};
constexpr double kTyreRadius = 0.347;
constexpr double kWheelTeethRatio = 2.6;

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

void RiderLimbsBuilder::append_vertex(const Vec3& p, const Vec3& n, const float col[3]) {
    out_.vertices.push_back(static_cast<float>(p.x));
    out_.vertices.push_back(static_cast<float>(p.y));
    out_.vertices.push_back(static_cast<float>(p.z));
    out_.vertices.push_back(static_cast<float>(n.x));
    out_.vertices.push_back(static_cast<float>(n.y));
    out_.vertices.push_back(static_cast<float>(n.z));
    out_.vertices.push_back(col[0]);
    out_.vertices.push_back(col[1]);
    out_.vertices.push_back(col[2]);
    out_.vertices.push_back(0.0f);
    out_.vertices.push_back(0.0f);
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

const RiderLimbsMesh& RiderLimbsBuilder::build(const Rider& rider, const Mat4& steer_transform, const Vec3& grip) {
    out_.vertices.clear();
    out_.indices.clear();

    const double spin = (rider.pedal_phase != 0.0)
        ? rider.pedal_phase
        : (-rider.travel / kTyreRadius / kWheelTeethRatio);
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
