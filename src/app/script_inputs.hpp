#pragma once

#include "sim/input.hpp"
#include "core/json.hpp"

#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace forzero {

// Diagnostic input is indexed by simulation step. Reject gaps and mismatched clocks
// before starting the session so a recording cannot silently run at a different rate.
inline std::vector<DriveInput> load_script_inputs(const std::string& path, double step_ms) {
    std::vector<DriveInput> out;
    for_each_jsonl_line(path, [&](JsonValue&& row, std::size_t) {
        DriveInput in;
        in.tick = row.at("tick").as_int();
        in.t_ms = row.at("tMs").as_number();
        if (in.tick < 0 || static_cast<std::size_t>(in.tick) != out.size() ||
            !(std::abs(in.t_ms - in.tick * step_ms) <= 1e-3))
            throw std::runtime_error("Invalid scripted input timing at step " + std::to_string(out.size()));
        in.gas = row.at("gas").as_bool();
        in.gas_pressure = row.at("gasPressure").as_number();
        in.brake = row.at("brake").as_bool();
        in.brake_pressure = row.at("brakePressure").as_number();
        in.digital_brake = row.at("digitalBrake").as_bool();
        in.steering = row.at("steering").as_number();
        in.has_steering = true;
        in.left = row.at("left").as_bool();
        in.right = row.at("right").as_bool();
        in.sprint = row.at("sprint").as_bool();
        if (row.has("brakePress")) {
            in.brake_press = row.at("brakePress").as_int();
        }
        out.push_back(in);
    });
    if (out.empty()) throw std::runtime_error("Empty scripted input: " + path);
    return out;
}

} // namespace forzero
