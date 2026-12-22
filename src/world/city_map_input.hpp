#pragma once

#include "world/city_map.hpp"
#include <SDL3/SDL.h>

namespace forzero {

// UI buttons, back and fullscreen take precedence over gestures.
inline void city_map_event(CityMap& map, const SDL_Event& ev, int width, int height) {
    using M = CityMap;
    using P = M::Point;
    if (width <= 0 || height <= 0) return;
    if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        switch (ev.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return map.command(M::Left);
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return map.command(M::Right);
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return map.command(M::Up);
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return map.command(M::Down);
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return map.command(M::ZoomOut);
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return map.command(M::ZoomIn);
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return map.command(M::Locate);
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return map.command(M::Overview);
        case SDL_GAMEPAD_BUTTON_SOUTH: return map.command(M::Focus);
        case SDL_GAMEPAD_BUTTON_WEST: return map.command(M::Next);
        case SDL_GAMEPAD_BUTTON_NORTH: return map.command(M::Filter);
        default: return;
        }
    }
    if (ev.type == SDL_EVENT_KEY_DOWN) {
        switch (ev.key.scancode) {
        case SDL_SCANCODE_LEFT: return map.command(M::Left);
        case SDL_SCANCODE_RIGHT: return map.command(M::Right);
        case SDL_SCANCODE_UP: return map.command(M::Up);
        case SDL_SCANCODE_DOWN: return map.command(M::Down);
        case SDL_SCANCODE_EQUALS:
        case SDL_SCANCODE_KP_PLUS: return map.command(M::ZoomIn);
        case SDL_SCANCODE_MINUS:
        case SDL_SCANCODE_KP_MINUS: return map.command(M::ZoomOut);
        case SDL_SCANCODE_R: return map.command(M::Locate);
        case SDL_SCANCODE_HOME:
        case SDL_SCANCODE_F: return map.command(M::Overview);
        case SDL_SCANCODE_PAGEUP: return map.command(M::Previous);
        case SDL_SCANCODE_PAGEDOWN: return map.command(M::Next);
        case SDL_SCANCODE_TAB: return map.command(M::Filter);
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_SPACE: return map.command(M::Focus);
        default: return;
        }
    }
    auto& fingers = map.fingers;
    if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST || ev.type == SDL_EVENT_WINDOW_MINIMIZED) {
        fingers.clear();
        map.pin.reset();
        map.last_tap_ns = 0;
        return;
    }
    const auto u = hud_scale(width, height);
    const auto v = map.canvas_view(width / u, height / u);
    if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
        const P p{ev.wheel.mouse_x / u, ev.wheel.mouse_y / u};
        if (v.contains(p))
            map.move_view(v, p, p, std::exp(ev.wheel.y * (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -.2f : .2f)));
        return;
    }
    const bool touch = ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_FINGER_UP ||
                       ev.type == SDL_EVENT_FINGER_CANCELED || ev.type == SDL_EVENT_FINGER_MOTION;
    const bool motion = ev.type == SDL_EVENT_MOUSE_MOTION;
    if (!touch && !motion && ev.type != SDL_EVENT_MOUSE_BUTTON_DOWN && ev.type != SDL_EVENT_MOUSE_BUTTON_UP)
        return;
    if (!touch && (motion ? ev.motion.which : ev.button.which) == SDL_TOUCH_MOUSEID) return;
    if (!touch && !motion && ev.button.button != SDL_BUTTON_LEFT) return;
    const auto id = touch ? ev.tfinger.fingerID : 0;
    const P p = touch ? P{ev.tfinger.x * v.w, ev.tfinger.y * v.h}
                      : P{(motion ? ev.motion.x : ev.button.x) / u, (motion ? ev.motion.y : ev.button.y) / u};
    auto it = std::find_if(fingers.begin(), fingers.end(), [&](auto f) { return f.id == id; });
    if (ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (it != fingers.end() || fingers.size() >= 2 || !v.contains(p)) return;
        map.dragged = !fingers.empty();
        if (map.dragged) {
            map.pin.reset();
            map.last_tap_ns = 0;
        }
        fingers.push_back({id, p, ev.common.timestamp});
        return;
    }
    if (it == fingers.end()) return;
    auto dist = [](P a, P b) { return std::hypot(a.x - b.x, a.y - b.y); };
    if (ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_CANCELED || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        if (!map.dragged && dist(it->p, p) < 7 && v.contains(p) && ev.type != SDL_EVENT_FINGER_CANCELED) {
            map.tap(v, p, touch ? 22.f : 12.f, std::max<std::uint64_t>(1,ev.common.timestamp));
            // Hold to inspect a place without replacing the rider's active guide.
            if (ev.common.timestamp-it->down_ns>=450000000) map.last_tap_ns=0;
            else map.route_selection=map.selected>=0;
        } else {
            map.pin.reset();
            map.last_tap_ns = 0;
        }
        fingers.erase(it);
        return;
    }
    if (!map.dragged && dist(it->p, p) < 7) return;
    map.dragged = true;
    if (fingers.size() == 2) {
        auto q = (it == fingers.begin() ? fingers.back() : fingers.front()).p;
        auto mid = [&](P a) { return P{(a.x + q.x) / 2, (a.y + q.y) / 2}; };
        map.move_view(v, mid(it->p), mid(p), dist(p, q) / std::max(1.f, dist(it->p, q)));
    } else map.move_view(v, it->p, p, 1);
    it->p = p;
}
} // namespace forzero
