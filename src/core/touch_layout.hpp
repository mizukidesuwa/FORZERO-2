#pragma once

#include <algorithm>

namespace forzero {

// Input uses window units and the HUD uses drawable pixels. Both share this virtual canvas.
inline float hud_scale(float width, float height) {
    const float scale = std::min(width / 390.f, std::max(width / 1600.f, height / 900.f));
    return std::min(height / 620.f, std::max(scale, std::min(width / 760.f, height / 720.f)));
}

struct TouchRect {
    float x, y, w, h;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cx() const { return x + w * .5f; }
    float cy() const { return y + h * .5f; }
};

struct TouchLayout {
    TouchRect left, right, brake, gas, skill, stick;
    TouchLayout(float w, float h, bool swapped, bool joystick) {
        const float edge = w < 650 ? 14 : 30;
        const float width = std::min((w - 2 * edge - 46) / 4, 132.f);
        const float height = std::min(width + 12, 124.f);
        const float bottom = h - 32;
        const float outer = w - edge - 2 * width - 10;
        const float steer = swapped ? outer : edge;
        left = {steer, bottom - height, width, height};
        right = {steer + width + 10, left.y, width, height};
        gas = {swapped ? edge : outer + width + 10, left.y, width, height};
        brake = {swapped ? edge + width + 10 : outer, left.y, width, height};
        skill = {gas.x, gas.y - 72, width, 62};
        if (joystick) skill = {swapped ? edge : w - edge - 90, bottom - 78, 90, 78};
        stick = {swapped ? w - edge - 134 : edge + 10, h - 154, 124, 124};
    }
};

} // namespace forzero
