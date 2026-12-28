#include "render/hud_canvas.hpp"

#include "race/activities.hpp"
#include "race/official_courses.hpp"
#include "world/bus_ride.hpp"

#include <algorithm>
#include <cmath>

namespace forzero::hud {

std::string medal_gap(const MedalTargets& medals,double ms,bool show_time) {
    const auto target=medals.next_medal_ms(ms);
    if(!target) return {};
    const auto gap=std::max(1LL,std::llround(ms-*target));
    auto text="距"+medals.medal(*target)+fmt(" %.3f 秒",gap*.001);
    if(show_time) text+="    目标 "+format_race_time(*target);
    return text;
}

std::string route_title(const std::string& name) {
    if (name == "HK DAM SPRINT") return "大潭水坝冲刺";
    if (name == "UCL QUAD DASH") return "伦敦大学学院冲刺";
    if (name == "QINGYUN SPRINT") return "青云冲刺";
    if (name == "QIAI LAKE SPRINT") return "栖霭湖冲刺";
    if (name == "GDUT CAMPUS RUN") return "广工校园挑战";
    if (name == "ZZU CAMPUS RUN") return "郑大校园挑战";
    if (name == "WHUT CAMPUS RUN") return "武理校园挑战";
    if (name == "WENSHAN SPRINT") return "粤海校区冲刺";
    return name;
}

std::string weather_text(const HudState& s) {
    return !s.env.weather_label.empty() ? s.env.weather_label : s.env.is_rain ? "雨天" : "晴天";
}

std::string mode_text(const HudState& s) {
    return s.ride.mode == RideMode::Standard ? "标准" : s.ride.mode == RideMode::Advanced ? "进阶" : "专业";
}

std::string ride_text(const HudState& s) {
    if (s.events.active) return s.events.active->chase() ? "影子追捕" : "闪送";
    if (s.events.bus && s.events.bus->active()) return "乘车";
    if (s.events.team) return "车队赛";
    if (s.practice.phase != PracticePhase::Off) return s.practice.is_section ? "区间练习" : "倒回";
    if (s.race.phase == TrialPhase::Workshop) return "路线工坊";
    if (s.race.phase != TrialPhase::FreeRide) return "计时挑战";
    return "自由骑行";
}

Canvas::Canvas(int width, int height, std::vector<UiButton>* controls,std::vector<HudVertex>& vertices)
    : pixels(float(width)), verts(vertices), buttons(controls) {
    const float u = hud_scale(width, height);
    w = width / u;
    h = height / u;
    verts.reserve(5000);
}

HudVertex Canvas::point(float x, float y, Color c, float u, float v) const {
    return {2 * x / w - 1, 1 - 2 * y / h, c.r, c.g, c.b, c.a, u, v};
}

void Canvas::photo(int index,float x,float y,float width,float height) {
    if(index<0 || index>=8 || width<=0 || height<=0) return;
    // Centre crop inside the selected cell, with a half-texel guard.
    const float ratio=width/height, u=(index%4+.5f)*.25f-2.f, v=(index/4+.5f)*.5f;
    const float du=std::min(1.f,ratio*9/16)*(.125f-.5f/2048);
    const float dv=std::min(1.f,(16.f/9)/ratio)*(.25f-.5f/576);
    quad(point(x,y,white,u-du,v-dv),point(x+width,y,white,u+du,v-dv),
         point(x+width,y+height,white,u+du,v+dv),point(x,y+height,white,u-du,v+dv));
}

void Canvas::quad(HudVertex a, HudVertex b, HudVertex c, HudVertex d) {
    verts.insert(verts.end(), {a, b, c, a, c, d});
}

void Canvas::rect(float x, float y, float width, float height, Color c) {
    float right = x + width, bottom = y + height;
    if ((width == w && x == 0) || (height == h && y == 0)) {
        if (x == 0) x -= w * margins.left;
        if (y == 0) y -= h * margins.top;
        if (right == w) right += w * margins.right;
        if (bottom == h) bottom += h * margins.bottom;
    }
    quad(point(x, y, c), point(right, y, c), point(right, bottom, c), point(x, bottom, c));
}

// Geometry extends by one pixel for coverage in hud.frag. The nine
// patches meet exactly, so translucent fills have no seams at the corners.
void Canvas::gradient(float x, float y, float width, float height, Color top, Color bottom, float radius) {
    if (width <= 0 || height <= 0) return;
    const float r = std::min({radius, width * .5f, height * .5f});
    if (r <= 0) {
        quad(point(x, y, top), point(x + width, y, top), point(x + width, y + height, bottom),
             point(x, y + height, bottom));
        return;
    }
    const float bleed = std::min(r, w / pixels), outer = r + bleed, t = outer / r;
    if (2 * r == width && 2 * r == height) {
        const float a = x + r, b = y + r;
        quad(point(a - outer, b - outer, top, 4 - t, -t), point(a + outer, b - outer, top, 4 + t, -t),
             point(a + outer, b + outer, bottom, 4 + t, t), point(a - outer, b + outer, bottom, 4 - t, t));
        return;
    }
    const float X[] = {x - bleed, x + r, x + width - r, x + width + bleed};
    const float Y[] = {y - bleed, y + r, y + height - r, y + height + bleed};
    const float uv[] = {-t, 0, 0, t};
    const Color colors[] = {top, blend_tint(top, bottom, r / height), blend_tint(bottom, top, r / height), bottom};
    auto p = [&](int i, int j) { return point(X[i], Y[j], colors[j], 4 + uv[i], uv[j]); };
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            if (X[i + 1] > X[i] && Y[j + 1] > Y[j]) quad(p(i, j), p(i + 1, j), p(i + 1, j + 1), p(i, j + 1));
}

void Canvas::box(float x, float y, float width, float height, Color c, float r) {
    gradient(x, y, width, height, c, c, r);
}

void Canvas::disc(float x, float y, float r, Color c) {
    box(x - r, y - r, r * 2, r * 2, c, r);
}

void Canvas::stroke(float x, float y, float X, float Y, float size, Color c) {
    if (size <= 0) return;
    const float pixel = w / pixels, r = std::max(size, pixel) * .5f;
    c.a *= std::min(1.f, size / pixel);
    const float outer = r + std::min(r, pixel);
    const float t = outer / r, f = outer / std::max(.0001f, std::hypot(X - x, Y - y));
    const float dx = (Y - y) * f, dy = (x - X) * f;
    quad(point(x + dx, y + dy, c, 4, t), point(X + dx, Y + dy, c, 4, t),
         point(X - dx, Y - dy, c, 4, -t), point(x - dx, y - dy, c, 4, -t));
}

void Canvas::line(float x, float y, float X, float Y, float size, Color c) {
    float f = .5f * size / std::max(.0001f, std::hypot(X - x, Y - y));
    float dx = (Y - y) * f, dy = (x - X) * f;
    quad(point(x + dx, y + dy, c), point(X + dx, Y + dy, c), point(X - dx, Y - dy, c),
         point(x - dx, y - dy, c));
}

void Canvas::chevron(float x, float y, float dir, Color c) {
    stroke(x - dir * 3, y - 6, x + dir * 3, y, 2, c);
    stroke(x + dir * 3, y, x - dir * 3, y + 6, 2, c);
}

void Canvas::hit(Action a, int i, float x, float y, float width, float height) {
    if (buttons) buttons->push_back({a, i, x / w, y / h, width / w, height / h});
}

float Canvas::measure(std::string_view s, float size, Face face) {
    float total = 0;
    while (!s.empty()) total += ride_advance(next_character(s), face) * size;
    return total;
}

// Positions use a common baseline, including mixed Chinese and Latin labels.
void Canvas::text(float x, float baseline, float size, std::string_view s, Color c, Face face,
                  float align, float max_width) {
    if (align || max_width < 10000) {
        float width = measure(s, size, face);
        if (width > max_width) size *= max_width / width;
        x -= align * std::min(width, max_width);
    }
    while (!s.empty()) {
        auto g = ride_glyph(next_character(s), face);
        float x0 = x + g.x * size, x1 = x0 + g.w * size, y0 = baseline + size * g.y, y1 = y0 + size * g.h;
        const float tilt = face == Face::Sport ? .145f : 0.f;
        const float a = (baseline - y0) * tilt, b = (baseline - y1) * tilt;
        if (g.w > 0 && g.h > 0)
            quad(point(x0 + a, y0, c, g.u0, g.v0), point(x1 + a, y0, c, g.u1, g.v0),
                 point(x1 + b, y1, c, g.u1, g.v1), point(x0 + b, y1, c, g.u0, g.v1));
        x += size * g.advance;
    }
}

RideFrame::RideFrame(const Canvas& c, const HudState& s) {
    small = c.w < 650;
    compact = c.w < 900;
    top = s.input.touch_ui || small;
    const bool guidance = s.input.touch_ui && (s.events.navigation || s.events.active);
    stacked = small && (guidance || s.race.phase != TrialPhase::FreeRide || s.practice.phase != PracticePhase::Off);
    pad = compact ? 14.f : 25.f;
    dial_w = compact ? 186.f : 242.f;
    map_size = compact ? 116.f : 154.f;
    timer_y = c.w < 1040 ? pad + 52 : pad;
    float left = pad, right = c.w - pad;
    if (top && !small && c.w < 1040) {
        left += dial_w + 8;
        right -= map_size + 8;
    }
    timer_w = std::min(388.f, right - left);
    timer_x = std::clamp((c.w - timer_w) / 2, left, std::max(left, right - timer_w));
    dial_y = pad + 52 + (stacked ? (guidance ? 52 : 104) : 0);
}

bool TouchDashboard::shown(const HudState& s) {
    return s.input.touch_ui && s.menu.detail != 2 && s.race.phase != TrialPhase::Finished &&
           s.practice.phase != PracticePhase::SectionFinished;
}

TouchDashboard::TouchDashboard(const Canvas& c, const HudState& s) {
    wide = c.w >= 865 && c.w > c.h;
    u = s.input.sizes.hud ? 1.f : wide ? std::clamp(c.w / 1080.f, 1.f, 1.28f) : std::clamp(c.w / 425.f, 1.f, 1.32f);
    // The short side of the phone canvas is normally 720 units, or
    // 620 at the manual size cap. Keep the top tools usable in both.
    if (wide && s.input.touch_ui && c.h<=721)
        u=std::max(u,std::min(c.w/750.f,c.h/369.f));
    pad = 12 * u;
    gap = 6 * u;
    row = 44 * u;
    map_size = 2 * row + gap;
    span = std::min(418 * u, c.w - 2 * pad - map_size - gap);
    timer_y = wide ? pad : pad + row + gap;
    timer_w = wide ? std::min(365 * u, c.w - 2 * pad - 476 * u) : span;
    timer_x = wide ? (c.w - timer_w) * .5f : pad;
    const bool status = s.events.navigation || s.events.active || s.race.phase != TrialPhase::FreeRide ||
                        s.practice.phase != PracticePhase::Off;
    tools_y = pad + gap + (!wide && status ? map_size : row);
    notice_y = wide ? pad + row + gap : pad + map_size + gap;
    if (!wide && status && (s.journey.phone_available || s.ride.can_shift)) notice_y = tools_y + row + gap;
    notice_w = wide ? timer_w : c.w - 32;
    if (s.input.touch_ui && s.menu.detail == 2) {
        // Guidance fits the same slot as the clock. Keep room below it
        // for the detailed dial, shifter and map, even at maximum scale.
        const RideFrame frame(c, s);
        u = 1;
        row = 44;
        timer_x = frame.timer_x;
        timer_y = frame.timer_y;
        timer_w = frame.timer_w;
        tools_y = frame.dial_y + frame.map_size + 6;
        if (frame.small) {
            notice_y = frame.stacked ? (c.h < 740 ? 298.f : 326.f) : 272.f;
            const TouchLayout layout(c.w, c.h, s.input.touch_swapped, s.input.touch_joystick, s.input.sizes);
            notice_w = c.w - 32;
            if (notice_y + 98 > layout.skill.y)
                notice_w = std::min(notice_w, c.w - 2 * (20 + layout.skill.w));
        } else {
            notice_y = timer_y + (status ? 50 : 0);
            notice_w = std::min(388.f, c.w - 2 * (frame.pad + frame.dial_w + 8));
        }
    }
}

CoursePlot::CoursePlot(const CustomRoute& r, float x, float y, float w, float h)
    : route(r), count(r.preview.size() > 1 ? r.preview.size() : r.gates.size()), cx(x + w / 2), cy(y + h / 2) {
    Vec3 lo = sample(0), hi = lo;
    for (std::size_t i = 1; i < count; ++i) {
        auto p = sample(i);
        lo.x = std::min(lo.x, p.x);
        hi.x = std::max(hi.x, p.x);
        lo.z = std::min(lo.z, p.z);
        hi.z = std::max(hi.z, p.z);
    }
    mx = (lo.x + hi.x) * .5;
    mz = (lo.z + hi.z) * .5;
    scale = std::min(w / std::max(1., hi.x - lo.x), h / std::max(1., hi.z - lo.z));
}

Vec3 CoursePlot::sample(std::size_t i) const {
    return route.preview.size() > 1 ? route.preview[i] : route.gates[i].pos;
}

float CoursePlot::px(Vec3 p) const {
    return cx + float((p.x - mx) * scale);
}

float CoursePlot::py(Vec3 p) const {
    return cy + float((p.z - mz) * scale);
}

void CoursePlot::trace(Canvas& c, float weight, Color col, float dy) const {
    float u = px(sample(0)), v = py(sample(0)) + dy;
    c.disc(u, v, weight * .5f, col);
    for (std::size_t i = 1; i < count; ++i) {
        const float x = px(sample(i)), y = py(sample(i)) + dy;
        if (i + 1 < count && std::hypot(x - u, y - v) < 1.6f) continue;
        c.stroke(u, v, x, y, weight, col);
        c.disc(x, y, weight * .5f, col);
        u = x;
        v = y;
    }
}

void icon(Canvas& c, Action a, float x, float y, Color col, float scale) {
    auto l = [&](float u, float v, float U, float V) {
        c.stroke(x + u * scale, y + v * scale, x + U * scale, y + V * scale, 1.85f * scale, col);
    };
    switch (a) {
    case Action::Resume:
        l(-5, -8, 7, 0);
        l(7, 0, -5, 8);
        l(-5, 8, -5, -8);
        break;
    case Action::SceneStudio:
        l(-9, -4, 0, -9); l(0, -9, 9, -4); l(9, -4, 0, 1); l(0, 1, -9, -4);
        l(0, 1, 0, 10); l(-9, -4, -9, 5); l(9, -4, 9, 5); l(-9, 5, 0, 10); l(0, 10, 9, 5);
        break;
    case Action::CityMapOpen:
    case Action::Maps:
        for (int i = -9; i <= 3; i += 6) {
            float d = i == -3 ? -2.f : 2.f;
            l(i, -7 + d, i + 6, -7 - d);
            l(i, 7 + d, i + 6, 7 - d);
            l(i, -7 + d, i, 7 + d);
        }
        l(9, -9, 9, 5);
        break;
    case Action::Phone:
        l(-6, -9, 6, -9); l(6, -9, 6, 9); l(-6, 9, 6, 9); l(-6, -9, -6, 9); l(-2, 6, 2, 6);
        break;
    case Action::Explore:
        for (int i=0;i<16;++i) {
            const float t=i*.392699f;
            l(10*std::cos(t),10*std::sin(t),10*std::cos(t+.392699f),10*std::sin(t+.392699f));
        }
        l(-5,5,-1,-1); l(-1,-1,5,-5); l(5,-5,1,1); l(1,1,-5,5);
        break;
    case Action::Honors:
        l(-6,-8,6,-8); l(-6,-8,-5,-1); l(6,-8,5,-1);
        l(-5,-1,0,4); l(5,-1,0,4); l(0,4,0,9); l(-5,9,5,9);
        for (float d : {-1.f,1.f}) {l(6*d,-6,10*d,-6); l(10*d,-6,9*d,-1); l(9*d,-1,4*d,1);}
        break;
    case Action::Story:
        l(-9, -7, 0, -5); l(0, -5, 9, -7); l(-9, -7, -9, 6); l(9, -7, 9, 6);
        l(-9, 6, 0, 8); l(0, 8, 9, 6); l(0, -5, 0, 8);
        break;
    case Action::Challenges:
    case Action::Activities:
    case Action::Routes:
    case Action::Start:
        l(-7, 10, -7, -9);
        l(-7, -9, 8, -9);
        l(8, -9, 5, -4);
        l(5, -4, 8, 1);
        l(8, 1, -7, 1);
        break;
    case Action::Section:
        l(-8, -7, -8, 7);
        l(8, -7, 8, 7);
        l(-4, -4, 4, 0);
        l(4, 0, -4, 4);
        l(-4, 4, -4, -4);
        break;
    case Action::Garage:
        l(-10, -1, 0, -9);
        l(0, -9, 10, -1);
        l(-8, -2, -8, 8);
        l(8, -2, 8, 8);
        l(-8, 8, 8, 8);
        l(-5, 0, 5, 0);
        l(-5, 4, 5, 4);
        break;
    case Action::Friends:
        for(float d:{-1.f,1.f}) {
            c.disc(x+d*5*scale,y-4*scale,3.5f*scale,col);
            l(d*9,7,d*8,3);l(d*8,3,d*3,3);l(d*3,3,d*2,7);
        }
        break;
    case Action::Community:
    case Action::RideTools:
        c.chevron(x, y, 1, col);
        break;
    case Action::Graphics:
        l(-9,-7,9,-7); l(9,-7,9,5); l(9,5,-9,5); l(-9,5,-9,-7);
        l(0,6,0,9); l(-5,9,5,9);
        break;
    case Action::Controls:
        l(-7,-6,7,-6); l(7,-6,10,6); l(10,6,7,8); l(7,8,3,4);
        l(3,4,-3,4); l(-3,4,-7,8); l(-7,8,-10,6); l(-10,6,-7,-6);
        l(-6,-1,-2,-1); l(-4,-3,-4,1); l(3,0,3,1); l(5,-3,5,-2);
        break;
    case Action::Environment:
        l(-9,5,-2,-6); l(-2,-6,5,5); l(-9,5,9,5);
        l(3,1,6,-3); l(6,-3,9,5); l(-6,9,6,9);
        c.disc(x+6*scale,y-8*scale,2.3f*scale,col);
        break;
    case Action::Sounds:
        l(-9,-3,-5,-3); l(-5,-3,1,-8); l(1,-8,1,8); l(1,8,-5,3);
        l(-5,3,-9,3); l(-9,3,-9,-3);
        l(4,-3,6,0); l(6,0,4,3); l(7,-6,10,0); l(10,0,7,6);
        break;
    case Action::Storage:
        l(-9,-7,-2,-7); l(-2,-7,1,-4); l(1,-4,9,-4); l(9,-4,9,7);
        l(9,7,-9,7); l(-9,7,-9,-7); l(-9,-1,9,-1);
        break;
    case Action::Guide:
        for(float dir:{-1.f,1.f}) {
            l(0,-5,dir*9,-8); l(dir*9,-8,dir*9,5); l(dir*9,5,0,8);
        }
        l(0,-5,0,8);
        break;
    case Action::About:
        c.disc(x,y-6*scale,1.8f*scale,col);
        l(-3,-1,0,-1); l(0,-1,0,8); l(-3,8,3,8);
        break;
    case Action::Interface:
    case Action::Options:
        for (int i = -6; i <= 6; i += 6) {
            l(-9, i, 9, i);
            float k = i ? -4.f : 4.f;
            l(k, i - 3, k, i + 3);
        }
        break;
    case Action::Leave:
    case Action::Quit:
        l(0, -8, -8, -8);
        l(-8, -8, -8, 8);
        l(-8, 8, 0, 8);
        l(-3, 0, 9, 0);
        c.chevron(x + 6, y, 1, col);
        break;
    case Action::ReturnToTrack:
    case Action::EventRecover:
        // Road edges converge towards the horizon. The arrow merges from the right.
        l(-10,9,-6,-9); l(9,9,8,5); l(6,-9,7,-5);
        l(10,1,4,1); l(4,1,0,-3); l(0,-3,0,-9);
        l(-3.5f,-5.5f,0,-9); l(0,-9,3.5f,-5.5f);
        l(0,2,0,3); l(0,7,0,9);
        break;
    case Action::Retry:
    case Action::Rewind:
        l(-8, -4, 6, -4);
        l(6, -4, 6, 6);
        l(6, 6, -5, 6);
        c.chevron(x - 5, y - 4, -1, col);
        break;
    default:
        l(-8, 0, 8, 0);
        l(0, -8, 0, 8);
        break;
    }
}

void dial_panel(Canvas& c, float x, float y, float w, float h, float r) {
    c.box(x, y + 2, w, h, {.018f, .028f, .042f, .20f}, r);
    c.gradient(x, y, w, h, dial_top, dial_base, r);
    c.stroke(x + r, y + .5f, x + w - r, y + .5f, 1, hair);
}

void race_flag(Canvas& c, float x, float y, float size, Color col) {
    const float d = size / 5;
    c.stroke(x, y - 1, x - .17f * size, y + size, 2 * d / 3, col);
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 5; ++i)
            if (!((i + j) % 2)) {
                float a = x + (i - j * .17f) * d, b = y + j * d;
                c.quad(c.point(a, b, col), c.point(a + d, b, col),
                       c.point(a + .83f * d, b + d, col), c.point(a - .17f * d, b + d, col));
            }
}

void keycap(Canvas& c, float right, float cy, std::string_view key, Color col) {
    if (key.empty()) return;
    const float w = std::clamp(14 + c.measure(key, 13, Face::Bold), 25.f, 80.f);
    c.box(right - w, cy - 12, w, 24, {.84f, .92f, .99f, .25f}, 5);
    c.box(right - w + 1, cy - 11, w - 2, 21, {.066f, .10f, .13f, .93f}, 4);
    c.text(right - w / 2, cy + 4.5f, 13, key, col, Face::Bold, .5f, w - 8);
}

void chart_line(Canvas& c, float x, float y, float X, float Y, float cx, float cy, float rx, float ry,
                float thickness, Color color) {
    float lo = 0, hi = 1;
    const float dx = X - x, dy = Y - y;
    const auto clip = [&](float p, float d, float r) {
        if (std::abs(d) < .001f) return std::abs(p) <= r;
        const float u = (-r - p) / d, v = (r - p) / d;
        lo = std::max(lo, std::min(u, v));
        hi = std::min(hi, std::max(u, v));
        return hi > lo;
    };
    if (clip(x - cx, dx, rx) && clip(y - cy, dy, ry))
        c.stroke(x + lo * dx, y + lo * dy, x + hi * dx, y + hi * dy, thickness, color);
}

void race_button(Canvas& c, Action action, int i, float x, float y, float w, float h, const std::string& text,
                 bool primary, Color color) {
    if (primary) c.gradient(x, y, w, h, {1, .545f, .257f, 1}, accent, 9);
    else c.box(x, y, w, h, {.12f, .165f, .196f, 1}, 8);
    c.text(x + w * .5f, y + h * .5f + 6, primary ? 19.f : 16.f, text, primary ? ink : color, Face::Bold, .5f, w - 16);
    c.hit(action, i, x, y, w, h);
}

void garage_button(Canvas& c, int code, float x, float y, float w, float h, const std::string& title,
                   Color bg, Action action) {
    c.box(x, y, w, h, bg, 6);
    if (title == "‹" || title == "›") c.chevron(x + w / 2, y + h / 2, title == "‹" ? -1.f : 1.f, white);
    else c.text(x + w / 2, y + h / 2 + 5, 16, title, action == Action::None ? dim : white, Face::Bold, .5f, w - 12);
    if (action != Action::None) c.hit(action, code, x, y, w, h);
}

} // namespace forzero::hud
