#pragma once

#include <algorithm>
#include <cmath>

namespace forzero {

// Input uses window units and the HUD uses drawable pixels. Both share this virtual canvas.
inline float hud_scale(float width, float height) {
    const float scale = std::min(width / 390.f, std::max(width / 1600.f, height / 900.f));
    return std::min(height / 620.f, std::max(scale, std::min(width / 760.f, height / 720.f)));
}

// User-facing percentages follow src/data/interface.js in FORZERO 6.
// Only the in-ride instruments use the HUD multiplier. Menus and editors
// always keep their readable, responsive canvas.
struct RideSizes {
    int buttons=100, stick=100, hud=0;
    static int percent(double n,int max=150) {
        if(!std::isfinite(n)) return 100;
        return int(std::round(std::clamp(n,50.,double(max))/5.))*5;
    }
    float scale(float w,float h) const {
        const auto base=hud_scale(w,h);
        return hud ? std::min({base*hud/100.f,w/390.f,h/620.f}) : base;
    }
    double stick_travel() const { return std::clamp(stick*.01,.75,1.35); }
    bool operator==(const RideSizes&) const = default;
};

struct TouchRect {
    float x, y, w, h;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cx() const { return x + w * .5f; }
    float cy() const { return y + h * .5f; }
};

struct TouchLayout {
    TouchRect left, right, brake, gas, skill, stick;
    TouchLayout(float w, float h, bool swapped, bool joystick, RideSizes sizes={}) {
        const float edge = w < 650 ? 14 : 30;
        const float pad_scale=sizes.buttons*.01f;
        const float available=(w-2*edge-46)/4;
        const float width=std::min(available,std::min(available,132.f)*pad_scale);
        const float height=std::min(available+12,124.f)*pad_scale;
        const float bottom = h - 32;
        const float outer = w - edge - 2 * width - 10;
        const float steer = swapped ? outer : edge;
        left = {steer, bottom - height, width, height};
        right = {steer + width + 10, left.y, width, height};
        gas = {swapped ? edge : outer + width + 10, left.y, width, height};
        brake = {swapped ? edge + width + 10 : outer, left.y, width, height};
        const float sh=std::max(38.f,62*pad_scale);
        skill = {gas.x, gas.y-sh-10, width, sh};
        if (joystick) skill = {swapped ? edge : w-edge-90*pad_scale, bottom-78*pad_scale, 90*pad_scale, 78*pad_scale};
        const float diameter=std::min({124*sizes.stick*.01f,w*.5f-edge-14,h*.45f});
        stick = {swapped ? w-edge-10-diameter : edge+10, h-30-diameter, diameter, diameter};
    }
};

} // namespace forzero
