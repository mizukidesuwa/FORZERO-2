#include "render/skin_mesh.hpp"
#include "race/arcade.hpp"
#include "render/mesh_pack.hpp"
#include "render/rider_pose_builder.hpp"
#include "render/skin_geometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace forzero {
namespace {
using namespace skin;

// Explicit bindings supersede conventional ids. Missing or disconnected chains
// retain the original span-based animation, with no added limbs.
struct Limb {
    const Part *upper = nullptr, *lower = nullptr, *end = nullptr;
    double lo = 99.0, hi = -99.0, span = 0.0, angle = 0.0, yaw = 0.0, roll = 0.0;
    V a{}, b{}, c{}, start{}, joint{}, target{}, delta{}, shoe{};
    bool arm = false, fit = false;

    void include(const Part& p) {
        auto axis = [&](V v) { return arm ? v.x : v.y; };
        if (p.primitive == "tube") {
            lo = std::min({lo, axis(p.from), axis(p.to)});
            hi = std::max({hi, axis(p.from), axis(p.to)});
        } else {
            const double half = axis(p.size) * (p.primitive == "ellipsoid" ? 1.0 : 0.5);
            lo = std::min(lo, axis(p.center) - half);
            hi = std::max(hi, axis(p.center) + half);
        }
        auto match = [&](const Part*& slot, const char* bind, const char* suffix) {
            if ((p.bind == bind && (!slot || slot->bind != bind)) || (!slot && p.id.ends_with(suffix))) slot = &p;
        };
        match(upper, "upper", arm ? "_sleeve" : "_upper_leg");
        match(lower, "lower", arm ? "_forearm" : "_lower_leg");
        match(end, "end", arm ? "_hand" : "_shoe");
    }

    void solve(double side, V pos, const Mat4& pose, bool trail, double foot, bool reverse) {
        span = std::max(arm ? 0.12 : 0.10, hi - lo);
        if (!upper || !lower || !end || upper->primitive != "tube" || lower->primitive != "tube" ||
            end->primitive == "tube" || end->primitive == "ellipsoid" || end->center.z * side <= 0.0 ||
            len(upper->to - lower->from) >= 0.003) {
            return;
        }
        a = upper->from;
        b = lower->from;
        c = lower->to;
        start = mat4_transform_point(pose, a);
        if (arm) {
            if (!(a.x < b.x && b.x < end->center.x && len(c - end->center) < 0.003)) return;
            c = end->center;
            target = pos;
            joint = solve_arm_ik(start, target, side);
        } else {
            if (!(a.y > b.y && b.y > c.y && end->center.y <= c.y && !end->yaw && len(c - end->center) < 0.12)) return;
            roll = trail ? 0.0 : mix(end->roll + 0.12 * std::sin(angle) - 0.07, 0.0, reverse ? foot : 0.0);
            shoe = pos - rotate({trail ? 0.0 : end->size.x * 0.18, -end->size.y * 0.5, 0.0}, roll, 0.0);
            target = shoe + rotate(c - end->center, roll - end->roll, 0.0);
            joint = solve_leg_ik(start, target);
        }
        fit = true;
    }

    double weight(V v) const { return clamp((arm ? v.x - lo : hi - v.y) / span, 0.0, 1.0); }

    V project(V point, const Mat4& pose, bool trail) const {
        if (fit) {
            if (!arm && point.y <= c.y) return shoe + rotate(point - end->center, roll - end->roll, 0.0);
            const bool first = arm ? (point.x < b.x) : (point.y >= b.y);
            const V u = first ? a : b;
            const V v = first ? b : c;
            const double t = clamp(arm ? (point.x - u.x) / (v.x - u.x) : (point.y - u.y) / (v.y - u.y), 0.0, 1.0);
            return lerp(first ? start : joint, first ? joint : target, t) + (point - lerp(u, v, t));
        }
        if (!arm && trail) return point;
        const double w = weight(point);
        const V anchor = mat4_transform_point(pose, point);
        if (arm) return lerp(anchor, point + delta, w);
        const double orbit = clamp(span * 0.24, 0.045, kCrankRadius * 0.88);
        const double bend = std::max(0.0, std::sin(angle)) * orbit * 0.55 * 4.0 * w * (1.0 - w);
        return lerp(anchor, point + V{orbit * std::cos(angle), orbit * std::sin(angle), 0.0}, w) +
               V{bend, bend * 0.25, 0.0};
    }
};

} // namespace

void build_skin_mesh(RiderLimbsMesh& out, const RiderSkin& skin, const Rider& rider,
                     const Mat4& steer, bool trail, double pitch, const Vec3& grip, const RiderKinematics* solved) {
    out.indices.clear();
    out.vertices.clear();
    const auto& parts = skin.geometry->parts;
    const RiderKinematics kin = solved ? *solved : solve_rider_kinematics(rider, trail);
    out.body_pose = kin.body_pose;
    const Mat4 steering = trail ? mat4_multiply(trail_support_pitch(pitch), steer) : steer;
    const V mount = trail ? kTrailMount : V{};

    Limb limbs[4];
    limbs[0].arm = limbs[1].arm = true;
    for (const auto& p : parts) {
        if (p.role >= 0) limbs[p.role].include(p);
    }

    for (int i = 0; i < 2; ++i) {
        const double side = i ? 1.0 : -1.0;
        auto& arm = limbs[i];
        auto& leg = limbs[i + 2];
        const V handle = trail ? V{kTrailGripBase.x, kTrailGripBase.y, side * kTrailGripBase.z}
                               : V{grip.x, grip.y + 0.016, side * grip.z};
        const V hand = mat4_transform_point(steering, handle);
        arm.delta = hand - handle;
        arm.yaw = std::atan2(-arm.delta.z, std::max(0.08, handle.x + 0.222));
        arm.solve(side, hand - mount, kin.body_pose, trail, kin.foot, kin.reversing);

        leg.angle = kin.spin + (i ? 0.0 : kPi);
        V target{};
        if (trail) {
            target = V{
                mix(kTrailFootrest.x, -0.09, kin.foot),
                kTrailFootrest.y * (1.0 - kin.foot),
                mix(kTrailFootrest.z, 0.276, kin.foot) * side,
            } - mount;
        } else {
            const V pedal = bicycle_pedal(side, leg.angle);
            const Part crank;
            RiderMeshEmitter e(out, crank);
            emit_bicycle_crank(e, side, pedal, /*arm_sides=*/8, /*spindle_sides=*/9);
            target = bicycle_foot_target(pedal, side, kin.foot, kin.reversing, kin.stride) +
                     V{0.0, kPedalSize.y * 0.5, 0.0};
        }
        leg.solve(side, target, trail ? Mat4{} : kin.body_pose, trail, kin.foot, kin.reversing);
    }

    for (const auto& p : parts) {
        RiderMeshEmitter emit(out, p);
        const auto* limb = p.role < 0 ? nullptr : &limbs[p.role];
        const Mat4& pose = (p.id == "head" || p.anchor == "head") ? kin.head_pose : kin.body_pose;
        auto project = [&](V v) {
            if (limb) return mount + limb->project(v, pose, trail);
            for (const auto& joint : p.chain) {
                const V d = v - joint.pivot;
                const double a = joint.amount * std::sin(kin.spin + joint.phase);
                const double s = std::sin(a), c = std::cos(a);
                if (joint.axis == 0) v = joint.pivot + V{d.x, d.y * c - d.z * s, d.y * s + d.z * c};
                else if (joint.axis == 1) v = joint.pivot + V{d.x * c + d.z * s, d.y, d.z * c - d.x * s};
                else v = joint.pivot + rotate(d, a, 0.0);
            }
            return mount + mat4_transform_point(pose, v);
        };
        if (p.primitive == "tube") {
            emit.tube(project(p.from), project(p.to), p.radius, p.radius2, p.color, p.sides, true);
            continue;
        }
        const V center = project(p.center);
        if (!p.faces.empty()) {
            if (limb) emit.surface(p, [&](V v) { return center + (v - p.center); });
            else emit.surface(p, project);
            continue;
        }
        double yaw = p.yaw, roll = p.roll;
        if (limb) {
            if (limb->arm && limb->weight(p.center) > 0.65) yaw += limb->yaw;
            if (!limb->arm) {
                if (limb->fit && limb->end == &p) roll = limb->roll;
                else if (!trail && limb->weight(p.center) > 0.72) roll += 0.12 * std::sin(limb->angle) - 0.07;
            }
        }
        const int lat = static_cast<int>(std::ceil(p.sides * 0.6));
        if (!limb) {
            // Static body pieces rotate about the same hip as the shoulders.
            const auto start = out.vertices.size();
            if (p.primitive == "ellipsoid") emit.ellipsoid({}, p.size, p.color, p.sides, lat, yaw, roll);
            else emit.box({}, p.size, p.color, p.primitive == "bevel-box", yaw, roll);
            Mat4 pose_at = pose;
            pose_at.m[12] = static_cast<float>(center.x);
            pose_at.m[13] = static_cast<float>(center.y);
            pose_at.m[14] = static_cast<float>(center.z);
            transform_mesh_vertices(out, start, pose_at);
        } else if (p.primitive == "ellipsoid") {
            emit.ellipsoid(center, p.size, p.color, p.sides, lat, yaw, roll);
        } else {
            emit.box(center, p.size, p.color, p.primitive == "bevel-box", yaw, roll);
        }
    }
}

#include "skin_grips.inl"
#include "arcade_cast.inl"
#include "skin_views.inl"
} // namespace forzero
