#pragma once

#include "render/hud_overlay.hpp"
#include "race/journey_page.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <optional>
#include <utility>

namespace forzero {

// Menu pause is independent of manual pause. A drawer can also be opened directly.
struct RideNavigation {
    bool root = false, settings = false;
    SettingsPage section=SettingsPage::Root;
    int section_row=0;
private:
    struct Location { SettingsPage page; int row; bool settings; };
    std::vector<Location> parents;
    struct Origin {
        int row,focus;
        SettingsPage page;
        bool root,routes,settings;
        std::vector<Location> parents;
    };
    std::optional<Origin> scene_origin,journey_origin;
    struct PhoneApp {
        SettingsPage page;
        int focus,sheet;
        bool key_focus;
        HandsetScroll scroll;
        std::optional<Origin> parent;
    };
    std::optional<PhoneApp> phone;

    Origin remember(bool routes) {
        return {row,focus(),section,root,routes,settings,parents};
    }
    // Consuming a return point also restores the parent stack. Only a
    // restored route list needs a refresh from the current map.
    bool restore(std::optional<Origin>& origin,bool& routes) {
        if (!origin) return false;
        root=origin->root;
        reveal=1;
        settings=origin->settings;
        parents=std::move(origin->parents);
        row=origin->row;
        submenu(origin->page);
        focus()=origin->focus;
        routes=origin->routes;
        origin.reset();
        return routes;
    }

public:
    void open_scene(bool routes) {
        if (root) scene_origin=remember(routes);
        else scene_origin.reset();
    }
    bool leave_scene(bool play,bool& routes) {
        if (play) scene_origin.reset();
        return restore(scene_origin,routes);
    }
    void open_journey(bool drawer,bool routes,bool preview) {
        if ((root && !drawer) || routes || preview) journey_origin=remember(routes || preview);
        else journey_origin.reset();
    }
    bool leave_journey(bool can_return,bool& routes) {
        if (!can_return) journey_origin.reset();
        return restore(journey_origin,routes);
    }
    bool from_works() const {
        return journey_origin && (journey_origin->page==SettingsPage::Create || journey_origin->page==SettingsPage::Works);
    }
    bool returning_to_menu() const { return journey_origin.has_value(); }
    void open_phone_app(SettingsPage page,int index,const JourneyView& view) {
        phone=PhoneApp{page,index,view.sheet,view.key_focus,view.scroll,std::exchange(journey_origin,std::nullopt)};
    }
    bool from_phone(SettingsPage page) const { return phone && phone->page==page; }
    auto resume_phone() {
        close();
        auto saved=std::move(*phone);
        phone.reset();
        journey_origin=std::exchange(saved.parent,std::nullopt);
        return saved;
    }
    // A garage or route picker may temporarily hide the originating page.
    void discard_closed(bool drawer,bool garage_origin,bool journey_or_map) {
        if (!root && !drawer && !garage_origin) phone.reset();
        if (!journey_or_map && !garage_origin) journey_origin.reset();
    }
    void enter(SettingsPage page) {
        parents.push_back({section, focus(), settings});
        submenu(page);
    }
    bool previous() {
        if(parents.empty()) return false;
        const auto parent=parents.back();
        parents.pop_back();
        settings=parent.settings;
        submenu(parent.page);
        focus()=parent.row;
        return true;
    }
    bool nested() const { return section!=SettingsPage::Root; }
    void submenu(SettingsPage page) {
        section=page;
        section_row=0;
        invalidate();
    }
    void back(SettingsPage fallback=SettingsPage::Root) {
        if (nested()) {
            if (!previous()) submenu(fallback);
        } else if (settings) settings=false;
        else if (root) close();
        else {
            root=true;
            row=0;
            reveal=0;
        }
    }
    // Actions that only navigate. Gameplay and settings changes stay with
    // their owners, after the same input and confirmation checks.
    bool navigate(UiAction action,int index) {
        using A=UiAction;
        switch (action) {
        case A::Controls:
            controls_tab=touch_ui?2:pad_ui?1:0;
            enter(SettingsPage::Controls);
            break;
        case A::ControlsTab:
            controls_tab=(index+3)%3;
            section_row=0;
            invalidate();
            break;
        case A::Interface: enter(SettingsPage::Interface); break;
        case A::VersionLink: case A::About:
            enter(SettingsPage::About);
            settings=true;
            break;
        case A::GuideTopic:
            section_row=(index+guide_chapters)%guide_chapters;
            break;
        case A::Shortcuts: enter(SettingsPage::Shortcuts); break;
        case A::Guide:
            enter(SettingsPage::Guide);
            break;
        case A::Options:
            settings = true;
            settings_row = 0;
            invalidate();
            break;
        case A::Graphics:
            graphics_tab=0;
            compare_after=true;
            enter(SettingsPage::Graphics);
            break;
        case A::GraphicsTab:
            graphics_tab=(index+3)%3;
            section_row=0;
            invalidate();
            break;
        case A::GraphicsFocus:
            section_row=index;
            break;
        case A::CompareEffect:
            compare_after=!compare_after;
            break;
        case A::Sizes:
            enter(SettingsPage::Sizes);
            break;
        default: return false;
        }
        return true;
    }
    // Follow the actual safe-area layout in the home and settings pages.
    bool move_in_grid(SDL_Scancode key,int n,JourneyView* phone=nullptr) {
        if (key!=SDL_SCANCODE_LEFT && key!=SDL_SCANCODE_RIGHT &&
            key!=SDL_SCANCODE_UP && key!=SDL_SCANCODE_DOWN) return false;
        int& current=phone?phone->focus:focus();
        // Widgets can open the same app as a dock icon. The icon is the last
        // registered target for its index and owns directional navigation.
        auto selectable=[&](const UiButton& b) {
            if (!phone) return b.action!=UiAction::VersionLink;
            if (b.action!=UiAction::JourneyPick) return false;
            const UiButton* end=buttons.data()+buttons.size();
            return std::none_of(&b+1,end,[&](auto& later){return later.action==b.action && later.index==b.index;});
        };
        const UiButton* from=nullptr;
        for (const auto& b:buttons) if (b.index==current && selectable(b)) from=&b;
        if (!from) return false;
        // Down from Resume has always opened the poster. In portrait the
        // quick actions are one row below Phone, reachable with left, down.
        if(!phone && !nested() && !settings && current==0 && key==SDL_SCANCODE_DOWN) {current=1;return true;}
        float best=10,nearest_row=10;
        const int original=current;
        for(const auto& b:buttons) {
            if(b.index==original || b.index>=n || !selectable(b)) continue;
            float dx=b.x+b.w*.5f-from->x-from->w*.5f,dy=b.y+b.h*.5f-from->y-from->h*.5f;
            bool horizontal=key==SDL_SCANCODE_LEFT || key==SDL_SCANCODE_RIGHT;
            if(horizontal && (b.y>=from->y+from->h || from->y>=b.y+b.h)) continue;
            float ahead=horizontal?dx:dy;
            if(key==SDL_SCANCODE_UP || key==SDL_SCANCODE_LEFT) ahead=-ahead;
            if(ahead<.01f) continue;
            // A short row of story apps sits between the dock and four
            // shortcuts. Visit that row first even if a farther icon aligns.
            if(phone && !horizontal) {
                if(ahead>nearest_row+.005f) continue;
                if(ahead<nearest_row-.005f) {nearest_row=ahead;best=10;}
            }
            float cost=ahead+2.2f*std::abs(horizontal?dy:dx);
            if(cost<best){best=cost;current=b.index;}
        }
        if (phone) phone->key_focus=true;
        return !phone || current!=original;
    }
    int row = 0, settings_row = 0, detail = 0;
    int graphics_tab=0,controls_tab=0;
    UiAction pending_confirmation=UiAction::None;
    bool confirm_selected=false,compare_after=true;
    int preview_minute=-1;
    bool pressed_by_touch=false;
    float pointer_x=-1, pointer_y=-1;
    float reveal = 0;
    std::vector<UiButton> buttons;
    UiButton down{};
    SDL_FingerID finger = 0;
    bool touch_ui = false, pad_ui = false;
    // Keep the first hint until an intentional action. SDL may mirror a
    // finger as a mouse and send axis jitter even while navigating by key.
    void observe_input(const SDL_Event& e) {
        switch(e.type) {
        case SDL_EVENT_FINGER_DOWN:
            if(e.tfinger.touchID!=SDL_MOUSE_TOUCHID) { touch_ui=true; pad_ui=false; }
            return;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if(std::abs(int(e.gaxis.value))<9000) return;
            [[fallthrough]];
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            touch_ui=false;
            pad_ui=true;
            return;
        case SDL_EVENT_MOUSE_MOTION:
            if(e.motion.which==SDL_TOUCH_MOUSEID || std::abs(e.motion.xrel)+std::abs(e.motion.yrel)<4) return;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if(e.button.which==SDL_TOUCH_MOUSEID) return;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if(e.wheel.which==SDL_TOUCH_MOUSEID || (!e.wheel.y && !e.wheel.x)) return;
            break;
        case SDL_EVENT_KEY_DOWN:
            if(e.key.repeat || e.key.scancode==SDL_SCANCODE_UNKNOWN) return;
            break;
        default: return;
        }
        if(e.type==SDL_EVENT_KEY_DOWN) pointer_x=pointer_y=-1;
        touch_ui=pad_ui=false;
    }
    struct HandsetDrag { SDL_FingerID finger; float start, last; bool moved=false; };
    std::optional<HandsetDrag> handset_drag;

    // Claim a swipe only after the finger has moved. A swipe that ends on
    // its starting button must never send a reply or choose a destination.
    bool scroll_handset(const SDL_Event& e,HandsetScroll& list) {
        if (e.type!=SDL_EVENT_FINGER_DOWN && e.type!=SDL_EVENT_FINGER_UP &&
            e.type!=SDL_EVENT_FINGER_MOTION && e.type!=SDL_EVENT_FINGER_CANCELED) return false;
        const auto& f=e.tfinger;
        if (f.touchID==SDL_MOUSE_TOUCHID) return false;
        if (handset_drag && f.fingerID!=handset_drag->finger) return true;
        if (e.type==SDL_EVENT_FINGER_DOWN) {
            if (down.action==UiAction::None && list.contains(f.x,f.y))
                handset_drag=HandsetDrag{f.fingerID,f.y,f.y};
            return false;
        }
        if (!handset_drag) return false;
        auto& drag=*handset_drag;
        // A deliberate swipe must cancel a reply even on a short conversation.
        // Allow extra tap movement when there is no list to scroll.
        const float slop=list.limit>0?7.f:11.f;
        if (e.type!=SDL_EVENT_FINGER_CANCELED &&
            (drag.moved || std::abs(f.y-drag.start)*list.canvas_height>slop)) {
            drag.moved=true;
            down={};
            if (list.limit>0) list.by((drag.last-f.y)*list.canvas_height);
            drag.last=f.y;
        }
        const bool consumed=drag.moved;
        if (e.type!=SDL_EVENT_FINGER_MOTION) handset_drag.reset();
        return consumed;
    }

    bool adjustable(UiAction a) const {
        return nested() && menu_adjustable(a);
    }
    int& focus() { return nested() ? section_row : settings ? settings_row : row; }
    void close() {
        root = settings = false;
        pending_confirmation=UiAction::None;
        parents.clear();
        section=SettingsPage::Root;
        row = settings_row = 0;
        reveal = 0;
        invalidate();
    }
    void invalidate() {
        handset_drag.reset();
        pointer_x=pointer_y=-1;
        preview_minute=-1;
        buttons.clear();
        down = {};
    }
    void decorate(HudState& s) {
        s.input.touch_ui=touch_ui;
        s.input.controller=pad_ui;
        s.input.pointer_x=pointer_x;
        s.input.pointer_y=pointer_y;
        s.input.pressed=down;
#ifdef SDL_PLATFORM_IOS
        // UIKit owns termination. Returning from SDL_main leaves a blank app.
        s.menu.can_quit=false;
#endif
        s.menu.open = root;
        s.menu.options_open = settings;
        s.menu.section=section;
        s.menu.focus = focus();
        s.menu.detail = detail;
        s.menu.graphics_tab=graphics_tab;
        s.menu.controls_tab=controls_tab;
        s.menu.pending_confirmation=pending_confirmation;
        s.menu.confirm_selected=confirm_selected;
        s.menu.compare_after=compare_after;
        s.env.preview_minute=preview_minute;
        s.menu.reveal = reveal;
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
        const float u=touch?e.tfinger.x:(motion?e.motion.x:e.button.x)/std::max(width,1);
        const float v=touch?e.tfinger.y:(motion?e.motion.y:e.button.y)/std::max(height,1);
        const auto b=hit(u,v);
        pointer_x=u;
        pointer_y=v;
        // Scrubbing only touches the preview. A cancelled gesture must not
        // clear ride history, change the service clock or write the profile.
        if(down.action==UiAction::Timeline || (down.action==UiAction::None && b.action==UiAction::Timeline &&
           (e.type==SDL_EVENT_FINGER_DOWN || e.type==SDL_EVENT_MOUSE_BUTTON_DOWN))) {
            if(down.action==UiAction::None) {
                down=b;
                pressed_by_touch=touch;
                finger=touch?e.tfinger.fingerID:0;
            } else if(touch!=pressed_by_touch || (touch && finger!=e.tfinger.fingerID)) return true;
            const bool inside=u>=down.x-.018f && u<=down.x+down.w+.018f &&
                v>=down.y-.022f && v<=down.y+down.h+.022f;
            preview_minute=inside?std::clamp(int((u-down.x)/down.w*1440),0,1439):-1;
            if(e.type==SDL_EVENT_FINGER_UP || e.type==SDL_EVENT_MOUSE_BUTTON_UP || e.type==SDL_EVENT_FINGER_CANCELED) {
                const int minute=preview_minute;
                preview_minute=-1;
                down={};
                if(minute>=0 && e.type!=SDL_EVENT_FINGER_CANCELED) dispatch(UiAction::Timeline,minute);
            }
            return true;
        }
        const bool row=b.action!=UiAction::GraphicsTab && b.action!=UiAction::ControlsTab &&
            b.action!=UiAction::ConfirmChoice && b.action!=UiAction::RestoreBinding && b.action!=UiAction::SelectMode &&
            b.action!=UiAction::TimePreset && b.action!=UiAction::Timeline && b.action!=UiAction::VersionLink;
        const bool preview_only=section==SettingsPage::Guide || section==SettingsPage::About;
        if (!preview_only && row && motion && !touch_ui && !pad_ui && root && !drawer && b.action != UiAction::None &&
            std::abs(e.motion.xrel)+std::abs(e.motion.yrel)>=4)
            focus() = b.index;
        if (motion || e.type == SDL_EVENT_FINGER_MOTION)
            return down.action!=UiAction::None && touch==pressed_by_touch && (!touch || finger==e.tfinger.fingerID);
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_FINGER_DOWN) {
            if (down.action != UiAction::None)
                return b.action != UiAction::None;
            if (b.action == UiAction::None)
                return false;
            down = b;
            pressed_by_touch=touch;
            finger = touch ? e.tfinger.fingerID : 0;
            if (root && !drawer && row && !preview_only)
                focus() = b.index;
            return true;
        }
        if (down.action == UiAction::None || touch!=pressed_by_touch || (touch && finger != e.tfinger.fingerID))
            return false;
        const auto prev = down;
        down = {};
        if (prev.action==UiAction::PhoneDesktop && e.type==SDL_EVENT_FINGER_UP &&
            e.tfinger.y<prev.y-.025f && e.tfinger.x>=prev.x && e.tfinger.x<=prev.x+prev.w)
            dispatch(prev.action,prev.index);
        else if (e.type != SDL_EVENT_FINGER_CANCELED && b.action == prev.action && b.index == prev.index)
            dispatch(b.action, adjustable(b.action) && section!=SettingsPage::Graphics &&
                (touch?e.tfinger.x:e.button.x/float(std::max(width,1))) < b.x+b.w*.38f ? -1 : b.index);
        return true;
    }
};
} // namespace forzero
