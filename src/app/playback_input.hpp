#pragma once
#include "app/journey.hpp"
#include "app/ride_navigation.hpp"
namespace forzero {
inline bool playback_pointer(Journey& j,const RideNavigation& nav,const SDL_Event& e,int w,int h) {
    const bool touch=e.type==SDL_EVENT_FINGER_DOWN || e.type==SDL_EVENT_FINGER_MOTION || e.type==SDL_EVENT_FINGER_UP;
    const bool motion=e.type==SDL_EVENT_MOUSE_MOTION;
    const bool down=e.type==SDL_EVENT_FINGER_DOWN || e.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
    const bool up=e.type==SDL_EVENT_FINGER_UP || e.type==SDL_EVENT_MOUSE_BUTTON_UP;
    if (e.type==SDL_EVENT_WINDOW_FOCUS_LOST || e.type==SDL_EVENT_FINGER_CANCELED) j.seeking=false;
    if (touch && e.tfinger.touchID==SDL_MOUSE_TOUCHID) return false;
    if (!touch && (down || up) && (e.button.which==SDL_TOUCH_MOUSEID || e.button.button!=SDL_BUTTON_LEFT)) return false;
    if (motion && e.motion.which==SDL_TOUCH_MOUSEID) return false;
    if ((!touch && !motion && !down && !up) || w<=0 || h<=0) return false;
    const auto id=touch ? int64_t(e.tfinger.fingerID) : -1;
    if (j.seeking ? id!=j.seek_id : !down) return false;
    float x=touch?e.tfinger.x:(motion?e.motion.x:e.button.x)/w;
    float y=touch?e.tfinger.y:(motion?e.motion.y:e.button.y)/h;
    for (const auto& button : nav.buttons) {
        if (button.action==UiAction::PlaybackSeek && (j.seeking || button.contains(x,y))) {
            j.playback.seek(std::clamp(double((x-button.x)/button.w),0.,1.));
            j.seeking=!up;
            j.seek_id=id;
            return true;
        }
    }
    if (up) j.seeking=false;
    return false;
}
inline std::optional<PlaybackCommand> playback_key(SDL_Scancode key,int pad) {
    using P=PlaybackCommand;
    if (pad==SDL_GAMEPAD_BUTTON_NORTH) return P::Camera;
    if (pad==SDL_GAMEPAD_BUTTON_WEST) return P::Switch;
    if (pad==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) return P::Rate;
    if (pad==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) return P::Map;
    if (pad==SDL_GAMEPAD_BUTTON_SOUTH) return P::Toggle;
    switch(key) {
    case SDL_SCANCODE_F2: case SDL_SCANCODE_ESCAPE: return P::Exit;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_SPACE: return P::Toggle;
    case SDL_SCANCODE_LEFT: return P::Previous;
    case SDL_SCANCODE_RIGHT: return P::Next;
    case SDL_SCANCODE_TAB: return P::Switch;
    case SDL_SCANCODE_V: return P::Camera;
    case SDL_SCANCODE_M: return P::Map;
    case SDL_SCANCODE_UP: case SDL_SCANCODE_RIGHTBRACKET: return P::Rate;
    default: return {};
    }
}
}
