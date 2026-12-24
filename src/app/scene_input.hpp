#pragma once
#include "app/scene_studio.hpp"
#include <SDL3/SDL.h>

namespace forzero {

inline std::optional<SceneTool> scene_key(SDL_Scancode sc,bool control) {
    using T=SceneTool;
    if(control && sc==SDL_SCANCODE_O) return T::Files;
    switch(sc) {
    case SDL_SCANCODE_ESCAPE: return T::Back;
    case SDL_SCANCODE_F12: case SDL_SCANCODE_RETURN: return T::Play;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_A: return T::Left;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_D: return control?T::Duplicate:T::Right;
    case SDL_SCANCODE_UP: case SDL_SCANCODE_W: return T::Forward;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_S: return T::Backward;
    case SDL_SCANCODE_Q: return T::TurnLeft;
    case SDL_SCANCODE_E: return T::TurnRight;
    case SDL_SCANCODE_TAB: return T::Next;
    case SDL_SCANCODE_R: return T::Orbit;
    case SDL_SCANCODE_H: return T::Toggle;
    case SDL_SCANCODE_SPACE: return T::Solid;
    case SDL_SCANCODE_DELETE: case SDL_SCANCODE_BACKSPACE: return T::Remove;
    case SDL_SCANCODE_EQUALS: return T::Larger;
    case SDL_SCANCODE_MINUS: return T::Smaller;
    default: break;
    }
    if(sc>=SDL_SCANCODE_1 && sc<=SDL_SCANCODE_6) return T(int(T::Add)+sc-SDL_SCANCODE_1);
    if(control && sc==SDL_SCANCODE_Z) return T::Undo;
    if(control && sc==SDL_SCANCODE_Y) return T::Redo;
    if(control && sc==SDL_SCANCODE_C) return T::Share;
    if(control && sc==SDL_SCANCODE_V) return T::Paste;
    return {};
}
} // namespace forzero
