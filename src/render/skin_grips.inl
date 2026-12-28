// First-person attachment and controls from render/rider-view.js and
// ride/skin-animation.js. The input skin and third-person pose stay immutable.
namespace {
V rgb(int n) { return V{double(n >> 16), double((n >> 8) & 255), double(n & 255)} * (1.0 / 255.0); }

constexpr V palm{-0.012, 0.009, 0.0};
void stock_glove(RiderMeshEmitter& e, double side) {
    // Cross-section around the bar. The knuckles rise at the index finger,
    // then taper toward the outside of the hand. The stripe is part of the shell.
    constexpr std::array<V, 9> profile{{
        {-0.049, -0.009}, {0.008, -0.026}, {0.031, -0.011},
        {0.031, 0.014}, {0.010, 0.035}, {-0.020, 0.044},
        {-0.032, 0.040}, {-0.041, 0.032}, {-0.051, 0.014},
    }};
    const V grip = rgb(0x182b35), back = rgb(0x355663), trim = rgb(0x6bc6cb);
    const std::array fabric{grip, grip, grip, kColGlove, back, back, trim, back, kColGlove};
    auto section = [&](double z) {
        auto ring = profile;
        const bool outer = z * side > 0.0;
        for (auto& p : ring) {
            p = p * (outer ? 0.86 : 0.90) + V{outer ? -0.007 : 0.0, 0.0, z};
        }
        const auto start = e.index();
        for (auto p : ring) e.vertex(p, {0, 0, signum(z)}, grip);
        for (std::uint32_t i = 2; i < ring.size(); ++i) {
            if (z < 0.0) e.tri(start, start + i, start + i - 1);
            else e.tri(start, start + i - 1, start + i);
        }
        return ring;
    };
    const auto left = section(-0.035), right = section(0.035);
    auto ridge = profile;
    for (auto& p : ridge) p.z = -0.015 * side;
    auto join = [&](const auto& a, const auto& b) {
        for (std::size_t i = 0; i < a.size(); ++i) {
            const auto j = (i + 1) % a.size();
            e.face({a[i], a[j], b[j], b[i]}, 4, unit(cross(a[j] - a[i], b[i] - a[i])), fabric[i]);
        }
    };
    join(left, ridge);
    join(ridge, right);
    e.ellipsoid({-0.027, -0.001, -0.032 * side}, {0.027, 0.015, 0.015}, kColGlove, 7, 4, side * 0.59, -0.62);
}

void grip_arm(RiderLimbsMesh& out, const RiderSkin* skin, double side, const Mat4& hand, const Mat4& arm) {
    const V elbow{-0.21, -0.135, 0.14 * side};
    if (!skin) {
        const Part base;
        RiderMeshEmitter e(out, base);
        std::size_t first = out.vertices.size();
        stock_glove(e, side);
        transform_mesh_vertices(out, first, hand);
        first = out.vertices.size();
        auto point = [&](double t) { return lerp(palm, elbow, t); };
        // End the skin inside the cuff so throttle rotation cannot expose a wrist seam.
        e.tube(elbow, point(0.2), 0.047, 0.035, kColSkin, 9);
        e.tube(elbow, point(2.65), 0.047, 0.062, kColSkin, 9);
        e.tube(palm, point(0.257), 0.031, 0.040, kColGlove, 10);
        e.tube(point(0.257), point(0.287), 0.040, 0.039, rgb(0x4aa4c4), 10);
        e.tube(point(0.291), point(0.308), 0.039, 0.039, rgb(0x213c49), 10);
        transform_mesh_vertices(out, first, arm);
        return;
    }
    auto has = [](const Part& p, std::initializer_list<std::string_view> words) {
        for (auto word : words) if (p.id.find(word) != std::string::npos) return true;
        return false;
    };
    auto distal = [&](const Part& p) {
        return p.role == (side < 0 ? 0 : 1) && !has(p, {"shoulder", "upper", "elbow", "armband"});
    };
    const auto& parts = skin->geometry->parts;
    constexpr double range = 0.115;
    const Part *link = nullptr, *solid = nullptr;
    auto reach = [](const Part& p) { return std::max(p.from.x, p.to.x); };
    for (const auto& p : parts) if (distal(p) && p.primitive == "tube") {
        if (has(p, {"forearm", "lower"})) { link = &p; break; }
        if (!has(p, {"cuff", "watch", "finger", "thumb"}) && (!link || reach(p) > reach(*link))) link = &p;
    }
    V start{}, end{};
    if (link) {
        start = link->from;
        end = link->to;
        if (start.x > end.x) std::swap(start, end);
    }
    bool named = false;
    for (const auto& p : parts) if (distal(p) && p.primitive != "tube") {
        const bool match = has(p, {"hand", "glove", "gripper", "paw", "palm"});
        if (!match && (named || (link && len(p.center - end) >= range))) continue;
        if (!solid || (match && !named) || p.center.x > solid->center.x) { solid = &p; named = match; }
    }
    if (!link && !solid) return;
    const V joint = solid ? solid->center : end, axis = start - end;
    for (const auto& p : parts) if (distal(p)) {
        const bool tube = p.primitive == "tube";
        if (&p != link && (tube ? std::min(len(p.from - joint), len(p.to - joint)) : len(p.center - joint)) > range) continue;
        const bool sleeve = &p == link || has(p, {"forearm", "wrist", "cuff", "watch", "sleeve"});
        auto place = [&](V x) {
            if (!sleeve || !link) return palm + (x - joint);
            const V offset = x - end;
            return palm + offset + (elbow - palm - axis) * clamp(dot(offset, axis) / std::max(1e-8, dot(axis, axis)), 0.0, 1.0);
        };
        const std::size_t first = out.vertices.size();
        RiderMeshEmitter e(out, p);
        const int lat = static_cast<int>(std::ceil(p.sides * 0.6));
        if (tube) e.tube(place(p.from), place(p.to), p.radius, p.radius2, p.color, p.sides);
        else if (!p.faces.empty()) e.surface(p, [&](V v) { return place(p.center) + (v - p.center); });
        else if (p.primitive == "ellipsoid") e.ellipsoid(place(p.center), p.size, p.color, p.sides, lat, p.yaw, p.roll);
        else e.box(place(p.center), p.size, p.color, p.primitive == "bevel-box", p.yaw, p.roll);
        transform_mesh_vertices(out, first, sleeve ? arm : hand);
    }
}
} // namespace

// ride-feedback.js createRideFeedback(true), ride-controls.js rideFeedback.
// Advance once per presentation frame, independent of first-person visibility.
void GripFeedback::update(const Rider& r, double dt) {
    const auto& c = r.terrain_contact;
    const bool center = r.surface_kind == "gravel";
    auto gravel = [&](bool down, const auto& material) {
        return r.has_terrain_contact ? down && (material ? *material == "gravel" : center) : center;
    };
    const double share = 0.5 * (gravel(c.front, c.front_surface) + gravel(c.rear, c.rear_surface));
    const double roughness = std::max(share, r.roughness) * clamp(std::abs(r.speed) / 10.0, 0.0, 1.0);
    amplitude = mix(amplitude, roughness * 0.007, 1.0 - std::exp(-8.0 * dt));
    phase = std::fmod(phase + dt * 21.0 * (2.0 * kPi), 2.0 * kPi);
    const double travel = r.has_suspension ? r.suspension.front.travel : 0.0;
    compression = 0.037 * std::max({clamp(r.landing_impulse, 0.0, 1.0), r.contact_impulse * 0.58, clamp(travel / 0.037, 0.0, 1.0)});
    vibration = std::sin(phase) * (amplitude + (r.crash_time ? r.contact_impulse * 0.008 : 0.0));
}

Mat4 build_grip_mesh(RiderLimbsMesh& out, const RiderSkin* skin, const Rider& r,
                     const CameraFrame& cam, const Vec3& grip, double brake_pitch,
                     const BikeStyle& style, const float* paint, const GripFeedback& feedback) {
    out.vertices.clear();
    out.indices.clear();
    const bool trail = r.vehicle == VehicleId::Trail;
    const double width = trail ? 0.316 : grip.z;
    const double stroke = r.has_suspension ? clamp(r.suspension.front.travel - r.suspension.rear.travel, -0.08, 0.08) : 0.0;
    const V rim = rgb(0x293235), metal = rgb(0x99a9ab), rubber = rgb(0x20262b);
    const V color = paint ? V{paint[0], paint[1], paint[2]} : rgb(trail ? 0xcc5a34 : 0x29746d);
    const V trim = trail ? (style[4] ? rgb(trail_trim_color(style[4])) : rubber)
                         : rgb(style[4] == 2 ? 0xe28532 : style[4] == 1 ? 0x925c38 : 0x242d2b);
    const Part base;
    RiderMeshEmitter e(out, base);
    e.tube({-0.18, -0.2, 0.0}, {0.0, -0.036, 0.0}, 0.039, 0.028, color, 12);
    e.tube({-0.56, -0.59, 0.0}, {-0.18, -0.2, 0.0}, 0.052, 0.039, color, 12);
    if (trail) {
        e.box({0.058, -0.025, 0.0}, {0.12, 0.040, 0.202}, color, true);
        e.box({0.239, -0.095, 0.0}, {0.27, 0.036, 0.13}, color, true);
        e.box({0.39, -0.086, 0.0}, {0.11, 0.037, 0.091}, color, true);
        auto dial = [](double y, double radius = 0.0, double angle = 0.0) {
            return V{0.068, 0.043, 0.0} + rotate({radius * std::cos(angle), y, radius * std::sin(angle)}, 0.76, 0.0);
        };
        e.tube(dial(-0.037), dial(-0.004), 0.077 * 0.91, 0.077, rgb(0x242e37), 24);
        e.tube(dial(-0.004), dial(0.002), 0.077, 0.077, rgb(0xa0afa9), 24);
        e.tube(dial(0.002), dial(0.004), 0.072, 0.070, rgb(0x17262f), 24);
        for (int i = 0; i <= 20; ++i) {
            const double angle = 2.16 * (i / 10.0 - 1.0), w = i % 2 ? 0.0011 : 0.0022;
            e.tube(dial(0.005, i % 2 ? 0.059 : 0.052, angle), dial(0.005, 0.064, angle), w, w, rgb(i >= 17 ? 0xf27038 : 0xe0e9d9), 5);
        }
        const double a = 2.16 * (2.0 * clamp(std::abs(r.speed) * 3.6 / 100.0, 0.0, 1.0) - 1.0);
        e.tube(dial(0.010, -0.014, a), dial(0.010, 0.060, a), 0.0045, 0.0026, rgb(0xf27038), 6);
        e.tube(dial(0.005), dial(0.014), 0.011, 0.008, rgb(0xd1d7cd), 10);
    }
    const std::size_t hub = out.vertices.size();
    e.tube({0.0, -0.08, 0.0}, {0.0, 0.016, 0.0}, 0.033, 0.028, rim, 14);
    e.tube({0.0, 0.016, 0.0}, {0.0, 0.020, 0.0}, 0.015, 0.015, metal, 12);
    e.tube({0.0, 0.020, 0.0}, {0.0, 0.021, 0.0}, 0.007, 0.007, rim, 6);
    if (!trail) e.box({0.013, 0.002, 0.0}, {0.04, 0.038, 0.104}, rim, true);
    for (double side : {-1.0, 1.0}) {
        const double z = width * side;
        if (trail) {
            e.box({0.052, 0.036, side * 0.30}, {0.074, 0.052, 0.178}, color, true);
            e.box({0.013, 0.039, side * 0.30}, {0.009, 0.025, 0.135}, rubber, true);
            e.tube({0.052, 0.03, side * 0.37}, {0.0, 0.008, side * 0.385}, 0.011, 0.008, rim, 10);
        } else {
            e.tube({0.009, 0.019, side * 0.039}, {0.009, 0.024, side * 0.039}, 0.006, 0.005, metal, 6);
        }
        e.tube({}, {0.026, 0.007, z * 0.65}, 0.015, 0.014, metal, 12);
        e.tube({0.026, 0.007, z * 0.65}, {0.0, 0.0, z}, 0.015, 0.014, trim, 12);
        e.tube({0.0, 0.0, z * 0.82}, {0.0, 0.0, z * 1.22}, 0.021, 0.021, trim, 12);
        for (double k : {0.68, 0.74, 1.18}) e.tube({0.0, 0.0, z * k}, {0.0, 0.0, z * (k + 0.025)}, 0.022, 0.022, metal, 12);
        e.box({0.009, 0.008, z * 0.742}, {0.045, 0.038, 0.046}, rubber, true);
        e.tube({0.006, 0.026, z * 0.742}, {0.006, 0.030, z * 0.742}, 0.007, 0.007, metal, 6);
        e.box({-0.015, 0.011, z * 0.742}, {0.007, 0.012, 0.022}, rgb(side < 0 ? 0x8bafa8 : 0xda714b));
        e.tube({0.024, 0.011, z * 0.742}, {0.135, 0.019, z * 0.48}, 0.004, 0.004, rim, 6);
        e.tube({0.135, 0.019, z * 0.48}, {0.165, -0.072, z * 0.27}, 0.004, 0.004, rim, 6);
        e.tube({0.165, -0.072, z * 0.27}, {0.056, -0.114, 0.0}, 0.004, 0.004, rim, 6);
        if (!trail && style[0]) {
            e.tube({0.03, 0.045, z}, {0.0, 0.0, z}, 0.023, 0.021, trim, 10);
            e.tube({0.0, 0.0, z}, {-0.066, -0.057, z * 1.08}, 0.018, 0.016, trim, 10);
        }
        e.tube({0.015, 0.0, z * 0.74}, {0.11, -0.067, z * 0.36}, 0.004, 0.004, rim, 6);
        e.tube({0.11, -0.067, z * 0.36}, {0.04, -0.12, 0.0}, 0.004, 0.004, rim, 6);
        const auto lever = out.vertices.size();
        e.tube({0.013, 0.006, -side * 0.06}, {0.065, 0.007, -side * 0.032}, 0.01, 0.008, metal, 10);
        e.tube({0.065, 0.007, -side * 0.032}, {0.061, 0.002, side * 0.069}, 0.008, 0.006, metal, 10);
        transform_mesh_vertices(out, lever, mat4_placement({0.0, 0.0, z}, 0.0, side * r.brake * 0.29));
        const double twist = (trail && side > 0.0) ? -r.throttle * 0.33 : 0.0;
        const auto hand = mat4_placement({0.0, 0.0, z}, 0.0, 0.0, twist);
        const auto bend = mat4_placement(palm, 0.0, 0.0, -brake_pitch * 4.5 + feedback.compression * 3.0 + stroke * 0.72 - twist);
        grip_arm(out, skin, side, hand, mat4_multiply(hand, mat4_multiply(bend, mat4_placement(palm * (-1.0)))));
    }
    transform_mesh_vertices(out, hub, mat4_placement({}, 0.0, -r.steering * 0.27));
    const bool portrait = cam.tan_half_fov_x < cam.tan_half_fov_y;
    const double scale = std::min(1.0, cam.tan_half_fov_x * (portrait ? 0.34 / width : 1.26));
    Mat4 basis;
    auto column = [&](int i, V p) {
        basis.m[i] = static_cast<float>(p.x);
        basis.m[i + 1] = static_cast<float>(p.y);
        basis.m[i + 2] = static_cast<float>(p.z);
    };
    column(0, cam.back * (-scale));
    column(4, cam.up * scale);
    column(8, cam.right * scale);
    column(12, cam.eye);
    const double heave = feedback.compression * 0.64 - brake_pitch * 0.48 - stroke * 0.26 +
                         r.tuck * 0.016 - r.stand * 0.018 + r.front_lift * 0.12 + feedback.vibration * 0.4;
    const double roll = clamp(r.lean * 0.17, -0.12, 0.12);
    const double y = (portrait ? -0.174 : -0.247) * cam.tan_half_fov_y / 0.56;
    return mat4_multiply(basis, mat4_placement({0.67 / scale, y / scale + heave, 0.0}, roll));
}
