#pragma once

#include "render/hud_overlay.hpp"
#include "render/ride_font.hpp"

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace forzero::hud {

using Action = UiAction;
using Color = HudColor;

constexpr Color white{.969f, .973f, .965f, 1};
constexpr Color dim{.70f, .76f, .79f, 1};
constexpr Color accent{1, .464f, .218f, 1};
constexpr Color ice{.408f, .867f, .773f, 1};
constexpr Color warning{1, .60f, .37f, 1};
constexpr Color hair{.76f, .85f, .9f, .17f};
constexpr Color panel{.067f, .098f, .128f, .94f};
constexpr Color ink{.043f, .066f, .088f, .965f};
// Darker orange keeps white button text readable.
constexpr Color blue{.77f, .247f, .078f, 1};

// Shared instrument & garage surfaces.
constexpr Color dial_top{.115f, .162f, .198f, .96f};
constexpr Color dial_base{.036f, .063f, .087f, .95f};
constexpr Color key_ink{.067f, .073f, .079f, 1};
constexpr Color garage_slate{.115f, .156f, .192f, 1};
constexpr Color garage_selected{.104f, .263f, .257f, 1};
constexpr Color garage_worktop{.075f, .108f, .137f, 1};
constexpr Color garage_lettering{.052f, .080f, .094f, 1};

constexpr Color blend_tint(Color a, Color b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

template <class... Args>
std::string fmt(const char* format, Args... args) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), format, args...);
    return buf;
}

std::string route_title(const std::string& name);
std::string medal_gap(const MedalTargets&, double ms, bool show_time);
std::string weather_text(const HudState& s);
std::string mode_text(const HudState& s);
std::string ride_text(const HudState& s);

struct Canvas {
    float w, h;
    const float pixels;
    HudMargins margins{};
    std::vector<HudVertex>& verts;
    std::vector<UiButton>* buttons;

    Canvas(int width, int height, std::vector<UiButton>* controls,std::vector<HudVertex>& vertices);
    HudVertex point(float x, float y, Color c, float u = .001f, float v = .001f) const;
    void quad(HudVertex a, HudVertex b, HudVertex c, HudVertex d);
    void rect(float x, float y, float width, float height, Color c);
    void photo(int index,float x,float y,float width,float height);
    void gradient(float x, float y, float width, float height, Color top, Color bottom, float radius = 0);
    void box(float x, float y, float width, float height, Color c, float r = 7);
    void disc(float x, float y, float r, Color c);
    void stroke(float x, float y, float X, float Y, float size, Color c);
    void line(float x, float y, float X, float Y, float size, Color c);
    void chevron(float x, float y, float dir, Color c);
    void hit(Action a, int i, float x, float y, float width, float height);
    float measure(std::string_view s, float size, Face face);
    void text(float x, float baseline, float size, std::string_view s, Color c = white, Face face = Face::Body,
              float align = 0, float max_width = 10000);
};

// Full controls on desktop and in the optional detailed instrument view.
struct RideFrame {
    bool small, compact, top, stacked;
    float pad, dial_w, map_size, dial_y, timer_x, timer_y, timer_w;
    RideFrame(const Canvas& c, const HudState& s);
};

// On touch screens the two instrument rows are no taller than the map.
// Keep the user's manual HUD scale. Buttons and steering have independent sizes.
struct TouchDashboard {
    static bool shown(const HudState& s);
    bool wide;
    float u, pad, gap, row, map_size, span, timer_x, timer_y, timer_w, tools_y, notice_y, notice_w;
    TouchDashboard(const Canvas& c, const HudState& s);
};

// North points up in both the featured event and the full route library.
struct CoursePlot {
    const CustomRoute& route;
    std::size_t count;
    double mx, mz, scale;
    float cx, cy;

    CoursePlot(const CustomRoute& r, float x, float y, float w, float h);
    Vec3 sample(std::size_t i) const;
    float px(Vec3 p) const;
    float py(Vec3 p) const;
    void trace(Canvas& c, float weight, Color col, float dy = 0) const;
};

void icon(Canvas& c, Action a, float x, float y, Color col, float scale = 1);
void dial_panel(Canvas& c, float x, float y, float w, float h, float r = 12);
void race_flag(Canvas& c, float x, float y, float size, Color col);
void keycap(Canvas& c, float right, float cy, std::string_view key, Color col = white);
void chart_line(Canvas& c, float x, float y, float X, float Y, float cx, float cy, float rx, float ry,
                float thickness, Color color);
void race_button(Canvas& c, Action action, int i, float x, float y, float w, float h, const std::string& text,
                 bool primary = false, Color color = white);
void garage_button(Canvas& c, int code, float x, float y, float w, float h, const std::string& title,
                   Color bg = garage_slate, Action action = Action::GarageCommand);

// Domain entry points dispatched by hud_overlay.cpp
void draw_instruments(Canvas& c, const HudState& s);
void draw_performance_hud(Canvas& c, const HudState& s);
void draw_race_info(Canvas& c, const HudState& s);
void draw_section_editor(Canvas& c, const HudState& s);
void draw_section_result(Canvas& c, const HudState& s);
void draw_launch_hint(Canvas& c, const HudState& s);
void draw_ride_guide(Canvas& c, const HudState& s);
void draw_guide_book(Canvas& c,const HudState& s);
void draw_work_art(Canvas& c,int kind,float x,float y,float w,float h);

void draw_menu(Canvas& c, const HudState& s);
void draw_creation(Canvas& c, const HudState& s, const std::vector<MenuEntry>& rows);
void draw_settings(Canvas& c, const HudState& s, const std::vector<MenuEntry>& rows);
void draw_confirmation(Canvas& c,const HudState& s);
void draw_touch_sample(Canvas& c,const HudState& s,float x,float y,float w,float h);
void option_row(Canvas& c, const HudState& s, const MenuEntry& row, int i, float x, float y, float w, float h);
std::vector<MenuEntry> display_options(const HudState& s);
void draw_sizes_preview(Canvas& c, const HudState& s, int width, int height);

void draw_garage_parts(Canvas& c, const HudState& s);
void draw_drawer(Canvas& c, const HudState& s);
void draw_travel(Canvas& c,const HudState& s);

void draw_journey(Canvas& c, const HudState& s, JourneyLayout* out_layout);
void draw_skyline(Canvas& c,std::string_view map,float x,float lake,float w,Color horizon,Color shore,Color steel,Color glow);
void draw_journey_prompt(Canvas& c, const HudState& s, bool bus_stop);
void draw_playback(Canvas& c, const HudState& s);

void draw_route_library(Canvas& c, const HudState& s);
void draw_trial_result(Canvas& c, const HudState& s);
void draw_route_editor(Canvas& c, const HudState& s);
void draw_scene_studio(Canvas& c, const HudState& s);
void draw_city_map(Canvas& c, const HudState& s);
void draw_exploration(Canvas& c,const HudState& s);
void draw_ride_links(Canvas& c,const HudState& s);
void draw_honors(Canvas& c,const HudState& s);
void draw_ride_log(Canvas& c,const HudState& s);
void draw_badge_notice(Canvas& c,const HudState& s);
void draw_city_minimap(Canvas& c, const HudState& s, float cx, float cy, float r, float ratio);
void draw_bus_prompt(Canvas& c, const HudState& s);
void draw_bus_ride(Canvas& c, const HudState& s);
void draw_activity_panel(Canvas& c, const HudState& s);
void draw_event_status(Canvas& c, const HudState& s);
void draw_event_result(Canvas& c, const HudState& s);

} // namespace forzero::hud
