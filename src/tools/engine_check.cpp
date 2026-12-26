#include "core/json.hpp"
#include "sim/planar_contact.hpp"
#include "sim/terrain_contact.hpp"

#include <array>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace forzero;

namespace {

struct State {
    contact::Body mover{{}, {4, 0}, 0, 8, 1};
    contact::Body object{{2, 0}, {}, 0, 2, 1};
    TerrainContact contact;
    int hits = 0;
};

using Sample = std::array<double, 10>;
using Trace = std::vector<Sample>;

// The caller owns the snapshot, the generated incline and the contact order.
Trace run(State& s, const TerrainSettings& settings, int steps) {
    constexpr double dt = 1.0 / 120.0;
    TerrainContactStepInput in;
    in.dt = dt;
    in.center_surface = "paved";
    in.support_at = [](double x, double) { return SupportPoint{{}, 0, false, .125 * x}; };
    in.material_at = [](double, double, bool) { return "paved"; };
    Trace trace;
    for (int i = 0; i < steps; ++i) {
        auto& a = s.mover;
        auto& b = s.object;
        a.center.x += dt * a.velocity.x;
        b.center.x += dt * b.velocity.x;
        if (b.center.x - a.center.x <= .5) {
            const auto impulse = contact::solve(a, b, {a.center.x + .25, 0}, {-1, 0}, .25, .1);
            if (impulse.normal > 0) ++s.hits;
        }
        in.previous = s.contact.support_history.empty() ? nullptr : &s.contact;
        in.position = s.contact.position;
        in.x = a.center.x;
        in.speed = a.velocity.x;
        in.center = in.support_at(in.x, 0).height;
        s.contact = step_terrain_contact(in, settings);
        const auto& c = s.contact;
        if (!c.grounded_support || !c.front || !c.rear || std::abs(c.position.y - in.center) > 1e-9)
            throw std::runtime_error("incline support lost");
        trace.push_back({a.center.x, a.velocity.x, b.center.x, b.velocity.x, c.position.y,
                         c.pitch, c.vertical_speed, c.floor, c.support_history.back().dist, double(s.hits)});
    }
    return trace;
}

} // namespace

int main() try {
    const auto config = parse_json(R"({"axles":[-0.45,0.55],"gravity":9.81})");
    const auto& offsets = config.at("axles").as_array();
    const std::array axles{offsets.at(0).as_number(), offsets.at(1).as_number()};
    const TerrainStepRules step{.2, .1, .01};
    TerrainContactRules rules;
    rules.gravity = config.at("gravity").as_number();
    rules.max_pitch = .6;
    rules.contact_travel = .04;
    rules.contact_slop = .01;
    rules.max_support_speed = 8;
    rules.support_velocity_rate = 20;
    rules.slope_window_meters = .5;
    rules.landing_speed = 3;
    const TerrainSettings settings{step, rules, axles};
    State s;
    run(s, settings, 24);
    auto restored = s;
    const auto expected = run(s, settings, 96);
    if (restored.hits || s.hits != 1 || s.object.center.x - s.mover.center.x <= .5 ||
        s.object.velocity.x <= s.mover.velocity.x || expected != run(restored, settings, 96))
        throw std::runtime_error("collision, separation or snapshot mismatch");
    std::cout << "120 fixed steps, 1 impact, 96 identical restored samples\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
