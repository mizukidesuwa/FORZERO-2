#include "render/support_motion.hpp"

#include <iostream>
#include <stdexcept>

using namespace forzero;

int main() try {
    auto check = [](bool ok, const char* what) {
        if (!ok) throw std::runtime_error(what);
    };
    SupportSampleInput s{12., 5., 1., 0., .4, .6, 90., 0., 0., true};
    s.front_pressure = .25;
    s.rear_pressure = .75;
    SupportMotion a, b;
    auto run = [&](SupportMotion& state, int hz, int steps) {
        for (int i = 0; i < steps; ++i) state.advance(s, 1. / hz, 5., 8.);
    };
    run(a, 120, 24);
    run(b, 15, 3);
    check(a.push > .8 && a.rear > a.front && a.stroke > .8, "load and drive");
    check(std::abs(a.push - b.push) < 1e-12 && std::abs(a.look - b.look) < 1e-12 &&
          std::abs(a.front - b.front) < 1e-12, "elapsed time");
    s.acceleration = -8.;
    s.drive = 0.;
    s.brake = 1.;
    s.grip_use = 1.1;
    s.bank = -.4;
    s.yaw_rate = -.6;
    a.advance(s, 0., 5., 8.);
    check(a.brace == 0. && a.bank > 0., "pause");
    run(a, 120, 24);
    check(a.brace > .95 && a.caution > .95 && a.slide == 0. && a.bank < 0., "braking without slide");
    s.lateral_speed = 5.;
    run(a, 120, 12);
    check(a.slide == 0., "missing angle");
    s.slide_angle = .45;
    run(a, 120, 12);
    check(a.slide > .8 && b.slide == 0., "independent slides");
    s.slide_angle = -.45;
    s.lateral_speed = -5.;
    run(a, 120, 1);
    check(a.slide > 0., "continuous reversal");
    run(a, 120, 20);
    check(a.slide < -.85, "opposite slip");
    s.supported = false;
    run(a, 120, 60);
    check(a.front == 0. && a.rear == 0. && a.caution < .01 &&
          a.brace < .01 && std::abs(a.slide) < .01, "unloaded recovery");
    s = {};
    s.supported = true;
    s.front_pressure = .5;
    s.impact = 1.;
    run(a, 120, 8);
    check(a.front > .7 && a.rear == 0. && a.compression > .7, "single wheel landing");
    s.impact = 0.;
    s.foot = .8;
    run(a, 120, 60);
    check(a.compression < .001 && std::abs(a.foot - .8) < .001, "settle");
    std::cout << "Support motion passed\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
