#include "render/hud_canvas.hpp"

#include "race/playback.hpp"
#include "race/venues.hpp"
#include "render/skin_mesh.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace forzero::hud {
namespace {
using std::string;
using std::to_string;

// Independent turntable. Preview never advances the paused simulation.
void draw_skin_preview(Canvas& c, const HudState& state, float x, float y, float w, float h) {
    const auto& skin = *state.journey.skin_preview;
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    const double clock = std::chrono::duration<double>(now).count();
    const bool trail = skin.trail && (!skin.bike || state.ride.vehicle == VehicleId::Trail);
    const auto* studio = state.journey.skin_studio;
    const int view = studio ? studio->angle() : -1;
    const bool frozen = studio && studio->frozen();
    const double angle = view < 0 ? clock * .55 : skin_angles[view];
    const bool full = h > 220;
    const float pad = full ? 39.f : 5.f;
    c.box(x, y, w, h, {.165f, .239f, .325f, 1}, 14);
    for (const auto& v : project_skin(skin, trail, angle, frozen ? .7 : clock, view == 5, w - 22, h - 2 * pad,
                                      state.journey.skin_vehicle, state.journey.skin_grip))
        c.verts.push_back(c.point(x + 11 + v.x, y + pad + v.y, {v.r, v.g, v.b, v.a}));
    if (full) {
        c.text(x + 18, y + 26, 14, trail ? "摩托车坐姿" : "自行车踩踏", ice, Face::Bold);
        if (frozen) c.text(x + w - 18, y + 26, 14, "已定格", ice, Face::Bold, 1);
        const auto title = studio && !studio->preview() ? "示例    " + skin.label : skin.label;
        c.text(x + w * .5f, y + h - 16, 16, title, white, Face::Bold, .5f, w - 28);
    }
}

// The scene is rendered by the dedicated GPU pass. Keep controls outside
// the hands and cabinets, and expose the same rows for touch and keyboard.
void draw_arcade(Canvas& c, const JourneyView& view, const VenueSession& venues, JourneyLayout& layout) {
    const auto& page = view.page;
    layout.sheets.assign(page.rows.size(), 0);
    layout.sheet = 0;
    layout.pages = 1;
    layout.reveal = false;
    const float w = std::min(c.w - 28, 480.f), x = (c.w - w) * .5f, y = c.h - 72, cell = (w - 16) / 3;
    c.box(14, 14, 180, 45, panel, 12);
    c.text(28, 44, 22, page.title, white, Face::Bold);
    c.text(180, 43, 16, fmt("%.1f s", venues.arcade_time()), ice, Face::Sport, 1);
    if (!page.body.empty()) {
        const float width = std::min(c.w - 20, c.measure(page.body, 18, Face::Bold) + 36);
        c.box((c.w - width) / 2, y - 56, width, 42, panel, 10);
        c.text(c.w / 2, y - 29, 18, page.body, white, Face::Bold, .5f, width - 24);
    }
    c.rect(x, y - 8, w, 3, hair);
    c.rect(x, y - 8, w * float(venues.arcade_progress()), 3, ice);
    for (int i = 0; i < int(page.rows.size()); ++i)
        race_button(c, Action::JourneyPick, i, x + (cell + 8) * i, y, cell, 49, page.rows[i].title, i == view.focus);
}

// Split by glyph boundaries, including ordinary paragraph breaks in letters.
std::vector<std::string_view> letter_lines(std::string_view text, float width, float size, Face face,
                                           bool keep_punctuation = false) {
    std::vector<std::string_view> lines;
    while (!text.empty()) {
        auto start = text;
        float used = 0;
        while (!text.empty() && text.front() != '\n') {
            auto part = text;
            const float advance = ride_glyph(next_character(part), face).advance * size;
            float need = advance;
            if (keep_punctuation && used) {
                auto tail = part;
                while (!tail.empty()) {
                    auto next = next_character(tail);
                    if (std::u32string_view(U"，。！？、：；）》」』”…,!?").find(next) == std::u32string_view::npos)
                        break;
                    need += ride_glyph(next, face).advance * size;
                    if (used + need > width) break;
                }
            }
            if (used && used + need > width) break;
            used += advance;
            text = part;
        }
        lines.push_back(start.substr(0, start.size() - text.size()));
        if (!text.empty() && text.front() == '\n') text.remove_prefix(1);
    }
    return lines;
}

// The handset uses the same logical canvas and safe area as the rest of the HUD.
namespace handset {
using App = HandsetContent;

constexpr Color rgb(unsigned value, float alpha = 1.f) {
    return {((value >> 16) & 255) / 255.f, ((value >> 8) & 255) / 255.f, (value & 255) / 255.f, alpha};
}

constexpr Color paper = rgb(0xffffff), text = rgb(0x162235), muted = rgb(0x637185),
                divider = rgb(0xe5e9ef), coral = rgb(0xff4856), mint = rgb(0x047e68);
constexpr Color action_blue = rgb(0x245dcc), violet = rgb(0x694bc7), amber = rgb(0xab4c1d);
constexpr const char* weekdays[] = {"周一", "周二", "周三", "周四", "周五", "周六", "周日"};

struct Frame { float x, y, w, h; };

Frame frame(Canvas& c) {
    const float h = std::min(756.f, c.h - 42), w = std::min({398.f, c.w - 36, h * .555f});
    const float x = c.w > 760 ? c.w - w - 42 : (c.w - w) / 2, y = (c.h - h) / 2;
    c.rect(0, 0, c.w, c.h, rgb(0x071123, .31f));
    c.box(x - 15, y - 5, w + 30, h + 25, rgb(0x030f19, .22f), 49);
    c.box(x - 12, y - 6, w + 24, h + 20, rgb(0x030f19, .30f), 46);
    for (int i = 0; i < 2; ++i) c.box(x - 11, y + 105 + 54 * i, 5, 41, rgb(0x354153), 2);
    c.box(x + w + 6, y + 131, 5, 70, rgb(0x354153), 2);
    c.gradient(x - 9, y - 9, w + 18, h + 18, rgb(0xafbbc5), rgb(0x374354), 43);
    c.box(x - 7, y - 7, w + 14, h + 14, rgb(0x0b1018), 41);
    return {x, y, w, h};
}

// A one-line preview is ellipsized, never scaled to fit a long conversation.
string preview(Canvas& c, std::string_view value, float size, float width, Face face = Face::Body) {
    value = value.substr(0, value.find('\n'));
    if (c.measure(value, size, face) <= width) return string(value);
    width -= c.measure("…", size, face);
    auto tail = value;
    while (!tail.empty()) {
        auto next = tail;
        width -= ride_glyph(next_character(next), face).advance * size;
        if (width < 0) break;
        tail = next;
    }
    return string(value.substr(0, value.size() - tail.size())) + "…";
}

void status(Canvas& c, const HudState& s, const Frame& f, Color color, bool home = false) {
    const auto [x, y, w, h] = f;
    const float cx = x + w * .5f, r = x + w - 25;
    c.box(cx - 40, y + 8, 80, 22, rgb(0x05080e), 11);
    c.disc(cx + 27, y + 19, 5, rgb(0x172232));
    c.disc(cx + 28, y + 18, 2, rgb(0x344459));
    if (home) {
        c.disc(x + 24, y + 19, 4, color);
        c.disc(x + 24, y + 19, 1.8f, rgb(0x376188));
        c.text(x + 33, y + 24, 13, s.ride.map_label, color, Face::Bold, 0, w * .5f - 79);
    } else {
        c.text(x + 26, y + 25, 15, s.env.clock_label, color, Face::Bold);
    }
    for (int i = 0; i < 4; ++i) c.box(r - 48 + i * 5, y + 21 - i * 2.8f, 3, 4 + i * 2.8f, color, 1);
    c.box(r - 23, y + 13, 22, 12, {color.r, color.g, color.b, .5f}, 3);
    c.box(r - 21, y + 15, 16, 8, color, 1.5f);
    c.box(r, y + 17, 2, 4, color, 1);
}

void handle(Canvas& c, const Frame& f, Color color, Action action = Action::JourneyClose) {
    const float cx = f.x + f.w * .5f, b = f.y + f.h;
    c.box(cx - 54, b - 14, 108, 4.5f, color, 2);
    c.hit(action, 0, cx - 79, b - 30, 158, 30);
}

void badge(Canvas& c, float x, float y, int n) {
    if (n <= 0) return;
    const float w = n < 10 ? 21.f : 29.f;
    c.box(x - w / 2, y - 10.5f, w, 21, coral, 11);
    c.text(x, y + 5, 13, n > 99 ? "99+" : to_string(n), paper, Face::Bold, .5f, w - 4);
}

// Distant blocks, a cable-stayed bridge and light on the lake. Time is the
// rider's clock, including when the story takes over the free-ride sky.
void wallpaper(Canvas& c, const Frame& f, const HudState& s) {
    const auto [x, y, w, h] = f;
    const bool night = s.env.clock_minute < 330 || s.env.clock_minute >= 1140;
    const bool low = s.env.clock_minute < 540 || s.env.clock_minute >= 990;
    const bool wet = s.env.is_rain;
    const Color zenith = rgb(night ? 0x11193e : wet ? 0x26445c : low ? 0x33427b : 0x115694);
    const Color middle = rgb(night ? 0x293e76 : wet ? 0x618092 : low ? 0xa378a0 : 0x61afe0);
    const Color horizon = rgb(night ? 0x8169a1 : wet ? 0xc9d6ce : low ? 0xffbd85 : 0xffdfa9);
    const Color water = rgb(night ? 0x494680 : wet ? 0x738d98 : low ? 0xc37776 : 0x599cbc);
    const Color shore = rgb(night ? 0x16204b : wet ? 0x2e485b : low ? 0x393666 : 0x194874);
    const Color steel = rgb(night ? 0x100f32 : low ? 0x352c55 : 0x123756);
    const Color glow = rgb(night ? 0xffefd4 : 0xfff3bb);
    const float lake = y + h * .452f, sx = x + w * .735f, sy = lake - h * .092f;
    c.gradient(x, y, w, h, zenith, rgb(0x081a32), 34);
    c.gradient(x, y, w, h * .38f, zenith, middle, 34);
    c.gradient(x, y + h * .29f, w, h * .162f, blend_tint(zenith, middle, .763f), horizon);
    c.gradient(x, lake, w, h * .24f, water, shore);
    c.gradient(x, lake + h * .24f, w, y + h - (lake + h * .24f) - 34, shore, rgb(0x081a32));
    if (!wet) {
        for (int i = 4; i > 0; --i) c.disc(sx, sy, w * (.072f + i * .027f), {glow.r, glow.g, glow.b, .07f});
        c.disc(sx, sy, w * (night ? .046f : .071f), glow);
        if (night) {
            for (int i = 0; i < 53; ++i) {
                float a = (i * 83 % 239) / 239.f, b = (i * 67 % 211) / 211.f;
                c.disc(x + 13 + a * (w - 26), y + 42 + b * h * .305f, i % 5 ? .65f : 1.2f, rgb(0xfffff5, .68f));
            }
        }
    }
    for (int i = 0; i < 22; ++i) {
        const float a = (i * 53 % 127) / 127.f, b = (i * 97 % 149) / 149.f;
        float width = w * (.035f + b * .154f);
        c.box(x + 1 + a * (w - width - 2), lake - h * (.036f + .117f * b), width, float(1 + (i % 4)),
              rgb(0xffead7, night ? .045f : .24f), 2);
    }
    const bool bridge=s.ride.map_id.empty() || s.ride.map_id=="whut";
    for (int layer = 0; bridge && layer < 2; ++layer) {
        auto col = blend_tint(horizon, shore, layer ? .66f : .38f);
        for (int i = 0; i < 33; ++i) {
            float u = x + w * i / 33, height = h * (.012f + ((i * 31 + layer * 19) % 61) / 1100.f);
            height *= ((i > 19 && i < 29) ? .46f : 1.f) * (layer ? .78f : 1.f);
            c.rect(u, lake - height, w / 33, height, col);
            if (i % 3 == 1) c.rect(u + 2, lake - height - 3, w / 33 - 4, 4, col);
            if (i % 3 == 0) c.rect(u + 3, lake - height - 7, 1, 8, col);
            if (night || low)
                for (int j = 0; j < 3; ++j)
                    if (height > 7 + j * 5) c.rect(u + 3 + (j % 2) * 3, lake - height + j * 5 + 3, 2, 2, glow);
        }
    }
    for (int i = 0; i < 135; ++i) {
        float u = (i * 37 % 139) / 139.f, v = (i * 61 % 137) / 137.f;
        float width = w * (.011f + (i % 6) * .01f);
        c.box(x + 1 + u * (w - width - 2), lake + v * h * .23f, width, float(i % 3 + 1),
              rgb(i % 2 ? 0xffefe6 : 0x081938, .13f * (1 - v)), 1);
    }
    if (!wet)
        for (int i = 0; i < 38; ++i) {
            float u = i / 38.f, a = (i * 31 % 41) / 41.f;
            float width = (1 - u * .85f) * w * (.03f + .09f * a);
            c.box(sx + ((i * 13 % 37) / 37.f - .5f) * w * .135f - width * .5f, lake + u * h * .191f, width,
                  float(1 + (i % 3)), rgb(0xffefb7, (1 - u) * (night ? .5f : .86f)), 1);
        }
    if(!bridge) draw_skyline(c,s.ride.map_id,x,lake,w,horizon,shore,steel,glow);
    else {
    const float deck = lake - h * .021f;
    for (int j = 0; j < 2; ++j) {
        float tx = x + w * (j ? .618f : .235f), high = h * (j ? .072f : .116f), span = w * (j ? .15f : .218f);
        for (int side : {-1, 1})
            for (int i = 1; i <= 9; ++i)
                c.stroke(tx, deck - high * (.57f + i * .04f), tx + side * span * i / 9, deck, .95f, steel);
        c.box(tx - 2, deck - high - 4, 4, high + 4, steel, 1);
        c.disc(tx, deck - high - 4, 1.65f, rgb(0xff7251));
        c.rect(tx - 3, deck, 6, lake - deck + 4, steel);
        c.rect(tx - 6, lake + 2, 12, 3, steel);
    }
    for (int i = 0; i < 9; ++i) {
        float u = x + w * (i + .5f) / 9;
        c.rect(u, deck, 2, lake - deck, steel);
        c.rect(u + 7, deck - 6, 1, 6, steel);
        c.disc(u + 7.5f, deck - 6, 1.5f, glow);
    }
    c.rect(x, deck, w, 3.5f, steel);
    c.rect(x, deck - 2, w, .9f, steel);
    }
    if (!night && !wet && s.ride.map_id!="shunde2")
        for (int i = 0; i < 5; ++i) {
            const float u = x + w * (.4f + i * .045f), v = sy - h * (.015f + (i * 7 % 5) * .009f);
            const float size = i % 2 ? 3.5f : 5.f;
            c.stroke(u - size, v - 2, u, v + 1, 1.3f, steel);
            c.stroke(u, v + 1, u + size, v - 2.5f, 1.3f, steel);
        }
    if (wet)
        for (int i = 0; i < 92; ++i) {
            const float u = x + 8 + (w - 16) * (i * 29 % 97) / 97.f, v = y + 45 + h * .54f * (i * 53 % 103) / 103.f;
            c.stroke(u, v, u - 3, v + 9, .9f, rgb(0xd6f6ff, .31f));
        }
    // The near bank is in shadow below the reflections.
    c.gradient(x, lake + h * .072f, w, h * .21f, rgb(0x0a1934, 0), rgb(0x091832, .56f));
    c.gradient(x, lake + h * .282f, w, h * .205f, rgb(0x091832, .56f), rgb(0x081a32, 0));
}

// Icons share a footprint. Their silhouettes also work without the labels.
void app_icon(Canvas& c, std::string_view id, float x, float y) {
    auto base = [&](unsigned a, unsigned b) {
        c.box(x - 26, y - 23, 52, 52, rgb(0x071633, .23f), 15);
        c.gradient(x - 27, y - 27, 54, 54, rgb(a), rgb(b), 14);
    };
    if(id=="explore") {
        base(0x27b7b0,0x127987);
        c.disc(x,y,20,paper);
        c.disc(x,y,17,rgb(0x213c5b));
        for(int i=0;i<8;++i) {
            const float t=i*.785398f;
            c.disc(x+14*std::cos(t),y+14*std::sin(t),1.1f,paper);
        }
        for(float d:{-1.f,1.f}) {
            const auto tone=d<0?paper:rgb(0xff8259);
            c.quad(c.point(x-4,y-3,tone),c.point(x+9*d,y-14*d,tone),
                   c.point(x+4,y+3,tone),c.point(x-4,y-3,tone));
        }
        c.disc(x,y,2.4f,rgb(0x2d4564));
    } else if(id=="music") {
        base(0x3bcaaa,0x125d73);
        c.stroke(x-6,y-11,x+13,y-16,6,paper);
        for(int i=0;i<2;++i) {
            const float left=x-7+i*19,cy=y+12-i*5;
            c.stroke(left,cy,left,cy-22,4,paper);
            c.disc(left-4,cy,6,paper);
        }
    } else if(id=="honors") {
        base(0xffb536,0xd44b36);
        for(int i:{-1,1}) c.stroke(x+10*i,y-21,x+2*i,y-3,8,rgb(0x852e39));
        c.disc(x,y+5,15,rgb(0xffe09d));
        c.disc(x,y+5,12,rgb(0xed8c19));
        for(int i=0;i<5;++i) {
            const float t=(i-1.25f)*1.25664f;
            auto ray=[&](float a,float r){return c.point(x+r*std::cos(a),y+5+r*std::sin(a),paper);};
            c.quad(ray(t-.62832f,4.2f),ray(t,9.7f),ray(t+.62832f,4.2f),ray(t,0));
        }
    } else if(id=="community") {
        base(0x6295f8,0x253f9d);
        for(int i:{1,-1}) {
            const float a=x+i*9, b=y+i*3;
            const auto tone=i<0?paper:rgb(0x9df6e1);
            c.disc(a,b-6,7,tone);
            c.box(a-10,b+3,20,11,tone,5);
        }
    } else if(id=="ride-log") {
        base(0x615b92,0x2b2f5a);
        for(int i=0;i<4;++i) {
            const float height=11+i*6;
            c.box(x+i*10-18,y+15-height,6,height,i==3?rgb(0x57f8c0):paper,3);
        }
        c.rect(x-19,y+17,37,1.5f,rgb(0xb1afe4));
    } else if (id == "ride") {
        base(0x284770, 0x11213e);
        for (int i = 0; i < 27; ++i) {
            float t = 3.74f - i * .16f;
            auto color = i < 21 ? rgb(0x63f1b1) : rgb(0xffb250);
            c.stroke(x + 16 * std::cos(t), y + 3 - 16 * std::sin(t), x + 20 * std::cos(t), y + 3 - 20 * std::sin(t), 2, color);
        }
        c.stroke(x - 3, y + 6, x + 10, y - 7, 3, paper);
        c.disc(x, y + 3, 3.5f, paper);
        c.box(x - 8, y + 15, 16, 2, rgb(0x67e6c1), 1);
    } else if (id == "messages" || id == "greet") {
        base(0x55e1ae, 0x08a880);
        c.box(x - 18, y - 14, 36, 27, paper, 12);
        c.quad(c.point(x - 10, y + 9, paper), c.point(x + 2, y + 10, paper),
               c.point(x - 9, y + 18, paper), c.point(x - 9, y + 16, paper));
        for (int i = -1; i <= 1; ++i) c.disc(x + 8 * i, y, 2.5f, rgb(0x17ba85));
    } else if (id == "schedule") {
        base(0xfffefe, 0xdfeaff);
        c.box(x - 27, y - 27, 54, 25, rgb(0xef5157), 13);
        c.rect(x - 27, y - 14, 54, 5, rgb(0xef5157));
        for (float u : {-10.f, 10.f}) c.box(x + u - 2, y - 23, 4, 10, paper, 2);
        c.stroke(x - 11, y + 6, x - 3, y + 14, 4.5f, rgb(0x27447e));
        c.stroke(x - 4, y + 14, x + 12, y - 1, 4.5f, rgb(0x27447e));
    } else if (id == "map") {
        base(0x7edbbb, 0x4cb6ef);
        c.stroke(x - 23, y - 15, x + 23, y + 17, 10, paper);
        c.stroke(x - 23, y - 15, x + 23, y + 17, 6, rgb(0xffc464));
        c.stroke(x + 14, y - 25, x - 13, y + 24, 7, paper);
        auto red = rgb(0xf2454b);
        c.disc(x, y - 4, 12, red);
        c.quad(c.point(x - 10, y + 2, red), c.point(x + 10, y + 2, red), c.point(x, y + 17, red), c.point(x, y + 17, red));
        c.disc(x, y - 4, 5, paper);
    } else if (id == "venues") {
        base(0xffb34a, 0xff642d);
        c.box(x - 15, y - 4, 30, 19, rgb(0xffedc6), 3);
        c.box(x - 10, y + 2, 10, 8, rgb(0xff9955), 1);
        c.box(x + 4, y + 2, 6, 13, rgb(0xaa4820), 1);
        for (int i = -2; i <= 2; ++i) {
            Color col = i % 2 ? rgb(0xff6a45) : paper;
            const float a = x + i * 7;
            c.quad(c.point(x + (i - .5f) * 6, y - 15, col), c.point(x + (i + .5f) * 6, y - 15, col),
                   c.point(a + 3.5f, y - 5, col), c.point(a - 3.5f, y - 5, col));
            c.disc(a, y - 5, 3.5f, col);
        }
    } else {
        base(0x9f91ff, 0x6146df);
        c.box(x - 16, y - 12, 32, 27, rgb(0xdecfff), 5);
        c.box(x - 16, y - 16, 32, 26, paper, 5);
        auto violet_col = rgb(0x7956ed);
        c.quad(c.point(x - 4, y - 10, violet_col), c.point(x + 7, y - 3, violet_col),
               c.point(x - 4, y + 4, violet_col), c.point(x - 4, y + 4, violet_col));
    }
}

void avatar(Canvas& c, std::string_view name, float x, float y, float r, bool mine = false) {
    // A stable contact portrait across the notification, inbox and bubbles.
    unsigned hash = 0;
    for (unsigned char ch : name) hash = hash * 31 + ch;
    constexpr unsigned colors[] = {0xffc867, 0x89d5ce, 0x9cbcff, 0xffacac, 0xc8adfd, 0x9bdeab};
    const auto shade = rgb(colors[hash % 6]), dark = rgb(0x263552);
    c.disc(x, y, r, shade);
    if (mine) {
        c.disc(x, y, r * .69f, rgb(0xffdfa9));
        c.disc(x, y - r * .16f, r * .68f, rgb(0xf88341));
        c.box(x - r * .73f, y - r * .17f, r * 1.46f, r * .51f, dark, r * .2f);
        c.stroke(x - r * .4f, y + r * .18f, x - r * .17f, y - r * .05f, 1.6f, paper);
        c.stroke(x + r * .18f, y + r * .18f, x + r * .41f, y - r * .05f, 1.6f, paper);
        return;
    }
    if (name.ends_with("群")) {
        for (int i : {-1, 1}) {
            const auto color = i < 0 ? rgb(0xfff2da) : paper;
            c.disc(x + r * .31f * i, y - .18f * r, .235f * r, color);
            c.box(x + r * (i * .31f - .29f), y + .12f * r, .58f * r, .37f * r, color, .17f * r);
        }
        return;
    }
    if ((hash >> 1) % 3 == 0) {
        c.disc(x, y + r * .08f, r * .64f, paper);
        c.disc(x - r * .37f, y - r * .42f, r * .23f, paper);
        c.disc(x + r * .37f, y - r * .42f, r * .23f, paper);
        c.disc(x, y + r * .26f, r * .1f, dark);
    } else if ((hash >> 1) % 3 == 1) {
        c.disc(x, y - r * .04f, r * .69f, dark);
        c.box(x - r * .54f, y - r * .32f, r * 1.08f, r * .97f, rgb(0xffddae), r * .47f);
        c.box(x - r * .63f, y - r * .58f, r * .84f, r * .39f, dark, r * .2f);
        c.box(x - r * .13f, y + r * .34f, r * .26f, r * .08f, dark, r * .04f);
    } else {
        c.disc(x, y + r * .01f, r * .64f, rgb(0xfff5cf));
        c.disc(x + r * .16f, y - r * .59f, r * .13f, rgb(0xfff5cf));
        c.box(x - r * .28f, y + r * .12f, r * .56f, r * .23f, rgb(0xfb8b34), r * .12f);
    }
    for (int side : {-1, 1}) c.disc(x + side * r * .27f, y + r * .015f, r * .08f, dark);
}

void weather_icon(Canvas& c, float x, float y, bool rain, bool night) {
    if (rain) {
        c.disc(x - 3, y - 2, 5, paper);
        c.box(x - 9, y - 3, 18, 7, paper, 3.5f);
        for (int i = -1; i <= 1; ++i) c.stroke(x + i * 5, y + 6, x + i * 5 - 2, y + 10, 1.5f, rgb(0xb7efff));
    } else if (night) {
        c.disc(x, y, 8, rgb(0xffedab));
        c.disc(x + 3, y - 3, 7, rgb(0x263766));
    } else {
        c.disc(x, y, 5, rgb(0xffdd80));
        for (int i = 0; i < 8; ++i) {
            float a = i * float(kPi) * .25f;
            c.stroke(x + 7 * std::cos(a), y + 7 * std::sin(a), x + 10 * std::cos(a), y + 10 * std::sin(a), 1.5f, rgb(0xffdd80));
        }
    }
}

void home(Canvas& c, const HudState& s, const JourneyView& view, JourneyLayout& layout) {
    const auto f = frame(c);
    const auto [x, y, w, h] = f;
    const float cx = x + w * .5f, right = x + w, bottom = y + h;
    const auto& page = view.page;
    wallpaper(c, f, s);
    status(c, s, f, paper, true);
    c.box(right - 71, y + 39, 54, 30, rgb(0x071634, .36f), 15);
    c.text(right - 44, y + 59, 14, "收起", paper, Face::Bold, .5f);
    c.hit(Action::JourneyClose, 0, right - 83, y + 31, 78, 46);

    const int n = int(page.rows.size());
    layout.sheets.assign(n, 0);
    layout.pages = 1;
    layout.sheet = 0;
    layout.reveal = false;
    int ride = -1, messages = -1;
    std::vector<int> dock, tools, others;
    for (int i = 0; i < n; ++i) {
        const auto& id = page.rows[i].id;
        if (id == "ride") ride = i;
        if (id == "messages") messages = i;
        if (id == "ride" || id == "venues" || id == "map" || id == "story") dock.push_back(i);
        else if(id=="explore" || id=="honors" || id=="community" || id=="ride-log" || id=="music") tools.push_back(i);
        else others.push_back(i);
    }
    const bool night = s.env.clock_minute < 330 || s.env.clock_minute >= 1140;
    const float base = y + h * .209f;
    c.text(cx, base, std::min(78.f, h * .105f), s.env.clock_label, paper, Face::Display, .5f, w - 76);
    // The date already includes the time in the journal. On the desktop the
    // time is the clock itself, so display only the weekday here.
    constexpr const char* days[] = {"星期一", "星期二", "星期三", "星期四", "星期五", "星期六", "星期日"};
    string date = page.phone.weekday < 0 ? page.subtitle : days[page.phone.weekday];
    string label = date + "   " + weather_text(s) + "   " + s.env.wind_speed;
    float length = std::min(c.measure(label, 16, Face::Bold), w - 74);
    const float row = base + 30;
    c.box(cx - length / 2 - 27, row - 23, length + 54, 32, rgb(0x0a264b, .32f), 16);
    weather_icon(c, cx - length / 2 - 5, row - 7, s.env.is_rain, night);
    c.text(cx - length / 2 + 12, row - 1, 16, label, paper, Face::Bold, 0, w - 74);

    const int rows=(!others.empty())+(!tools.empty());
    const float pitch=h>680?104:92,dock_y=bottom-84,top_y=dock_y-rows*pitch;
    const float card_height = h > 650 ? 82.f : 68.f;
    const float card=top_y-(rows?45:72)-card_height;
    const float l = x + 19, inner = w - 38;
    c.box(l, card + 3, inner, card_height, rgb(0x041328, .2f), 23);
    c.gradient(l, card, inner, card_height, rgb(0xfffffe, .97f), rgb(0xe2effc, .94f), 23);
    const float mid = card + card_height * .5f;
    if (messages >= 0 && !page.phone.preview.empty()) {
        avatar(c, page.phone.sender, l + 38, mid, 22);
        c.text(l + 71, mid - 5, 16, page.phone.sender, text, Face::Bold, 0, inner - 159);
        c.text(l + inner - 17, mid - 5, 13, page.rows[messages].detail, muted, Face::Body, 1, 76);
        c.text(l + 71, mid + 19, 15, preview(c, page.phone.preview, 15, inner - 88), text);
        c.hit(Action::PhoneNotice, 0, l, card, inner, card_height);
    } else if (ride >= 0) {
        const string data[] = {fmt("%.1f", std::abs(s.ride.speed_kmh)), fmt("%.2f", s.ride.trip_km),
                               fmt("%.0f%%", s.ride.energy01 * 100)};
        const char* units[] = {"时速 km/h", "里程 km", s.ride.vehicle == VehicleId::Bike ? "体力" : "能量"};
        float col = inner / 3;
        for (int i = 0; i < 3; ++i) {
            float u = l + col * (i + .5f);
            if (i) c.rect(u - col * .5f, mid - 17, 1, 34, rgb(0xc8d7e5));
            c.text(u, mid - 6, 13, units[i], muted, Face::Bold, .5f, col - 6);
            c.text(u, mid + 21, 23, data[i], i == 2 ? mint : text, Face::Bold, .5f, col - 6);
        }
        c.hit(Action::JourneyPick, ride, l, card, inner, card_height);
    }
    c.gradient(x + 12, bottom - 132, w - 24, 102, rgb(0xc3dafe, .27f), rgb(0xabbce6, .16f), 28);
    auto draw_row = [&](const std::vector<int>& apps, float cy) {
        if (apps.empty()) return;
        const float step = std::min(105.f, (w - 34) / float(apps.size()));
        for (int j = 0; j < int(apps.size()); ++j) {
            const int i = apps[j];
            const auto& item = page.rows[i];
            const float a = cx + (j - (apps.size() - 1) * .5f) * step;
            if (i == view.focus && (!s.input.touch_ui || view.key_focus || s.input.controller))
                c.box(a - 30, cy - 30, 60, 60, paper, 17);
            app_icon(c, item.id, a, cy);
            badge(c, a + 22, cy - 23, item.badge);
            c.text(a, cy + 47, 14, item.title, paper, Face::Bold, .5f, step - 3);
            if (item.enabled) c.hit(Action::JourneyPick, i, a - step / 2, cy - 39, step, 88);
        }
    };
    draw_row(tools, top_y);
    draw_row(others, dock_y-pitch);
    draw_row(dock, dock_y);
    handle(c, f, paper);
}

// Only the blocks at the two edges need clipping. Preserve the font atlas UVs
// and antialiased stroke coverage, including on the diagonal of a triangle.
void clip_edge(Canvas& c, std::size_t first, float top, float bottom) {
    auto point_at = [](HudVertex a, HudVertex b, float y) {
        float t = (y - a.y) / (b.y - a.y);
        return HudVertex{a.x + (b.x - a.x) * t, y, a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                         a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
    };
    const float bounds[] = {1.f - 2.f * top / c.h, 1.f - 2.f * bottom / c.h};
    std::vector<HudVertex> part(c.verts.begin() + std::ptrdiff_t(first), c.verts.end());
    c.verts.resize(first);
    for (std::size_t i = 0; i < part.size(); i += 3) {
        HudVertex a[6] = {part[i], part[i + 1], part[i + 2]}, b[6];
        int count = 3;
        for (int side = 0; side < 2 && count; ++side) {
            auto inside = [&](HudVertex p) { return side ? p.y >= bounds[side] : p.y <= bounds[side]; };
            int n = 0;
            for (int j = 0; j < count; ++j) {
                auto u = a[j], v = a[(j + 1) % count];
                if (inside(u)) b[n++] = u;
                if (inside(u) != inside(v)) b[n++] = point_at(u, v, bounds[side]);
            }
            count = n;
            std::copy_n(b, n, a);
        }
        for (int j = 2; j < count; ++j) c.verts.insert(c.verts.end(), {a[0], a[j - 1], a[j]});
    }
}

void pin(Canvas& c, float x, float y, Color color) {
    c.disc(x, y - 3, 7.5f, color);
    c.quad(c.point(x - 6, y + 1, color), c.point(x + 6, y + 1, color),
           c.point(x, y + 10, color), c.point(x, y + 10, color));
    c.disc(x, y - 3, 3, paper);
}

void offer(Canvas& c, const HandsetContent::Offer& item, float x, float y, float w) {
    const Color chocolate = rgb(0x70361c);
    c.gradient(x, y, w, 102, rgb(0xffedbd), rgb(0xffd4a5), 18);
    c.box(x + 14, y + 12, 65, 19, rgb(0xfffbef, .85f), 10);
    c.text(x + 46, y + 26, 12, "店铺推荐", amber, Face::Bold, .5f);
    c.text(x + 15, y + 58, 22, item.item, chocolate, Face::Bold, 0, w - 130);
    c.text(x + 15, y + 84, 14, item.shop + "    " + item.price, amber, Face::Bold, 0, w - 120);
    // A takeaway cup, a citrus wheel and ice. Its close target is separate
    // from the shop list and has no purchase or navigation action.
    const float a = x + w - 82, b = y + 54;
    c.disc(a, b - 1, 39, rgb(0xffbf72));
    c.box(a - 31, b + 28, 63, 6, rgb(0xd47a3f, .46f), 3);
    if (!item.coffee) c.stroke(a - 2, b - 7, a + 11, b - 44, 5, rgb(0x266c5a));
    c.quad(c.point(a - 21, b - 22, paper), c.point(a + 21, b - 22, paper),
           c.point(a + 16, b + 29, paper), c.point(a - 16, b + 29, paper));
    if (item.coffee) {
        c.box(a - 23, b - 25, 46, 7, chocolate, 3);
        c.box(a - 19, b - 29, 38, 7, chocolate, 3);
        c.box(a - 19, b - 8, 38, 22, rgb(0xd7a474), 3);
        c.disc(a, b + 3, 8, chocolate);
        c.stroke(a - 4, b + 8, a + 4, b - 2, 2, paper);
        for (int i : {-1, 1}) c.stroke(a + i * 6, b - 33, a + i * 6 + 3, b - 42, 2, paper);
    } else {
        auto juice = rgb(0xf88539);
        c.quad(c.point(a - 18, b - 12, juice), c.point(a + 18, b - 12, juice),
               c.point(a + 13, b + 26, juice), c.point(a - 13, b + 26, juice));
        c.box(a - 24, b - 24, 48, 6, rgb(0xfffcdf), 3);
        c.box(a - 12, b - 10, 11, 12, rgb(0xffe699, .93f), 3);
        c.box(a + 4, b - 6, 9, 10, rgb(0xffdc95), 3);
        c.box(a - 11, b + 10, 11, 10, rgb(0xffc96a), 3);
        c.disc(a + 17, b + 16, 15, rgb(0xffeca1));
        c.disc(a + 17, b + 16, 12, rgb(0xffac23));
        for (int i = 0; i < 8; ++i) {
            const float t = float(kPi) * i / 4;
            c.stroke(a + 17, b + 16, a + 17 + std::cos(t) * 12, b + 16 + std::sin(t) * 12, 1.4f, paper);
        }
    }
    const float close = x + w - 22;
    c.disc(close, y + 22, 12, rgb(0xffffff, .74f));
    for (int d : {-1, 1}) c.stroke(close - 4, y + 22 + d * 4, close + 4, y + 22 - d * 4, 1.8f, chocolate);
}

void cover(Canvas& c, const JourneyPage& page, float x, float y, float w) {
    c.gradient(x, y, w, 121, rgb(0x6578e5), rgb(0x5642ad), 19);
    const float base = y + 91;
    c.disc(x + w - 69, y + 42, 24, rgb(0xffdc99));
    for (int i = 0; i < 10; ++i) {
        const float u = x + w - 125 + i * 12, v = base - 21 - i % 4 * 8;
        c.rect(u, v, 12, base - v, rgb(0x9898e8));
    }
    const float a = x + w - 82;
    const auto wall = rgb(0xffbd9d), windows = rgb(0x8a577d);
    c.rect(a - 43, base - 32, 94, 32, wall);
    c.rect(a - 11, base - 52, 31, 52, wall);
    c.rect(a - 14, base - 55, 37, 4, rgb(0xffedd0));
    for (int i = 0; i < 9; ++i)
        for (int j = 0; j < 2; ++j) c.box(a - 39 + i * 10, base - 26 + j * 13, 5, 8, windows, 1);
    c.disc(a + 4, base - 41, 7, paper);
    c.stroke(a + 4, base - 41, a + 4, base - 46, 1.6f, windows);
    c.stroke(a + 4, base - 41, a + 8, base - 40, 1.6f, windows);
    for (int i = 0; i < 14; ++i) c.disc(a - 49 + i * 9, base + 2, float(7 + i % 4), rgb(0x363479));
    c.box(a - 55, base + 2, 129, 8, rgb(0x363479), 3);
    c.text(x + 18, y + 47, 23, "校园故事", paper, Face::Bold);
    c.text(x + 18, y + 76, 14, page.subtitle, rgb(0xf1eeff), Face::Body, 0, w - 154);
}

void dashboard(Canvas& c, const HudState& s, float x, float y, float w) {
    c.gradient(x, y, w, 214, rgb(0x183753), rgb(0x0b2339), 20);
    const float mid = x + w / 2, cy = y + 122;
    for (int i = 0; i <= 50; ++i) {
        float a = float(kPi) * (1 - i / 50.f);
        auto col = i / 50.f <= s.ride.energy01 ? rgb(0x60efb8) : rgb(0x345169);
        const float d = i % 5 == 0 ? 81.f : 87.f;
        c.stroke(mid + d * std::cos(a), cy - d * std::sin(a), mid + 95 * std::cos(a), cy - 95 * std::sin(a), 3, col);
    }
    c.text(mid, y + 104, 48, fmt("%.1f", std::abs(s.ride.speed_kmh)), paper, Face::Display, .5f, 134);
    c.text(mid, y + 127, 15, "km/h", rgb(0xbacee1), Face::Bold, .5f);
    c.text(mid, y + 155, 15, s.ride.vehicle == VehicleId::Bike ? "体力" : "能量", rgb(0xbacee1), Face::Bold, .5f);
    c.text(mid, y + 190, 29, fmt("%.0f%%", 100 * s.ride.energy01), rgb(0x60efb8), Face::Display, .5f);
    const string values[] = {fmt("%.2f km", s.ride.trip_km), fmt("%.1f%%", s.ride.grade * 100), s.env.wind_speed,
                             weather_text(s)};
    const char* names[] = {"本程里程", "坡度", "风速", "天气"};
    for (int i = 0; i < 4; ++i) {
        float u = x + i % 2 * (w + 10) * .5f, v = y + 225 + (i / 2) * 87;
        c.box(u, v, (w - 10) / 2, 78, paper, 15);
        c.text(u + 14, v + 27, 14, names[i], muted);
        c.text(u + 14, v + 59, 21, values[i], text, Face::Bold, 0, w / 2 - 32);
    }
}

// Content heights and hit regions come from the same wrapped rows.
struct Block {
    enum Kind { Cover, Meter, Offer, Receipt, NearbyHeading, Note, Calendar, Mornings, Bubble, ReplyHeading, Row };
    Kind kind;
    float y, height;
    int index;
    std::vector<std::string_view> lines;
    int side = 0; // Two short replies can share one line.
};

bool quick_reply(const JourneyRow& row) {
    return row.id.starts_with("reply:") || row.id.starts_with("choice:");
}

std::vector<Block> layout_blocks(const JourneyPage& page, float width, float& height) {
    const auto& phone = page.phone;
    const auto app = phone.app;
    const bool chat = app == App::Chat, inbox = app == App::Inbox, nearby = app == App::Nearby;
    std::vector<Block> blocks;
    height = 12;
    auto add = [&](Block::Kind kind, float h, int index = -1, float gap = 10) -> Block& {
        blocks.push_back({kind, height, h, index, {}});
        height += h + gap;
        return blocks.back();
    };
    if (app == App::Stories) add(Block::Cover, 121);
    if (app == App::Ride) add(Block::Meter, 390);
    if (nearby && !phone.offer.item.empty()) add(Block::Offer, 102);
    if (nearby && !phone.receipts.empty()) add(Block::Receipt, 34 + float(phone.receipts.size()) * 50);
    if (app == App::Schedule && phone.weekday >= 0) add(Block::Calendar, 51);
    if (app == App::Week) add(Block::Mornings, 55 * float(phone.mornings.size()) + 46);
    if (chat) {
        auto message = [&](std::string_view body, bool stamp, int index) {
            auto lines = letter_lines(body, width - 90, 16, Face::Body, true);
            auto h = std::max(41.f, 18 + 22.f * float(lines.size())) + (stamp ? 32 : 0);
            add(Block::Bubble, h, index, 12).lines = std::move(lines);
        };
        if (phone.bubbles.empty()) message(page.body, false, -1);
        for (int i = 0; i < int(phone.bubbles.size()); ++i) {
            auto& b = phone.bubbles[i];
            message(b.text, !b.stamp.empty(), i);
        }
    } else if (!page.body.empty() && app != App::Week && app != App::Ride && phone.receipts.empty()) {
        auto lines = letter_lines(page.body, width - 32, 16, Face::Body, true);
        float h = 28 + 23 * float(lines.size());
        add(Block::Note, h).lines = std::move(lines);
    }
    if (nearby && !page.rows.empty()) add(Block::NearbyHeading, 30, -1, 4);
    // Show a shared location in the conversation, then the reply tray. Keep
    // the original row indices for the controller and story command checks.
    if (chat)
        for (int i = 0; i < int(page.rows.size()); ++i)
            if (page.rows[i].id.starts_with("place")) add(Block::Row, 66, i);
    for (int i = 0; i < int(page.rows.size()); ++i) {
        const auto& row = page.rows[i];
        if (inbox) { add(Block::Row, 78, i, 0); continue; }
        if (nearby) { add(Block::Row, 65, i, 0); continue; }
        if (chat && row.id.starts_with("place")) continue;
        const bool reply = chat && quick_reply(row);
        if (reply) {
            auto same = [&](int j) {
                return j >= 0 && j < int(page.rows.size()) && quick_reply(page.rows[j]) && page.rows[j].detail == row.detail;
            };
            if (!same(i - 1)) add(Block::ReplyHeading, 30, i, 3);
            const auto fits = [&](int j) {
                return letter_lines(page.rows[j].title, (width - 10) * .5f - 46, 16, Face::Bold, true).size() == 1;
            };
            if (same(i + 1) && fits(i) && fits(i + 1)) {
                auto& first = add(Block::Row, 49, i, 8);
                first.side = -1;
                first.lines = {row.title};
                auto second = first;
                second.side = 1;
                second.index = ++i;
                second.lines = {page.rows[i].title};
                blocks.push_back(std::move(second));
                continue;
            }
        }
        auto lines = letter_lines(row.title, width - (row.id == "back" ? 42 : chat ? 62 : 82), 16, Face::Bold, true);
        float h = (row.detail.empty() || reply ? 29 : 45) + 22 * float(std::max<std::size_t>(1, lines.size()));
        add(Block::Row, h, i, chat ? 9.f : 6.f).lines = std::move(lines);
    }
    height += 6;
    return blocks;
}

void bubble(Canvas& c, const JourneyPage& p, const Block& b, float x, float y, float w) {
    const auto* note = b.index >= 0 ? &p.phone.bubbles[b.index] : nullptr;
    const bool mine = note && note->mine;
    float h = b.height;
    if (note && !note->stamp.empty()) {
        c.text(x + w * .5f, y + 20, 13, note->stamp, muted, Face::Body, .5f, w - 12);
        y += 32;
        h -= 32;
    }
    float width = 22;
    for (auto line : b.lines) width = std::max(width, c.measure(line, 16, Face::Body));
    width += 26;
    const float left = mine ? x + w - 45 - width : x + 45;
    const auto color = mine ? rgb(0x9aedc6) : paper;
    avatar(c, mine ? "我" : p.title, mine ? x + w - 18 : x + 18, y + 19, 18, mine);
    c.box(left, y + 1.5f, width, h, rgb(0x172c42, .055f), 14);
    c.box(left, y, width, h, color, 14);
    const float a = mine ? left + width : left, d = mine ? 1.f : -1.f;
    c.quad(c.point(a - d * 3, y + 11, color), c.point(a + d * 5, y + 17, color),
           c.point(a - d * 3, y + 24, color), c.point(a - d * 3, y + 24, color));
    float base = y + 26;
    for (auto line : b.lines) {
        c.text(left + 13, base, 16, line, text);
        base += 22;
    }
}

void calendar(Canvas& c, const HandsetContent& phone, float x, float y, float w, bool week) {
    if (week) {
        c.box(x, y, w, 55 * float(phone.mornings.size()) + 46, paper, 17);
        for (int i = 0; i < int(phone.mornings.size()); ++i) {
            const bool today = i == phone.weekday;
            const float u = y + i * 55;
            if (today) c.box(x + 5, u + 5, w - 10, 46, rgb(0xeaf2ff), 12);
            c.text(x + 17, u + 34, 16, today ? "今天" : weekdays[i], today ? action_blue : muted, Face::Bold);
            c.text(x + 68, u + 34, 16, phone.mornings[i], today ? action_blue : text, Face::Bold, 0, w - 82);
            if (i != 6 && !today) c.rect(x + 68, u + 54, w - 82, 1, divider);
        }
        c.text(x + 15, y + 55 * float(phone.mornings.size()) + 26, 14, phone.week_note, muted, Face::Body, 0, w - 30);
    } else {
        c.box(x, y, w, 51, paper, 15);
        for (int i = 0; i < 7; ++i) {
            const float a = x + w / 7 * (i + .5f);
            const bool today = i == phone.weekday;
            if (today) c.box(a - 19, y + 6, 38, 39, action_blue, 12);
            c.text(a, y + 31, 15, weekdays[i], today ? paper : muted, Face::Bold, .5f);
        }
    }
}

void summary(Canvas& c, const JourneyPage& p, const Block& b, float x, float y, float w) {
    const auto app = p.phone.app;
    const bool schedule = app == App::Schedule, place = app == App::Place, recap = app == App::Recap;
    const bool color = schedule || place || recap;
    if (color)
        c.gradient(x, y, w, b.height, place ? rgb(0x138572) : recap ? rgb(0x554891) : rgb(0x3774e6),
                   place ? rgb(0x076456) : recap ? rgb(0x382d64) : rgb(0x234aba), 17);
    else
        c.box(x, y, w, b.height, paper, 16);
    float base = y + 30;
    for (int i = 0; i < int(b.lines.size()); ++i) {
        const bool lead = !i && color;
        c.text(x + 16, base, 16, b.lines[i], color ? (lead ? paper : rgb(0xf1f6ff)) : text,
               lead ? Face::Bold : Face::Body, 0, w - 32);
        base += 23;
    }
}

void contact(Canvas& c, const JourneyRow& row, float x, float y, float w, bool focus) {
    c.box(x, y, w, 78, focus ? rgb(0xe1f5f0) : paper, focus ? 12.f : 0.f);
    avatar(c, row.title, x + 31, y + 39, 23);
    c.text(x + 65, y + 32, 17, preview(c, row.title, 17, w - 127, Face::Bold), text, Face::Bold);
    c.text(x + w - 10, y + 30, 13, row.stamp, muted, Face::Body, 1);
    c.text(x + 65, y + 57, 15, preview(c, row.detail, 15, w - (row.badge ? 111 : 78)), muted);
    badge(c, x + w - 21, y + 52, row.badge);
    c.rect(x + 65, y + 77, w - 75, 1, divider);
}

void ledger(Canvas& c, const HandsetContent& phone, float x, float y, float w) {
    c.box(x, y, w, 34 + 50 * float(phone.receipts.size()), paper, 16);
    c.text(x + 15, y + 24, 14, "最近消费", muted, Face::Bold);
    float at = y + 29;
    for (const auto& receipt : phone.receipts) {
        c.text(x + 15, at + 19, 16, preview(c, receipt.item, 16, w - 107, Face::Bold), text, Face::Bold);
        c.text(x + 15, at + 40, 13, preview(c, receipt.shop, 13, w - 105), muted);
        c.text(x + w - 15, at + 29, 18, receipt.price, amber, Face::Bold, 1, 75);
        at += 50;
    }
}

void shop(Canvas& c, const JourneyRow& row, float x, float y, float w, bool focus) {
    c.box(x, y, w, 65, focus ? rgb(0xffedd9) : paper, focus ? 13.f : 0.f);
    c.disc(x + 26, y + 32, 18, rgb(0xffeedc));
    pin(c, x + 26, y + 32, amber);
    c.text(x + 54, y + 28, 16, preview(c, row.title, 16, w - 144, Face::Bold), text, Face::Bold);
    c.text(x + 54, y + 50, 13, preview(c, row.detail, 13, w - 64), muted);
    c.text(x + w - (row.enabled ? 29 : 12), y + 28, 13, row.stamp, muted, Face::Body, 1, 62);
    if (row.enabled) c.chevron(x + w - 14, y + 31, 1, amber);
    c.rect(x + 55, y + 64, w - 69, 1, divider);
}

void row_icon(Canvas& c, std::string_view id, float x, float y, Color color) {
    c.disc(x, y, 17, {color.r, color.g, color.b, .10f});
    if (id.starts_with("place") || id == "map") pin(c, x, y, color);
    else if (id == "week" || id == "schedule") {
        c.box(x - 9, y - 8, 18, 17, color, 4);
        c.rect(x - 7, y - 2, 14, 9, paper);
        for (int i : {-1, 1}) c.box(x + i * 4 - 1, y - 10, 2, 5, color, 1);
        c.box(x - 4, y + 1, 4, 4, color, 1);
    } else if (id == "messages" || id == "inbox") {
        c.box(x - 10, y - 8, 20, 15, color, 5);
        c.stroke(x - 3, y + 5, x - 6, y + 10, 3, color);
        for (int i = -1; i <= 1; ++i) c.disc(x + i * 5, y, 1.4f, paper);
    } else if (id == "yes") {
        c.stroke(x - 8, y, x - 2, y + 6, 2.5f, color);
        c.stroke(x - 2, y + 6, x + 8, y - 6, 2.5f, color);
    } else if (id == "exit" || id == "restart" || id.starts_with("cancel-")) {
        for (int d : {-1, 1}) c.stroke(x - 6, y + d * 6, x + 6, y - d * 6, 2.5f, color);
    } else if (id.starts_with("trip:")) {
        c.disc(x, y, 10, color);
        c.disc(x, y, 8, paper);
        c.stroke(x, y, x, y - 6, 2, color);
        c.stroke(x, y, x + 4, y + 3, 2, color);
    } else {
        c.quad(c.point(x - 5, y - 8, color), c.point(x + 8, y, color),
               c.point(x - 5, y + 8, color), c.point(x - 5, y + 8, color));
    }
}

void option(Canvas& c, const JourneyRow& row, const Block& b, float x, float y, float w, Color color,
            bool focus, bool chat) {
    const bool back = row.id == "back", place = row.id.starts_with("place");
    const bool reply = chat && quick_reply(row);
    const bool alert = row.id == "restart" || row.id == "exit" || row.id.starts_with("cancel-");
    if (alert) color = rgb(0xc43f4f);
    const float mid = y + b.height * .5f;
    if (focus) c.box(x - 1, y - 1, w + 2, b.height + 2, color, 15);
    c.box(x, y, w, b.height, focus ? blend_tint(paper, color, .075f) : back ? rgb(0xffffff, .49f) : paper, 14);
    if (back) {
        c.text(x + w * .5f, mid + 6, 16, row.title, color, Face::Bold, .5f, w - 30);
        return;
    }
    if (chat && place) {
        // A shared pin opens the actual map/place screen. Showing it commits
        // neither the route nor a story reply.
        c.box(x + 10, y + 9, 51, 48, rgb(0xcae9d9), 10);
        c.stroke(x + 13, y + 17, x + 56, y + 46, 6, paper);
        c.stroke(x + 49, y + 12, x + 25, y + 54, 6, paper);
        pin(c, x + 36, y + 31, rgb(0xf05545));
        c.text(x + 73, y + 29, 16, row.detail, text, Face::Bold, 0, w - 104);
        c.text(x + 73, y + 50, 14, row.title, muted);
        c.chevron(x + w - 17, mid, 1, color);
        return;
    }
    float left = x + (chat ? 14 : 53);
    if (!chat) row_icon(c, row.id, x + 26, mid, color);
    float base = y + (row.detail.empty() || reply ? 31 : 26);
    for (auto line : b.lines) {
        c.text(left, base, 16, line, !row.enabled ? muted : reply || alert ? color : text, Face::Bold);
        base += 22;
    }
    if (!reply) c.text(left, base - 1, 14, row.detail, muted, Face::Body, 0, x + w - left - 36);
    if (row.enabled) {
        if (reply) {
            c.disc(x + w - 23, mid, 12, color);
            c.stroke(x + w - 29, mid, x + w - 17, mid, 1.8f, paper);
            c.chevron(x + w - 20, mid, 1, paper);
        } else {
            c.chevron(x + w - 18, mid, 1, focus ? color : muted);
        }
    }
}

// The scroll viewport also reports off-screen choices to keyboard, controller
// and accessibility checks. Enter cannot dispatch a row hidden behind chrome.
void app(Canvas& c, const HudState& s, const JourneyView& view, JourneyLayout& layout) {
    const auto f = frame(c);
    const auto [x, y, w, h] = f;
    const auto& p = view.page;
    const auto& phone = p.phone;
    const auto kind = phone.app;
    const bool inbox = kind == App::Inbox, chat = kind == App::Chat, nearby = kind == App::Nearby;
    const Color theme = inbox || chat || kind == App::Place || kind == App::Ride ? mint
                      : nearby ? amber : kind == App::Stories || kind == App::Workshop || kind == App::Recap ? violet : action_blue;
    const Color background = chat ? rgb(0xeef2f5) : inbox ? paper : nearby ? rgb(0xf8f5f1) : rgb(0xf1f4f9);
    const float cx = x + w / 2, l = x + 14, inner = w - 28;
    const bool subtitle = !p.subtitle.empty() && kind != App::Stories && !(phone.weekday >= 0 && (chat || inbox));
    const float top = y + (subtitle ? 109 : 86);
    float height;
    auto blocks = layout_blocks(p, inner, height);
    const bool overflow = height > y + h - 32 - top;
    const float bottom = y + h - (overflow ? 70 : 32);
    const float space = bottom - top;
    if (chat && height < space) {
        bool tray = false;
        for (auto& b : blocks) {
            if (b.kind == Block::ReplyHeading || (b.kind == Block::Row && p.rows[b.index].id == "back")) tray = true;
            if (tray) b.y += space - height;
        }
    }
    layout.has_scroll = true;
    auto& scroll = layout.scroll;
    scroll.left = x / c.w;
    scroll.right = (x + w) / c.w;
    scroll.top = top / c.h;
    scroll.bottom = bottom / c.h;
    scroll.canvas_height = c.h;
    scroll.limit = std::max(0.f, height - space);
    scroll.stride = space - 84;
    // Open a long conversation on the most recent exchange, keeping its
    // first reply visible. Imported long-form letters still open at the start.
    if (!scroll.opened && chat && phone.bubbles.size() > 1) {
        for (const auto& b : blocks)
            if (b.kind == Block::Row) {
                scroll.offset = std::max(0.f, b.y + b.height + 74 - space);
                break;
            }
    }
    scroll.opened = true;
    if (layout.reveal)
        for (const auto& b : blocks)
            if (b.kind == Block::Row && b.index == view.focus) {
                if (b.height + 6 >= space || b.y + b.height > scroll.offset + space)
                    scroll.offset = b.y + b.height + 6 - space;
                else if (b.y < scroll.offset)
                    scroll.offset = b.y - 6;
                scroll.refocus = false;
            }
    layout.reveal = false;
    scroll.offset = std::clamp(scroll.offset, 0.f, scroll.limit);
    const bool up = scroll.offset > 0, down = scroll.offset < scroll.limit;
    layout.sheet = int(std::ceil(scroll.offset / scroll.stride));
    layout.pages = layout.sheet + 1 + int(std::ceil((scroll.limit - scroll.offset) / scroll.stride));
    layout.sheets.assign(p.rows.size(), layout.sheet);
    c.box(x, y, w, h, background, 34);
    c.box(x, y, w, top - y, paper, 34);
    c.rect(x, top - 35, w, 35, paper);
    status(c, s, f, text);
    c.chevron(x + 26, y + 62, -1, theme);
    c.hit(Action::Back, 0, x, y + 38, 55, 46);
    c.text(cx, y + 69, 20, preview(c, p.title, 20, w - 136, Face::Bold), text, Face::Bold, .5f);
    c.text(x + w - 18, y + 67, 15, "收起", theme, Face::Bold, 1);
    c.hit(Action::JourneyClose, 0, x + w - 64, y + 38, 64, 46);
    if (subtitle) c.text(cx, y + 95, 14, p.subtitle, muted, Face::Body, .5f, w - 27);
    c.rect(x, top - 1, w, 1, divider);
    int first_visible = -1;
    for (const auto& b : blocks) {
        const float at = top + b.y - scroll.offset, end = at + b.height;
        const float a = std::max(at, top), z = std::min(end, bottom);
        const bool row = b.kind == Block::Row;
        const bool tappable = z - a >= std::min(36.f, b.height) && end <= bottom + .01f;
        if (row) {
            if (!tappable) layout.sheets[b.index] += end > bottom ? 1 : -1;
            else if (first_visible < 0 && p.rows[b.index].enabled) first_visible = b.index;
        }
        if (z <= a) continue;
        const auto begin = c.verts.size();
        switch (b.kind) {
        case Block::Cover: cover(c, p, l, at, inner); break;
        case Block::Meter: dashboard(c, s, l, at, inner); break;
        case Block::Calendar:
        case Block::Mornings: calendar(c, phone, l, at, inner, b.kind == Block::Mornings); break;
        case Block::Note: summary(c, p, b, l, at, inner); break;
        case Block::Offer:
            offer(c, phone.offer, l, at, inner);
            if (at + 22 >= top && at + 22 < bottom)
                c.hit(Action::HideOffer, 0, l + inner - 44, a, 44, std::min(at + 44, bottom) - a);
            break;
        case Block::Receipt: ledger(c, phone, l, at, inner); break;
        case Block::NearbyHeading:
            c.text(l + 5, at + 20, 15, "附近地点", text, Face::Bold);
            c.text(l + inner - 6, at + 20, 13, p.rows.front().enabled ? "点选导航" : "剧情中仅查看", muted, Face::Body, 1);
            break;
        case Block::Bubble: bubble(c, p, b, l, at, inner); break;
        case Block::ReplyHeading: {
            const auto& caption = p.rows[b.index].detail;
            c.text(l + 4, at + 22, 14, caption.empty() ? "快捷回复" : caption, muted, Face::Bold, 0, inner - 8);
            break;
        }
        case Block::Row: {
            const float width = b.side ? (inner - 10) * .5f : inner;
            const float left = b.side > 0 ? l + width + 10 : l;
            const auto& item = p.rows[b.index];
            const bool focus = item.enabled && (scroll.refocus ? first_visible : view.focus) == b.index &&
                               (!s.input.touch_ui || view.key_focus || s.input.controller);
            if (inbox) contact(c, item, l, at, inner, focus);
            else if (nearby) shop(c, item, l, at, inner, focus);
            else option(c, item, b, left, at, width, theme, focus, chat);
            if (item.enabled && tappable) c.hit(Action::JourneyPick, b.index, left, a, width, z - a);
            break;
        }
        }
        if (at < top + 2 || end > bottom - 2) clip_edge(c, begin, top, bottom);
    }
    if (scroll.refocus && first_visible >= 0) layout.focus = first_visible;
    scroll.refocus = false;
    if (overflow) {
        const float thumb = std::max(24.f, space * space / height);
        c.box(x + w - 6, top + (space - thumb) * scroll.offset / scroll.limit, 3, thumb, rgb(0x405677, .39f), 1.5f);
        c.rect(x, bottom, w, 1, divider);
        auto control = [&](int dir, bool active) {
            const float a = cx + dir * 45, v = bottom + 21;
            const Color col = active ? theme : rgb(0xb3c1cc);
            c.stroke(a - 7, v - dir * 3, a, v + dir * 4, 2, col);
            c.stroke(a, v + dir * 4, a + 7, v - dir * 3, 2, col);
            if (active) c.hit(Action::JourneyTurn, dir, a - 36, bottom, 72, 40);
        };
        control(-1, up);
        control(1, down);
    }
    handle(c, f, text, Action::PhoneDesktop);
}
// Shared by portrait and landscape. The phone stays in the existing safe area.
void music(Canvas& c,const HudState& s,const JourneyView& v,JourneyLayout& layout) {
    const auto f=frame(c);
    const auto [x,y,w,h]=f;
    const auto& p=v.page;
    const auto& m=s.music;
    const float cx=x+w/2,l=x+18,a=w-36,r=l+a;
    const float u=h/680;
    const auto accent=rgb(0x89f4d2),dim=rgb(0xa6bdc8),dark=rgb(0x10232e),tint=rgb(0x233944);
    const Color themes[]={rgb(0x805342),rgb(0x17545e),rgb(0x444270),rgb(0x295057)};
    const auto theme=themes[std::clamp(m.theme,0,3)];
    c.gradient(x,y,w,h,theme,dark,35);
    c.box(x,y+h*.43f,w,h*.57f,dark,32);
    status(c,s,f,paper);
    layout.sheets.assign(p.rows.size(),0);
    layout.pages=1;layout.sheet=0;layout.reveal=false;
    auto find=[&](std::string_view id){
        for(int i=0;i<int(p.rows.size());++i) if(p.rows[i].id==id) return i;
        return -1;
    };
    const bool main=find("toggle")>=0;
    auto active=[&](int i){return v.focus==i && (!s.input.touch_ui || v.key_focus || s.input.controller);};
    auto target=[&](int i,float left,float mid,float width,float height){
        if(i<0 || !p.rows[i].enabled) return;
        if(active(i)) {
            c.box(left+1,mid-height/2+1,width-2,height-2,paper,13);
            c.box(left+3,mid-height/2+3,width-6,height-6,tint,11);
        }
        c.hit(Action::JourneyPick,i,left,mid-height/2,width,height);
    };
    auto button=[&](std::string_view id,float left,float mid,float width,float height,bool selected=false){
        const int i=find(id);
        if(i<0) return;
        const auto& item=p.rows[i];
        if(selected) c.box(left+2,mid-height/2+3,width-4,height-6,accent,11);
        target(i,left,mid,width,height);
        c.text(left+width/2,mid+5,14,item.title,!item.enabled?rgb(0x7e99a7):selected&&!active(i)?dark:paper,
               Face::Bold,.5f,width-7);
    };
    const float head=y+52;
    c.chevron(l+9,head,-1,paper);
    c.text(l+26,head+5,14,main?"桌面":"返回",paper,Face::Bold);
    c.hit(Action::Back,0,x+9,head-19,69,38);
    c.text(cx,head+6,18,main?"音乐":find("startup")>=0?"音乐设置":"曲目",paper,Face::Bold,.5f);
    c.text(r-19,head+5,14,"收起",paper,Face::Bold,.5f);
    c.hit(Action::JourneyClose,0,r-48,head-19,56,38);
    if(!main) {
        c.text(l,y+119*u,22,preview(c,p.title,22,a,Face::Bold),paper,Face::Bold);
        c.text(l,y+146*u,14,preview(c,p.subtitle,14,a),dim);
        float mid=y+201*u;
        for(int i=0;i<int(p.rows.size());++i) {
            const auto& item=p.rows[i];
            c.box(l,mid-27*u,a,54*u,tint,14);
            target(i,l,mid,a,56*u);
            c.text(l+15,mid+6,16,item.title,item.enabled?paper:dim,Face::Bold,0,a*.57f);
            c.text(r-15,mid+5,15,item.detail,item.enabled?accent:dim,Face::Body,1,a*.37f);
            mid+=64*u;
        }
        for(auto part: {p.body.substr(0,p.body.find('\n')), p.body.find('\n')==string::npos?
                 string{}:p.body.substr(p.body.find('\n')+1)}) {
            c.text(l,mid,14,part,dim,Face::Body,0,a);
            mid+=22;
        }
        handle(c,f,paper,Action::PhoneDesktop);
        return;
    }

    // A tiny sleeve drawn in the phone's existing vector atlas.
    const float sleeve=y+111*u+7,side=std::min(68.f,63*u),px=l+side/2;
    c.gradient(l,sleeve-side/2,side,side,blend_tint(theme,paper,.35f),theme,13);
    c.disc(px+side*.16f,sleeve-side*.15f,side*.16f,m.theme==0?rgb(0xffdd8a):accent);
    for(int i=0;i<4;++i) {
        const float mid=sleeve+side*(.05f+i*.085f);
        c.stroke(l+6,mid+side*.06f,px,mid-side*.05f,3,blend_tint(paper,theme,i*.2f));
        c.stroke(px,mid-side*.05f,l+side-6,mid,3,blend_tint(paper,theme,i*.2f));
    }
    const float tx=l+side+12,tw=r-tx;
    c.text(tx,sleeve-13,20,preview(c,m.title,20,tw,Face::Bold),paper,Face::Bold);
    c.text(tx,sleeve+7,13,preview(c,m.artist,13,tw),dim);
    c.text(tx,sleeve+26,13,m.status,accent,Face::Bold,0,tw);
    const float seek=y+185*u;
    auto time=[](double seconds){return fmt("%d:%02d",int(seconds)/60,int(seconds)%60);};
    button("rewind",l-4,seek,46,38*u);
    button("forward",r-42,seek,46,38*u);
    const float bar=a-94,progress=float(std::clamp(m.position/std::max(1.,m.length),0.,1.));
    c.box(l+47,seek-8,bar,4,rgb(0xffffff,.26f),2);
    if(progress>0) c.box(l+47,seek-8,bar*progress,4,accent,2);
    c.disc(l+47+bar*progress,seek-6,4,paper);
    c.text(l+47,seek+13,12,time(m.position),dim,Face::Bold);
    c.text(r-47,seek+13,12,time(m.length),dim,Face::Bold,1);
    const float controls=y+233*u,cell=a/5;
    for(int i=0;i<5;++i) {
        const float xx=l+cell*(i+.5f);
        constexpr const char* ids[]={"liked","prev","toggle","next","auto"};
        target(find(ids[i]),xx-cell*.5f,controls,cell,52*u);
        if(i==0) c.text(xx,controls+5,14,m.liked?"已收藏":"收藏",m.liked?accent:paper,Face::Bold,.5f,cell-5);
        else if(i==4) c.text(xx,controls+5,14,"自动",m.automatic?accent:paper,Face::Bold,.5f);
        else {
            if(i==2) c.disc(xx,controls,21*u,accent);
            const auto tone=i==2?dark:paper;
            if(i==2 && m.playing) {
                for(int d:{-1,1}) c.box(xx+5*d-2.5f,controls-8,5,16,tone,1);
            } else {
                const float d=i==1?-1.f:1.f;
                c.quad(c.point(xx-6*d,controls-9,tone),c.point(xx+7*d,controls,tone),
                       c.point(xx-6*d,controls+9,tone),c.point(xx-6*d,controls-9,tone));
                if(i!=2) c.box(xx+8*d-1.5f,controls-9,3,18,tone,1);
            }
        }
    }
    const float vol=y+280*u;
    c.box(l,vol-17*u,a-64,34*u,rgb(0xffffff,.10f),13);
    button("softer",l,vol,44,39*u);
    button("louder",r-108,vol,44,39*u);
    c.text(cx-32,vol+5,14,"音乐音量  "+to_string(m.volume)+"%",paper,Face::Bold,.5f,a-154);
    button("settings",r-58,vol,58,39*u);
    for(int i=0;i<4;++i) {
        const auto id="tab-"+to_string(i);
        const int key=find(id);
        button(id,l+i*a/4,y+329*u,a/4,42*u,key>=0 && !p.rows[key].detail.empty());
    }
    const float search=y+376*u;
    const int query=find("search"),clear=find("clear");
    const bool reset=clear>=0 && p.rows[clear].enabled;
    const float area=a-122;
    c.box(l,search-18*u,area,36*u,tint,11);
    target(query,l,search,area-(reset?40:0),40*u);
    if(query>=0) {
        const auto& field=p.rows[query];
        const auto& value=field.detail.empty()?field.title:field.detail;
        c.text(l+10,search+5,14,preview(c,value,14,area-(reset?56:18)),field.detail.empty()?dim:accent);
    }
    if(reset) button("clear",l+area-40,search,40,40*u);
    button("sort",r-120,search,70,40*u);
    button("import",r-49,search,49,40*u,true);
    int n=0;
    for(int i=0;i<int(p.rows.size());++i) {
        const auto& row=p.rows[i];
        if(!row.id.starts_with("play-")) continue;
        const float mid=y+(436+65*n)*u;
        target(i,l,mid,a-51,59*u);
        c.text(l+5,mid-3,16,preview(c,row.title,16,a-68,Face::Bold),paper,Face::Bold);
        c.text(l+5,mid+17,13,preview(c,row.detail,13,a-68),dim);
        button("more-"+row.id.substr(5),r-50,mid,50,50*u);
        c.rect(l,mid+31*u,a,1,tint);
        ++n;
    }
    if(!n) c.text(cx,y+499*u,15,p.body,dim,Face::Body,.5f,a);
    const float pager=y+623*u;
    button("earlier",l,pager,77,39*u);
    button("later",r-77,pager,77,39*u);
    c.text(cx,pager+5,14,p.subtitle,dim,Face::Bold,.5f);
    handle(c,f,paper,Action::PhoneDesktop);
}
} // namespace handset

// Shared normalized controls for the route chart and the 3D player.
void playback_chart(Canvas& c, const HudState& s, float top, float bottom) {
    const auto& player = *s.journey.playback;
    const auto& data = player.data();
    c.rect(0, 0, c.w, c.h, {.043f, .082f, .139f, 1});
    auto lo = data.main.frames.front().position, hi = lo;
    auto bounds = [&](const PlaybackTrack& track) {
        for (const auto& f : track.frames) {
            lo.x = std::min(lo.x, f.position.x);
            hi.x = std::max(hi.x, f.position.x);
            lo.z = std::min(lo.z, f.position.z);
            hi.z = std::max(hi.z, f.position.z);
        }
    };
    bounds(data.main);
    bounds(data.reference);
    for (auto& peer : data.peers) bounds(peer.track);
    const double x0 = (lo.x + hi.x) / 2, z0 = (lo.z + hi.z) / 2;
    const double scale = std::min((c.w - 80) / std::max(20., hi.x - lo.x), (bottom - top - 66) / std::max(20., hi.z - lo.z));
    if (scale <= 0) return;
    auto x = [&](double v) { return float(c.w / 2 + (v - x0) * scale); };
    auto y = [&](double v) { return float((top + bottom) / 2 + (v - z0) * scale); };
    const double unit = std::pow(10., std::floor(std::log10(100 / scale)));
    const float tick = float(scale * unit * (scale * unit < 20 ? 5 : scale * unit < 50 ? 2 : 1));
    for (float px = std::fmod(x(0), tick); px < c.w; px += tick) c.rect(px, top, 1, bottom - top, {.52f, .74f, 1, .08f});
    for (float py = top + std::fmod(y(0) - top, tick); py < bottom; py += tick) c.rect(0, py, c.w, 1, {.52f, .74f, 1, .08f});
    if (s.ride.world) {
        const auto radius = std::min(8000., std::hypot(c.w, bottom - top) * .5 / scale);
        for (const auto& r : s.ride.world->nearby_roads(x0, z0, radius))
            chart_line(c, x(r.x), y(r.z), x(r.end_x), y(r.end_z), c.w / 2, (bottom + top) / 2, c.w / 2, (bottom - top) / 2,
                       float(clamp(1.7 + scale * 1.8, 2., 8.)), {.21f, .31f, .43f, 1});
    }
    auto trace = [&](const PlaybackTrack& t, Color color) {
        for (std::size_t i = 1; i < t.frames.size(); ++i) {
            const auto& a = t.frames[i - 1].position;
            const auto& b = t.frames[i].position;
            if (t.frames[i].disconnected) continue;
            auto tint = color;
            if (t.frames[i].ms > player.time_ms()) tint.a = .46f;
            c.line(x(a.x), y(a.z), x(b.x), y(b.z), 3, tint);
        }
    };
    trace(data.reference, warning);
    const Color pale{.89f, .75f, 1, .75f};
    for (const auto& peer : data.peers) trace(peer.track, &peer.track == &player.comparison() ? warning : pale);
    trace(data.main, ice);
    for (double split : data.main.splits) {
        const auto p = data.main.at(split).position;
        c.box(x(p.x) - 5, y(p.z) - 5, 10, 10, white, 5);
        c.box(x(p.x) - 3, y(p.z) - 3, 6, 6, ink, 3);
    }
    auto pin = [&](const PlaybackTrack& t, Color color, bool selected) {
        const auto f = t.at(player.time_ms());
        const auto px = x(f.position.x), py = y(f.position.z);
        const float r = selected ? 10.f : 7.f;
        c.box(px - r - 2, py - r - 2, 2 * r + 4, 2 * r + 4, ink, r + 2);
        c.box(px - r, py - r, 2 * r, 2 * r, color, r);
        c.line(px, py, px + r * float(std::cos(f.heading)), py + r * float(std::sin(f.heading)), 3, ink);
    };
    for (const auto& peer : data.peers)
        if (&peer.track != &player.comparison() && peer.track.covers(player.time_ms())) pin(peer.track, pale, false);
    if (player.ghost()) pin(player.comparison(), warning, player.switched());
    pin(data.main, ice, !player.switched());
    c.rect(0, 0, c.w, top - 10, {.043f, .082f, .139f, 1});
    c.rect(0, bottom + 10, c.w, c.h - bottom - 10, {.043f, .082f, .139f, 1});
    c.text(24, bottom - 2, 14, fmt("%.0f m", tick / scale), dim);
    c.rect(24, bottom + 5, tick, 2, dim);
}

// The summary stays beside the controls on a wide display. On a phone the
// same information precedes the controls, with page breaks at card boundaries.
void draw_directory(Canvas& c,const HudState& s,const JourneyView& view,JourneyLayout& layout) {
    const auto& p=view.page;
    const bool room=p.format==JourneyPage::Lobby, budget=p.format==JourneyPage::Budget;
    const bool wide=c.w>=780, small=c.h<600;
    const float w=std::min(c.w-24,wide?1110.f:570.f), h=std::min(c.h-20,820.f);
    const float x=(c.w-w)*.5f,y=(c.h-h)*.5f,pad=wide?26:16,l=x+pad,r=x+w-pad;
    const bool skins=s.journey.skin_page && s.journey.skin_preview;
    const float header=y+(small?62:76),bottom=y+h-63;
    const float preview=skins ? (wide?std::clamp(bottom-header-156,128.f,462.f):std::min(252.f,(bottom-header)*.36f)) : 0;
    const float top=header+(skins && !wide ? preview+10 : 0);
    const float summary=wide?std::min(w*.41f,440.f):r-l;
    const float column=wide?l+summary+24:l, width=r-column;
    const auto color=budget?warning:ice;
    c.rect(0,0,c.w,c.h,{.008f,.022f,.036f,.66f});
    c.gradient(x,y,w,h,{.070f,.115f,.151f,1},{.032f,.052f,.076f,1},18);
    c.chevron(l+5,y+33,-1,ice);
    c.text(l+24,y+41,wide?25.f:21.f,p.title,white,Face::Bold,0,r-l-97);
    c.hit(Action::Back,0,x,y,60,61);
    c.text(r,y+39,16,"收起",ice,Face::Bold,1);
    c.hit(Action::JourneyClose,0,r-53,y,53+pad,61);
    c.rect(l,header-8,r-l,1,hair);
    if(skins) draw_skin_preview(c,s,l,header,summary,preview);

    struct Line { int sheet; float y; std::string_view text; int kind; };
    struct Card { int sheet,row; float y,h; std::string_view group; std::vector<std::string_view> detail; };
    std::vector<Line> lines;
    std::vector<Card> cards;
    int sheet=0;
    const float summary_y=top+4+(skins && wide?preview+10:0);
    float at=summary_y;
    auto write=[&](std::string_view text,int kind) {
        const float size=kind==1?18:kind==2?14:16;
        const auto face=kind?Face::Bold:Face::Body;
        for(auto line:letter_lines(text,summary-34,size,face,true)) {
            const float dy=kind>=3?28:kind==1?26:22;
            if(at+dy>bottom) { ++sheet;at=summary_y; }
            lines.push_back({sheet,at,line,kind});
            at+=dy;
        }
    };
    if(!p.subtitle.empty()) {write(p.subtitle,1);at+=8;}
    const auto body=std::string_view(p.body);
    if(p.members!=string::npos) {
        write("本轮规则",2);
        write(body.substr(0,p.members),0);
        at+=10;
        write("房间成员",2);
        auto members=body.substr(std::min(body.size(),p.members+1));
        while(!members.empty()) {
            const auto end=members.find('\n');
            const auto rider=letter_lines(members.substr(0,end),summary-34,16,Face::Bold,true);
            if(at+28*rider.size()>bottom) {++sheet;at=top+4;write("房间成员",2);}
            for(size_t j=0;j<rider.size();++j) {
                lines.push_back({sheet,at,rider[j],j?4:3});
                at+=28;
            }
            if(end==string::npos) break;
            members.remove_prefix(end+1);
        }
    } else write(body,0);
    const int intro=sheet;
    if(wide) at=top;
    else if(!lines.empty()) at+=14;
    layout.sheets.clear();
    auto group=[&](int i)->std::string_view {
        const auto& id=p.rows[i].id;
        if(skins) {
            if(id=="angle" || id=="freeze" || id=="sheet") return "三维预览";
            if(id=="apply" || id=="cancel") return "试穿中";
            if(id=="default" || id=="example" || id.starts_with("wear:")) return "我的衣橱";
            if(id=="paste" || id=="import" || id=="template") return "导入与创作";
            if(id=="delete" || id=="rename" || id=="export" || id=="pin" || id=="upgrade") return "管理模型";
            return "原稿与部件";
        }
        if(room) {
            if(id=="ask-leave" || id=="leave") return "结束连接";
            if(p.rules>=0 && i>=p.rules) return "调整房间规则";
            return p.members!=string::npos?"房间操作":"连接选项";
        }
        if(budget) {
            if(id=="route" || id=="limit" || id=="issue") return "新建挑战单";
            if(id.starts_with("pick:")) return "已有挑战";
            if(id.starts_with("compare:") || id.starts_with("rank:")) return "独立成绩";
            if(id=="begin" || id=="garage") return "实车与挑战";
            if(id=="back") return "返回";
            return "离线交换";
        }
        return "回放目录";
    };
    for(int i=0;i<int(p.rows.size());++i) {
        const auto& row=p.rows[i];
        auto detail=letter_lines(row.detail,width-46,14,Face::Body,true);
        const float row_h=detail.empty()?49.f:42+19*float(detail.size());
        const auto name=group(i);
        bool header=i==0 || group(i-1)!=name;
        if(at+row_h+(header?29:0)>bottom && at>top) {++sheet;at=top;header=true;}
        if(header) at+=29;
        cards.push_back({sheet,i,at,row_h,header?name:std::string_view{},std::move(detail)});
        layout.sheets.push_back(sheet);
        at+=row_h+6;
    }
    layout.pages=sheet+1;
    layout.sheet=std::clamp(layout.sheet,0,sheet);
    if(layout.reveal && layout.focus>=0 && layout.focus<int(layout.sheets.size()))
        layout.sheet=layout.sheets[layout.focus];
    layout.reveal=false;
    for(const auto& line:lines) {
        if(line.sheet!=(wide?std::min(intro,layout.sheet):layout.sheet)) continue;
        if(line.kind>=3) {
            c.box(l,line.y-2,summary,26,{.10f,.165f,.20f,1},6);
            if(line.kind==3) c.disc(l+12,line.y+11,3,ice);
            else c.rect(l+10,line.y-6,3,25,ice);
        }
        c.text(l+(line.kind>=3?23:2),line.y+17,line.kind==1?18:line.kind==2?14:16,line.text,
               line.kind==1?color:line.kind==2?dim:white,line.kind?Face::Bold:Face::Body,0,summary-26);
    }
    if(wide) {
        c.rect(column-12,top+7,1,bottom-top-13,hair);
        if(!s.input.touch_ui && at>=top && (lines.empty() || lines.back().y<bottom-47))
            c.text(l,bottom-8,14,s.input.controller?"方向键选择    A 确认    B 返回":"上下选择    左右翻页    Enter 确认",dim,Face::Body,0,summary);
    }
    for(const auto& card:cards) {
        if(card.sheet!=layout.sheet) continue;
        if(!card.group.empty()) c.text(column+2,card.y-9,15,card.group,dim,Face::Bold);
        const auto& row=p.rows[card.row];
        const bool focused=row.enabled && card.row==layout.focus;
        const bool leave=row.id=="ask-leave" || row.id=="leave" || (skins && row.id=="delete");
        c.box(column,card.y,width,card.h,focused?Color{.103f,.235f,.285f,1}:Color{.085f,.132f,.169f,1},9);
        if(focused) c.box(column,card.y+10,3,card.h-20,color,1.5f);
        c.text(column+14,card.y+(card.detail.empty()?31:25),17,row.title,!row.enabled?dim:leave?warning:white,
               Face::Bold,0,width-45);
        float ty=card.y+47;
        for(auto line:card.detail) {c.text(column+14,ty,14,line,focused?white:dim,Face::Body);ty+=19;}
        if(row.enabled) {
            c.chevron(r-16,card.y+card.h*.5f,1,leave?warning:color);
            c.hit(Action::JourneyPick,card.row,column,card.y,width,card.h);
        }
    }
    if(layout.pages>1) {
        if(layout.sheet>0) race_button(c,Action::JourneyTurn,-1,column,bottom+8,84,44,"上一页");
        if(layout.sheet<sheet) race_button(c,Action::JourneyTurn,1,r-84,bottom+8,84,44,"下一页");
        c.text(column+width*.5f,bottom+35,15,fmt("第 %d 页，共 %d 页",layout.sheet+1,layout.pages),dim,Face::Bold,.5f,width-174);
    }
}
} // namespace

void draw_journey(Canvas& c, const HudState& s, JourneyLayout* out_layout) {
    const auto& view = *s.journey.view;
    const auto& page = view.page;
    JourneyLayout layout;
    layout.sheets = view.sheets;
    layout.scroll = view.scroll;
    layout.pages = view.pages;
    layout.sheet = view.sheet;
    layout.focus = view.focus;
    layout.reveal = view.reveal;
    layout.valid = true;

    auto finish = [&] {
        if (out_layout) *out_layout = std::move(layout);
    };
    if(page.format==JourneyPage::Lobby || page.format==JourneyPage::Budget || page.format==JourneyPage::Directory) {
        draw_directory(c,s,view,layout);
        finish();
        return;
    }
    if(page.format==JourneyPage::Music) {
        handset::music(c,s,view,layout);
        finish();
        return;
    }
    if (page.format == JourneyPage::Home) {
        handset::home(c, s, view, layout);
        finish();
        return;
    }
    if (s.journey.arcade) {
        draw_arcade(c, view, *s.journey.arcade, layout);
        finish();
        return;
    }
    const bool scene = page.format == JourneyPage::Dialogue;
    const bool chat = page.format == JourneyPage::Message;
    if (s.journey.handset && !scene) {
        handset::app(c, s, view, layout);
        finish();
        return;
    }
    float w = std::min(c.w - 20, scene ? 820.f : 510.f), h = std::min(c.h - 24, scene ? 405.f : 748.f);
    float x = (c.w - w) / 2, y = scene ? c.h - h - 12 : (c.h - h) / 2;
    if (!scene) c.rect(0, 0, c.w, c.h, {.01f, .025f, .05f, .52f});
    c.box(x, y, w, h, ink, 21);
    if (!scene) c.box(x + w / 2 - 28, y + 9, 56, 4, hair, 2);
    const float l = x + 20, inner = w - 40;
    c.chevron(l + 7, y + 43, -1, ice);
    c.hit(Action::Back, 0, x, y + 16, 54, 56);
    c.text(l + 30, y + 52, 25, page.title, white, Face::Bold, 0, inner - 94);
    c.text(x + w - 20, y + 49, 16, "收起", ice, Face::Bold, 1);
    c.hit(Action::JourneyClose, 0, x + w - 72, y + 16, 72, 54);
    c.text(l, y + 84, 16, page.subtitle, ice, Face::Bold, 0, inner);
    c.rect(l, y + 100, inner, 1, hair);
    const float top = y + 115, bottom = y + h - 70;
    float at = top;
    struct Block { int sheet, row; float top, height; std::vector<std::string_view> lines; };
    std::vector<Block> blocks;
    int sheet = 0;
    auto space = [&](float height) {
        if (at + height > bottom) {
            ++sheet;
            at = top;
        }
    };
    for (auto line : letter_lines(page.body, inner - (chat ? 40 : 4), 17, Face::Body)) {
        space(26);
        blocks.push_back({sheet, -1, at, 26, {line}});
        at += 26;
    }
    if (!page.body.empty()) at += 12;
    layout.sheets.clear();
    for (int i = 0; i < int(page.rows.size()); ++i) {
        const auto& row = page.rows[i];
        auto lines = letter_lines(row.title, inner - 47, 17, Face::Bold);
        // Very long imported replies stay readable; only the last part is selectable.
        const auto max_lines = std::max(1, std::min(10, int((bottom - top - 44) / 22)));
        while (int(lines.size()) > max_lines) {
            space(25);
            blocks.push_back({sheet, -1, at, 25, {lines.front()}});
            lines.erase(lines.begin());
            at += 25;
        }
        float height = (row.detail.empty() ? 30 : 44) + 22 * float(lines.size());
        space(height);
        layout.sheets.push_back(sheet);
        blocks.push_back({sheet, i, at, height, std::move(lines)});
        at += height + 7;
    }
    layout.pages = sheet + 1;
    layout.sheet = std::clamp(layout.sheet, 0, sheet);
    if (layout.reveal && layout.focus >= 0 && layout.focus < int(layout.sheets.size()))
        layout.sheet = layout.sheets[layout.focus];
    layout.reveal = false;
    if (chat) {
        float end = top;
        for (const auto& b : blocks)
            if (b.sheet == layout.sheet && b.row < 0) end = b.top + b.height;
        if (end > top) c.box(l, top - 6, inner - 8, end - top + 10, {.06f, .23f, .27f, 1}, 12);
    }
    for (const auto& b : blocks) {
        if (b.sheet != layout.sheet) continue;
        if (b.row < 0) {
            c.text(l + (chat ? 14 : 2), b.top + 18, 17, b.lines.front(), white);
            continue;
        }
        const auto& row = page.rows[b.row];
        const bool focus = layout.focus == b.row && row.enabled;
        c.box(l, b.top, inner, b.height, focus ? blue : Color{.088f, .135f, .202f, 1}, 9);
        float ty = b.top + (row.detail.empty() ? 32 : 26);
        for (auto line : b.lines) {
            c.text(l + 15, ty, 17, line, row.enabled ? white : dim, Face::Bold);
            ty += 22;
        }
        c.text(l + 15, ty, 14, row.detail, focus ? white : dim, Face::Body, 0, inner - 47);
        if (row.enabled) {
            c.chevron(l + inner - 18, b.top + b.height * .5f, 1, focus ? white : ice);
            c.hit(Action::JourneyPick, b.row, l, b.top, inner, b.height);
        }
    }
    if (layout.pages > 1) {
        if (layout.sheet > 0) race_button(c, Action::JourneyTurn, -1, l, bottom + 10, 86, 44, "上一页");
        if (layout.sheet < sheet) race_button(c, Action::JourneyTurn, 1, l + inner - 86, bottom + 10, 86, 44, "下一页");
        c.text(x + w / 2, bottom + 37, 15, fmt("%d/%d", layout.sheet + 1, layout.pages), dim, Face::Bold, .5f);
    } else {
        c.box(x + w / 2 - 48, y + h - 14, 96, 4, hair, 2);
        if (!s.input.touch_ui) c.text(x + w / 2, bottom + 34, 14,
            s.input.controller ? "上下选择    A 确认    B 返回" : "上下选择    Enter 确认    Esc 返回", dim, Face::Body, .5f);
    }
    finish();
}

void draw_journey_prompt(Canvas& c, const HudState& s, bool bus_stop) {
    const float pad = c.w < 650 ? 14.f : 25.f;
    const TouchDashboard f(c, s);
    const bool small = TouchDashboard::shown(s);
    const float x = small ? f.pad : c.w - pad - 48;
    const float y = s.input.touch_ui ? f.tools_y : pad + (c.w < 650 ? 184 : 222);
    if (small) c.disc(x + 24, y + 22, 19, {.021f, .05f, .076f, .78f});
    else c.box(x, y, 48, 44, panel, 9);
    icon(c, Action::Phone, x + 24, y + 22, white);
    if (s.journey.unread) c.box(x + 32, y + 4, 10, 10, ice, 5);
    c.hit(Action::Phone, 0, x, y, 48, 44);
    const bool venue = !s.journey.venue_prompt.empty();
    if (!bus_stop && (venue || !s.journey.story_hint.empty()) &&
        !(s.input.touch_ui && (!s.ride.toast_text.empty() || s.ride.loading_map))) {
        const float w = std::min(410.f, s.input.touch_ui ? f.notice_w : c.w - 36);
        const float top = s.input.touch_ui ? f.notice_y
                                           : s.events.navigation ? (c.w < 650 ? 368.f : 192.f) : (c.w < 900 ? y + 58 : 92.f);
        c.box((c.w - w) / 2, top, w, 46, panel, 9);
        const bool show_key=venue && !s.input.touch_ui;
        c.text(c.w / 2 - (show_key ? 17 : 0), top + 29, 16,
               venue ? s.journey.venue_prompt : s.journey.story_hint,
               ice, Face::Bold, .5f, w - (show_key ? 54 : 20));
        if(show_key) keycap(c,(c.w+w)/2-10,top+23,s.input.controller?"A":"E",ice);
        c.hit(venue ? Action::Venue : Action::Phone, 0, (c.w - w) / 2, top, w, 46);
    }
}

void draw_playback(Canvas& c, const HudState& s) {
    using P = PlaybackCommand;
    const auto& p = *s.journey.playback;
    const auto& rec = p.data();
    const bool narrow = c.w < 610;
    const float width = std::min(800.f, c.w - 24), x = (c.w - width) * .5f, l = x + 16, inner = width - 32;
    const float y = c.h - 146;
    if (p.map()) playback_chart(c, s, 98, y - 18);
    c.box(x, 12, width, 78, ink, 15);
    c.text(l, 44, 20, route_title(rec.title), white, Face::Bold, 0, inner - 94);
    c.text(l + inner - (s.input.touch_ui ? 0 : 44), 43, 16, "退出", ice, Face::Bold, 1);
    if(!s.input.touch_ui) keycap(c,l+inner,37,s.input.controller?"B":"Esc",ice);
    c.hit(Action::PlaybackCommand, int(P::Exit), x + width - 96, 12, 96, 49);
    auto status = p.map() ? "走线" : p.roadside() ? "路边" : "跟车";
    if (p.comparing()) {
        auto ref = rec.peer.empty() ? "原最佳" : p.peer_name();
        const double speed = rec.main.at(p.time_ms()).speed, other = p.comparison().at(p.time_ms()).speed;
        c.text(l, 72, 15, "本次", ice, Face::Bold);
        c.text(l + 46, 72, 15, ref, warning, Face::Bold, 0, narrow ? 66.f : 140.f);
        const auto delta = (speed - other) * 3.6;
        std::string gap = p.ghost() ? fmt("速度差 %+.1f km/h", std::abs(delta) < .05 ? 0. : delta) : "对手轨迹缺失";
        if (auto t = p.gap_ms()) gap += "   " + format_delta_time(std::abs(*t) < .5 ? 0. : *t);
        c.text(l + inner, 72, 15, gap, white, Face::Bold, 1, inner - (narrow ? 120 : 193));
    } else {
        c.text(l, 72, 15, string(p.rider().vehicle == VehicleId::Bike ? "自行车  " : "摩托车  ") + status, ice, Face::Bold);
        c.text(l + inner, 72, 15, fmt("%.1f km/h", p.rider().speed * 3.6), white, Face::Bold, 1);
    }

    c.box(x, y, width, 134, ink, 15);
    c.text(l, y + 28, 16, format_race_time(p.time_ms()), white, Face::Bold);
    c.text(l + inner, y + 28, 16, format_race_time(p.duration_ms()), dim, Face::Bold, 1);
    const auto& marks = rec.main.splits;
    auto reached = std::upper_bound(marks.begin(), marks.end(), p.time_ms() + 1e-6) - marks.begin();
    std::string message = p.switched() ? (rec.peer.empty() ? "原最佳" : p.peer_name()) : "本次";
    if (!marks.empty())
        message += p.time_ms() + 1e-6 >= rec.main.duration() ? "  " + rec.finish
                                                             : fmt("  第 %d 段", int(reached) + 1 - int(marks.front() == 0));
    else
        message = p.playing() ? "播放中" : p.time_ms() >= p.duration_ms() ? "播放结束" : "已暂停";
    c.text(c.w / 2, y + 28, 15, message, ice, Face::Bold, .5f, inner - 168);
    const float bar = y + 53, pos = l + float(inner * p.time_ms() / p.duration_ms());
    c.rect(l, bar - 2, inner, 4, hair);
    c.rect(l, bar - 2, pos - l, 4, ice);
    for (double t : marks) c.rect(l + float(inner * t / p.duration_ms()) - 1, bar - 5, 2, 10, white);
    c.box(pos - 7, bar - 7, 14, 14, white, 7);
    c.hit(Action::PlaybackSeek, 0, l, bar - 20, inner, 40);
    const int count = p.comparing() ? 7 : 6;
    const float pitch = (width - 16) / count;
    int index = 0;
    auto button = [&](P action, std::string_view label, bool primary = false) {
        const float bx = x + 10 + pitch * index++;
        c.box(bx, y + 78, pitch - 4, 44, primary ? blue : Color{.09f, .145f, .235f, 1}, 8);
        c.text(bx + (pitch - 4) / 2, y + 106, narrow ? 14.f : 16.f, label, white, Face::Bold, .5f, pitch - 10);
        c.hit(Action::PlaybackCommand, int(action), bx, y + 78, pitch - 4, 44);
    };
    button(P::Previous, marks.empty() ? "开头" : narrow ? "前段" : "上一段");
    button(P::Toggle, p.playing() ? "暂停" : p.time_ms() >= p.duration_ms() ? "重播" : "播放", true);
    button(P::Next, marks.empty() ? "结尾" : narrow ? "后段" : "下一段");
    button(P::Rate, p.rate() == 1 ? "1×" : "2×");
    if (p.comparing()) button(P::Switch, "换车");
    button(P::Camera, p.roadside() ? "跟车" : "路边");
    button(P::Map, p.map() ? "实景" : "地图");
}

} // namespace forzero::hud
