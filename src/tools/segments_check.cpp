#include "engine/segments.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

using namespace forzero;
using namespace forzero::segments;

namespace {
void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}
Interval ride(int fps) {
    Interval run{3, Phase::Waiting, {}};
    int tick = 0;
    for (int frame = 0; tick < 120; ++frame) {
        while (tick < (frame+1)*120/fps && tick < 120) {
            std::optional<Hit> hit;
            if (tick == 2) hit = Hit{0,.25};
            if (tick == 41) hit = Hit{1,.7};
            if (tick == 112) hit = Hit{2,.75};
            run.sample(tick,1000./120.,{tick*.1,0,0},{(tick+1)*.1,0,0},tick == 70 ? 5 : 12,hit);
            ++tick;
        }
    }
    return run;
}
}

int main() try {
    std::vector<Edge> roads{
        {0,1,{{0,0,0},{10,2,0},{10,2,10}}},
        {1,2,{{10,2,10},{20,0,10}}},
        {1,3,{{10,7,10},{50,7,10}}},
        {1,4,{{50,2,10},{60,2,10}}},
        {5,1,{{12,2,10},{10,2,10}}}};
    const std::array<std::size_t,1> starts{0};
    const auto graph = analyse(1,roads,starts,10,.1,.1);
    check(graph.status == Status::Ready && graph.candidates == std::vector<std::size_t>{0,1},
          "disconnected, reverse or overpass");
    check(graph.edges[0].grade == .1 && graph.edges[1].grade == -.2 &&
          std::abs(graph.edges[0].curvature-kPi/40) < 1e-12,"grade and curvature");
    check(analyse(1,{}, {},1,1,1).status == Status::Missing &&
          analyse(2,roads,starts,1,1,1).status == Status::Unsupported,"version");
    roads.back().path.back().x = std::numeric_limits<double>::infinity();
    check(analyse(1,roads,starts,1,1,1).status == Status::Invalid,"invalid point");
    for (const int fps : {24,30,60,90,120,144}) {
        const auto run = ride(fps);
        check(run.phase == Phase::Complete && run.metrics.gates == 3 &&
              std::abs(run.metrics.elapsed_ms-110.5*1000/120) < 1e-9 &&
              std::abs(run.metrics.distance-11.05) < 1e-10 &&
              run.metrics.min_speed == 5 && run.metrics.max_speed == 12,"fixed-step metrics");
    }
    for (int tick : {1,2,4}) {
        Interval run{3,Phase::Waiting,{}};
        run.sample(2,10,{},{},3,Hit{0,.2});
        run.sample(tick,10,{},{},3,Hit{1,.2});
        check(run.phase == Phase::Interrupted,"rewind or gap");
    }
    Interval run{3,Phase::Waiting,{}};
    run.sample(1,10,{},{},3,Hit{0,.2});
    run.sample(2,10,{},{},3,Hit{2,.2});
    check(run.phase == Phase::Interrupted,"order");
    std::cout << "segments: directed connectivity, grades, bends, ordered intervals and 6 frame rates passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
