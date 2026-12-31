#pragma once

#include "app/ride_bindings.hpp"
#include "app/verify_ride_ui.hpp"
#include "race/practice_session.hpp"
#include "sim/rider.hpp"
#include <iostream>

namespace forzero {

// Exercise SDL's live controller translation, including merging input and the
// neutral latch. No injected steering or bypass of the fixed-step input path.
class ControllerCheck : public RideUiCheck {
    SDL_JoystickID id=0;
    SDL_Joystick* pad_device=nullptr;
    int step=0,started=0,held_shot=-1;
    int controls_page=0;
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
    // A fixture uses id 0 for pushed events or its own SDL virtual pad.
    // Always pass removals so InputActions can release a detached pad.
    bool external_pad(const SDL_Event& e) const {
        switch(e.type) {
        case SDL_EVENT_GAMEPAD_ADDED: return e.gdevice.which!=id;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP:
            return e.gbutton.which && e.gbutton.which!=id;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: return e.gaxis.which && e.gaxis.which!=id;
        default: return false;
        }
    }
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

    void advance(const RideNavigation& nav,const InputActions& actions,const RideBindings& bindings,
                 const PracticeSession& practice,const SectionEditor& trim,const Rider& rider,
                 int ticks,bool paused,bool routes,bool first,const std::string& dir,double elapsed) {
        capture.clear();
        if(elapsed>45000) throw std::runtime_error("Controller check stalled at "+std::to_string(step));
        auto save=[&](const char* name) {
            if(!dir.empty()) capture=(std::filesystem::path(dir)/name).string();
        };
        auto nav_tap=[&](UiAction action,int wanted=-1) {
            const UiButton* from=nullptr,*to=nullptr;
            const int cur=nav.nested()?nav.section_row:nav.settings?nav.settings_row:nav.row;
            for(const auto& b:nav.buttons) {
                if(b.index==cur) from=&b;
                if(b.action==action && (wanted<0 || b.index==wanted)) to=&b;
            }
            if(!to) return false;
            if(cur==to->index) { tap(SDL_GAMEPAD_BUTTON_SOUTH); return true; }
            if(!nav.settings && !nav.nested() && from) {
                const float dx=(to->x+to->w*.5f)-(from->x+from->w*.5f);
                const float dy=(to->y+to->h*.5f)-(from->y+from->h*.5f);
                if(std::abs(dx)>std::abs(dy)) tap(dx>0?SDL_GAMEPAD_BUTTON_DPAD_RIGHT:SDL_GAMEPAD_BUTTON_DPAD_LEFT);
                else tap(dy>0?SDL_GAMEPAD_BUTTON_DPAD_DOWN:SDL_GAMEPAD_BUTTON_DPAD_UP);
                return false;
            }
            tap(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            return false;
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
            if(nav.root || ticks-started<75) return;
            if (!actions.waiting_for_release().rt || actions.waiting_for_release().stick)
                throw std::runtime_error("Held RT not reported after menu");
            if (held_shot!=step) {held_shot=step;save("03a-release-rt.bmp");return;}
            release();
            break;
        case 9:
            if(actions.waiting_for_release().any()) return;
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
            axis(SDL_GAMEPAD_AXIS_LEFTX,23000);
            tap(SDL_GAMEPAD_BUTTON_SOUTH);
            started=ticks;
            check_neutral=true;
            break;
        case 12:
            if(paused || ticks-started<75) return;
            if (!actions.waiting_for_release().lt || !actions.waiting_for_release().stick)
                throw std::runtime_error("Brake and stick not reported together");
            if (held_shot!=step) {held_shot=step;save("04a-release-lt-stick.bmp");return;}
            release();
            break;
        case 13:
            if(actions.waiting_for_release().any()) return;
            check_neutral=false;
            axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,SDL_JOYSTICK_AXIS_MAX);
            break;
        case 14:
            if(!last.gas) return;
            detach();
            break;
        case 15:
            if(actions.has_gamepad() || last.gas) return;
            if(actions.waiting_for_release().any()) throw std::runtime_error("Stale prompt after unplug");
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
            axis(SDL_GAMEPAD_AXIS_LEFTX,0);
            axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,SDL_JOYSTICK_AXIS_MAX);
            break;
        case 20:
            if(!practice.has_ride_segment()) return;
            axis(SDL_GAMEPAD_AXIS_LEFTX,SDL_JOYSTICK_AXIS_MAX);
            // The previous partial turn and its release can still be queued.
            // Only click once the simulation actually sees the new full turn.
            if (last.steering<.99 || !last.gas) {
                if (last.right && last.gas)
                    std::cout<<"[Pad] waiting for full turn, previous steering="<<last.steering<<" tick="<<ticks<<'\n';
                return;
            }
            std::cout<<"[Pad] stick click at steering="<<last.steering<<" tick="<<ticks<<'\n';
            button(SDL_GAMEPAD_BUTTON_LEFT_STICK,true);
            tap(SDL_GAMEPAD_BUTTON_RIGHT_STICK);
            started=ticks;
            break;
        case 21:
            if(trim.open || practice.phase()!=PracticePhase::Off)
                throw std::runtime_error("Stick click interrupted steering");
            if(ticks==started) return;
            if(last.steering<.99 || !last.gas) throw std::runtime_error("Stick click released steering or throttle");
            if(ticks<started+10) return;
            if(started>=0) {
                save("05-stick-turn.bmp");
                started=-1;
                return;
            }
            button(SDL_GAMEPAD_BUTTON_LEFT_STICK,false);
            release();
            tap(SDL_GAMEPAD_BUTTON_START);
            break;
        case 22:
            if(!nav.root || nav.reveal<1) return;
            tap(SDL_GAMEPAD_BUTTON_LEFT_STICK);
            tap(SDL_GAMEPAD_BUTTON_RIGHT_STICK);
            break;
        case 23:
            if(!nav.root || trim.open || practice.phase()!=PracticePhase::Off)
                throw std::runtime_error("Stick click interrupted pause menu");
            if(!nav_tap(UiAction::Options)) return;
            break;
        case 24:
            if(!controls_page) {
                if(!nav.settings || nav.nested() || !nav_tap(UiAction::Controls)) return;
                ++controls_page;
                return;
            }
            if(controls_page<5) {
                if(nav.section!=SettingsPage::Controls || nav.controls_tab!=controls_page%3) return;
                if(controls_page==1) save("04a-touch.bmp");
                if(controls_page==2) save("04b-keyboard.bmp");
                if(controls_page==3) save("04c-gamepad.bmp");
                tap(controls_page==4?SDL_GAMEPAD_BUTTON_EAST:SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
                ++controls_page;
                return;
            }
            if(!nav.settings || nav.nested()) return;
            if(!nav_tap(UiAction::Bindings)) return;
            break;
        case 25:
            if(nav.section!=SettingsPage::Bindings) return;
            if(!nav_tap(UiAction::Device)) return;
            break;
        case 26:
            if(!bindings.pad || nav.buttons.empty()) return;
            if(bindings.gamepad.size()<3 || bindings.gamepad[2].key!=RideBindings::kUnbound ||
               bindings.gamepad[1].key!=SDL_GAMEPAD_BUTTON_WEST)
                throw std::runtime_error("Unexpected default gamepad bindings");
            save("05-bindings-pad.bmp");
            if(!nav_tap(UiAction::Bind,3)) return;
            break;
        case 27:
            if(bindings.waiting!=2) return;
            tap(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
            break;
        case 28:
            if(bindings.waiting>=0) return;
            if(bindings.gamepad[2].key!=SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
                throw std::runtime_error("Failed to bind segment practice to LB");
            save("06-bindings-pad-lb.bmp");
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 29:
            if(nav.nested()) return;
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 30:
            if(nav.settings) return;
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 31:
            if(nav.root || trim.open) return;
            tap(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
            break;
        case 32:
            if(!trim.open) return;
            tap(SDL_GAMEPAD_BUTTON_RIGHT_STICK);
            break;
        case 33:
            if(!trim.open) throw std::runtime_error("Unbound R3 closed section selector");
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 34:
            if(trim.open) return;
            tap(SDL_GAMEPAD_BUTTON_START);
            break;
        case 35:
            if(!nav.root || nav.settings || nav.nested()) return;
            if(!nav_tap(UiAction::Options)) return;
            break;
        case 36:
            if(!nav.settings || nav.nested()) return;
            if(!nav_tap(UiAction::Bindings)) return;
            break;
        case 37:
            if(nav.section!=SettingsPage::Bindings || !bindings.pad) return;
            if(!nav_tap(UiAction::Bind,3)) return;
            break;
        case 38:
            if(bindings.waiting!=2) return;
            tap(SDL_GAMEPAD_BUTTON_BACK);
            break;
        case 39:
            if(bindings.waiting>=0) return;
            if(bindings.gamepad[2].key!=RideBindings::kUnbound)
                throw std::runtime_error("View button did not clear segment practice binding");
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 40:
            if(nav.nested()) return;
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 41:
            if(nav.settings) return;
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 42:
            if(nav.root) return;
            tap(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
            break;
        case 43:
            if(trim.open) throw std::runtime_error("Cleared LB binding still triggered segment practice");
            tap(SDL_GAMEPAD_BUTTON_START);
            break;
        case 44:
            if(!nav.root || nav.settings || nav.nested()) return;
            if(!nav_tap(UiAction::RideTools)) return;
            break;
        case 45:
            if(nav.section!=SettingsPage::RideTools) return;
            if(!nav_tap(UiAction::Section)) return;
            break;
        case 46:
            if(!trim.open) throw std::runtime_error("Pause menu segment practice failed via gamepad");
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 47:
            if(trim.open) return;
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 48:
            if(nav.nested()) return;
            tap(SDL_GAMEPAD_BUTTON_EAST);
            break;
        case 49:
            if(nav.root) return;
            key(SDL_SCANCODE_F3);
            break;
        case 50:
            if(!trim.open) throw std::runtime_error("Keyboard F3 failed to open segment practice");
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 51:
            if(trim.open) return;
            tap(SDL_GAMEPAD_BUTTON_WEST);
            break;
        case 52:
            if(trim.open || practice.is_section_drill())
                throw std::runtime_error("West button triggered segment practice instead of rewind");
            if(practice.phase()!=PracticePhase::LeadInReplay) return;
            save("07-rewind.bmp");
            break;
        case 53:
            std::cout<<"[PASS] SDL virtual controller ride, brake, menu, resume, unplug, reconnect, unbound L3/R3, custom LB, View clear, pause menu, F3 and west button rewind\n";
            passed=true;
            break;
        }
        ++step;
    }
};
} // namespace forzero
