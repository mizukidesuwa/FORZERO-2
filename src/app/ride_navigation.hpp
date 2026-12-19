#pragma once

#include "render/hud_overlay.hpp"
#include <SDL3/SDL.h>
#include <algorithm>

namespace forzero {

// Menu pause is independent of manual pause. A drawer can also be opened directly.
struct RideNavigation {
    bool root = false, settings = false;
    int row = 0, settings_row = 0, detail = 0;
    float reveal = 0;
    std::vector<UiButton> buttons;
    UiButton down{};
    SDL_FingerID finger = 0;
    bool touch_ui = false;

    int& focus() { return settings ? settings_row : row; }
    void close() {
        root = settings = false;
        row = settings_row = 0;
        reveal = 0;
        invalidate();
    }
    void invalidate() {
        buttons.clear();
        down = {};
    }
    void decorate(HudState& s) {
        s.menu_open = root;
        s.options_open = settings;
        s.focus = focus();
        s.detail = detail;
        s.reveal = reveal;
    }
    UiButton hit(float x, float y) const {
        for (auto it = buttons.rbegin(); it != buttons.rend(); ++it)
            if (it->contains(x, y))
                return *it;
        return {};
    }
    // Activation requires a matching release. A moving finger can cancel by sliding off.
    template <class Dispatch>
    bool pointer(const SDL_Event& e, int width, int height, bool drawer, Dispatch dispatch) {
        const bool touch = e.type == SDL_EVENT_FINGER_DOWN || e.type == SDL_EVENT_FINGER_UP ||
                           e.type == SDL_EVENT_FINGER_MOTION || e.type == SDL_EVENT_FINGER_CANCELED;
        const bool motion = e.type == SDL_EVENT_MOUSE_MOTION;
        if (!touch && !motion && e.type != SDL_EVENT_MOUSE_BUTTON_DOWN && e.type != SDL_EVENT_MOUSE_BUTTON_UP)
            return false;
        if (!touch && !motion && e.button.button != SDL_BUTTON_LEFT)
            return false;
        if (!touch && (motion ? e.motion.which : e.button.which) == SDL_TOUCH_MOUSEID)
            return true;
        if (touch && e.tfinger.touchID == SDL_MOUSE_TOUCHID)
            return true;
        const auto b = touch ? hit(e.tfinger.x, e.tfinger.y)
                             : hit((motion ? e.motion.x : e.button.x) / std::max(width, 1),
                                   (motion ? e.motion.y : e.button.y) / std::max(height, 1));
        if (touch)
            touch_ui = true;
        if (motion && root && !drawer && b.action != UiAction::None)
            focus() = b.index;
        if (motion || e.type == SDL_EVENT_FINGER_MOTION)
            return down.action != UiAction::None && (!touch || finger == e.tfinger.fingerID);
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_FINGER_DOWN) {
            if (down.action != UiAction::None)
                return b.action != UiAction::None;
            if (b.action == UiAction::None)
                return false;
            down = b;
            finger = touch ? e.tfinger.fingerID : 0;
            if (root && !drawer)
                focus() = b.index;
            return true;
        }
        if (down.action == UiAction::None || (touch && finger != e.tfinger.fingerID))
            return false;
        const auto prev = down;
        down = {};
        if (e.type != SDL_EVENT_FINGER_CANCELED && b.action == prev.action && b.index == prev.index)
            dispatch(b.action, b.index);
        return true;
    }
};
} // namespace forzero
