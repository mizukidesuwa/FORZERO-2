#pragma once

#include "race/workshop_network.hpp"
#include "sim/rider.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {
// FORZERO-6 scripts/lib/drive-fixed-course.mjs and src/world/geometry.js
// coursePlan. The driver sees the full stitched line, but can only send input.
struct WorkshopDriver {
    const std::vector<WorkshopSample> &path;
    std::vector<double> speeds;
    double spacing;
    int nearest = 0;

    Vec3 along(double d) const {
        d = clamp(d, 0, path.back().distance);
        const auto b = std::lower_bound(path.begin() + 1, path.end(), d,
                                        [](const WorkshopSample &row, double at) { return row.distance < at; });
        const auto &a = *(b - 1);
        const double t = (d - a.distance) / std::max(.0001, b->distance - a.distance);
        return {mix(a.p.x, b->p.x, t), 0, mix(a.p.z, b->p.z, t)};
    }

    double angle(double d) const {
        const auto a = along(d - .67), b = along(d + .67);
        return std::atan2(b.z - a.z, b.x - a.x);
    }

    explicit WorkshopDriver(const WorkshopRoute &course) : path(course.path) {
        const double length = path.back().distance;
        const int n = static_cast<int>(std::ceil(length / 2.35));
        spacing = length / n;
        speeds.resize(n + 1);
        for (int i = n; i >= 0; --i) {
            const double d = clamp(i * spacing, 2.45, length - 2.45);
            const double curvature = std::abs(wrap_angle(angle(d + 2.4) - angle(d - 2.4))) / 4.8;
            speeds[i] = clamp(std::sqrt(7.9 / std::max(.001, curvature)), 5.35, 14.9);
            if (i < n)
                speeds[i] = std::min(speeds[i], std::sqrt(speeds[i + 1] * speeds[i + 1] + 2 * 4.65 * spacing));
        }
    }

    DriveInput controls(const Rider &r, double limit) {
        double best = 1e12;
        for (int i = std::max(0, nearest - 7); i < std::min(int(path.size()), nearest + 76); ++i) {
            const double x = path[i].p.x - r.position.x, z = path[i].p.z - r.position.z;
            if (x * x + z * z < best) {
                nearest = i;
                best = x * x + z * z;
            }
        }
        const double d = path[nearest].distance;
        const auto goal = along(d + clamp(1.7 + r.speed * .29, 1.85, 5.8));
        const double turn =
            wrap_angle(std::atan2(goal.z - r.position.z, goal.x - r.position.x) - r.heading - r.yaw_rate * .085);
        const double i = std::min((d + .65) / spacing, double(speeds.size() - 1));
        const double planned = mix(speeds[std::floor(i)], speeds[std::ceil(i)], i - std::floor(i));
        const double speed = std::min({planned, limit,
                                       std::abs(turn) > .75   ? 5.4
                                       : std::abs(turn) > .38 ? 7.9
                                                              : limit});
        DriveInput input;
        input.has_steering = false;
        input.left = turn < -.025;
        input.right = turn > .025;
        input.gas = r.speed < speed - .06;
        input.brake = r.speed > speed + .32;
        return input;
    }
};

} // namespace forzero
