#pragma once

#include "sim/input.hpp"
#include "sim/params.hpp"
#include "platform/touch_drive.hpp"

#include <SDL3/SDL.h>

#include <deque>
#include <set>

namespace forzero {

class InputActions {
public:
    explicit InputActions(SDL_JoystickID preferred=0);
    bool has_gamepad() const { return gamepad_!=nullptr; }
    // Physical controls suppressed by the existing resume latch. The UI
    // observes this snapshot without polling SDL or feeding input back.
    struct HeldPad {
        bool stick=false,rt=false,lt=false,south=false;
        bool any() const { return stick || rt || lt || south; }
    };
    HeldPad waiting_for_release() const { return held_; }
    void disconnect();
    ~InputActions();

    void handle_event(const SDL_Event& ev, double now_ms, int window_w, int window_h, const SimParams& params);
    void release_all();
    void check_pad_neutral(const SimParams& params);
    void configure_touch(bool joystick, bool swapped);
    void resize_controls(RideSizes sizes) { release_all(); sizes_=sizes; }
    RideSizes sizes() const { return sizes_; }
    bool joystick() const { return joystick_; }
    bool swapped() const { return swapped_; }
    TouchState touch() const { return touch_.state(); }
    DriveInput sample(double now_ms, int tick, const SimParams& params);

private:
    std::set<SDL_Scancode> keys_;
    SDL_Gamepad* gamepad_ = nullptr;

    double pad_steer_ = 0.0;
    double pad_gas_ = 0.0;
    double pad_brake_ = 0.0;
    bool pad_sprint_ = false;

    bool touch_active_ = false;
    TouchDrive touch_;
    RideSizes sizes_;
    bool joystick_ = false, swapped_ = false;
    bool wait_for_pad_neutral_ = false;
    HeldPad held_;
    float touch_origin_x_ = 0.0f;
    float touch_origin_y_ = 0.0f;
    double touch_steer_ = 0.0;
    double touch_gas_ = 0.0;
    double touch_brake_ = 0.0;

    double keyboard_axis_ = 0.0;
    double steer_since_ms_ = 0.0;
    int brake_press_ = 0;
    bool braking_ = false;

    struct Snapshot {
        DriveInput input;
        TouchState touch;
        double keyboard_axis = 0, steer_since_ms = 0;
    };
    Snapshot applied_;
    std::deque<Snapshot> changes_;
    void queue(double now_ms);
    void poll_gamepad(const SimParams& params);
};

} // namespace forzero
