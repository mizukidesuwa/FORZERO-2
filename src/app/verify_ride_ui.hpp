#pragma once

#include "app/ride_navigation.hpp"
#include "platform/input_actions.hpp"
#include "render/camera.hpp"
#include <filesystem>
#include <stdexcept>

namespace forzero {

// Feeds SDL events through the normal application loop; never edits gameplay state.
class RideUiCheck {
    int frame_ = 0;
    int touch_step_ = 0;
    int audio_step_ = 0;
    int hold_until_tick_ = 0;
    double touch_speed_ = 0;
    int paused_tick_ = 0;
    double race_ms_ = 0;
    int race_frame_ = 0;
    bool captured_approach_ = false, crossed_start_ = false;
protected:
    static void push(SDL_Event e) {
        if (!SDL_PushEvent(&e))
            throw std::runtime_error(SDL_GetError());
    }
    static void key(SDL_Scancode sc, bool held = false) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = sc;
        push(e);
        if (!held) {
            e.type = SDL_EVENT_KEY_UP;
            push(e);
        }
    }
    static void stick(Uint32 type, float x, float y, SDL_FingerID id = 32) {
        SDL_Event e{};
        e.type = type;
        e.tfinger.fingerID = id;
        e.tfinger.touchID = 1;
        e.tfinger.x = x;
        e.tfinger.y = y;
        push(e);
    }
    static void pad(SDL_GamepadButton b) {
        SDL_Event e{};
        e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        e.gbutton.button = b;
        push(e);
        e.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
        push(e);
    }
    static void click(const RideNavigation& nav, UiAction a, bool touch, int w, int h, int index = -1) {
        for (const auto& b : nav.buttons) {
            if (b.action != a || (index >= 0 && b.index != index))
                continue;
            SDL_Event e{};
            if (touch) {
                e.type = SDL_EVENT_FINGER_DOWN;
                e.tfinger.fingerID = 42;
                e.tfinger.touchID = 1;
                e.tfinger.x = b.x + b.w / 2;
                e.tfinger.y = b.y + b.h / 2;
                push(e);
                e.type = SDL_EVENT_FINGER_UP;
                push(e);
            } else {
                e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                e.button.button = SDL_BUTTON_LEFT;
                e.button.x = (b.x + b.w / 2) * w;
                e.button.y = (b.y + b.h / 2) * h;
                push(e);
                e.type = SDL_EVENT_MOUSE_BUTTON_UP;
                push(e);
            }
            return;
        }
        throw std::runtime_error("Expected UI button not found");
    }

public:
    static void verify_contacts(InputActions& input, const SimParams& params) {
        input.configure_touch(true, false);
        auto finger = [&](Uint32 type, SDL_FingerID id, int x, int y) {
            SDL_Event e{};
            e.type = type;
            e.tfinger.fingerID = id;
            e.tfinger.x = x / 1024.f;
            e.tfinger.y = y / 1024.f;
            input.handle_event(e, 0, 1024, 1024, params);
        };
        auto expect = [&](double steer, double throttle, bool sprint) {
            const auto in = input.sample(0, 0, params);
            if (std::abs(in.steering - steer) > 1e-10 ||
                std::abs(in.gas_pressure.value_or(-1.) - throttle) > 1e-10 || in.sprint != sprint ||
                in.brake_pressure.value_or(-1.) != 0.)
                throw std::runtime_error("Touch axes / finger ownership divergence");
        };
        finger(SDL_EVENT_FINGER_DOWN, 1, 150, 800);
        finger(SDL_EVENT_FINGER_MOTION, 1, 158, 792);
        expect(0, 0, false);
        finger(SDL_EVENT_FINGER_MOTION, 1, 172, 782);
        expect(.5, .5, false);
        finger(SDL_EVENT_FINGER_DOWN, 2, 900, 800);
        expect(.5, 1, true);
        finger(SDL_EVENT_FINGER_CANCELED, 2, 900, 800);
        expect(.5, .5, false);
        finger(SDL_EVENT_FINGER_DOWN, 2, 900, 800);
        finger(SDL_EVENT_FINGER_CANCELED, 1, 172, 782);
        expect(0, 1, true);
        finger(SDL_EVENT_FINGER_UP, 2, 900, 800);
        expect(0, 0, false);
    }
    std::string capture;
    std::string expected_route;
    bool passed = false;
    void advance(const RideNavigation& nav, const InputActions& input, bool maps, bool garage, bool routes,
                 bool paused, int ticks, const TimeTrialSession& trial, const Rider& rider, CameraView camera, int w, int h,
                 const std::string& dir, double elapsed_ms) {
        if (elapsed_ms > 30000)
            throw std::runtime_error("Ride UI test timeout");
        capture.clear();
        auto check = [&](bool ok, const char* label) {
            if (!ok)
                throw std::runtime_error("Ride UI frame " + std::to_string(frame_) + ": " + label);
        };
        auto save = [&](const char* label) {
            if (!dir.empty())
                capture = (std::filesystem::path(dir) / (std::string(label) + ".bmp")).string();
        };
        switch (frame_++) {
        case 0:
            save("01-ride");
            break;
        case 1:
            key(SDL_SCANCODE_P);
            break;
        case 2:
            check(paused, "manual pause");
            paused_tick_ = ticks;
            click(nav, UiAction::Menu, false, w, h);
            break;
        case 3:
            check(nav.root && paused, "mouse open");
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 4:
            check(!nav.root && paused && ticks == paused_tick_, "pause restored");
            key(SDL_SCANCODE_P);
            break;
        case 5:
            key(SDL_SCANCODE_V);
            key(SDL_SCANCODE_M);
            save("02-maps");
            break;
        case 6:
            check(maps && camera == CameraView::First, "M map / V camera");
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 7:
            check(!maps && !nav.root, "direct map return");
            key(SDL_SCANCODE_V);
            key(SDL_SCANCODE_V);
            key(SDL_SCANCODE_V);
            pad(SDL_GAMEPAD_BUTTON_START);
            break;
        case 8:
            check(nav.root, "gamepad start");
            break;
        case 9:
            if (nav.reveal < 1) {
                --frame_;
                break;
            }
            save("03-menu");
            break;
        case 10:
            click(nav, UiAction::Garage, true, w, h);
            save("04-garage");
            break;
        case 11:
            check(garage && nav.root, "finger open garage");
            if (audio_step_ == 0) {
                click(nav, UiAction::Tab, true, w, h, 2);
                save("04a-sound");
                ++audio_step_;
                --frame_;
                break;
            }
            if (audio_step_ == 1) {
                click(nav, UiAction::Adjust, true, w, h, 4);
                click(nav, UiAction::Select, true, w, h, 3);
                save("04b-preview");
                ++audio_step_;
                --frame_;
                break;
            }
            pad(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 12:
            check(!garage && nav.root && ride_menu(HudState{}).at(nav.row).action == UiAction::Garage,
                  "drawer focus restoration");
            click(nav, UiAction::Options, false, w, h);
            save("05-settings");
            break;
        case 13:
            check(nav.settings, "settings opened");
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 14:
            check(!nav.settings && nav.root, "settings return");
            key(SDL_SCANCODE_HOME);
            pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            pad(SDL_GAMEPAD_BUTTON_SOUTH);
            save("06-routes");
            break;
        case 15:
            check(routes, "gamepad route list");
            if (!expected_route.empty()) pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            key(SDL_SCANCODE_RETURN);
            break;
        case 16:
            check(!nav.root && !routes && trial.phase() == TrialPhase::Countdown, "countdown");
            check(expected_route.empty() || trial.active_route().id == expected_route, "custom route selected");
            if (trial.active_route().starts_before_gate) check(trial.next_gate() == 0, "run-up before gate zero");
            key(SDL_SCANCODE_ESCAPE);
            paused_tick_ = ticks;
            break;
        case 17:
            check(nav.root && trial.phase() == TrialPhase::Countdown && ticks == paused_tick_, "countdown frozen");
            key(SDL_SCANCODE_ESCAPE);
            key(SDL_SCANCODE_W, true);
            break;
        default:
            if (!race_frame_) {
                if (trial.phase() != TrialPhase::Racing || trial.elapsed_ms() < 450)
                    break;
                race_frame_ = frame_;
                save("07-race");
                break;
            }
            switch (frame_ - race_frame_) {
            case 1:
                race_ms_ = trial.elapsed_ms();
                paused_tick_ = ticks;
                key(SDL_SCANCODE_ESCAPE);
                save("08-race-menu");
                break;
            case 6:
                check(nav.root && ticks == paused_tick_ && trial.elapsed_ms() == race_ms_, "race paused");
                key(SDL_SCANCODE_ESCAPE);
                break;
            case 7:
                check(!nav.root && trial.phase() == TrialPhase::Racing, "race retained");
                if (trial.active_route().starts_before_gate) key(SDL_SCANCODE_W, true);
                break;
            default:
                if (touch_step_ > 0 && nav.root) {
                    switch (touch_step_++) {
                    case 3:
                    case 8:
                        check(!input.touch().direction && !input.touch().sprint, "menu clears contacts");
                        click(nav, UiAction::Options, true, w, h);
                        break;
                    case 4:
                    case 9:
                        click(nav, UiAction::TouchSide, true, w, h);
                        if (touch_step_ == 10) click(nav, UiAction::TouchStyle, true, w, h);
                        break;
                    case 5:
                    case 10:
                        key(SDL_SCANCODE_ESCAPE);
                        key(SDL_SCANCODE_ESCAPE);
                        break;
                    default: check(false, "unexpected touch menu step");
                    }
                } else if (frame_ - race_frame_ > 7 && !nav.root && trial.phase() == TrialPhase::Racing &&
                    trial.elapsed_ms() > race_ms_) {
                    if (trial.active_route().starts_before_gate && !crossed_start_) {
                        const auto& gate = trial.active_route().gates.front();
                        const auto dx = gate.pos.x - rider.position.x, dz = gate.pos.z - rider.position.z;
                        const auto remaining = dx * gate.forward.x + dz * gate.forward.z;
                        if (trial.next_gate() == 0) {
                            check(remaining >= -1e-6 && trial.elapsed_ms() < 5000, "start line reached on approach");
                            if (!captured_approach_ && remaining < .5) {
                                save("07a-approach");
                                captured_approach_ = true;
                            }
                        } else {
                            check(captured_approach_ && remaining <= 0 && trial.next_gate() == 1, "first gate counted once");
                            save("07b-crossed");
                            crossed_start_ = true;
                        }
                        break;
                    }
                    key(SDL_SCANCODE_ESCAPE);
                } else if (frame_ - race_frame_ > 7 && nav.root && trial.phase() == TrialPhase::Racing)
                    click(nav, UiAction::Leave, false, w, h);
                else if (trial.phase() == TrialPhase::FreeRide && !nav.root) {
                    if (ticks < hold_until_tick_) break;
                    const float u = hud_scale(w, h);
                    const TouchLayout layout(w / u, h / u, input.swapped(), input.joystick());
                    const auto state = input.touch();
                    auto press = [&](Uint32 type, TouchRect b, SDL_FingerID id) {
                        stick(type, b.cx() * u / w, b.cy() * u / h, id);
                    };
                    switch (touch_step_++) {
                    case 0:
                        check(!input.joystick() && !input.swapped(), "default touch layout");
                        touch_speed_ = rider.speed;
                        hold_until_tick_ = ticks + 24;
                        press(SDL_EVENT_FINGER_DOWN, layout.right, 32);
                        press(SDL_EVENT_FINGER_DOWN, layout.gas, 33);
                        save("09-turn");
                        break;
                    case 1:
                        check(state.direction == 1 && state.gas && !state.brake, "accelerate and steer");
                        click(nav, UiAction::Bell, true, w, h);
                        check(rider.speed > touch_speed_ && rider.steering > 0, "touch throttle and turn reached rider");
                        touch_speed_ = rider.speed;
                        hold_until_tick_ = ticks + 18;
                        stick(SDL_EVENT_FINGER_MOTION, (layout.right.x + .15f * layout.right.w) * u / w,
                              layout.right.cy() * u / h, 32);
                        press(SDL_EVENT_FINGER_MOTION, layout.brake, 33);
                        save("10-brake");
                        break;
                    case 2:
                        check(std::abs(state.direction - .5) < 1e-4 && !state.gas && state.brake, "brake mid-turn");
                        check(rider.speed < touch_speed_ && rider.brake > 0 && rider.steering > 0,
                              "touch brake and partial turn reached rider");
                        press(SDL_EVENT_FINGER_UP, layout.brake, 33);
                        press(SDL_EVENT_FINGER_CANCELED, layout.right, 32);
                        click(nav, UiAction::Menu, true, w, h);
                        break;
                    case 6:
                        check(input.swapped(), "handedness option");
                        hold_until_tick_ = ticks + 24;
                        press(SDL_EVENT_FINGER_DOWN, layout.left, 32);
                        press(SDL_EVENT_FINGER_DOWN, layout.skill, 33);
                        save("11-swapped");
                        break;
                    case 7:
                        check(state.sprint && state.direction == -1, "mirrored sprint and turn");
                        check(rider.steering < 0, "mirrored turn reached rider");
                        click(nav, UiAction::Menu, true, w, h);
                        break;
                    case 11:
                        check(input.joystick() && !input.swapped(), "joystick option");
                        stick(SDL_EVENT_FINGER_DOWN, .2f, .82f);
                        stick(SDL_EVENT_FINGER_MOTION, .2f + 22.f / w, .82f + 18.f / h);
                        save("12-stick");
                        break;
                    case 12:
                        check(state.stick && std::abs(state.direction - .5) < 1e-4 &&
                                  std::abs(state.pedal + .5) < 1e-4, "diagonal brake through SDL");
                        stick(SDL_EVENT_FINGER_UP, .2f, .82f);
                        break;
                    case 13:
                        check(!state.stick && !state.pedal && !state.direction, "stick release");
                        passed = true;
                        break;
                    default: check(false, "unexpected touch step");
                    }
                }
            }
        }
    }
};
} // namespace forzero
