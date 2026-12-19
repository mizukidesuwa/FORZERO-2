#include "render/traffic.hpp"
#include "world/map_world_query.hpp"

namespace forzero {
namespace {
struct Range {
    double detail, fade, draw;
};
constexpr Range cycle{38, 164, 204}, motor{60, 184, 226}, city{75, 188, 232};

bool visible(const CameraFrame& camera, Vec3 p, const TrafficActor& actor) {
    if (!camera.initialized) return true;
    const double radius = std::hypot(actor.half_l, actor.half_w);
    const double h = actor.height ? actor.height : 3.8;
    const auto& m = camera.vp.m;
    // D3D/Vulkan clip depth is [0,w]. Reject only when all eight corners
    // are outside the same plane, including at the near clip.
    for (int axis = 0; axis < 3; axis++)
        for (int side : {-1, 1}) {
            auto coefficient = [&](int i) { return (axis == 2 && side == 1 ? 0 : m[i + 3]) + side * m[i + axis]; };
            auto x = coefficient(0), y = coefficient(4), z = coefficient(8);
            if (x * p.x + y * (p.y + (y > 0 ? h : -.1)) + z * p.z + coefficient(12) +
                    radius * (std::abs(x) + std::abs(z)) <
                0)
                return false;
        }
    return true;
}

void cue(std::vector<TrafficDraw>& result, const CameraFrame& camera, const Rider& rider, const TrafficActor& actor,
         const TrafficPose& pose, Vec3 p, double time, double distance, float opacity) {
    constexpr double horizon = 6.5, step = .5;
    if (distance < 10 || rider.speed < 1 || distance > (rider.speed + actor.speed) * horizon + actor.half_l) return;
    double fx = std::cos(rider.heading), fz = std::sin(rider.heading);
    double dx = p.x - rider.position.x, dz = p.z - rider.position.z;
    if (dx * fx + dz * fz < 0 || std::abs(p.y - rider.position.y) > 2.2) return;
    double across = (pose.forward.z * fx - pose.forward.x * fz) * actor.direction;
    bool side = std::abs(across) > .55;
    double best = 2.6 + actor.half_w, at = 0;
    if (std::abs(dz * fx - dx * fz) > best + std::abs(across) * actor.speed * horizon + 4) return;
    for (double t = step; t <= horizon; t += step) {
        auto next = traffic_position(actor, time + t);
        if (!next || next->entering || next->opacity < actor.collision_opacity) continue;
        double x = next->point.x - rider.position.x, z = next->point.z - rider.position.z;
        double longitudinal = std::max(0., std::abs(x * fx + z * fz - rider.speed * t) - actor.half_l -
                                               (rider.speed + actor.speed) * step * .5);
        double miss = std::hypot(longitudinal, z * fx - x * fz);
        if (miss < best) {
            best = miss;
            at = t;
        }
    }
    double alpha = opacity * clamp((horizon - at) / 1.45, 0, 1) * clamp((distance - 10) / 12, 0, 1) *
                   clamp(2.6 + actor.half_w - best, 0, 1);
    if (alpha <= 0) return;
    double scale = std::max(.58, distance * .023);
    p.y += (actor.height ? actor.height : 2) + 1.2 * scale;
    auto matrix = mat4_placement(p, 0, std::atan2(camera.back.x, camera.back.z) + (side && across < 0 ? kPi : 0));
    for (int i = 0; i < 12; i++) matrix.m[i] *= float(scale);
    result.push_back({side ? 0u : 1u, matrix, float(alpha), 1});
}
} // namespace

std::vector<TrafficDraw> prepare_traffic(const TrafficSystem& traffic, double time, MapWorldQuery& world,
                                         const CameraFrame& camera, const Rider& rider, bool hints, const Vec3* shuttle, double bus_half_length) {
    std::vector<TrafficDraw> result;
    for (auto& a : traffic.actors()) {
        Range range = a.pedal >= 0 ? cycle : a.schedule ? motor : city;
        auto pose = traffic_position(a, time);
        if (!pose || pose->opacity <= 0) continue;
        auto p = pose->point;
        double d = std::hypot(p.x - camera.eye.x, p.z - camera.eye.z);
        if (d >= range.draw) continue;
        p.y += traffic_elevation(world, *pose);
        if (shuttle && std::abs(p.y-shuttle->y)<3 && std::hypot(p.x-shuttle->x,p.z-shuttle->z)<a.half_l+bus_half_length) continue;
        if (!visible(camera, p, a)) continue;
        double heading = std::atan2(pose->forward.z * a.direction, pose->forward.x * a.direction);
        double pitch = traffic.pitch() ? std::atan(world.rider_grade(p, heading)) : 0;
        auto matrix = mat4_placement(p, 0, -heading, pitch);
        double detail = a.lod >= 0 && !pose->signal && a.lod != pose->mesh
                            ? clamp((d - range.detail) / (range.detail * .35), 0, 1)
                            : 0;
        float opacity = float(std::min(pose->opacity, (range.draw - d) / (range.draw - range.fade)));
        float blend = float(detail * detail * (3 - 2 * detail));
        result.push_back(
            {std::size_t(detail == 1 ? a.lod : pose->mesh), matrix, opacity, detail == 1 ? 1 : 1 - blend});
        if (detail > 0 && detail < 1) result.push_back({std::size_t(a.lod), matrix, opacity, -blend});
        if (hints) cue(result, camera, rider, a, *pose, p, time, d, opacity);
    }
    return result;
}
} // namespace forzero
