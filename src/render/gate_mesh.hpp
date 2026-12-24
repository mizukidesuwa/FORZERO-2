#pragma once

#include "race/time_trial.hpp"
#include <cstdint>

namespace forzero {

struct RoadArrow {
    double x,z,dx,dz,y,slope,cross;
    bool operator==(const RoadArrow&) const = default;
};
std::vector<RoadArrow> road_arrows(const CustomRoute& route,int next,Vec3 rider,MapWorldQuery& world);
void append_road_arrow(const RoadArrow& arrow,std::vector<float>& vertices,std::vector<std::uint32_t>& indices);

// Snapshot the inputs to append_gate_mesh. Workshop edits and a retry can
// reuse the same gate index/address with different positions or colours.
struct GateDraw {
    RouteGate gate;
    bool terminal, active, workshop;

    bool operator==(const GateDraw& other) const {
        const auto same=[](Vec3 a,Vec3 b) { return a.x==b.x && a.y==b.y && a.z==b.z; };
        const auto& g=other.gate;
        return terminal==other.terminal && active==other.active && workshop==other.workshop &&
               same(gate.pos,g.pos) && same(gate.forward,g.forward) && same(gate.side,g.side) &&
               gate.half_width==g.half_width && gate.rise==g.rise &&
               gate.left_dy==g.left_dy && gate.right_dy==g.right_dy;
    }
};

// Append a single road-relative 6.x trackBanner to the dynamic world mesh.
void append_gate_mesh(const RouteGate& gate, bool terminal, bool active, bool workshop,
                      std::vector<float>& vertices, std::vector<std::uint32_t>& indices);

} // namespace forzero
