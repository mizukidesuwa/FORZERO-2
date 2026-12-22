#pragma once

#include "sim/params.hpp"

#include <optional>
#include <string>
#include <vector>

namespace forzero {

struct DeviceEvent {
    int seq = 0;
    double t_ms = 0.0;
    std::string type; // "key_down", "key_up", "gamepad"
    std::string code;
    double axis = 0.0;
    double gas_trigger = 0.0;
    double brake_trigger = 0.0;
    bool sprint = false;
};

struct DeviceEventLog {
    std::string ride_mode = "standard";
    double step_ms = 1000.0 / 120.0;
    int total_ticks = 0;
    std::vector<DeviceEvent> events;
};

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

DeviceEventLog load_device_events(const std::string& path);
std::vector<DriveInput> load_drive_inputs_jsonl(const std::string& path);
std::vector<DriveInput> lower_device_events(const DeviceEventLog& log, const SimParams& params);

} // namespace forzero
