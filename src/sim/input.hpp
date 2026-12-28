#pragma once

#include <optional>

namespace forzero {

struct DriveInput {
    int tick = 0;
    double t_ms = 0.0;
    bool gas = false;
    std::optional<double> gas_pressure;
    bool brake = false;
    std::optional<double> brake_pressure;
    bool digital_brake = false;
    double steering = 0.0;
    bool has_steering = true;
    bool left = false;
    bool right = false;
    bool sprint = false;
    std::optional<int> brake_press;
};

} // namespace forzero
