#pragma once

#include "render/hud_overlay.hpp"
#include <SDL3/SDL.h>
#include <algorithm>

namespace forzero {

// Menu pause is independent of manual pause. A drawer can also be opened directly.
struct RideNavigation {
    bool root = false, settings = false;
    SettingsPage section=SettingsPage::Root;
    int section_row=0;
    bool nested() const { return section!=SettingsPage::Root; }
    void submenu(SettingsPage page) {
        section=page;
        section_row=0;
        invalidate();
    }
    // Follow the actual safe-area layout in the home and settings pages.
    bool move_in_grid(SDL_Scancode key,int n) {
        if (key!=SDL_SCANCODE_LEFT && key!=SDL_SCANCODE_RIGHT &&
            key!=SDL_SCANCODE_UP && key!=SDL_SCANCODE_DOWN) return false;
        int& current=focus();
        if(!settings && current==0 && key==SDL_SCANCODE_DOWN) {current=1;return true;}
        const UiButton* from=nullptr;
        for(const auto& b:buttons) if(b.index==current) from=&b;
        if(!from) return false;
        float best=10;
        const int original=current;
        for(const auto& b:buttons) {
            if(b.index==original || b.index>=n) continue;
            float dx=b.x+b.w*.5f-from->x-from->w*.5f,dy=b.y+b.h*.5f-from->y-from->h*.5f;
            bool horizontal=key==SDL_SCANCODE_LEFT || key==SDL_SCANCODE_RIGHT;
            if(horizontal && (b.y>=from->y+from->h || from->y>=b.y+b.h)) continue;
            float ahead=horizontal?dx:dy;
            if(key==SDL_SCANCODE_UP || key==SDL_SCANCODE_LEFT) ahead=-ahead;
            if(ahead<.01f) continue;
            float cost=ahead+2.2f*std::abs(horizontal?dy:dx);
            if(cost<best){best=cost;current=b.index;}
        }
        return true;
    }
    int row = 0, settings_row = 0, detail = 0;
    float reveal = 0;
    std::vector<UiButton> buttons;
    UiButton down{};
    SDL_FingerID finger = 0;
    bool touch_ui = false;

    bool adjustable(UiAction a) const {
        return nested() && menu_adjustable(a);
    }
    int& focus() { return nested() ? section_row : settings ? settings_row : row; }
    void close() {
        root = settings = false;
        section=SettingsPage::Root;
        row = settings_row = 0;
        reveal = 0;
        invalidate();
    }
    void invalidate() {
        buttons.clear();
        down = {};
    }
    void decorate(HudState& s) {
#ifdef SDL_PLATFORM_IOS
        // UIKit owns termination. Returning from SDL_main leaves a blank app.
        s.can_quit=false;
#endif
        s.menu_open = root;
        s.options_open = settings;
        s.section=section;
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
            dispatch(b.action, adjustable(b.action) &&
                (touch?e.tfinger.x:e.button.x/float(std::max(width,1))) < b.x+b.w*.38f ? -1 : b.index);
        return true;
    }
};
} // namespace forzero
