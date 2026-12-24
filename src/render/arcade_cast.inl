// FORZERO-6 standingRider. Reuse the native skin primitives and two-joint
// solver. The original suit has extra sleeve and sock segments.
namespace {
const auto& arcade_kit() {
    static const auto standard = [] {
        std::vector<Part> parts;
        auto add = [&](const char* id, int role, V color, V from, V to, double r, double r2, V center, V size, double roll) {
            Part p;
            p.id = id; p.role = role; p.primitive = r ? "tube" : "bevel-box"; p.color = color;
            p.from = from; p.to = to; p.radius = r; p.radius2 = r2; p.center = center; p.size = size; p.roll = roll;
            parts.push_back(p);
        };
#include "arcade_kit.inc"
        return parts;
    }();
    return standard;
}

// createTrailTubes joins both segments at the bisector, including the
// exposed cuff when consecutive radii differ. Independent caps leave holes.
void suit_chain(RiderLimbsMesh& out, const Limb& limb, int role, const Mat4& pose) {
    const Part blank;
    RiderMeshEmitter e(out, blank);
    struct Link { V a, b, axis, color; double r1, r2; };
    std::array<Link, 4> links{};
    int n = 0;
    for (const auto& q : arcade_kit()) if (q.role == role && q.primitive == "tube") {
        const auto a = limb.project(q.from, pose, true);
        const auto b = limb.project(q.to, pose, true);
        links[static_cast<std::size_t>(n++)] = {a, b, unit(b - a), q.color, q.radius, q.radius2};
    }
    auto start = RiderMeshEmitter::make_ring(links[0].a, links[0].axis, links[0].r1);
    e.cap_ring_indexed(start, links[0].axis * (-1.0), links[0].color);
    for (int i = 0; i < n; ++i) {
        const auto& l = links[static_cast<std::size_t>(i)];
        const auto axis = (i + 1 == n) ? l.axis : unit(l.axis + links[static_cast<std::size_t>(i + 1)].axis);
        auto end = RiderMeshEmitter::make_ring(l.b, axis, l.r2);
        e.join_rings(start, end, l.color, false);
        if (i + 1 == n) {
            e.cap_ring_indexed(end, axis, l.color);
        } else if (l.r2 == links[static_cast<std::size_t>(i + 1)].r1) {
            start = end;
        } else {
            const auto& next = links[static_cast<std::size_t>(i + 1)];
            start = RiderMeshEmitter::make_ring(l.b, axis, next.r1);
            e.join_rings(end, start, l.r2 > next.r1 ? l.color : next.color, false);
        }
    }
}

void standing(RiderLimbsMesh& out, const RiderLimbsMesh& torso, const RiderLimbsMesh& head,
              const RiderSkin* skin, const arcade::Pose& p, const Mat4& floor, int tint) {
    const auto& parts = skin ? skin->geometry->parts : arcade_kit();
    const auto first = out.vertices.size();
    const auto body = mat4_multiply(
        mat4_placement({0.016, 0.855 - p.dip, p.weight}, -0.07 * p.weight, p.turn, (skin ? 0.22 : 0.53) - 0.65 * p.dip),
        mat4_placement({0.222, -0.99, 0.0}));
    V pivot{0.184, 1.477, 0.0};
    Limb limbs[4];
    limbs[0].arm = limbs[1].arm = true;
    for (const auto& part : parts) {
        if (part.id == "head") pivot = part.center;
        if (part.role >= 0) limbs[part.role].include(part);
    }
    const auto face = mat4_multiply(
        body,
        mat4_multiply(mat4_placement(pivot, 0.0, p.look, skin ? -0.24 : -0.49 - p.dip),
                      mat4_placement(pivot * (-1.0))));
    if (!skin) {
        auto append = [&](const RiderLimbsMesh& mesh, const Mat4& transform) {
            const auto start = out.vertices.size();
            out.vertices.insert(out.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
            for (auto idx : mesh.indices) out.indices.push_back(static_cast<std::uint32_t>(start / 11) + idx);
            transform_mesh_vertices(out, start, transform);
        };
        append(torso, body);
        append(head, face);
    }
    for (int i = 0; i < 4; ++i) {
        auto& l = limbs[i];
        const int side = (i % 2) ? 1 : -1;
        const V target = l.arm ? p.hands[static_cast<std::size_t>(i)]
                               : V{0.06 + side * 0.075, l.end ? l.end->size.y / 2.0 : 0.05, side * 0.195};
        l.solve(side, target, body, true, 0.0, false);
        if (l.fit) continue;
        if (l.upper && l.lower && l.end && l.upper->primitive == "tube" && l.lower->primitive == "tube") {
            auto c = l.lower->to;
            if (!l.arm) for (const auto& q : parts) if (q.role == i && q.id.ends_with("_ankle")) c = q.to;
            l.a = l.upper->from;
            l.b = l.lower->from;
            l.c = l.arm ? l.end->center : c;
            if (l.arm ? (l.a.x < l.b.x && l.b.x < l.c.x) : (l.a.y > l.b.y && l.b.y > l.c.y)) {
                l.start = mat4_transform_point(body, l.a);
                l.shoe = target;
                l.target = l.arm ? target : target + rotate(c - l.end->center, -l.end->roll, 0.0);
                l.joint = l.arm ? solve_arm_ik(l.start, target, side) : solve_leg_ik(l.start, l.target);
                l.fit = true;
            }
        }
        const auto anchor = l.end ? l.end->center : (l.arm ? V{l.hi, 1.05, side * 0.23} : V{0.08, l.lo, side * 0.14});
        l.delta = target - anchor;
    }
    if (!skin) for (int i = 0; i < 4; ++i) suit_chain(out, limbs[i], i, body);
    for (const auto& q : parts) {
        if (!skin && q.primitive == "tube") continue;
        RiderMeshEmitter e(out, q);
        const auto* l = q.role < 0 ? nullptr : &limbs[q.role];
        const auto& model = (q.id == "head" || q.anchor == "head") ? face : body;
        auto map = [&](V v) {
            if (!l) return mat4_transform_point(model, v);
            if (!l->fit) return lerp(mat4_transform_point(body, v), v + l->delta, l->weight(v));
            return l->project(v, body, true);
        };
        if (q.primitive == "tube") {
            e.tube(map(q.from), map(q.to), q.radius, q.radius2, q.color, q.sides);
        } else if (!q.faces.empty()) {
            e.surface(q, map);
        } else {
            const auto start = out.vertices.size();
            const auto center = l ? map(q.center) : q.center;
            const double roll = (l && !l->arm && l->end == &q) ? 0.0 : q.roll;
            const int lat = static_cast<int>(std::ceil(q.sides * 0.6));
            if (q.primitive == "ellipsoid") e.ellipsoid(center, q.size, q.color, q.sides, lat, q.yaw, roll);
            else e.box(center, q.size, q.color, q.primitive == "bevel-box", q.yaw, roll);
            if (!l) transform_mesh_vertices(out, start, model);
        }
    }
    transform_mesh_vertices(out, first, floor);
    if (tint) for (auto i = first + 6; i < out.vertices.size(); i += 11) {
        auto* c = out.vertices.data() + i;
        if (c[2] <= c[1] || c[2] < 0.38f) continue;
        c[0] = c[2] * 1.13f;
        c[1] = c[2] * (tint == 2 ? 0.78f : 0.44f);
        c[2] *= tint == 2 ? 0.22f : 0.64f;
    }
}

void cabinet_lights(RiderLimbsMesh& out, const arcade::Pose& pose, double z, double t, bool partner) {
    const Part blank;
    RiderMeshEmitter e(out, blank);
    const auto mint = rgb(0x56ffdc), gold = rgb(0xffbf57), pink = rgb(0xff688d), black = rgb(0x10152b);
    auto arc = [&](double x, double y, double dz, double r, double a, double span, double width, V color) {
        const int n = static_cast<int>(std::ceil(span * 9.0));
        for (int i = 0; i <= n; ++i) {
            const double b = a + span * i / n;
            const auto j = e.index();
            for (double radius : {r, r - width}) e.vertex({x, y + radius * std::sin(b), z + dz + radius * std::cos(b)}, {-1.0, 0.0, 0.0}, color);
            if (i > 0) { e.tri(j - 2, j, j + 1); e.tri(j - 2, j + 1, j - 1); }
        }
    };
    for (int s : {-1, 1}) for (int i = 0; i < 4; ++i) {
        const double a = t * 1.15 * s + i * 1.57;
        const double r = 0.06 + 0.245 * std::fmod(t * 0.84 + i * 0.25, 1.0);
        const double b = kPi * (0.25 * i + 0.625) + (s < 0 ? kPi : 0.0);
        const auto c = s < 0 ? mint : pink;
        arc(0.632, 1.355, 0.0, 0.08 + i * 0.056, a, 0.95, 0.009, c);
        arc(0.626, 1.355 + r * std::sin(b), r * std::cos(b), 0.025, 0.0, kTau, 0.008, c);
        arc(0.625, 1.355, 0.0, 0.56, a, 0.47, 0.009, i % 2 ? c : gold);
    }
    for (int i = 0; i < pose.count; ++i) {
        const auto hit = pose.hits[static_cast<std::size_t>(i)];
        const auto pad = arcade::pads[static_cast<std::size_t>(hit.pad)];
        const double k = hit.age / 0.26;
        arc(0.579, pad.y, pad.z, 0.104 + k * 0.1, 0.07, 6.14, 0.019 * (1.0 - k), hit.pad < 4 ? mint : gold);
        if (k < 0.59) e.box({0.602, pad.y, z + pad.z}, {0.009, 0.109, 0.123}, rgb(0xfffced));
        for (int j = 0; j < 6; ++j) {
            const double a = j * 1.047, b = 0.122 + 0.106 * k;
            e.box({0.543, pad.y + b * std::cos(a), z + pad.z + b * std::sin(a)}, {0.012, 0.032 * (1.0 - k), 0.01}, gold);
        }
    }
    if (!partner && t > 14.08 && t < 14.72) for (double a : {-0.785, 0.785}) {
        e.tube({0.588, 1.292, z + 0.086 * std::sin(a)}, {0.588, 1.424, z - 0.086 * std::sin(a)}, 0.014, 0.014, pink, 5);
    }
    if (pose.phone > 0.22) {
        const auto h = pose.hands[1] + V{0.0, 0.0, z};
        e.box(h + V{0.019, 0.065, 0.0}, {0.026, 0.169, 0.087}, black, true, -0.38, 0.45);
        e.box(h + V{0.002, 0.065, 0.008}, {0.006, 0.143, 0.077}, mint, false, -0.38, 0.45);
        for (int i = 0; i < 3; ++i) e.box(h + V{-0.015 + i * 0.012, 0.041 + i * 0.029, 0.014}, {0.009, 0.013, 0.054}, black, false, -0.38, 0.45);
    }
}
} // namespace

void build_arcade_cast(RiderLimbsMesh& out, const RiderLimbsMesh& torso, const RiderLimbsMesh& head,
                       const RiderSkin* skin, double t, bool replay) {
    out.indices.clear();
    out.vertices.clear();
    arcade::Pose guest;
    guest.hands = {V{0.08, 0.79, -0.22}, V{0.12, 0.79, 0.22}};
    guest.weight = 0.03; guest.dip = 0.015; guest.turn = -0.32; guest.look = -0.04;
    standing(out, torso, head, nullptr, guest, mat4_placement({-0.61, 0.012, -1.99}, 0.0, -0.68), 2);
    for (bool partner : {false, true}) {
        const double z = partner ? -0.635 : 0.635;
        auto p = arcade::pose(t, replay, partner);
        cabinet_lights(out, p, z, t, partner);
        for (auto& h : p.hands) h.y -= 0.075;
        standing(out, torso, head, partner ? nullptr : skin, p, mat4_placement({0.0, 0.075, z}), partner);
    }
}
