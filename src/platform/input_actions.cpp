#include "platform/input_actions.hpp"

#include "core/math.hpp"
#include "sim/control_state.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

InputActions::InputActions() {
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        if (count > 0) {
            gamepad_ = SDL_OpenGamepad(ids[0]);
        }
        SDL_free(ids);
    }
}

InputActions::~InputActions() {
    if (gamepad_) {
        SDL_CloseGamepad(gamepad_);
        gamepad_ = nullptr;
    }
}

void InputActions::release_all() {
    keys_.clear();
    steering_finger_.reset();
    skill_finger_.reset();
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

void InputActions::update_keyboard_axis_and_brake(double now_ms) {
    const bool left = keys_.count(SDL_SCANCODE_A) || keys_.count(SDL_SCANCODE_LEFT);
    const bool right = keys_.count(SDL_SCANCODE_D) || keys_.count(SDL_SCANCODE_RIGHT);
    const double axis = static_cast<double>(right ? 1 : 0) - static_cast<double>(left ? 1 : 0);
    if (axis != keyboard_axis_) {
        keyboard_axis_ = axis;
        steer_since_ms_ = now_ms;
    }
    const bool key_brake = keys_.count(SDL_SCANCODE_S) || keys_.count(SDL_SCANCODE_DOWN);
    const double brake_pressure = key_brake ? 1.0 : std::max(pad_brake_, touch_brake_);
    const bool now_braking = brake_pressure > 0.0;
    if (now_braking && !braking_) ++brake_press_;
    braking_ = now_braking;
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
    switch (ev.type) {
        case SDL_EVENT_KEY_DOWN:
            if (!ev.key.repeat) {
                keys_.insert(ev.key.scancode);
                update_keyboard_axis_and_brake(now_ms);
            }
            break;
        case SDL_EVENT_KEY_UP:
            keys_.erase(ev.key.scancode);
            update_keyboard_axis_and_brake(now_ms);
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (!gamepad_) {
                gamepad_ = SDL_OpenGamepad(ev.gdevice.which);
                check_pad_neutral(params);
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (gamepad_ && SDL_GetGamepadID(gamepad_) == ev.gdevice.which) {
                SDL_CloseGamepad(gamepad_);
                gamepad_ = nullptr;
                pad_steer_ = pad_gas_ = pad_brake_ = 0.0;
                pad_sprint_ = false;
            }
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            poll_gamepad(params);
            update_keyboard_axis_and_brake(now_ms);
            break;
        case SDL_EVENT_FINGER_DOWN:
            if(ev.tfinger.x < .5f && !steering_finger_) {
                steering_finger_=ev.tfinger.fingerID;
                touch_origin_x_=ev.tfinger.x;
                touch_origin_y_=ev.tfinger.y;
            } else if (ev.tfinger.x>=.5f && ev.tfinger.y>=.65f && !skill_finger_) {
                skill_finger_=ev.tfinger.fingerID;
            }
            break;
        case SDL_EVENT_FINGER_MOTION:
            if(steering_finger_==ev.tfinger.fingerID) {
                // FORZERO-6 drive-input.js stickAxis at the default 100% stick scale.
                const auto& stick=params.touch_stick;
                auto axis=[&](double delta,double travel){
                    double distance=std::abs(delta);
                    if(distance<=stick.dead_zone) return 0.0;
                    return signum(delta)*clamp((distance-stick.dead_zone)/(travel-stick.dead_zone),0.,1.);
                };
                touch_steer_=axis((ev.tfinger.x-touch_origin_x_)*window_w,stick.horizontal);
                const double pedal=axis((touch_origin_y_-ev.tfinger.y)*window_h,stick.vertical);
                touch_gas_=std::max(0.,pedal);
                touch_brake_=std::max(0.,-pedal);
                update_keyboard_axis_and_brake(now_ms);
            }
            break;
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            if(steering_finger_==ev.tfinger.fingerID) {
                steering_finger_.reset();
                touch_steer_=touch_gas_=touch_brake_=0;
                update_keyboard_axis_and_brake(now_ms);
            }
            if(skill_finger_==ev.tfinger.fingerID) skill_finger_.reset();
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
                update_keyboard_axis_and_brake(now_ms);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (ev.button.button == SDL_BUTTON_LEFT && touch_active_) {
                touch_active_ = false;
                touch_steer_ = touch_gas_ = touch_brake_ = 0.0;
                update_keyboard_axis_and_brake(now_ms);
            }
            break;
        default:
            break;
    }
}

DriveInput InputActions::sample(double now_ms, int tick, const SimParams& params) const {
    const bool key_gas = keys_.count(SDL_SCANCODE_W) || keys_.count(SDL_SCANCODE_UP);
    const bool key_brake = keys_.count(SDL_SCANCODE_S) || keys_.count(SDL_SCANCODE_DOWN);
    const bool key_sprint = keys_.count(SDL_SCANCODE_LSHIFT) || keys_.count(SDL_SCANCODE_RSHIFT);

    const bool sprint = key_sprint || pad_sprint_ || skill_finger_.has_value();
    const bool digital_brake = key_brake;
    const double brake_pressure = digital_brake ? 1.0 : std::max(pad_brake_, touch_brake_);
    const double gas_pressure = (key_gas || (sprint && brake_pressure == 0.0)) ? 1.0 : std::max(pad_gas_, touch_gas_);
    const double kb_steer = ramp_keyboard_steering(params, keyboard_axis_, std::max(0.0, now_ms - steer_since_ms_));
    const double steering = clamp(pad_steer_ + touch_steer_ + kb_steer, -1.0, 1.0);

    DriveInput in;
    in.tick = tick;
    in.t_ms = now_ms;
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
    in.brake_press = brake_press_;
    return in;
}

} // namespace forzero
