#include "sim/input.hpp"

#include "core/json.hpp"
#include "core/math.hpp"
#include "sim/control_state.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace forzero {

namespace {

const std::unordered_map<std::string, std::string>& drive_codes() {
    static const std::unordered_map<std::string, std::string> kCodes = {
        {"KeyW", "gas"}, {"ArrowUp", "gas"},
        {"KeyS", "brake"}, {"ArrowDown", "brake"},
        {"KeyA", "left"}, {"ArrowLeft", "left"},
        {"KeyD", "right"}, {"ArrowRight", "right"},
        {"ShiftLeft", "sprint"}, {"ShiftRight", "sprint"},
    };
    return kCodes;
}

} // namespace

DeviceEventLog load_device_events(const std::string& path) {
    JsonValue root = parse_json_file(path);
    DeviceEventLog log;
    log.ride_mode = root.string_or("rideMode", "standard");
    log.step_ms = root.number_or("stepMs", 1000.0 / 120.0);
    log.total_ticks = root.at("totalTicks").as_int();
    const auto& arr = root.at("events").as_array();
    log.events.reserve(arr.size());
    int idx = 0;
    for (const auto& item : arr) {
        DeviceEvent ev;
        ev.seq = item.has("seq") ? item.at("seq").as_int() : idx;
        ev.t_ms = item.at("tMs").as_number();
        ev.type = item.at("type").as_string();
        ev.code = item.string_or("code", "");
        ev.axis = item.number_or("axis", 0.0);
        ev.gas_trigger = item.number_or("gasTrigger", 0.0);
        ev.brake_trigger = item.number_or("brakeTrigger", 0.0);
        ev.sprint = item.bool_or("sprint", false);
        log.events.push_back(std::move(ev));
        ++idx;
    }
    return log;
}

std::vector<DriveInput> load_drive_inputs_jsonl(const std::string& path) {
    std::vector<DriveInput> out;
    for_each_jsonl_line(path, [&](JsonValue&& row, std::size_t) {
        DriveInput in;
        in.tick = row.at("tick").as_int();
        in.t_ms = row.at("tMs").as_number();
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
    return out;
}

std::vector<DriveInput> lower_device_events(const DeviceEventLog& log, const SimParams& params) {
    const double step_ms = log.step_ms > 0.0 ? log.step_ms : params.clock.step_ms;
    std::vector<DeviceEvent> events = log.events;
    std::sort(events.begin(), events.end(), [](const DeviceEvent& a, const DeviceEvent& b) {
        if (a.t_ms != b.t_ms) return a.t_ms < b.t_ms;
        return a.seq < b.seq;
    });

    const auto& codes = drive_codes();
    std::set<std::string> keys;
    double pad_steering = 0.0;
    double pad_gas = 0.0;
    double pad_brake = 0.0;
    bool pad_sprint = false;

    double keyboard_axis = 0.0;
    double steer_since = 0.0;
    int brake_press = 0;
    bool braking = false;
    std::size_t event_idx = 0;

    auto current_actions = [&]() {
        bool gas = false, brake = false, left = false, right = false, sprint = false;
        for (const auto& code : keys) {
            const auto& action = codes.at(code);
            if (action == "gas") gas = true;
            else if (action == "brake") brake = true;
            else if (action == "left") left = true;
            else if (action == "right") right = true;
            else if (action == "sprint") sprint = true;
        }
        return std::tuple<bool, bool, bool, bool, bool>{gas, brake, left, right, sprint};
    };

    auto apply_event = [&](const DeviceEvent& ev) {
        if (ev.type == "key_down") {
            if (codes.find(ev.code) == codes.end()) {
                throw std::runtime_error("Unsupported key code in device event: " + ev.code);
            }
            keys.insert(ev.code);
        } else if (ev.type == "key_up") {
            if (codes.find(ev.code) == codes.end()) {
                throw std::runtime_error("Unsupported key code in device event: " + ev.code);
            }
            keys.erase(ev.code);
        } else if (ev.type == "gamepad") {
            const double dead = params.gamepad_controls.dead_zone;
            const double threshold = params.gamepad_controls.trigger_threshold;
            pad_steering = signum(ev.axis) * clamp((std::abs(ev.axis) - dead) / (1.0 - dead), 0.0, 1.0);
            pad_brake = ev.brake_trigger > threshold ? clamp(ev.brake_trigger, 0.0, 1.0) : 0.0;
            pad_gas = ev.gas_trigger > threshold ? clamp(ev.gas_trigger, 0.0, 1.0) : 0.0;
            pad_sprint = ev.sprint;
        } else {
            throw std::runtime_error("Unsupported device event type: " + ev.type);
        }

        auto [gas_a, brake_a, left_a, right_a, sprint_a] = current_actions();
        (void)gas_a;
        (void)sprint_a;
        const double axis = static_cast<double>(right_a ? 1 : 0) - static_cast<double>(left_a ? 1 : 0);
        if (axis != keyboard_axis) {
            keyboard_axis = axis;
            steer_since = ev.t_ms;
        }

        const double brake_pressure = brake_a ? 1.0 : pad_brake;
        const bool now_braking = brake_pressure > 0.0;
        if (now_braking && !braking) {
            ++brake_press;
        }
        braking = now_braking;
    };

    std::vector<DriveInput> inputs;
    inputs.reserve(static_cast<std::size_t>(log.total_ticks));

    for (int tick = 0; tick < log.total_ticks; ++tick) {
        const double t_ms = static_cast<double>(tick) * step_ms;
        while (event_idx < events.size() && events[event_idx].t_ms <= t_ms + 1e-9) {
            apply_event(events[event_idx]);
            ++event_idx;
        }
        auto [gas_a, brake_a, left_a, right_a, sprint_a] = current_actions();
        (void)left_a;
        (void)right_a;
        const bool sprint = sprint_a || pad_sprint;
        const bool digital_brake = brake_a;
        const double brake_pressure = digital_brake ? 1.0 : pad_brake;
        const double gas_pressure = (gas_a || (sprint && brake_pressure == 0.0)) ? 1.0 : pad_gas;
        const double kb_steer = ramp_keyboard_steering(params, keyboard_axis, std::max(0.0, t_ms - steer_since));
        const double steering = clamp(pad_steering + kb_steer, -1.0, 1.0);

        DriveInput in;
        in.tick = tick;
        in.t_ms = t_ms;
        in.gas = gas_pressure > 0.0;
        in.gas_pressure = gas_pressure;
        in.brake = brake_pressure > 0.0;
        in.brake_pressure = brake_pressure;
        in.digital_brake = digital_brake;
        in.steering = steering;
        in.has_steering = true;
        in.left = steering < 0.0;
        in.right = steering > 0.0;
        in.sprint = sprint;
        in.brake_press = brake_press;
        inputs.push_back(in);
    }

    return inputs;
}

} // namespace forzero
