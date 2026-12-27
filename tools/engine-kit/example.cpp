#include "engine/kit_version.hpp"
#include "sim/planar_contact.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

using forzero::contact::Body;

struct Snapshot {
    Body moving{{0, 0}, {4, 0}, 0, 8, 1};
    Body light{{2, 0}, {0, 0}, 0, 2, 1};
    int impacts = 0;
};

void advance(Snapshot& s, int steps) {
    constexpr double dt = 1.0 / 120.0;
    for (int i = 0; i < steps; ++i) {
        auto& a = s.moving;
        auto& b = s.light;
        a.center.x += a.velocity.x * dt;
        b.center.x += b.velocity.x * dt;
        if (b.center.x - a.center.x <= .5) {
            const auto impulse = forzero::contact::solve(
                a, b, {(a.center.x + b.center.x) / 2, 0}, {-1, 0}, .25, .1);
            if (impulse.normal > 0) ++s.impacts;
        }
    }
}

int main() {
    static_assert(forzero::engine_kit::compatible(0, 2, 0));
    static_assert(!forzero::engine_kit::compatible(0, 1, 0));
    Snapshot s;
    advance(s, 24);
    auto restored = s;
    advance(s, 96);
    advance(restored, 96);
    const auto momentum = s.moving.mass * s.moving.velocity.x + s.light.mass * s.light.velocity.x;
    if (s.impacts != 1 || s.light.center.x - s.moving.center.x <= .5 ||
        std::abs(momentum - 32) > 1e-9 || restored.impacts != s.impacts ||
        s.moving.center.x != restored.moving.center.x || s.light.center.x != restored.light.center.x)
        throw std::runtime_error("contact or restored snapshot failed");
    std::cout << "Engine kit " << forzero::engine_kit::version
              << ": 120 steps, one impact, separated bodies and repeatable snapshot\n";
}
