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

void CameraFrame::set_projection(double fov, double aspect) {
    tan_half_fov_y = std::tan(fov * 0.5);
    tan_half_fov_x = tan_half_fov_y * aspect;
    // Swap clip distances during projection, before multiplication by the
    // view. Subtracting a rounded forward depth from 1 loses the window /
    // wall separation we need at long range. Both planes stay finite.
    vp = mat4_multiply(mat4_perspective_zo(fov, aspect, far_z, near_z), view);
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

const char* camera_view_name(CameraView view) {
    switch (view) {
        case CameraView::First: return "first";
        case CameraView::Second: return "second";
        case CameraView::Side: return "side";
        case CameraView::Third:
        default: return "third";
    }
}

namespace {

template <typename HitFn>
Vec3 avoid_obstacle(const Vec3& origin, const Vec3& eye, HitFn&& hit) {
    constexpr int kSteps = 20;
    double clear = 0.0;
    for (int i = 1; i <= kSteps; ++i) {
        const double part = static_cast<double>(i) / static_cast<double>(kSteps);
        if (hit(mix(origin.x, eye.x, part), mix(origin.z, eye.z, part), mix(origin.y, eye.y, part))) {
            double lo = clear;
            double hi = part;
            for (int k = 0; k < 8; ++k) {
                const double mid = (lo + hi) * 0.5;
                if (hit(mix(origin.x, eye.x, mid), mix(origin.z, eye.z, mid), mix(origin.y, eye.y, mid))) {
                    hi = mid;
                } else {
                    lo = mid;
                }
            }
            return v_lerp(origin, eye, std::max(0.0, lo - 0.006));
        }
        clear = part;
    }
    return eye;
}

} // namespace

// FORZERO-6 ride-camera.js. Probe both verges at the fixed anchor, then
// shorten only the subject ray when the rider passes behind a wall or tree.
const CameraFrame& RideCamera::roadside(const Rider& anchor, const Rider& rider, int side,
                                        WorldQuery& query, double aspect) {
    auto ground = [&](double x, double z) {
        double y=query.ride_elevation(x,z);
        return std::max(y,query.terrain_mesh_height(x,z).value_or(y));
    };
    auto clear_ray = [&](Vec3 start, Vec3 end, double margin) {
        return avoid_obstacle(start,end,[&](double x,double z,double y) {
            return query.is_camera_blocked(x,z,.3,y) || y<ground(x,z)+.12 || query.is_tree_blocked(x,z,margin);
        });
    };
    const Vec3 origin=v_add(anchor.position,{0,1.42,0});
    const Vec3 right={-std::sin(anchor.heading),0,std::cos(anchor.heading)};
    const double distance=4.4+std::min(3.8,std::abs(anchor.speed)*.23);
    auto place = [&](int sign) {
        Vec3 p=v_add(origin,v_scale(right,sign*distance));
        p.y=std::max(p.y,ground(p.x,p.z)+1.15);
        return clear_ray(origin,p,1.15);
    };
    auto range = [&](Vec3 p) { return std::hypot(p.x-origin.x,p.z-origin.z); };
    Vec3 tripod=place(side);
    if (range(tripod)<distance*.7) {
        Vec3 other=place(-side);
        if (range(other)>range(tripod)) tripod=other;
    }
    const Vec3 subject=v_add(rider.position,{0,1.04,0});
    const double fov=aspect<1 ? .83 : .69;
    state_={};
    state_.eye=clear_ray(subject,tripod,.4);
    state_.target=v_add(subject,{.18*std::cos(rider.heading),0,.18*std::sin(rider.heading)});
    state_.near_z=.08;
    state_.view=view_at(state_.eye,state_.target,state_.right,state_.up,state_.back);
    state_.set_projection(fov, aspect);
    state_.initialized=true;
    return state_;
}

const CameraFrame& RideCamera::update(
    const Rider& rider,
    WorldQuery& query,
    double aspect,
    double dt,
    CameraView view,
    bool postcard, bool passenger) {
    const bool portrait = aspect < 1.0;
    const Vec3 f = {std::cos(rider.heading), 0.0, std::sin(rider.heading)};
    const Vec3 s = {-f.z, 0.0, f.x};
    const Vec3 p = rider.position;
    // A spin through 180 degrees crosses atan2's wrap. Follow lateral slip
    // relative to the nearest rolling direction so the camera stays continuous.
    const double camera_slip = std::copysign(std::min(std::abs(rider.slide_angle),
        kPi - std::abs(rider.slide_angle)), rider.slide_angle);
    const double pitch = rider.has_terrain_contact ? rider.terrain_contact.pitch : 0.0;
    const double incline = ramp_range(std::abs(pitch), 0.40, 0.73);

    auto blocked = [&](double x, double z, double y) {
        return query.is_camera_blocked(x, z, 0.3, y);
    };
    auto ground_y = [&](double x, double z) {
        const double e = query.ride_elevation(x, z);
        const auto m = query.terrain_mesh_height(x, z);
        return m.has_value() ? std::max(e, *m) : e;
    };
    auto terrain_hit = [&](double x, double z, double y) {
        return y < ground_y(x, z) + 0.12;
    };
    auto obstacle = [&](double x, double z, double y) {
        return blocked(x, z, y) || terrain_hit(x, z, y);
    };
    auto side_obstacle = [&](double x, double z, double y) {
        return obstacle(x, z, y) || query.is_tree_blocked(x, z, 0.31);
    };

    if (view == CameraView::First) {
        const double eye_h = (rider.vehicle == VehicleId::Trail) ? 1.82 : 1.78;
        const double max_slope = mix(13.0, 52.0, incline) * kPi / 180.0;
        const double slope = clamp(pitch * 0.82, -max_slope, max_slope);
        const double response = (dt > 0.0) ? (1.0 - std::exp(-10.0 * dt)) : 1.0;
        const double gaze = mix(state_.initialized ? state_.gaze : slope, slope, response);
        const double max_lead = 5.0 * kPi / 180.0;
        const double turning = clamp(rider.yaw_rate * 0.11, -max_lead, max_lead);
        const double lead = mix(state_.initialized ? state_.lead : 0.0, turning * clamp(rider.speed / 7.0, 0.0, 1.0), response);
        const double posture = rider.stand * 0.05 - rider.tuck * 0.12;
        const double lift = mix(state_.initialized ? state_.lift : 0.0, posture, response);
        const Vec3 origin = v_add(p, {0.0, eye_h + lift, 0.0});
        const Vec3 eye = avoid_obstacle(origin, v_add(origin, v_scale(f, 0.18)), obstacle);
        const double drift = clamp(camera_slip * 0.35, -0.23, 0.23);
        const double travel = mix(state_.initialized ? state_.travel : drift, drift, response);
        const double aim_hdg = rider.heading + lead + travel;
        Vec3 target = v_add(eye, v_scale({std::cos(aim_hdg), 0.0, std::sin(aim_hdg)}, 14.0));
        target.y += std::tan(gaze - 6.0 * kPi / 180.0) * 14.0;
        const double fov = portrait ? 1.15 : 1.02;
        state_.eye = eye;
        state_.target = target;
        state_.near_z = 0.20;
        state_.far_z = 4200.0;
        state_.view = view_at(eye, target, state_.right, state_.up, state_.back);
        state_.set_projection(fov, aspect);
        state_.initialized = true;
        state_.postcard = false;
        state_.gaze = gaze;
        state_.lead = lead;
        state_.lift = lift;
        state_.travel = travel;
        return state_;
    }

    auto side_comp = [&](double look_ahead, Vec3& out_eye, Vec3& out_target) {
        out_eye = v_add(p, v_add(v_scale(f, 2.35), v_add(v_scale(s, 8.9), {0.0, 4.15, 0.0})));
        out_target = v_add(p, v_add(v_scale(f, look_ahead), v_add(v_scale(s, -3.12), {0.0, 1.64, 0.0})));
    };

    if (view == CameraView::Side) {
        const double speed_k = clamp(rider.speed / 12.0, 0.0, 1.0);
        const double look = portrait ? (-0.80 + 0.33 * speed_k) : (-1.05 + 1.32 * speed_k);
        Vec3 eye{}, target{};
        side_comp(look, eye, target);
        const Vec3 focus = v_add(p, {0.0, 1.02, 0.0});
        eye = avoid_obstacle(focus, eye, side_obstacle);
        const double fov = portrait ? 0.88 : 0.81;
        state_.eye = eye;
        state_.target = target;
        state_.near_z = 0.56;
        state_.far_z = 4200.0;
        state_.view = view_at(eye, target, state_.right, state_.up, state_.back);
        state_.set_projection(fov, aspect);
        state_.initialized = true;
        state_.postcard = false;
        return state_;
    }

    // Second or Third person (exact FORZERO-6 ride-camera.js)
    Vec3 eye{}, target{};
    const bool use_postcard = (view == CameraView::Third && postcard);
    if (view == CameraView::Second) {
        eye = v_add(p, v_add(v_scale(f, 6.0), v_add(v_scale(s, 0.7), {0.0, 2.65, 0.0})));
        target = v_add(p, {0.0, 1.30, 0.0});
    } else if (passenger) {
        eye=v_add(p,v_add(v_scale(f,portrait?-15.:-12.),v_add(v_scale(s,portrait?1.3:3.2),{0,6.9,0})));
        target=v_add(p,v_add(v_scale(f,4.),{0,1.35,0}));
    } else if (use_postcard) {
        side_comp(portrait ? 0.0 : -1.05, eye, target);
    } else {
        const double distance = portrait ? 6.7 : 6.3;
        const double shoulder = portrait ? 0.6 : 0.94;
        const double height = 3.05;
        const double look_ahead = 5.0;
        const double look_height = 1.82;

        eye = v_add(p, v_add(v_scale(f, -distance), v_add(v_scale(s, shoulder), {0.0, height, 0.0})));
        target = v_add(p, v_add(v_scale(f, look_ahead + std::max(0.0, rider.speed) * 0.087), {0.0, look_height, 0.0}));

        if (camera_slip != 0.0) {
            const double follow = clamp(camera_slip * 0.52, -0.32, 0.32);
            eye = v_add(eye, v_scale(s, -distance * std::sin(follow)));
            target = v_add(target, v_scale(s, look_ahead * std::sin(follow)));
        }
    }

    double here = query.ride_elevation(p.x, p.z);
    double ahead = query.ride_elevation(target.x, target.z);
    if (view == CameraView::Third && !use_postcard && !passenger) {
        // The look point can enter or leave a bridge before the wheels.
        // Follow the occupied surface even when approaching a rail obliquely.
        const auto deck = query.flyover_at(p.x, p.z);
        const auto next = query.flyover_at(target.x, target.z);
        const bool upper = deck && (rider.has_terrain_contact ? rider.terrain_contact.over_deck
            : std::abs(p.y - *deck) < std::abs(p.y - here - kRoadY));
        if (upper) here = *deck - kCityAsphalt;
        if (upper || next) {
            const double projected = here + v_dot(v_sub(target, p), f) * std::tan(pitch);
            if (next) {
                const double top = *next - kCityAsphalt;
                if (std::abs(top - projected) < std::abs(ahead - projected)) ahead = top;
            } else if (upper) {
                // Looking past the edge of a deck must not aim into the bore.
                ahead = std::max(ahead, std::min(here, projected));
            }
        }
    }
    target.y += ahead - here;
    if (view == CameraView::Third && !use_postcard && !passenger && incline > 0.0) {
        // A look-ahead point high on a bank can move the rider completely
        // outside the view. Close the boom and aim near the rider instead.
        const double behind = pitch > 0.0 ? 4.5 : 3.4;
        const double height = 2.7 + std::max(0.0, -std::tan(pitch)) * behind;
        eye = v_lerp(eye, v_add(p, v_add(v_scale(f, -behind), {0, height, 0})), incline);
        const Vec3 focus = pitch > 0.0 ? v_add(v_scale(f, -0.55), {0, 0.70, 0}) : Vec3{0, 1.35, 0};
        target = v_lerp(target, v_add(p, focus), incline);
    }

    Vec3 origin = v_add(p, v_add(v_scale(f, -0.57), {0.0, 2.7, 0.0}));
    if (blocked(origin.x, origin.z, origin.y)) origin = {p.x, p.y + 2.15, p.z};
    const Vec3 rider_focus = v_add(p, {0.0, 1.30, 0.0});
    auto place_eye = [&](Vec3 pos) {
        pos.y = std::max(pos.y, ground_y(pos.x, pos.z) + 1.45);
        const Vec3 outside_wall = avoid_obstacle(origin, pos, blocked);
        const Vec3 above_terrain = avoid_obstacle(rider_focus, outside_wall, terrain_hit);
        const bool moved = (above_terrain.x != outside_wall.x || above_terrain.y != outside_wall.y || above_terrain.z != outside_wall.z);
        return moved ? avoid_obstacle(rider_focus, above_terrain, blocked) : above_terrain;
    };

    eye = place_eye(eye);
    if (state_.initialized && dt > 0.0) {
        const double smooth = 1.0 - std::exp(-dt * (state_.postcard == use_postcard ? 7.85 : 4.9));
        eye = place_eye(v_lerp(state_.eye, eye, smooth));
        const double track = view == CameraView::Third && !use_postcard && !passenger
            ? mix(smooth, 1.0, incline) : smooth;
        target = v_lerp(state_.target, target, track);
    }
    if (eye.x == target.x && eye.z == target.z) {
        target = v_add(target, v_scale(f, view == CameraView::Second ? -1.0 : 1.0));
    }

    const double fov = use_postcard ? (portrait ? 0.88 : 0.81) : (portrait ? 1.01 : 0.96);
    state_.eye = eye;
    state_.target = target;
    state_.near_z = 0.56;
    state_.far_z = 4200.0;
    state_.view = view_at(eye, target, state_.right, state_.up, state_.back);
    state_.set_projection(fov, aspect);
    state_.initialized = true;
    state_.postcard = use_postcard;
    return state_;
}

const CameraFrame& RideCamera::update_third_person(const Rider& rider, WorldQuery& query, double aspect, double dt) {
    return update(rider, query, aspect, dt, CameraView::Third, false);
}

} // namespace forzero
