#pragma once

#include "race/time_trial.hpp"
#include <cstdint>

namespace forzero {

struct RoadArrow {
    double x,z,dx,dz,y,slope,cross;
    double ahead_m = 0;
    bool operator==(const RoadArrow&) const = default;
};
// Presentation-only cache for an immutable course and installed world. The
// caller changes the attempt on course replacement, even at the same address.
struct RoadArrowWork {
    std::size_t lengths=0, gate_samples=0, project_segments=0, anchors=0, height_marks=0;
};
class RoadArrowCache {
public:
    const std::vector<RoadArrow>& draw(const CustomRoute&,std::uint64_t attempt,int next,Vec3 rider,
                                      MapWorldQuery&,RoadArrowWork* work=nullptr);
    void invalidate() { *this={}; }
private:
    const CustomRoute* route_=nullptr;
    const MapWorldQuery* world_=nullptr;
    std::uint64_t attempt_=0;
    std::vector<double> length_, prefix_;
    int next_=-1;
    std::size_t start_=0, end_=0, projected_=0;
    double anchor_=0;
    bool raised_=false, anchored_=false;
    std::vector<RoadArrow> candidates_, visible_;
};
std::vector<RoadArrow> road_arrows(const CustomRoute& route,int next,Vec3 rider,MapWorldQuery& world);
void append_road_arrow(const RoadArrow& arrow,std::vector<float>& vertices,std::vector<std::uint32_t>& indices);

// Snapshot the inputs to append_gate_mesh. Workshop edits and a retry can
// reuse the same gate index/address with different positions or colours.
struct GateDraw {
    RouteGate gate;
    bool terminal, active, workshop, finish=false;

    bool operator==(const GateDraw& other) const {
        const auto same=[](Vec3 a,Vec3 b) { return a.x==b.x && a.y==b.y && a.z==b.z; };
        const auto& g=other.gate;
        return terminal==other.terminal && active==other.active && workshop==other.workshop && finish==other.finish &&
               same(gate.pos,g.pos) && same(gate.forward,g.forward) && same(gate.side,g.side) &&
               gate.half_width==g.half_width && gate.rise==g.rise &&
               gate.left_dy==g.left_dy && gate.right_dy==g.right_dy;
    }
};

// Visual only. The road-relative timing plane belongs to RouteGate.
void append_gate_mesh(const RouteGate& gate, bool terminal, bool active, bool workshop,
                      std::vector<float>& vertices, std::vector<std::uint32_t>& indices,bool finish=false);

} // namespace forzero
