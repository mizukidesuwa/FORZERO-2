#pragma once

#include "core/touch_layout.hpp"
#include "sim/params.hpp"
#include <SDL3/SDL.h>
#include <cmath>
#include <limits>
#include <vector>

namespace forzero {

struct TouchState {
    double direction = 0, start_ms = 0, full_ms = 0, pedal = 0;
    bool gas = false, brake = false, sprint = false, stick = false;

    double steering(double now) const {
        // drive-input.js steeringAt: taps ramp from 14%, horizontal slides are absolute.
        if (full_ms == 0) return direction;
        return direction * std::min(1., .14 + .86 * std::max(0., now - start_ms) / full_ms);
    }
};

class TouchDrive {
    enum class Key { None, Left, Right, Gas, Brake, Sprint, Stick };
    struct Contact {
        SDL_TouchID device;
        SDL_FingerID id;
        Key key;
        double x, y, start_ms, full_ms = 0, direction = 0, pedal = 0;
        bool steering() const { return key == Key::Left || key == Key::Right || key == Key::Stick; }
    };
    std::vector<Contact> contacts_;
    double last_direction_ = 0, released_ms_ = 0;

    static Key hit(const TouchLayout& layout, const TouchButtons& p, double x, double y,
                   const Contact* held = nullptr) {
        double best = std::numeric_limits<double>::infinity();
        Key result = Key::None;
        auto consider = [&](Key key, TouchRect r) {
            const double dx = std::min(x - r.x, r.right() - x);
            const double dy = std::min(y - r.y, r.bottom() - y);
            const double depth = std::min(dx, dy);
            if (depth < -p.release_margin || (held && held->key != key && depth < p.switch_inset)) return;
            const double distance = std::hypot(std::min(dx, 0.), std::min(dy, 0.));
            if (distance < best) {
                best = distance;
                result = key;
            }
        };
        if (!held) {
            consider(Key::Left, layout.left);
            consider(Key::Right, layout.right);
        }
        consider(Key::Gas, layout.gas);
        consider(Key::Brake, layout.brake);
        consider(Key::Sprint, layout.skill);
        return result;
    }

    const Contact* active_steer() const {
        for (auto i = contacts_.rbegin(); i != contacts_.rend(); ++i)
            if (i->steering()) return &*i;
        return nullptr;
    }

public:
    TouchState state() const {
        TouchState s;
        for (const auto& c : contacts_) {
            if (c.steering()) {
                s.direction = c.direction;
                s.start_ms = c.start_ms;
                s.full_ms = c.full_ms;
                s.pedal = c.pedal;
                s.stick = c.key == Key::Stick;
            } else {
                s.gas |= c.key == Key::Gas;
                s.brake |= c.key == Key::Brake;
                s.sprint |= c.key == Key::Sprint;
            }
        }
        return s;
    }

    bool event(const SDL_TouchFingerEvent& e, double now, int w, int h, const SimParams& params,
               bool joystick, bool swapped,RideSizes sizes={}) {
        auto it = std::find_if(contacts_.begin(), contacts_.end(), [&](const auto& c) {
            return c.device == e.touchID && c.id == e.fingerID;
        });
        if (e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED) {
            if (it == contacts_.end()) return false;
            if (!joystick && active_steer() == &*it) {
                last_direction_ = e.type == SDL_EVENT_FINGER_UP ? it->direction : 0;
                released_ms_ = now;
            }
            contacts_.erase(it);
            return true;
        }
        if (w <= 0 || h <= 0 || !std::isfinite(e.x) || !std::isfinite(e.y)) return false;
        auto p=params.touch_buttons;
        p.release_margin*=std::max(1.,sizes.buttons*.01);
        p.switch_inset*=sizes.buttons*.01;
        const float u = sizes.scale(w,h);
        const TouchLayout layout(w / u, h / u, swapped, joystick,sizes);
        const double x = double(e.x) * w / u, y = double(e.y) * h / u;
        if (e.type == SDL_EVENT_FINGER_DOWN) {
            if (it != contacts_.end()) return false;
            Key key = Key::None;
            if (!joystick) key = hit(layout, p, x, y);
            else if ((e.x < .5f) != swapped) {
                if (!active_steer()) key = Key::Stick;
            } else if (e.y >= .65f) key = Key::Sprint;
            if (key == Key::None) return false;
            Contact c{e.touchID, e.fingerID, key, x, y, now};
            if (key == Key::Left || key == Key::Right) {
                const auto* held = active_steer();
                const double prior = held ? held->direction :
                    (now - released_ms_ <= p.reverse_window_ms ? last_direction_ : 0.);
                c.direction = key == Key::Left ? -1. : 1.;
                c.full_ms = prior * c.direction < 0 ? p.reverse_ms : p.full_ms;
            }
            contacts_.push_back(c);
            return true;
        }
        if (it == contacts_.end()) return false;
        if (it->key == Key::Stick) {
            const auto& stick = params.touch_stick;
            auto axis = [&](double delta, double travel) {
                const double distance = std::abs(delta) * u/sizes.stick_travel();
                if (distance <= stick.dead_zone) return 0.;
                return std::copysign(std::min(1., (distance - stick.dead_zone) / (travel - stick.dead_zone)), delta);
            };
            it->direction = axis(x - it->x, stick.horizontal);
            it->pedal = axis(it->y - y, stick.vertical);
        } else if (it->steering()) {
            const auto& l = layout.left;
            const auto& r = layout.right;
            if (y < l.y || y > l.bottom() || x < l.x || x > r.right()) return false;
            if (it->full_ms && std::abs(x - it->x) <= p.drift_px) return false;
            const double value = x < l.right() ? -std::min(1., (l.right() - x) / (l.w * p.transition_ratio))
                               : x > r.x ? std::min(1., (x - r.x) / (r.w * p.transition_ratio)) : 0.;
            if (it->direction == value) return false;
            it->direction = value;
            it->full_ms = 0;
        } else if (!joystick) {
            const auto next = hit(layout, p, x, y, &*it);
            if (next == it->key) return false;
            it->key = next;
        } else return false;
        return true;
    }
};

} // namespace forzero
