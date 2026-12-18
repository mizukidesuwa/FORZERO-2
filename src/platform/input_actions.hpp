#pragma once

#include "sim/input.hpp"
#include "sim/params.hpp"

#include <SDL3/SDL.h>

#include <set>

namespace forzero {

class InputActions {
public:
    InputActions();
    ~InputActions();

    void handle_event(const SDL_Event& ev, double now_ms, int window_w, int window_h, const SimParams& params);
    void release_all();
    DriveInput sample(double now_ms, int tick, const SimParams& params) const;

private:
    std::set<SDL_Scancode> keys_;
    SDL_Gamepad* gamepad_ = nullptr;

    double pad_steer_ = 0.0;
    double pad_gas_ = 0.0;
    double pad_brake_ = 0.0;
    bool pad_sprint_ = false;

    bool touch_active_ = false;
    float touch_origin_x_ = 0.0f;
    float touch_origin_y_ = 0.0f;
    double touch_steer_ = 0.0;
    double touch_gas_ = 0.0;
    double touch_brake_ = 0.0;

    double keyboard_axis_ = 0.0;
    double steer_since_ms_ = 0.0;
    int brake_press_ = 0;
    bool braking_ = false;

    void update_keyboard_axis_and_brake(double now_ms);
    void poll_gamepad(const SimParams& params);
};

} // namespace forzero
