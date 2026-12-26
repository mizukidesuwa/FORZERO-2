#pragma once

#include <algorithm>
#include <cmath>

namespace forzero {

// Local forward speed and acceleration in SI units, angles in radians.
// Load and support fractions are normalized. No dependency on a particular rig.
struct SupportSampleInput {
    double speed, acceleration, drive, brake, bank, yaw_rate, cadence_rpm;
    double foot, impact;
    bool supported;
    double grip_use = 0, lateral_speed = 0, slide_angle = 0;
    double front_pressure = 0, rear_pressure = 0;
};

struct SupportMotion {
    double push = 0, brace = 0, bank = 0, look = 0, stroke = 0, foot = 0, compression = 0;
    double caution = 0, slide = 0, front = 0, rear = 0;

    void advance(const SupportSampleInput& s, double dt, double full_drive, double full_brake) {
        if (dt <= 0) return;
        auto unit = [](double x) { return std::clamp(x, 0., 1.); };
        const double moving = s.supported ? unit(s.speed / 2.) : 0.;
        const double press = moving * unit(s.brake);
        const double effort = moving * unit(s.drive) * (1. - press);
        const double load = unit(s.acceleration / full_drive);
        const double decel = unit(-s.acceleration / full_brake);
        // The eyes lead the slower shoulders through a reversal. Keep the
        // response bounded during a skid and unload smoothly off the ground.
        const double fast = 1. - std::exp(-19. * dt);
        const double slow = 1. - std::exp(-10. * dt);
        push += (effort * load - push) * slow;
        brace += (press * decel - brace) * (press > brace ? fast : slow);
        bank += (moving * std::clamp(s.bank, -.85, .85) - bank) * slow;
        look += (moving * std::clamp(s.yaw_rate, -1., 1.) - look) * fast;
        stroke += (effort * unit(s.cadence_rpm / 48.) - stroke) * slow;
        foot += ((s.supported ? unit(s.foot) : 0.) - foot) * fast;
        compression += ((s.supported ? unit(s.impact) : 0.) - compression) * fast;
        // High demand can precede a slide. Only observed lateral travel and
        // slip angle together give a direction, including a spin past 90°.
        const double speed = s.supported ? unit(std::hypot(s.speed, s.lateral_speed) / 4.) : 0.;
        const double risk = speed * unit((s.grip_use - .72) / .36);
        const double slip = unit((std::abs(std::sin(s.slide_angle)) - .055) / .32);
        const double drift = speed * slip * std::clamp(s.lateral_speed / 3., -1., 1.);
        caution += (risk - caution) * (risk > caution ? fast : slow);
        slide += (drift - slide) * (std::abs(drift) > std::abs(slide) ? fast : slow);
        auto tyre = [&](double previous, double pressure) {
            if (!s.supported || pressure <= 0.) return 0.;
            return previous + (unit(pressure + .56 * s.impact) - previous) * fast;
        };
        front = tyre(front, s.front_pressure);
        rear = tyre(rear, s.rear_pressure);
    }
};

} // namespace forzero
