#include "platform/input_actions.hpp"

#include "core/math.hpp"
#include "sim/control_state.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

InputActions::InputActions(SDL_JoystickID preferred) {
    if (preferred) {
        gamepad_=SDL_OpenGamepad(preferred);
        return;
    }
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        if (count > 0) {
            gamepad_ = SDL_OpenGamepad(ids[0]);
        }
        SDL_free(ids);
    }
}

InputActions::~InputActions() { disconnect(); }

void InputActions::disconnect() {
    if (gamepad_) {
        SDL_CloseGamepad(gamepad_);
        gamepad_ = nullptr;
    }
}

void InputActions::configure_touch(bool joystick, bool swapped) {
    release_all();
    joystick_ = joystick;
    swapped_ = swapped;
}

void InputActions::release_all() {
    keys_.clear();
    touch_ = {};
    applied_ = {};
    changes_.clear();
    wait_for_pad_neutral_ = true;
    pad_steer_ = 0.0;
    pad_gas_ = 0.0;
    pad_brake_ = 0.0;
    pad_sprint_ = false;
    touch_active_ = false;
    touch_steer_ = 0.0;
    touch_gas_ = 0.0;
    touch_brake_ = 0.0;
    keyboard_axis_ = 0.0;
    braking_ = false;
}

void InputActions::queue(double now_ms) {
    const bool left = keys_.count(SDL_SCANCODE_A) || keys_.count(SDL_SCANCODE_LEFT);
    const bool right = keys_.count(SDL_SCANCODE_D) || keys_.count(SDL_SCANCODE_RIGHT);
    const double axis = static_cast<double>(right ? 1 : 0) - static_cast<double>(left ? 1 : 0);
    if (axis != keyboard_axis_) {
        keyboard_axis_ = axis;
        steer_since_ms_ = now_ms;
    }
    const bool key_gas = keys_.count(SDL_SCANCODE_W) || keys_.count(SDL_SCANCODE_UP);
    const bool key_brake = keys_.count(SDL_SCANCODE_S) || keys_.count(SDL_SCANCODE_DOWN);
    const bool key_sprint = keys_.count(SDL_SCANCODE_LSHIFT) || keys_.count(SDL_SCANCODE_RSHIFT);
    const auto t = touch();
    DriveInput in;
    in.t_ms = now_ms;
    in.sprint = key_sprint || pad_sprint_ || t.sprint;
    in.digital_brake = key_brake || t.brake;
    in.brake_pressure = in.digital_brake ? 1. : std::max({pad_brake_, touch_brake_, -t.pedal});
    in.brake = *in.brake_pressure > 0;
    in.gas_pressure = key_gas || t.gas || (in.sprint && !in.brake) ? 1. :
                      std::max({pad_gas_, touch_gas_, t.pedal});
    in.gas = *in.gas_pressure > 0;
    in.steering = pad_steer_ + touch_steer_;
    if (in.brake && !braking_) ++brake_press_;
    braking_ = in.brake;
    in.brake_press = brake_press_;
    changes_.push_back({in, t, keyboard_axis_, steer_since_ms_});
}

void InputActions::check_pad_neutral(const SimParams& params) {
    if (wait_for_pad_neutral_ && gamepad_) poll_gamepad(params);
}

void InputActions::poll_gamepad(const SimParams& params) {
    if (!gamepad_) {
        pad_steer_ = pad_gas_ = pad_brake_ = 0.0;
        pad_sprint_ = false;
        return;
    }
    const double raw_x = static_cast<double>(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_LEFTX)) / 32767.0;
    const double raw_rt = static_cast<double>(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) / 32767.0;
    const double raw_lt = static_cast<double>(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) / 32767.0;
    const double dead = params.gamepad_controls.dead_zone;
    const double thresh = params.gamepad_controls.trigger_threshold;
    pad_steer_ = signum(raw_x) * clamp((std::abs(raw_x) - dead) / (1.0 - dead), 0.0, 1.0);
    pad_gas_ = raw_rt > thresh ? clamp(raw_rt, 0.0, 1.0) : 0.0;
    pad_brake_ = raw_lt > thresh ? clamp(raw_lt, 0.0, 1.0) : 0.0;
    pad_sprint_ = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_SOUTH);
    if(wait_for_pad_neutral_) {
        wait_for_pad_neutral_ = pad_steer_ || pad_gas_ || pad_brake_ || pad_sprint_;
        pad_steer_=pad_gas_=pad_brake_=0;
        pad_sprint_=false;
    }
}

void InputActions::handle_event(const SDL_Event& ev, double now_ms, int window_w, int window_h, const SimParams& params) {
    if (!changes_.empty()) now_ms = std::max(now_ms, changes_.back().input.t_ms);
    switch (ev.type) {
        case SDL_EVENT_KEY_DOWN:
            if (!ev.key.repeat) {
                keys_.insert(ev.key.scancode);
                queue(now_ms);
            }
            break;
        case SDL_EVENT_KEY_UP:
            keys_.erase(ev.key.scancode);
            queue(now_ms);
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (!gamepad_) {
                gamepad_ = SDL_OpenGamepad(ev.gdevice.which);
                check_pad_neutral(params);
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (gamepad_ && SDL_GetGamepadID(gamepad_) == ev.gdevice.which) {
                disconnect();
                pad_steer_ = pad_gas_ = pad_brake_ = 0.0;
                pad_sprint_ = false;
                queue(now_ms);
            }
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            poll_gamepad(params);
            queue(now_ms);
            break;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            if (touch_.event(ev.tfinger, now_ms, window_w, window_h, params, joystick_, swapped_,sizes_))
                queue(now_ms);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (ev.button.button == SDL_BUTTON_LEFT && ev.button.x < static_cast<float>(window_w) * 0.5f) {
                touch_active_ = true;
                touch_origin_x_ = ev.button.x;
                touch_origin_y_ = ev.button.y;
                touch_steer_ = touch_gas_ = touch_brake_ = 0.0;
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (touch_active_) {
                const double radius = std::max(48.0, static_cast<double>(std::min(window_w, window_h)) * 0.14);
                const double dx = (ev.motion.x - touch_origin_x_) / radius;
                const double dy = (touch_origin_y_ - ev.motion.y) / radius;
                const double dead = 0.08;
                touch_steer_ = signum(dx) * clamp((std::abs(dx) - dead) / (1.0 - dead), 0.0, 1.0);
                touch_gas_ = dy > dead ? clamp((dy - dead) / (1.0 - dead), 0.0, 1.0) : 0.0;
                touch_brake_ = dy < -dead ? clamp((-dy - dead) / (1.0 - dead), 0.0, 1.0) : 0.0;
                queue(now_ms);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (ev.button.button == SDL_BUTTON_LEFT && touch_active_) {
                touch_active_ = false;
                touch_steer_ = touch_gas_ = touch_brake_ = 0.0;
                queue(now_ms);
            }
            break;
        default:
            break;
    }
}

DriveInput InputActions::sample(double now_ms, int tick, const SimParams& params) {
    // Keep taps and reversals in order even when several arrive in one render frame.
    while (!changes_.empty() && changes_.front().input.t_ms <= now_ms + .0001) {
        applied_ = changes_.front();
        changes_.pop_front();
    }
    DriveInput in = applied_.input;
    in.tick = tick;
    in.t_ms = now_ms;
    if (!in.gas_pressure) in.gas_pressure = 0;
    if (!in.brake_pressure) in.brake_pressure = 0;
    if (!in.brake_press) in.brake_press = 0;
    const double kb = ramp_keyboard_steering(params, applied_.keyboard_axis,
                                             std::max(0., now_ms - applied_.steer_since_ms));
    in.steering = clamp(in.steering + applied_.touch.steering(now_ms) + kb, -1., 1.);
    in.left = in.steering < 0;
    in.right = in.steering > 0;
    return in;
}

} // namespace forzero
