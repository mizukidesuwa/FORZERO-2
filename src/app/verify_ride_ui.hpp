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
    bool stick_seen_ = false, released_ = false;
    int paused_tick_ = 0;
    double race_ms_ = 0;
    int race_frame_ = 0;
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
    static void stick(Uint32 type, float x, float y) {
        SDL_Event e{};
        e.type = type;
        e.tfinger.fingerID = 32;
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
    static void click(const RideNavigation& nav, UiAction a, bool touch, int w, int h) {
        for (const auto& b : nav.buttons) {
            if (b.action != a)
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
    bool passed = false;
    void advance(const RideNavigation& nav, const InputActions& input, bool maps, bool garage, bool routes,
                 bool paused, int ticks, const TimeTrialSession& trial, CameraView camera, int w, int h,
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
            key(SDL_SCANCODE_RETURN);
            break;
        case 16:
            check(!nav.root && !routes && trial.phase() == TrialPhase::Countdown, "countdown");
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
                break;
            default:
                if (frame_ - race_frame_ > 7 && !nav.root && trial.phase() == TrialPhase::Racing &&
                    trial.elapsed_ms() > race_ms_)
                    key(SDL_SCANCODE_ESCAPE);
                else if (frame_ - race_frame_ > 7 && nav.root && trial.phase() == TrialPhase::Racing)
                    click(nav, UiAction::Leave, false, w, h);
                else if (trial.phase() == TrialPhase::FreeRide && !nav.root) {
                    if (!stick_seen_) {
                        stick(SDL_EVENT_FINGER_DOWN, .2f, .82f);
                        stick(SDL_EVENT_FINGER_MOTION, .2f + 22.f / w, .82f + 18.f / h);
                        save("09-braking");
                        stick_seen_ = true;
                    } else if (!released_) {
                        check(input.touching_stick() && std::abs(input.touch_steering() - .5) < 1e-4 &&
                                  std::abs(input.touch_pedal() + .5) < 1e-4,
                              "diagonal brake through SDL");
                        stick(SDL_EVENT_FINGER_UP, .2f, .82f);
                        released_ = true;
                    } else {
                        check(!input.touching_stick() && input.touch_pedal() == 0 && input.touch_steering() == 0,
                              "stick release");
                        passed = true;
                    }
                }
            }
        }
    }
};
} // namespace forzero
