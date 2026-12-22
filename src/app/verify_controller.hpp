#pragma once

#include "app/verify_ride_ui.hpp"
#include "sim/rider.hpp"
#include <iostream>

namespace forzero {

// Exercise SDL's live controller translation, including merging input and the
// neutral latch. No injected steering or bypass of the fixed-step input path.
class ControllerCheck : public RideUiCheck {
    SDL_JoystickID id=0;
    SDL_Joystick* pad_device=nullptr;
    int step=0,started=0;
    bool check_neutral=false;
    DriveInput last;
    void axis(SDL_GamepadAxis key,Sint16 value) {
        if(!SDL_SetJoystickVirtualAxis(pad_device,key,value)) throw std::runtime_error(SDL_GetError());
    }
    void button(SDL_GamepadButton key,bool pressed) {
        if(!SDL_SetJoystickVirtualButton(pad_device,key,pressed)) throw std::runtime_error(SDL_GetError());
    }
    void tap(SDL_GamepadButton key) {
        button(key,true);
        SDL_UpdateJoysticks();
        button(key,false);
        SDL_UpdateJoysticks();
    }
    void release() {
        axis(SDL_GAMEPAD_AXIS_LEFTX,0);
        axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER,SDL_JOYSTICK_AXIS_MIN);
        axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,SDL_JOYSTICK_AXIS_MIN);
    }

public:
    ~ControllerCheck() { detach(); }
    SDL_JoystickID attach() {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.name="FORZERO ride check";
        desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
        id=SDL_AttachVirtualJoystick(&desc);
        if(!id || !(pad_device=SDL_OpenJoystick(id))) throw std::runtime_error(SDL_GetError());
        release();
        SDL_UpdateJoysticks();
        return id;
    }
    void detach() {
        if(pad_device) SDL_CloseJoystick(pad_device);
        if(id) SDL_DetachVirtualJoystick(id);
        pad_device=nullptr;
        id=0;
    }
    void observe(const DriveInput& input) {
        last=input;
        if(check_neutral && (input.gas || input.brake || input.sprint || input.steering))
            throw std::runtime_error("Held controller input leaked through pause or disconnect");
    }

    void advance(const RideNavigation& nav,const InputActions& actions,const Rider& rider,
                 int ticks,bool paused,bool routes,bool first,const std::string& dir,double elapsed) {
        capture.clear();
        if(elapsed>30000) throw std::runtime_error("Controller check stalled at "+std::to_string(step));
        auto save=[&](const char* name) {
            if(!dir.empty()) capture=(std::filesystem::path(dir)/name).string();
        };
        switch(step) {
        case 0:
            if(!actions.has_gamepad()) throw std::runtime_error("SDL virtual controller not mapped");
            save("01-controller.bmp");
            break;
        case 1:
            axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,16384);
            axis(SDL_GAMEPAD_AXIS_LEFTX,-21000);
            break;
        case 2:
            if(first || !(last.gas && last.gas_pressure.value_or(1)<1 && last.left &&
                rider.speed>0 && rider.steering<0)) return;
            save("02-turn.bmp");
            button(SDL_GAMEPAD_BUTTON_SOUTH,true);
            break;
        case 3:
            if(!last.sprint) return;
            button(SDL_GAMEPAD_BUTTON_SOUTH,false);
            axis(SDL_GAMEPAD_AXIS_LEFTX,0);
            tap(SDL_GAMEPAD_BUTTON_START);
            break;
        case 4:
            if(!nav.root || nav.reveal<1) return;
            save("03-menu.bmp");
            tap(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            break;
        case 5:
            if(!nav.root || !nav.row) return;
            tap(SDL_GAMEPAD_BUTTON_SOUTH);
            break;
        case 6:
            if(!routes) return;
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 7:
            if(routes || !nav.root) return;
            tap(SDL_GAMEPAD_BUTTON_START);
            check_neutral=true;
            started=ticks;
            break;
        case 8:
            if(nav.root || ticks==started) return;
            release();
            break;
        case 9:
            check_neutral=false;
            axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER,SDL_JOYSTICK_AXIS_MAX);
            break;
        case 10:
            if(!last.brake || last.digital_brake || rider.brake<=0) return;
            save("04-braking.bmp");
            key(SDL_SCANCODE_P);
            break;
        case 11:
            if(!paused) return;
            tap(SDL_GAMEPAD_BUTTON_SOUTH);
            check_neutral=true;
            break;
        case 12:
            if(paused) return;
            release();
            break;
        case 13:
            check_neutral=false;
            axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,SDL_JOYSTICK_AXIS_MAX);
            break;
        case 14:
            if(!last.gas) return;
            detach();
            break;
        case 15:
            if(actions.has_gamepad() || last.gas) return;
            check_neutral=true;
            // Reconnect while a paused menu owns the input.
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 16:
            if(!nav.root) return;
            attach();
            break;
        case 17:
            if(!actions.has_gamepad()) return;
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 18:
            if(nav.root) return;
            check_neutral=false;
            axis(SDL_GAMEPAD_AXIS_LEFTX,24000);
            axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,SDL_JOYSTICK_AXIS_MAX);
            break;
        case 19:
            if(!(last.gas && last.right && rider.steering>0)) return;
            std::cout<<"[PASS] SDL virtual controller ride, brake, menu, resume, unplug and reconnect\n";
            passed=true;
            break;
        }
        ++step;
    }
};
} // namespace forzero
