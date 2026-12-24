#pragma once

#include <algorithm>
#include <cmath>

namespace forzero {

struct Vec2 {
    double x = 0.0;
    double z = 0.0;
};

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTau = 2.0 * kPi;
inline constexpr double kRoadY = 0.041;
inline constexpr double kCityAsphalt = kRoadY - 0.004;

inline double clamp(double x, double lo, double hi) {
    return std::min(hi, std::max(lo, x));
}

inline double mix(double a, double b, double t) {
    return a + (b - a) * t;
}

inline double signum(double x) {
    if (x > 0.0) return 1.0;
    if (x < 0.0) return -1.0;
    return 0.0;
}

inline double wrap_angle(double angle) {
    return std::atan2(std::sin(angle), std::cos(angle));
}

inline double nz(double v) {
    return v == 0.0 ? 0.0 : v;
}

inline double blend_rate(double rate, double dt) {
    return 1.0 - std::exp(-rate * dt);
}

inline double ramp_range(double value, double low, double high) {
    return clamp((value - low) / (high - low), 0.0, 1.0);
}

} // namespace forzero
