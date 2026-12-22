#pragma once

#include "race/time_trial.hpp"
#include <cstdint>

namespace forzero {

// Append a single road-relative 6.x trackBanner to the dynamic world mesh.
void append_gate_mesh(const RouteGate& gate, bool terminal, bool active, bool workshop,
                      std::vector<float>& vertices, std::vector<std::uint32_t>& indices);

} // namespace forzero
