#pragma once

#include "app/route_editor.hpp"
#include "render/hud_overlay.hpp"

#include <SDL3/SDL.h>

namespace forzero {

// Called after RideNavigation handles chrome, back and fullscreen. The map never owns
// a button press, and a two-finger gesture cannot end in a junction selection.
template <class Dispatch>
void route_editor_event(RouteEditor& e, const SDL_Event& ev, int width, int height, Dispatch dispatch) {
    using E = RouteEditor;
    using Point = E::Point;
    if (width <= 0 || height <= 0)
        return;
    int cmd = -1;
    if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        switch (ev.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            cmd = E::Left;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            cmd = E::Right;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP:
            cmd = E::Up;
            break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
            cmd = E::Down;
            break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
            cmd = E::ZoomOut;
            break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
            cmd = E::ZoomIn;
            break;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK:
            cmd = E::Locate;
            break;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
            cmd = E::Fit;
            break;
        case SDL_GAMEPAD_BUTTON_SOUTH:
            cmd = E::Pick;
            break;
        case SDL_GAMEPAD_BUTTON_WEST:
            cmd = E::Undo;
            break;
        case SDL_GAMEPAD_BUTTON_NORTH:
            cmd = E::Loop;
            break;
        case SDL_GAMEPAD_BUTTON_START:
            cmd = E::Save;
            break;
        default:
            return;
        }
    } else if (ev.type == SDL_EVENT_KEY_DOWN) {
        switch (ev.key.scancode) {
        case SDL_SCANCODE_LEFT:
            cmd = E::Left;
            break;
        case SDL_SCANCODE_RIGHT:
            cmd = E::Right;
            break;
        case SDL_SCANCODE_UP:
            cmd = E::Up;
            break;
        case SDL_SCANCODE_DOWN:
            cmd = E::Down;
            break;
        case SDL_SCANCODE_EQUALS:
        case SDL_SCANCODE_KP_PLUS:
            cmd = E::ZoomIn;
            break;
        case SDL_SCANCODE_MINUS:
        case SDL_SCANCODE_KP_MINUS:
            cmd = E::ZoomOut;
            break;
        case SDL_SCANCODE_R:
            cmd = E::Locate;
            break;
        case SDL_SCANCODE_F:
            cmd = E::Fit;
            break;
        case SDL_SCANCODE_HOME:
            cmd = E::Overview;
            break;
        case SDL_SCANCODE_SPACE:
            cmd = E::Pick;
            break;
        case SDL_SCANCODE_BACKSPACE:
        case SDL_SCANCODE_Z:
            cmd = E::Undo;
            break;
        case SDL_SCANCODE_DELETE:
            cmd = E::Reset;
            break;
        case SDL_SCANCODE_C:
            cmd = E::Loop;
            break;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
            cmd = E::Save;
            break;
        default:
            return;
        }
        if (ev.key.repeat && cmd < E::Left)
            return;
    }
    if (cmd >= 0) {
        e.last_tap_ns = 0;
        e.gamepad = ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        e.keyboard = true;
        dispatch(UiAction::EditorCommand, cmd);
        return;
    }
    const auto v = e.view(width, height);
    if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
        const Point p{ev.wheel.mouse_x * v.w / width, ev.wheel.mouse_y * v.h / height};
        if (!v.contains(p))
            return;
        e.last_tap_ns = 0;
        const float ticks = ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -ev.wheel.y : ev.wheel.y;
        e.move_view(v, p, p, std::exp(.2f * ticks));
        e.focus = -1;
        e.keyboard = e.gamepad = false;
        return;
    }
    const bool touch = ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_FINGER_MOTION ||
                       ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_CANCELED;
    const bool motion = ev.type == SDL_EVENT_MOUSE_MOTION;
    if (!touch && !motion && ev.type != SDL_EVENT_MOUSE_BUTTON_DOWN && ev.type != SDL_EVENT_MOUSE_BUTTON_UP)
        return;
    if (!touch && !motion && ev.button.button != SDL_BUTTON_LEFT)
        return;
    const auto id = touch ? ev.tfinger.fingerID : 0;
    const Point p = touch ? Point{ev.tfinger.x * v.w, ev.tfinger.y * v.h}
                          : Point{(motion ? ev.motion.x : ev.button.x) * v.w / width,
                                  (motion ? ev.motion.y : ev.button.y) * v.h / height};
    auto& fingers = e.pointers;
    auto it = std::find_if(fingers.begin(), fingers.end(), [&](const auto& ptr) { return ptr.id == id; });
    e.keyboard = e.gamepad = false;
    const float radius = touch ? 22.f : 12.f;
    if (ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (!v.contains(p) || v.beneath_controls(p, v.grid_step() * v.scale) || it != fingers.end() ||
            fingers.size() >= 2)
            return;
        e.dragged = !fingers.empty();
        if (e.dragged)
            e.last_tap_ns = 0;
        fingers.push_back({id, p});
        e.focus = e.dragged ? -1 : e.nearest(v, p, radius);
        return;
    }
    if (it == fingers.end()) {
        if (motion && fingers.empty())
            e.focus = v.contains(p) ? e.nearest(v, p, radius) : -1;
        return;
    }
    auto distance = [](Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); };
    if (ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_CANCELED ||
        ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        if (!e.dragged && ev.type != SDL_EVENT_FINGER_CANCELED && distance(it->p, p) < 7 && v.contains(p)) {
            e.focus = e.nearest(v, p, radius);
            if (e.focus >= 0) {
                e.select(e.focus);
                e.last_tap_ns = 0;
            } else if (e.last_tap_ns && ev.common.timestamp - e.last_tap_ns < 310000000 &&
                       distance(e.last_tap, p) < 24) {
                e.move_view(v, p, p, 2);
                e.last_tap_ns = 0;
            } else {
                e.last_tap = p;
                e.last_tap_ns = ev.common.timestamp;
            }
        }
        fingers.erase(it);
        if (touch)
            e.focus = -1;
        return;
    }
    if (!e.dragged && distance(it->p, p) < 7)
        return;
    e.last_tap_ns = 0;
    e.dragged = true;
    e.focus = -1;
    if (fingers.size() == 2) {
        auto other = (it == fingers.begin() ? fingers.back() : fingers.front()).p;
        auto mid = [&](Point a) { return Point{(a.x + other.x) / 2, (a.y + other.y) / 2}; };
        e.move_view(v, mid(it->p), mid(p), distance(p, other) / std::max(1.f, distance(it->p, other)));
    } else
        e.move_view(v, it->p, p, 1);
    it->p = p;
}
} // namespace forzero
