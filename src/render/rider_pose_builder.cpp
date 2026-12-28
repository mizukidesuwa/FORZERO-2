#include "render/rider_pose_builder.hpp"
#include "render/skin_mesh.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

namespace {

using namespace skin;

struct VehicleRigPose {
    Mat4 root;
    Mat4 chassis;
    Mat4 swing;
    Mat4 fork;
    Mat4 steer;
    Vec3 front_hub{};
    double front_squash = 0., rear_squash = 0.;
    double turn = 0.0;
    double spin = 0.0;
};

VehicleRigPose solve_vehicle_rig(const Rider& rider, bool is_trail, const RiderPackLayout& layout,
                                 double front_travel, double rear_travel, const SupportMotion* motion = nullptr) {
    VehicleRigPose rig{};
    rig.root = ride_transform(rider, is_trail);
    const VehicleMetrics& m = is_trail ? layout.trail : layout.bike;
    const double span = m.front.x - m.rear.x;
    if (motion && rider.has_terrain_contact && span > .1) {
        // Lower the hubs by the amount removed at the contact patch, without
        // changing the rolling radius, wheel phase or simulated contact.
        const double depth = is_trail ? .017 : .009;
        rig.front_squash = depth * motion->front;
        rig.rear_squash = depth * motion->rear;
        const double pitch = std::atan2(rig.rear_squash - rig.front_squash, span);
        Vec3 pivot = m.rear;
        pivot.y -= rig.rear_squash;
        rig.root = mat4_multiply(rig.root, mat4_multiply(mat4_placement(pivot, 0., 0., pitch),
                                                        mat4_placement(m.rear * -1.)));
    }
    rig.chassis = rig.root;
    rig.swing = rig.root;
    if (is_trail) {
        compute_trail_suspension(rig.root, front_travel, rear_travel, m, rig.chassis, rig.swing);
    } else if (motion && span > .1) {
        // Hardtail: pitch the frame and rider about the rear axle. The
        // telescoping lower fork and both wheel hubs stay on the road.
        const double pitch = -std::atan2(clamp(front_travel, -.035, .035), span);
        rig.chassis = mat4_multiply(rig.root, mat4_multiply(mat4_placement(m.rear, 0., 0., pitch),
                                                           mat4_placement(m.rear * -1.)));
    }
    rig.turn = (is_trail ? kTrailSteerScale : kBikeSteerScale) * rider.steering;
    rig.spin = -rider.travel / m.tyre_radius;
    rig.fork = mat4_placement(m.pivot, 0.0, rig.turn, 0.0);
    rig.steer = mat4_multiply(rig.fork, mat4_placement({-m.pivot.x, -m.pivot.y, -m.pivot.z}));
    rig.front_hub = mat4_transform_point(rig.steer, m.front);
    return rig;
}

struct RiderDrawSource {
    gpu::MotionKey identity;
    std::uint32_t revision;
    bool trail;

    gpu::MotionPart part(RiderPart role) const {
        auto key=identity;
        key.part=static_cast<std::uint16_t>(role);
        return {key,revision*2+unsigned(trail)};
    }

    gpu::MotionPart generated(RiderPart role) const {
        auto result=part(role);
        result.deformation=gpu::Deformation::Generated;
        // A skin or pose builder can change vertex order at any time.
        result.corresponding_vertices=false;
        return result;
    }

    RiderDrawItem mesh(RiderPart role, RiderMeshBank bank, const char* name, const Mat4& model,
                       float roughness, bool use_mesh_cull, const float* paint,
                       bool shadow_pass, bool main_pass, unsigned variant=0) const {
        RiderDrawItem item{};
        item.part = part(role);
        // Stable roles can switch between banks or discrete foot poses.
        item.part.source=(item.part.source*4+unsigned(bank))*6+variant;
        item.bank = bank;
        item.part_name = name;
        item.dynamic_slot = RiderDynamicSlot::None;
        item.model = model;
        item.roughness = roughness;
        item.use_mesh_cull = use_mesh_cull;
        if (paint) {
            item.has_paint = true;
            item.paint_rgb[0] = paint[0];
            item.paint_rgb[1] = paint[1];
            item.paint_rgb[2] = paint[2];
        }
        item.shadow_pass = shadow_pass;
        item.main_pass = main_pass;
        return item;
    }

    RiderDrawItem limbs(RiderDynamicSlot slot, const Mat4& model, float roughness,
                        bool shadow_pass, bool main_pass) const {
        RiderDrawItem item{};
        item.part = generated(RiderPart::Limbs);
        item.dynamic_slot = slot;
        item.model = model;
        item.roughness = roughness;
        item.use_mesh_cull = false;
        item.shadow_pass = shadow_pass;
        item.main_pass = main_pass;
        return item;
    }
};

RiderDynamicSlot street_slot_for(std::size_t idx) {
    switch (idx) {
        case 0: return RiderDynamicSlot::StreetPeer0;
        case 1: return RiderDynamicSlot::StreetPeer1;
        default: return RiderDynamicSlot::StreetPeer2;
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Absorbed Pose & Suspension Functions
// ---------------------------------------------------------------------------

Mat4 ride_transform(const Rider& rider, bool is_trail) {
    const double pitch = rider.has_terrain_contact ? rider.terrain_contact.pitch : 0.0;
    const double lift = rider.front_lift - rider.rear_lift;
    const double pedal = (!is_trail && rider.speed > 3.0) ? (rider.stand * std::sin(rider.pedal_phase) * 0.048) : 0.0;
    const double roll = rider.edge_roll + rider.fall_roll;
    const double heave = std::abs(lift) * 0.53 + std::abs(roll) * 0.24;
    const Vec3 pos{rider.position.x, rider.position.y + 0.004 + heave, rider.position.z};
    return mat4_placement(pos, rider.lean + roll + pedal, -rider.heading - rider.air_yaw, pitch + lift + rider.air_pitch);
}

Mat4 trail_support_pitch(double pitch) {
    return mat4_multiply(
        mat4_placement(kTrailFootrest, 0.0, 0.0, pitch),
        mat4_placement({-kTrailFootrest.x, -kTrailFootrest.y, -kTrailFootrest.z}));
}

double trail_load_response(const Rider& rider, const SimParams& params) {
    const auto& p = params.rider_pitch;
    if (!rider.has_front_load || !rider.has_terrain_contact)
        return clamp(rider.brake_deceleration / p.full_decel, 0.0, 1.0);
    const auto& contact = rider.terrain_contact;
    if (rider.speed <= 0.0 || rider.crash_time || !contact.front || !contact.rear) return 0.0;
    const auto& car = params.trail_chassis;
    const auto& axles = params.axles_for(VehicleId::Trail);
    const double shift = rider.front_load - car.front - car.cog * std::tan(contact.pitch) / (axles[1] - axles[0]);
    const double dive = clamp((shift - p.dead_band) / (p.full_dive - p.dead_band), 0.0, 1.0);
    const double drive = clamp((-shift - p.dead_band) / (p.full_drive - p.dead_band), 0.0, 1.0);
    return (dive - p.drive_limit * drive) * std::min(1.0, rider.speed / p.moving);
}

double trail_brake_pitch(const Rider& rider, const SimParams& params, double prior, double dt) {
    if (rider.vehicle != VehicleId::Trail) return 0.0;
    const auto& p = params.rider_pitch;
    const double stroke = rider.has_suspension ? rider.suspension.front.travel - rider.suspension.rear.travel : 0.0;
    const double response = clamp(trail_load_response(rider, params) + stroke * 3.0, -0.78, 1.0);
    return mix(prior, response * p.maximum, 1.0 - std::exp(-p.rate * dt));
}

void RiderFeedback::step(const Rider& r, const SimParams& params) {
    if (vehicle != r.vehicle || !r.has_terrain_contact) {
        *this = {};
        vehicle = r.vehicle;
        if (!r.has_terrain_contact) return;
    }
    const auto& ground = r.terrain_contact;
    const bool supported = !r.crash_time && !r.airtime && (ground.front || ground.rear);
    const bool trail = r.vehicle == VehicleId::Trail;
    const double dt = params.clock.physics_step;
    brake_pitch = trail_brake_pitch(r, params, brake_pitch, dt);
    auto pressure = [&](bool contact, double weight, double lift, const AxleState& axle) {
        if (!contact || !r.has_front_load) return 0.;
        const double normal = r.has_suspension ? axle.contact : 1.;
        return weight * normal * clamp(1. - lift / .025, 0., 1.);
    };
    const double grip = std::max({r.grip_load, r.front_slip, r.rear_slip, r.brake_lock});
    motion.advance({r.speed, r.accel, ground.rear ? r.throttle : 0., r.brake,
                    r.lean, r.yaw_rate, r.cadence, r.foot_step, r.landing_impulse, supported,
                    grip, r.lateral_speed, r.slide_angle,
                    pressure(ground.front, r.front_load, r.front_lift, r.suspension.front),
                    pressure(ground.rear, 1. - r.front_load, r.rear_lift, r.suspension.rear)},
                   dt, trail ? 6.0 : 4.6, trail ? 9.0 : 7.5);
}

void RidePose::before_step(const Rider& r) {
    previous_ = Sample{
        r.position, r.heading, r.lean, r.travel,
        r.has_terrain_contact ? std::optional<double>{r.terrain_contact.pitch} : std::nullopt,
        r.vehicle,
    };
}

const Rider& RidePose::sample(const Rider& r, double fraction) {
    if (!previous_ || previous_->vehicle != r.vehicle) return r;
    const auto& a = *previous_;
    const double dx = r.position.x - a.p.x, dz = r.position.z - a.p.z;
    const double t = clamp(fraction, 0.0, 1.0);
    if (dx * dx + dz * dz >= 36.0 || t >= 0.999) return r;
    shown_ = r;
    shown_.position = {mix(a.p.x, r.position.x, t), mix(a.p.y, r.position.y, t), mix(a.p.z, r.position.z, t)};
    const double turn = r.heading - a.heading;
    shown_.heading = a.heading + std::atan2(std::sin(turn), std::cos(turn)) * t;
    shown_.lean = mix(a.lean, r.lean, t);
    shown_.travel = mix(a.travel, r.travel, t);
    if (a.pitch && r.has_terrain_contact)
        shown_.terrain_contact.pitch = mix(*a.pitch, r.terrain_contact.pitch, t);
    return shown_;
}

// ---------------------------------------------------------------------------
// Unified Geometry Emitter
// ---------------------------------------------------------------------------

void RiderMeshEmitter::face(const std::array<Vec3, 4>& points, int count,
                            const Vec3& normal, const Vec3& color, bool quad_uv) {
    const auto start = index();
    for (int i = 0; i < count; ++i) {
        const float tu = quad_uv ? static_cast<float>(count == 4 && (i == 1 || i == 2)) : u;
        const float tv = quad_uv ? static_cast<float>(count == 4 && i >= 2) : v;
        vertex_uv(points[static_cast<std::size_t>(i)], normal, color, tu, tv);
    }
    tri(start, start + 1, start + 2);
    if (count == 4) tri(start, start + 2, start + 3);
}

void RiderMeshEmitter::tube(const Vec3& a, const Vec3& b, double r1, double r2,
                            const Vec3& color, int sides, bool capped) {
    const V delta = b - a;
    const V axis = unit(delta);
    const V ref = std::abs(axis.y) > 0.85 ? V{0.0, 0.0, 1.0} : V{0.0, 1.0, 0.0};
    const V ax_u = unit(cross(axis, ref));
    const V ax_v = cross(axis, ax_u);
    const double taper = (r1 - r2) / std::max(0.001, len(delta));
    const auto start = index();
    for (int i = 0; i <= sides; ++i) {
        const double angle = kTau * static_cast<double>(i) / static_cast<double>(sides);
        const V radial = ax_u * std::cos(angle) + ax_v * std::sin(angle);
        const V normal = unit(radial + axis * taper);
        vertex(a + radial * r1, normal, color);
        vertex(b + radial * r2, normal, color);
        const auto j = start + static_cast<std::uint32_t>(2 * i);
        if (i > 0) {
            tri(j - 2, j, j + 1);
            tri(j - 2, j + 1, j - 1);
        }
    }
    if (!capped) return;
    for (int end : {0, 1}) {
        const V n = axis * (end ? 1.0 : -1.0);
        const V c = end ? b : a;
        const double radius = end ? r2 : r1;
        const auto base = index();
        vertex(c, n, color);
        for (int i = 0; i <= sides; ++i) {
            const double angle = kTau * static_cast<double>(i) / static_cast<double>(sides);
            vertex(c + (ax_u * std::cos(angle) + ax_v * std::sin(angle)) * radius, n, color);
            if (i > 0) {
                tri(base,
                    base + static_cast<std::uint32_t>(i + 1 - end),
                    base + static_cast<std::uint32_t>(i + end));
            }
        }
    }
}

void RiderMeshEmitter::box(const Vec3& center, const Vec3& size, const Vec3& color,
                           bool beveled, double yaw, double roll, bool quad_uv) {
    const double bevel = beveled ? 0.16 * std::min({size.x, size.y, size.z}) : 0.0;
    auto corner = [&](std::array<int, 3> sign, int face_axis) -> V {
        return {
            sign[0] * (size.x * 0.5 - (face_axis == 0 ? 0.0 : bevel)),
            sign[1] * (size.y * 0.5 - (face_axis == 1 ? 0.0 : bevel)),
            sign[2] * (size.z * 0.5 - (face_axis == 2 ? 0.0 : bevel)),
        };
    };
    auto panel = [&](std::array<V, 4> pts, int count = 4) {
        V n = unit(cross(pts[1] - pts[0], pts[2] - pts[0]));
        if (dot(pts[0], n) < 0.0) {
            std::reverse(pts.begin(), pts.begin() + count);
            n = n * (-1.0);
        }
        std::array<V, 4> world_pts{};
        for (int j = 0; j < count; ++j) {
            world_pts[static_cast<std::size_t>(j)] = center + rotate(pts[static_cast<std::size_t>(j)], roll, yaw);
        }
        face(world_pts, count, rotate(n, roll, yaw), color, quad_uv);
    };
    for (int axis = 0; axis < 3; ++axis) {
        const int a = (axis + 1) % 3, b = (axis + 2) % 3;
        auto pt = [&](int sign, int cu, int cv, int f) {
            std::array<int, 3> d{};
            d[static_cast<std::size_t>(axis)] = sign;
            d[static_cast<std::size_t>(a)] = cu;
            d[static_cast<std::size_t>(b)] = cv;
            return corner(d, f);
        };
        for (int s : {-1, 1}) {
            panel({pt(s, -1, -1, axis), pt(s, 1, -1, axis), pt(s, 1, 1, axis), pt(s, -1, 1, axis)});
        }
        if (beveled) {
            for (int cu : {-1, 1}) {
                for (int cv : {-1, 1}) {
                    panel({pt(-1, cu, cv, a), pt(1, cu, cv, a), pt(1, cu, cv, b), pt(-1, cu, cv, b)});
                }
            }
        }
    }
    if (beveled) {
        for (int x : {-1, 1}) {
            for (int y : {-1, 1}) {
                for (int z : {-1, 1}) {
                    const std::array<int, 3> d{x, y, z};
                    panel({corner(d, 0), corner(d, 1), corner(d, 2)}, 3);
                }
            }
        }
    }
}

void RiderMeshEmitter::ellipsoid(const Vec3& center, const Vec3& radii, const Vec3& color,
                                 int lon, int lat, double yaw, double roll) {
    const double rx = std::max(radii.x, 1e-5);
    const double ry = std::max(radii.y, 1e-5);
    const double rz = std::max(radii.z, 1e-5);
    const auto base = index();
    for (int j = 0; j <= lat; ++j) {
        const double phi = kPi * static_cast<double>(j) / static_cast<double>(lat);
        const double y = std::cos(phi);
        const double rad = std::sin(phi);
        for (int i = 0; i <= lon; ++i) {
            const double th = kTau * static_cast<double>(i) / static_cast<double>(lon);
            const double x = rad * std::cos(th);
            const double z = rad * std::sin(th);
            const V n = unit({x / rx, y / ry, z / rz});
            vertex(center + rotate({x * radii.x, y * radii.y, z * radii.z}, roll, yaw),
                   rotate(n, roll, yaw), color);
            if (i > 0 && j > 0) {
                const auto d = base + static_cast<std::uint32_t>(j * (lon + 1) + i);
                const auto a = d - static_cast<std::uint32_t>(lon + 2);
                if (j > 1) tri(a, a + 1, d);
                if (j < lat) tri(a, d, d - 1);
            }
        }
    }
}

ArmRing RiderMeshEmitter::make_ring(const Vec3& center, const Vec3& axis, double radius) {
    static const ArmRing kCircle = [] {
        ArmRing points{};
        for (std::size_t i = 0; i < points.size(); ++i) {
            const double angle = kTau * static_cast<double>(i) / static_cast<double>(points.size());
            points[i] = {std::cos(angle), std::sin(angle), 0.0};
        }
        return points;
    }();
    const V u_dir = unit(cross(axis, std::abs(axis.z) > 0.9 ? V{0.0, 1.0, 0.0} : V{0.0, 0.0, 1.0}));
    const V v_dir = cross(axis, u_dir);
    ArmRing ring{};
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const V dir = u_dir * kCircle[i].x + v_dir * kCircle[i].y;
        ring[i] = center + dir * radius;
    }
    return ring;
}

void RiderMeshEmitter::join_rings(const ArmRing& a, const ArmRing& b, const Vec3& color, bool quad_uv) {
    for (std::size_t i = 0; i < a.size(); ++i) {
        const std::size_t k = (i + 1) % a.size();
        const V normal = unit(cross(a[k] - a[i], b[i] - a[i]));
        face({a[i], a[k], b[k], b[i]}, 4, normal, color, quad_uv);
    }
}

void RiderMeshEmitter::cap_ring_indexed(const ArmRing& ring, const Vec3& normal, const Vec3& color) {
    const auto k = index();
    for (const auto& pt : ring) vertex(pt, normal, color);
    for (std::uint32_t i = 2; i < static_cast<std::uint32_t>(ring.size()); ++i) {
        tri(k, k + i - 1, k + i);
    }
}

void RiderMeshEmitter::cap_ring_separate(const ArmRing& ring, const Vec3& color) {
    const V normal = unit(cross(ring[1] - ring[0], ring[2] - ring[0]));
    for (std::size_t i = 1; i + 1 < ring.size(); ++i) {
        face({ring[0], ring[i], ring[i + 1]}, 3, normal, color, true);
    }
}

void transform_mesh_vertices(RiderLimbsMesh& mesh, std::size_t first_float, const Mat4& matrix) {
    const auto& m = matrix.m;
    for (std::size_t i = first_float; i < mesh.vertices.size(); i += 11) {
        for (int k : {0, 3}) {
            float* v = mesh.vertices.data() + i + k;
            V t = V{m[0], m[1], m[2]} * v[0] + V{m[4], m[5], m[6]} * v[1] + V{m[8], m[9], m[10]} * v[2];
            if (k == 0) t = t + V{m[12], m[13], m[14]};
            v[0] = static_cast<float>(t.x);
            v[1] = static_cast<float>(t.y);
            v[2] = static_cast<float>(t.z);
        }
    }
}

void emit_bicycle_crank(RiderMeshEmitter& emit, double side, const Vec3& pedal,
                        int arm_sides, int spindle_sides) {
    emit.tube({bike_crank.x, bike_crank.y, side * 0.076}, {pedal.x, pedal.y, side * 0.103},
              0.020, 0.017, kColCrankArm, arm_sides, true);
    emit.tube({pedal.x, pedal.y, side * 0.095}, {pedal.x, pedal.y, side * 0.189},
              0.011, 0.011, kColSpindle, spindle_sides, true);
    emit.box(pedal, kPedalSize, kColPedal);
    emit.box({pedal.x, pedal.y, side * 0.20}, {0.068, 0.018, 0.010}, kColReflector);
}

// ---------------------------------------------------------------------------
// Unified Rider Kinematics & 2-Bone IK Solver
// ---------------------------------------------------------------------------

Mat4 bicycle_body_transform(double tuck, double stand, double bob, double body_roll) {
    const Vec3 shift{
        tuck * kTuckReach + stand * kStandReach,
        bob + stand * kStandRise,
        0.0,
    };
    const double pitch = kTuckPitch * tuck + kStandPitch * stand;
    return mat4_multiply(
        mat4_placement(kBikeHipPivot + shift, body_roll, 0.0, pitch),
        mat4_placement({-kBikeHipPivot.x, -kBikeHipPivot.y, -kBikeHipPivot.z}));
}

RiderKinematics solve_rider_kinematics(const Rider& rider, bool is_trail, const SupportMotion* motion) {
    RiderKinematics k{};
    k.spin = is_trail
        ? (-rider.travel / kTrailTyreRadius)
        : ((rider.pedal_phase != 0.0) ? rider.pedal_phase
                                      : (-rider.travel / kBikeTyreRadius / kLegacyVisualRatio));
    k.reversing = (rider.airtime == 0.0) && (rider.speed < -0.05) && std::hypot(rider.speed, rider.lateral_speed) < 2.5;
    k.trail_foot_index = static_cast<int>(std::ceil(clamp(rider.foot_step, 0.0, 1.0) * 5.0));
    // Allow the sole to plant fully despite filtering the short walking pulse.
    const double foot = motion ? clamp(motion->foot / .94, 0., 1.) : rider.foot_step;
    k.foot = is_trail ? foot : std::max(foot, k.reversing ? clamp(-rider.speed / 0.4, 0.0, 1.0) : 0.0);
    k.stride = -rider.travel * kTau / 1.2;
    k.bob = 0.009 * std::cos(k.spin * 2.0) + rider.stand * 0.012 * std::sin(k.spin) +
            (k.reversing ? k.foot * (0.008 * std::cos(2.0 * k.stride) - 0.035) : 0.0);
    if (!motion) {
        k.body_roll = clamp(rider.lean * 0.28, -0.22, 0.22);
        k.body_pose = is_trail ? mat4_identity()
                               : bicycle_body_transform(rider.tuck, rider.stand, k.bob, k.body_roll);
        k.head_pose = k.body_pose;
        return k;
    }

    const auto& m = *motion;
    const double protect = std::max(m.caution, std::abs(m.slide));
    const double turn = m.bank * (1. - .75 * protect);
    const double stand = is_trail ? 0. : rider.stand;
    const double tuck = is_trail ? 0. : rider.tuck;
    // Pedal reaction opposes the existing standing frame rock. The pelvis
    // crosses the saddle while the shoulders rotate towards the loaded grip.
    const double effort = is_trail ? 0. : m.stroke * (1. - .7 * tuck);
    const double sweep = effort * std::sin(k.spin);
    const double twist = effort * std::cos(k.spin);
    const double drive = m.push * (1. - .85 * tuck) * (1. - .6 * protect);
    // Existing motorcycle support pitch already includes the suspension
    // stroke. Flex at the waist on impact and unwind as support returns.
    const double reach = std::abs(rider.steering);
    const double brace = m.brace * (1. - .64 * reach);
    const double fold = (is_trail ? -.30 * drive + .21 * brace : -.205 * drive + .135 * brace)
                      + .095 * protect * (1. - m.brace) - .14 * m.compression;
    const double pitch = fold + kTuckPitch * tuck + kStandPitch * stand;
    // Bring the outside shoulder forward to reach the far grip. In a drift
    // let the upper body follow the velocity instead of adding more bank.
    const double yaw = -.13 * m.look - .15 * rider.steering + (.045 + .05 * stand) * twist - .10 * m.slide;
    k.body_roll = (is_trail ? .34 : .26) * turn - (.055 + .08 * stand) * sweep
                - .18 * m.bank * protect + .20 * m.slide;
    Vec3 shift{};
    if (!is_trail) {
        shift = {kTuckReach * tuck + kStandReach * stand + .026 * drive - .029 * brace,
                 k.bob + kStandRise * stand - .023 * m.compression + .009 * effort * std::cos(2. * k.spin),
                 (.012 + .014 * stand) * sweep + .028 * turn};
    }
    k.body_pose = mat4_multiply(mat4_placement(kBikeHipPivot + shift, k.body_roll, yaw, pitch),
                                mat4_placement(kBikeHipPivot * -1.));
    // Maintain a level gaze through the bend. Pivot at the neck, in the
    // original rider coordinates (before mounting on the motorcycle).
    const Vec3 neck = is_trail ? Vec3{.04, 1.405, 0.} : Vec3{.114, 1.357, 0.};
    const double nod = -.67 * pitch - .075 * m.brace;
    const Mat4 gaze = mat4_placement(neck, -.70 * m.bank - .48 * k.body_roll,
                                     -.32 * m.look - .6 * yaw - .25 * m.slide, nod);
    k.head_pose = mat4_multiply(k.body_pose, mat4_multiply(gaze, mat4_placement(neck * -1.)));
    return k;
}

Vec3 bicycle_pedal(double side, double angle) {
    return {
        bike_crank.x + kCrankRadius * std::cos(angle),
        bike_crank.y + kCrankRadius * std::sin(angle),
        side * 0.146,
    };
}

Vec3 bicycle_sole_target(const Vec3& pedal, double side, double foot, bool reversing, double stride) {
    // Blend between contact surfaces. Only the pedal end of the stride
    // includes pedal thickness, for both stock and fitted skin shoes.
    const Vec3 top = pedal + Vec3{0., .5 * kPedalSize.y, 0.};
    if (foot <= 0.0) return top;
    Vec3 ground{};
    if (!reversing) {
        ground = {-0.09, 0.0, side * 0.23};
    } else {
        ground = {
            -0.12 + side * 0.19 * std::sin(stride),
            0.095 * std::max(0.0, -side * std::cos(stride)),
            side * 0.25,
        };
    }
    return lerp(top, ground, foot);
}

double bicycle_sole_pitch(double angle, double foot, double rest_pitch) {
    return mix(rest_pitch + 0.12 * std::sin(angle) - 0.07, 0.0, foot);
}

Vec3 solve_leg_ik(const Vec3& hip, const Vec3& ankle) {
    const double dx = ankle.x - hip.x;
    const double dy = ankle.y - hip.y;
    const double raw_d = std::hypot(dx, dy);
    const double inv_d = 1.0 / std::max(raw_d, 1e-8);
    const double dir_x = dx * inv_d;
    const double dir_y = dy * inv_d;
    const double d = clamp(raw_d, kLegMinDist, kLegMaxDist);
    const double along = (kLegUpper * kLegUpper - kLegLower * kLegLower + d * d) / (2.0 * d);
    const double bend = std::sqrt(std::max(0.0, kLegUpper * kLegUpper - along * along));
    return {
        hip.x + dir_x * along - dir_y * bend,
        hip.y + dir_y * along + dir_x * bend,
        (hip.z + ankle.z) * 0.5 + signum(hip.z) * 0.018,
    };
}

Vec3 solve_arm_ik(const Vec3& shoulder, const Vec3& wrist, double side) {
    const V delta = wrist - shoulder;
    const double length = std::max(0.001, len(delta));
    const double reach = std::min(length, kArmMaxReach);
    const double mid = (kArmUpper * kArmUpper - kArmLower * kArmLower + reach * reach) / (2.0 * reach);
    const double bend = std::sqrt(std::max(0.0, kArmUpper * kArmUpper - mid * mid));
    const V axis = delta * (1.0 / length);
    const V pole{-0.4, -0.9, side * 0.35};
    const V projected = unit(pole - axis * dot(axis, pole));
    return lerp(shoulder, wrist, clamp(mid / reach, 0.0, 1.0)) + projected * bend;
}

TrailArmPose solve_trail_arm(double side, const Mat4& grip_pose, const Mat4& body) {
    constexpr Vec3 kWaist{-0.193, 1.028, 0.0};
    static const Mat4 kTorso = mat4_multiply(
        mat4_placement(kWaist, 0.0, 0.0, 0.23),
        mat4_placement(kWaist * (-1.0)));
    const Vec3 shoulder{0.042, 1.302, side * 0.158};
    const Vec3 cuff{0.128, 1.205, side * 0.194};
    const Vec3 elbow{0.192, 1.133, side * 0.218};
    const Vec3 grip{kTrailGripBase.x, kTrailGripBase.y, side * kTrailGripBase.z};
    const Vec3 upper = mat4_transform_point(body, mat4_transform_point(kTorso, shoulder));
    const Vec3 wrist = mat4_transform_point(grip_pose, grip) - kTrailMount;
    const Vec3 joint = solve_arm_ik(upper, wrist, side);
    const double t = (cuff.x - shoulder.x) / (elbow.x - shoulder.x);
    const Vec3 hem = lerp(upper, joint, t) + (cuff - lerp(shoulder, elbow, t));
    return {upper, hem, joint, wrist, std::atan2(grip.z - wrist.z, grip.x + 0.222)};
}

// ---------------------------------------------------------------------------
// Default Rider Limb Builders (folded from rider_limbs.cpp)
// ---------------------------------------------------------------------------

void build_default_trail_arms(RiderLimbsMesh& out, const Mat4& steer_transform, double support_pitch,
                              const Mat4& body) {
    out.vertices.clear();
    out.indices.clear();
    out.body_pose = mat4_identity();

    // The renderer pitches the seated body about the footrests. Undo that
    // rotation at the grips so the hands follow the handlebar under braking.
    const Mat4 target = mat4_multiply(trail_support_pitch(support_pitch), steer_transform);
    const TrailArmPose arms[] = {solve_trail_arm(-1.0, target, body), solve_trail_arm(1.0, target, body)};
    RiderMeshEmitter emit(out);

    // movingPoweredSkinArms emits the two gloves before flushing the tube chains.
    for (const auto& arm : arms) {
        emit.box(arm.wrist + kTrailMount, {0.088, 0.060, 0.070}, kColGlove,
                 /*beveled=*/true, arm.yaw, -0.13, /*quad_uv=*/true);
    }

    for (const auto& arm : arms) {
        const Vec3 sleeve = unit(arm.cuff - arm.shoulder);
        const Vec3 upper = unit(arm.elbow - arm.cuff);
        const Vec3 forearm = unit(arm.wrist - arm.elbow);
        const Vec3 cuff_axis = unit(sleeve + upper);
        const auto shoulder = RiderMeshEmitter::make_ring(arm.shoulder + kTrailMount, sleeve, 0.091);
        const auto hem = RiderMeshEmitter::make_ring(arm.cuff + kTrailMount, cuff_axis, 0.077);
        const auto cuff = RiderMeshEmitter::make_ring(arm.cuff + kTrailMount, cuff_axis, 0.055);
        const auto elbow = RiderMeshEmitter::make_ring(arm.elbow + kTrailMount, unit(upper + forearm), 0.047);
        const auto wrist = RiderMeshEmitter::make_ring(arm.wrist + kTrailMount, forearm, 0.032);
        auto back = shoulder;
        std::reverse(back.begin(), back.end());
        emit.cap_ring_separate(back, kColJersey);
        emit.join_rings(shoulder, hem, kColJersey, true);
        emit.join_rings(hem, cuff, kColJersey, true);
        emit.join_rings(cuff, elbow, kColSkin, true);
        emit.join_rings(elbow, wrist, kColSkin, true);
        emit.cap_ring_separate(wrist, kColSkin);
    }
}

void build_default_bike_limbs(RiderLimbsMesh& out, const Rider& rider,
                              const Mat4& steer_transform, const Vec3& grip, const RiderKinematics* pose) {
    out.vertices.clear();
    out.indices.clear();

    const RiderKinematics kin = pose ? *pose : solve_rider_kinematics(rider, false);
    out.body_pose = kin.body_pose;

    RiderMeshEmitter emit(out);
    for (double side : {-1.0, 1.0}) {
        const double a = kin.spin + (side < 0.0 ? kPi : 0.0);
        const Vec3 pedal = bicycle_pedal(side, a);
        const double foot_angle = bicycle_sole_pitch(a, kin.foot);
        // Pivot the sole on top of the pedal, not around the ankle.
        const Vec3 sole = bicycle_sole_target(pedal, side, kin.foot, kin.reversing, kin.stride);
        const Mat4 shoe_place = mat4_placement(sole - rotate({-.037, -.046, 0.}, foot_angle, 0.), 0., 0., foot_angle);

        const Vec3 hip = mat4_transform_point(out.body_pose, {-0.222, 0.990, side * 0.109});
        const Vec3 ankle = mat4_transform_point(shoe_place, {-0.076, 0.048, 0.0});
        const Vec3 knee = solve_leg_ik(hip, ankle);
        const Vec3 cuff = lerp(hip, knee, 0.82);
        const Vec3 shoe_cuff = lerp(ankle, knee, 0.29);

        // Cranks, spindles, pedals & amber reflectors
        emit_bicycle_crank(emit, side, pedal, /*arm_sides=*/7, /*spindle_sides=*/7);

        // Legs (shorts -> knee -> calf -> sock -> trail shoe)
        emit.tube(hip, cuff, 0.080, 0.060, kColShorts, 9, true);
        emit.tube(cuff, knee, 0.056, 0.050, kColSkin, 9, false);
        emit.ellipsoid(knee, {0.053, 0.049, 0.054}, kColSkin, 8, 5);
        emit.tube(knee, shoe_cuff, 0.050, 0.031, kColSkin, 9, false);
        emit.tube(shoe_cuff, ankle, 0.033, 0.028, kColSock, 8, true);
        emit.ellipsoid(mat4_transform_point(shoe_place, {0.0, 0.0, 0.0}),
                       {0.115, 0.043, 0.050}, kColShoe, 10, 6, 0.0, foot_angle);
        emit.ellipsoid(mat4_transform_point(shoe_place, {0.010, -0.028, 0.0}),
                       {0.118, 0.020, 0.051}, kColSole, 10, 5, 0.0, foot_angle);

        // Arms (jersey sleeve -> forearm -> gloved hand gripping handlebar)
        const Vec3 shoulder = mat4_transform_point(out.body_pose, {-0.02, 1.347, side * 0.143});
        const Vec3 hand = mat4_transform_point(steer_transform, {grip.x, grip.y + 0.016, side * grip.z});
        const Vec3 elbow = solve_arm_ik(shoulder, hand, side);
        const Vec3 hem = lerp(shoulder, elbow, 0.57);

        emit.ellipsoid(shoulder, {0.067, 0.075, 0.071}, kColJersey, 10, 6, 0.0, -0.22);
        emit.tube(shoulder, hem, 0.070, 0.058, kColJersey, 9, true);
        emit.tube(hem, elbow, 0.052, 0.041, kColSkin, 8, false);
        emit.ellipsoid(elbow, {0.043, 0.048, 0.042}, kColSkin, 8, 5);
        emit.tube(elbow, hand, 0.045, 0.028, kColSkin, 9, true);
        emit.ellipsoid(hand, {0.048, 0.031, 0.040}, kColGlove, 9, 6, 0.0, -0.12);
    }
}

RiderLimbsBuilder::RiderLimbsBuilder() {
    out_.vertices.reserve(2400 * 11);
    out_.indices.reserve(4800);
}

const RiderLimbsMesh& RiderLimbsBuilder::build(const Rider& rider, const Mat4& steer_transform, const Vec3& grip) {
    build_default_bike_limbs(out_, rider, steer_transform, grip);
    return out_;
}

const RiderLimbsMesh& RiderLimbsBuilder::build_trail(const Mat4& steer_transform, double support_pitch) {
    build_default_trail_arms(out_, steer_transform, support_pitch);
    return out_;
}

// ---------------------------------------------------------------------------
// Unified Rider / Vehicle Render Pose & Draw-List Builder
// ---------------------------------------------------------------------------

bool BikePartFlags::has(std::string_view name) const {
    if (name == "bike_frame") return frame;
    if (name == "bike_steering") return steering;
    if (name == "bike_fork_lower") return fork_lower;
    if (name == "bike_wheel") return wheel;
    if (name == "bike_rear_wheel") return rear_wheel;
    if (name == "bike_front_wheel") return front_wheel;
    if (name == "bike_rear_rotor") return rear_rotor;
    if (name == "bike_front_rotor") return front_rotor;
    if (name == "bike_ring") return ring;
    if (name == "bike_cassette") return cassette;
    if (name == "bike_chain") return chain;
    return false;
}

void compute_trail_suspension(const Mat4& base_root, double front_travel, double rear_travel,
                              const VehicleMetrics& trail, Mat4& out_chassis, Mat4& out_swing) {
    if (front_travel == 0.0 && rear_travel == 0.0) {
        out_chassis = base_root;
        out_swing = base_root;
        return;
    }
    const double drop = clamp(rear_travel, -kTrailSuspensionLimit, kTrailSuspensionLimit);
    const double s_pitch = std::atan2(drop - clamp(front_travel, -kTrailSuspensionLimit, kTrailSuspensionLimit),
                                      trail.front.x - trail.rear.x);
    const Vec3 axis{trail.rear.x, trail.rear.y - drop, 0.0};
    const Mat4 mount = mat4_multiply(
        mat4_placement(axis, 0.0, 0.0, s_pitch),
        mat4_placement({-trail.rear.x, -trail.rear.y, 0.0}));
    out_chassis = mat4_multiply(base_root, mount);

    const double x = trail.swing_pivot.x - trail.rear.x;
    const double y = trail.swing_pivot.y - trail.rear.y;
    const Vec3 mp = mat4_transform_point(mount, trail.swing_pivot);
    const double u = mp.x - trail.rear.x;
    const double v = mp.y - trail.rear.y;
    const double angle = std::atan2(v, u) - std::atan2(y, x);
    Mat4 arm = mat4_placement(trail.rear, 0.0, 0.0, angle);
    const double base_len = std::hypot(x, y);
    const double ratio = (base_len > 1e-6) ? (std::hypot(u, v) / base_len) : 1.0;
    arm.m[0] *= static_cast<float>(ratio);
    arm.m[1] *= static_cast<float>(ratio);
    arm.m[4] *= static_cast<float>(ratio);
    arm.m[5] *= static_cast<float>(ratio);
    out_swing = mat4_multiply(
        base_root,
        mat4_multiply(arm, mat4_placement({-trail.rear.x, -trail.rear.y, -trail.rear.z})));
}

Rider recorded_rider(const GhostPose& pose) {
    Rider r{};
    r.position = pose.position;
    r.heading = pose.heading;
    r.speed = pose.speed;
    r.travel = pose.travel;
    r.steering = pose.steering;
    r.vehicle = pose.vehicle;
    const auto& m = pose.motion;
    r.lean = m.lean;
    r.air_pitch = m.pitch;
    r.stand = m.stand;
    r.tuck = m.tuck;
    r.pedal_phase = m.pedal;
    r.foot_step = m.foot;
    return r;
}

double recorded_support(const GhostMotion& motion) {
    return clamp(0.6 * std::max(0.0, std::min(motion.front, motion.rear)), 0.0, 0.165);
}

float compute_close_range_ghost_opacity(const Vec3& player_pos, const Vec3& ghost_pos,
                                        bool ghost_is_trail, const RiderPackLayout& layout) {
    const double separation = std::hypot(
        ghost_pos.x - player_pos.x,
        ghost_pos.y - player_pos.y,
        ghost_pos.z - player_pos.z);
    const VehicleMetrics& m = ghost_is_trail ? layout.trail : layout.bike;
    const double length = m.front.x - m.rear.x + 2.0 * m.tyre_radius;
    const double t = clamp((separation - length) / std::max(length, 1.0), 0.0, 1.0);
    return static_cast<float>(t * t * (3.0 - 2.0 * t));
}

const char* trail_rider_mesh_name(int foot_index) {
    static constexpr std::array<const char*, 6> kNames = {
        "trail_rider_0",
        "trail_rider_1",
        "trail_rider_2",
        "trail_rider_3",
        "trail_rider_4",
        "trail_rider_5",
    };
    const int clamped = std::clamp(foot_index, 0, 5);
    return kNames[static_cast<std::size_t>(clamped)];
}

namespace {
// Stock meshes have no joint attributes. Blend the two narrow bands at the
// waist and neck in bind space. All vertices of the helmet move together.
void append_stock_body(RiderLimbsMesh& out, const RiderKinematics& k, bool trail,
                       const RiderLimbsMesh& rest, const RiderLimbsMesh& next, float blend) {
    const auto first = out.vertices.size();
    const auto base = static_cast<std::uint32_t>(first / 11);
    out.vertices.insert(out.vertices.end(), rest.vertices.begin(), rest.vertices.end());
    for (auto index : rest.indices) out.indices.push_back(base + index);
    const Vec3 mount = trail ? kTrailMount : Vec3{};
    auto mounted = [&](const Mat4& pose) {
        return mat4_multiply(mat4_placement(mount), mat4_multiply(pose, mat4_placement(mount * -1.)));
    };
    const auto body = mounted(k.body_pose);
    const auto head = mounted(k.head_pose);
    const float neck = trail ? 1.215f : 1.315f;
    for (std::size_t i = 0; i < rest.vertices.size(); i += 11) {
        auto* v = &out.vertices[first + i];
        if (blend > 0) {
            for (int j = 0; j < 6; ++j) v[j] += blend * (next.vertices[i+j] - v[j]);
        }
        const float y = v[1];
        if (trail && y <= .84f) continue;
        const float torso = trail ? std::min(1.f, (y - .84f) / .12f) : 1.f;
        const float gaze = std::clamp((y - neck) / .08f, 0.f, 1.f);
        for (int j : {0, 3}) {
            const float x0 = v[j], y0 = v[j+1], z0 = v[j+2];
            for (int axis = 0; axis < 3; ++axis) {
                auto apply = [&](const Mat4& m) {
                    return m.m[axis] * x0 + m.m[4+axis] * y0 + m.m[8+axis] * z0 +
                           (j == 0 ? m.m[12+axis] : 0.f);
                };
                const float b = apply(body);
                const float target = gaze > 0 ? b + (apply(head) - b) * gaze : b;
                v[j+axis] += (target - v[j+axis]) * torso;
            }
        }
    }
}
} // namespace

void RiderPoseBuilder::build(const RiderSceneInput& input, const RiderPackLayout& layout,
                             RiderDrawList& out) const {
    out.opaque_draws.clear();
    out.ghost_draws.clear();
    out.player_limbs.vertices.clear();
    out.player_limbs.indices.clear();
    out.player_grips.vertices.clear();
    out.player_grips.indices.clear();
    out.ghost_limbs.vertices.clear();
    out.ghost_limbs.indices.clear();
    out.street_count = 0;
    out.draw_grips = false;
    out.grip_model = mat4_identity();
    out.grip_part = {};
    out.ghost_visible = false;
    out.ghost_opacity = 1.0f;
    out.player_is_trail = false;
    out.player_hidden = false;
    out.player_root = mat4_identity();
    out.player_chassis = mat4_identity();
    out.player_fork = mat4_identity();
    out.front_lamp_world = {};
    out.rear_lamp_world = {};

    if (!input.rider) return;
    const Rider& rider = *input.rider;

    // 1. Street riders (always submitted before the player in both shadow and colour passes)
    if (input.street && !input.street->riders.empty()) {
        const std::size_t count = std::min(input.street->riders.size(), RiderDrawList::kMaxStreetRiders);
        out.street_count = count;
        out.opaque_draws.reserve(8 * count + 10);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& peer = input.street->riders[i];
            const bool moto = (peer.vehicle == VehicleId::Trail && layout.has_trail_pack);
            auto identity=peer.identity;
            if (identity.domain==RivalRider) identity.generation=input.rider_generation;
            const RiderDrawSource peer_source{identity,0,moto};
            const Rider pose = recorded_rider(peer);
            const auto& m = peer.motion;
            const VehicleRigPose rig = solve_vehicle_rig(pose, moto, layout, m.front, m.rear);
            const double support = moto ? recorded_support(m) : 0.0;
            const Mat4 body = moto ? mat4_multiply(rig.chassis, trail_support_pitch(-support)) : rig.root;
            const bool wearing = peer.skin && (moto ? peer.skin->trail : peer.skin->bike);
            auto& peer_mesh = out.street_limbs[i];
            peer_mesh.vertices.clear();
            peer_mesh.indices.clear();
            if (wearing) {
                build_skin_mesh(peer_mesh, *peer.skin, pose, rig.steer, moto, support);
            } else if (moto) {
                build_default_trail_arms(peer_mesh, rig.steer, support);
            } else {
                build_default_bike_limbs(peer_mesh, pose, rig.steer);
            }

            const RiderMeshBank bank = moto ? RiderMeshBank::StockTrail : RiderMeshBank::StockBike;
            const VehicleMetrics& vm = moto ? layout.trail : layout.bike;
            out.opaque_draws.push_back(peer_source.mesh(RiderPart::Frame,
                bank, moto ? "trail_frame" : "bike_frame", rig.chassis, 0.5f, true, peer.paint, true, true));
            if (!wearing) {
                if (moto) {
                    const int foot = static_cast<int>(std::ceil(clamp(m.foot, 0.0, 1.0) * 5.0));
                    out.opaque_draws.push_back(peer_source.mesh(RiderPart::Body,
                        bank, trail_rider_mesh_name(foot), body, 0.5f, true, nullptr, true, true, foot));
                } else {
                    out.opaque_draws.push_back(peer_source.mesh(RiderPart::Body,
                        bank, "bike_body", mat4_multiply(rig.root, peer_mesh.body_pose), 0.5f, true, nullptr, true, true));
                }
            }
            out.opaque_draws.push_back(peer_source.mesh(RiderPart::Steering,
                bank, moto ? "trail_steering" : "bike_steering",
                mat4_multiply(rig.chassis, rig.fork), 0.5f, true, nullptr, true, true));
            out.opaque_draws.push_back(peer_source.mesh(RiderPart::LowerFork,
                bank, moto ? "trail_fork_lower" : "bike_fork_lower",
                mat4_multiply(rig.root, rig.fork), 0.5f, true, peer.paint, true, true));
            if (moto) {
                out.opaque_draws.push_back(peer_source.mesh(RiderPart::Swing,
                    bank, "trail_swing", rig.swing, 0.5f, true, nullptr, true, true));
            }
            const char* wheel = moto ? "trail_wheel" : "bike_wheel";
            out.opaque_draws.push_back(peer_source.mesh(RiderPart::RearWheel,
                bank, wheel, mat4_multiply(rig.root, mat4_placement(vm.rear, 0.0, 0.0, rig.spin)),
                0.5f, true, nullptr, true, true));
            out.opaque_draws.push_back(peer_source.mesh(RiderPart::FrontWheel,
                bank, wheel, mat4_multiply(rig.root, mat4_placement(rig.front_hub, 0.0, rig.turn, rig.spin)),
                0.5f, true, nullptr, true, true));
            if (!peer_mesh.vertices.empty() && !peer_mesh.indices.empty()) {
                out.opaque_draws.push_back(peer_source.limbs(
                    street_slot_for(i), body, 0.5f, true, true));
            }
        }
    }

    // 2. Player rider pose, dynamic limbs, and first-person grips
    const bool rider_is_trail = (rider.vehicle == VehicleId::Trail && layout.has_trail_pack);
    const double player_front_tr = rider.has_suspension ? rider.suspension.front.travel : 0.0;
    const double player_rear_tr = rider.has_suspension ? rider.suspension.rear.travel : 0.0;
    const VehicleRigPose player_rig = solve_vehicle_rig(rider, rider_is_trail, layout, player_front_tr,
                                                       player_rear_tr, input.motion);
    auto tyre = [&](bool front) {
        const auto& m = rider_is_trail ? layout.trail : layout.bike;
        const double depth = front ? player_rig.front_squash : player_rig.rear_squash;
        if (depth > 0.) {
            out.opaque_draws.back().part.deformation = gpu::Deformation::VertexShader;
            out.opaque_draws.back().tyre = {float(std::sin(player_rig.spin)), float(std::cos(player_rig.spin)),
                                            float(m.tyre_radius), float(depth)};
        }
    };

    double support_pitch = 0.0;
    Mat4 body_world = player_rig.root;
    int player_trail_foot = 0;
    if (rider_is_trail) {
        const double landing = rider.has_suspension
            ? std::max(0.0, std::min(rider.suspension.front.travel, rider.suspension.rear.travel))
            : 0.0;
        support_pitch = clamp(input.brake_pitch + landing * 0.6, -0.155, 0.165);
        body_world = mat4_multiply(player_rig.chassis, trail_support_pitch(-support_pitch));
        player_trail_foot = static_cast<int>(std::ceil(clamp(rider.foot_step, 0.0, 1.0) * 5.0));
    }

    const bool custom_skin = input.player_skin && (rider_is_trail ? input.player_skin->trail : input.player_skin->bike);
    const bool dynamic_body = input.motion && !custom_skin &&
        !(rider_is_trail ? layout.trail_bodies[0] : layout.bike_body).vertices.empty();
    const RiderDrawSource player_source{{input.rider_generation,0,LocalRider,0},layout.style_revision,rider_is_trail};
    const auto kin = solve_rider_kinematics(rider, rider_is_trail,
                                            (dynamic_body || custom_skin) ? input.motion : nullptr);
    if (custom_skin) {
        build_skin_mesh(out.player_limbs, *input.player_skin, rider, player_rig.steer,
                        rider_is_trail, support_pitch, layout.bike_grip, &kin);
    } else if (rider_is_trail) {
        build_default_trail_arms(out.player_limbs, player_rig.steer, support_pitch, kin.body_pose);
    } else {
        build_default_bike_limbs(out.player_limbs, rider, player_rig.steer, layout.bike_grip, &kin);
    }
    if (dynamic_body) {
        const double frame = clamp(kin.foot, 0., 1.) * 5.;
        const int lo = static_cast<int>(frame);
        const auto& rest = rider_is_trail ? layout.trail_bodies[lo] : layout.bike_body;
        const auto& next = rider_is_trail ? layout.trail_bodies[std::min(lo+1, 5)] : rest;
        append_stock_body(out.player_limbs, kin, rider_is_trail, rest, next,
                          rider_is_trail ? static_cast<float>(frame - lo) : 0.f);
    }
    if (!rider_is_trail) {
        body_world = mat4_multiply(player_rig.chassis, out.player_limbs.body_pose);
    }

    const BikePartFlags& active_bike_parts = layout.has_player_bike_style
        ? layout.player_bike_parts
        : layout.stock_bike_parts;
    const bool hide_bike_rider = !rider_is_trail && !active_bike_parts.frame;
    const bool hide_player = input.street && input.street->hide_player;
    const bool grips = input.first_person && input.cam && !hide_bike_rider && !hide_player;

    out.player_is_trail = rider_is_trail;
    out.player_hidden = hide_player;
    out.player_root = player_rig.root;
    out.player_chassis = player_rig.chassis;
    out.player_fork = player_rig.fork;
    out.front_lamp_world = rider_is_trail
        ? mat4_transform_point(mat4_multiply(player_rig.chassis, player_rig.fork),
                               {0.620 - layout.trail.pivot.x, 0.824 - layout.trail.pivot.y, 0.0})
        : mat4_transform_point(player_rig.chassis, {0.559, 1.002, 0.0});
    out.rear_lamp_world = rider_is_trail
        ? mat4_transform_point(player_rig.chassis, {-0.81, 0.68, 0.0})
        : mat4_transform_point(player_rig.chassis, {-0.435, 0.872, 0.0});

    if (grips) {
        const GripFeedback fallback_fb{};
        out.grip_model = build_grip_mesh(
            out.player_grips,
            custom_skin ? input.player_skin : nullptr,
            rider,
            *input.cam,
            layout.bike_grip,
            input.brake_pitch,
            input.grip_style,
            input.bike_paint_rgb,
            input.grip_feedback ? *input.grip_feedback : fallback_fb);
        out.draw_grips = !out.player_grips.indices.empty();
        out.grip_part = player_source.generated(RiderPart::Grips);
    }

    if (!hide_player) {
        // Keep the full rider for the shadow pass. First-person road camera skips third-person main draws.
        const bool draw_main = !grips;
        if (rider_is_trail) {
            const RiderMeshBank trail_bank = layout.has_player_trail_style
                ? RiderMeshBank::PlayerTrail
                : RiderMeshBank::StockTrail;
            const char* rear_wheel = layout.has_player_trail_style ? "trail_rear_wheel" : "trail_wheel";
            const char* front_wheel = layout.has_player_trail_style ? "trail_front_wheel" : "trail_wheel";

            out.opaque_draws.push_back(player_source.mesh(RiderPart::Frame,
                trail_bank, "trail_frame", player_rig.chassis, 0.45f, true, nullptr, true, draw_main));
            if (!custom_skin && !dynamic_body) {
                out.opaque_draws.push_back(player_source.mesh(RiderPart::Body,
                    RiderMeshBank::StockTrail, trail_rider_mesh_name(player_trail_foot),
                    body_world, 0.55f, true, nullptr, true, draw_main, player_trail_foot));
            }
            if (!out.player_limbs.indices.empty()) {
                out.opaque_draws.push_back(player_source.limbs(
                    RiderDynamicSlot::PlayerLimbs, body_world, 0.55f, true, draw_main));
            }
            out.opaque_draws.push_back(player_source.mesh(RiderPart::Steering,
                trail_bank, "trail_steering", mat4_multiply(player_rig.chassis, player_rig.fork),
                0.45f, true, nullptr, true, draw_main));
            out.opaque_draws.push_back(player_source.mesh(RiderPart::LowerFork,
                trail_bank, "trail_fork_lower", mat4_multiply(player_rig.root, player_rig.fork),
                0.45f, true, nullptr, true, draw_main));
            out.opaque_draws.push_back(player_source.mesh(RiderPart::Swing,
                trail_bank, "trail_swing", player_rig.swing, 0.45f, true, nullptr, true, draw_main));
            out.opaque_draws.push_back(player_source.mesh(RiderPart::RearWheel,
                trail_bank, rear_wheel,
                mat4_multiply(player_rig.root, mat4_placement(layout.trail.rear, 0.0, 0.0, player_rig.spin)),
                0.65f, false, nullptr, true, draw_main));
            tyre(false);
            out.opaque_draws.push_back(player_source.mesh(RiderPart::FrontWheel,
                trail_bank, front_wheel,
                mat4_multiply(player_rig.root, mat4_placement(player_rig.front_hub, 0.0, player_rig.turn, player_rig.spin)),
                0.65f, false, nullptr, true, draw_main));
            tyre(true);
        } else {
            const RiderMeshBank bike_bank = layout.has_player_bike_style
                ? RiderMeshBank::PlayerBike
                : RiderMeshBank::StockBike;
            const float* stock_paint = layout.player_bike_empty ? input.bike_paint_rgb : nullptr;

            if (active_bike_parts.frame) {
                out.opaque_draws.push_back(player_source.mesh(RiderPart::Frame,
                    bike_bank, "bike_frame", player_rig.chassis, 0.45f, true, stock_paint, true, draw_main));
            }
            if (!hide_bike_rider && !custom_skin && !dynamic_body) {
                out.opaque_draws.push_back(player_source.mesh(RiderPart::Body,
                    RiderMeshBank::StockBike, "bike_body", body_world, 0.55f, true, nullptr, true, draw_main));
            }
            if (active_bike_parts.steering) {
                out.opaque_draws.push_back(player_source.mesh(RiderPart::Steering,
                    bike_bank, "bike_steering", mat4_multiply(player_rig.chassis, player_rig.fork),
                    0.45f, true, stock_paint, true, draw_main));
            }
            if (active_bike_parts.fork_lower) {
                out.opaque_draws.push_back(player_source.mesh(RiderPart::LowerFork,
                    bike_bank, "bike_fork_lower", mat4_multiply(player_rig.root, player_rig.fork),
                    0.45f, true, stock_paint, true, draw_main));
            }
            visit_bike_hardware(
                [&](const char* name) -> std::optional<const char*> {
                    if (active_bike_parts.has(name)) return name;
                    return std::nullopt;
                },
                [&](const char* name, Vec3 p, double yaw, double phase, RiderPart role) {
                    const std::string_view part{name};
                    const auto& mount = part == "bike_ring" || part == "bike_chain"
                        ? player_rig.chassis : player_rig.root;
                    out.opaque_draws.push_back(player_source.mesh(role,
                        bike_bank, name, mat4_multiply(mount, mat4_placement(p, 0.0, yaw, phase)),
                        0.65f, false, nullptr, true, draw_main));
                    if (part.ends_with("_wheel")) tyre(role == RiderPart::FrontWheel);
                },
                layout.bike.rear, player_rig.front_hub, player_rig.turn, player_rig.spin, rider.pedal_phase);
            if (!hide_bike_rider && !out.player_limbs.indices.empty()) {
                out.opaque_draws.push_back(player_source.limbs(
                    RiderDynamicSlot::PlayerLimbs, player_rig.chassis, 0.55f, true, draw_main));
            }
        }
    }

    // 3. Timed ghost (including first-person close-range fade-out)
    if (input.ghost != nullptr) {
        const GhostPose& ghost = *input.ghost;
        const bool ghost_is_trail = (ghost.vehicle == VehicleId::Trail && layout.has_trail_pack);
        float ghost_opacity = 1.0f;
        if (grips) {
            ghost_opacity = compute_close_range_ghost_opacity(rider.position, ghost.position, ghost_is_trail, layout);
        }
        out.ghost_opacity = ghost_opacity;
        if (ghost_opacity > 0.0f) {
            out.ghost_visible = true;
            const RiderDrawSource ghost_source{{input.ghost_generation,0,TimedGhost,0},0,ghost_is_trail};
            const Rider gr = recorded_rider(ghost);
            const auto& m = ghost.motion;
            const VehicleRigPose ghost_rig = solve_vehicle_rig(gr, ghost_is_trail, layout, m.front, m.rear);
            if (ghost_is_trail) {
                const double ghost_support = recorded_support(m);
                const int ghost_foot = static_cast<int>(std::ceil(clamp(m.foot, 0.0, 1.0) * 5.0));
                build_default_trail_arms(out.ghost_limbs, ghost_rig.steer, ghost_support);
                const Mat4 ghost_body_world = mat4_multiply(ghost_rig.chassis, trail_support_pitch(-ghost_support));

                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::Frame,
                    RiderMeshBank::StockTrail, "trail_frame", ghost_rig.chassis, 0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::Body,
                    RiderMeshBank::StockTrail, trail_rider_mesh_name(ghost_foot), ghost_body_world,
                    0.5f, false, nullptr, false, true, ghost_foot));
                if (!out.ghost_limbs.indices.empty()) {
                    out.ghost_draws.push_back(ghost_source.limbs(
                        RiderDynamicSlot::GhostLimbs, ghost_body_world, 0.5f, false, true));
                }
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::Steering,
                    RiderMeshBank::StockTrail, "trail_steering",
                    mat4_multiply(ghost_rig.chassis, ghost_rig.fork), 0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::LowerFork,
                    RiderMeshBank::StockTrail, "trail_fork_lower",
                    mat4_multiply(ghost_rig.root, ghost_rig.fork), 0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::Swing,
                    RiderMeshBank::StockTrail, "trail_swing", ghost_rig.swing, 0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::RearWheel,
                    RiderMeshBank::StockTrail, "trail_wheel",
                    mat4_multiply(ghost_rig.root, mat4_placement(layout.trail.rear, 0.0, 0.0, ghost_rig.spin)),
                    0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::FrontWheel,
                    RiderMeshBank::StockTrail, "trail_wheel",
                    mat4_multiply(ghost_rig.root, mat4_placement(ghost_rig.front_hub, 0.0, ghost_rig.turn, ghost_rig.spin)),
                    0.5f, false, nullptr, false, true));
            } else {
                build_default_bike_limbs(out.ghost_limbs, gr, ghost_rig.steer);
                const Mat4 ghost_body_world = mat4_multiply(ghost_rig.root, out.ghost_limbs.body_pose);

                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::Frame,
                    RiderMeshBank::StockBike, "bike_frame", ghost_rig.root, 0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::Body,
                    RiderMeshBank::StockBike, "bike_body", ghost_body_world, 0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::Steering,
                    RiderMeshBank::StockBike, "bike_steering",
                    mat4_multiply(ghost_rig.root, ghost_rig.fork), 0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::LowerFork,
                    RiderMeshBank::StockBike, "bike_fork_lower",
                    mat4_multiply(ghost_rig.root, ghost_rig.fork), 0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::RearWheel,
                    RiderMeshBank::StockBike, "bike_wheel",
                    mat4_multiply(ghost_rig.root, mat4_placement(layout.bike.rear, 0.0, 0.0, ghost_rig.spin)),
                    0.5f, false, nullptr, false, true));
                out.ghost_draws.push_back(ghost_source.mesh(RiderPart::FrontWheel,
                    RiderMeshBank::StockBike, "bike_wheel",
                    mat4_multiply(ghost_rig.root, mat4_placement(ghost_rig.front_hub, 0.0, ghost_rig.turn, ghost_rig.spin)),
                    0.5f, false, nullptr, false, true));
                if (!out.ghost_limbs.indices.empty()) {
                    out.ghost_draws.push_back(ghost_source.limbs(
                        RiderDynamicSlot::GhostLimbs, ghost_rig.root, 0.5f, false, true));
                }
            }
        }
    }
}

} // namespace forzero
