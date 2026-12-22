#pragma once
#include "race/official_courses.hpp"
#include "race/rivals.hpp"
#include "tools/workshop_driver.hpp"
#include <stdexcept>

namespace forzero {

// Use only the XZ polyline of the FORZERO 6 benchmark as a navigation aid.
// No poses, speeds, times or controls from the benchmark enter the simulation.
inline WorkshopRoute course_guide(const OfficialCourse& course, VehicleId vehicle) {
    const auto run = rival_benchmark(course.route, vehicle);
    if (!run || run->splits_ms != course.targets(vehicle).splits_ms)
        throw std::runtime_error("Missing or mismatched benchmark");
    WorkshopRoute layout;
    auto& path = layout.path;
    for (const auto& s : run->samples) {
        if (path.empty()) {
            path.push_back({{s.x, 0, s.z}, 0});
            continue;
        }
        // The driver's search spans 75 rows. Keep it within 19 m, so at
        // Zhaonan bridge it cannot jump to the road 70 m ahead underneath.
        const auto a = path.back();
        const double d = std::hypot(s.x - a.p.x, s.z - a.p.z);
        const int n = static_cast<int>(std::ceil(d / .25));
        for (int i = 1; i <= n; ++i) {
            const double t = double(i) / n;
            path.push_back({{mix(a.p.x, s.x, t), 0, mix(a.p.z, s.z, t)}, a.distance + d*t});
        }
    }
    if (path.size()<2) throw std::runtime_error("Missing driving line");
    return layout;
}

} // namespace forzero
