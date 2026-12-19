#include "race/playback.hpp"
#include "render/skin_mesh.hpp"
#include "render/hud_overlay.hpp"
#include "race/venues.hpp"
#include "app/garage.hpp"
#include "sim/part_labels.hpp"
#include "race/official_courses.hpp"
#include "world/roadside.hpp"
#include "world/city_map.hpp"
#include "race/activities.hpp"
#include "app/route_editor.hpp"
#include "core/touch_layout.hpp"
#include "core/sound_slots.hpp"
#include "render/ride_font.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace forzero {
namespace {
using Action = UiAction;
using Color = HudColor;
using std::string;
using std::to_string;

constexpr Color white{.97f, .98f, 1, 1}, dim{.73f, .79f, .87f, 1}, blue{.15f, .40f, 1, 1};
constexpr Color ice{.39f, .90f, .96f, 1}, warning{1, .58f, .38f, 1}, hair{.75f, .85f, 1, .21f};
constexpr Color panel{.025f, .048f, .084f, .88f}, ink{.022f, .036f, .065f, .96f};

template <class... Args> string fmt(const char* format, Args... args) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), format, args...);
    return buf;
}
string route_title(const string& name) {
    if (name == "HK DAM SPRINT")
        return "大潭水坝冲刺";
    if (name == "UCL QUAD DASH")
        return "伦敦大学学院冲刺";
    if (name == "QINGYUN SPRINT")
        return "青云冲刺";
    if (name == "QIAI LAKE SPRINT")
        return "栖霭湖冲刺";
    if (name == "GDUT CAMPUS RUN")
        return "广工校园挑战";
    if (name == "ZZU CAMPUS RUN")
        return "郑大校园挑战";
    if (name == "WHUT CAMPUS RUN")
        return "武理校园挑战";
    if (name == "WENSHAN SPRINT")
        return "粤海校区冲刺";
    return name;
}
string weather(const HudState& s) {
    return s.is_rain ? "雨天" : s.weather_label.empty() ? "晴天" : s.weather_label;
}
string mode(const HudState& s) {
    return s.ride_mode == RideMode::Standard ? "标准" : s.ride_mode == RideMode::Advanced ? "进阶" : "专业";
}
string ride(const HudState& s) {
    if (s.event) return s.event->chase()?"影子追捕":"闪送";
    if (s.bus && s.bus->active()) return "乘车";
    if (s.team) return "车队赛";
    if (s.practice_phase != PracticePhase::Off)
        return "区间练习";
    if (s.trial_phase == TrialPhase::Workshop)
        return "路线工坊";
    if (s.trial_phase != TrialPhase::FreeRide)
        return "计时挑战";
    return "自由骑行";
}

struct Canvas {
    float w, h;
    std::vector<HudVertex> verts;
    std::vector<UiButton>* buttons;
    Canvas(int width, int height, std::vector<UiButton>* controls) : buttons(controls) {
        const float u = hud_scale(width, height);
        w = width / u;
        h = height / u;
        verts.reserve(5000);
    }
    HudVertex point(float x, float y, Color c, float u = .001f, float v = .001f) const {
        return {2 * x / w - 1, 1 - 2 * y / h, c.r, c.g, c.b, c.a, u, v};
    }
    void quad(HudVertex a, HudVertex b, HudVertex c, HudVertex d) { verts.insert(verts.end(), {a, b, c, a, c, d}); }
    void rect(float x, float y, float width, float height, Color c) {
        quad(point(x, y, c), point(x + width, y, c), point(x + width, y + height, c), point(x, y + height, c));
    }
    void box(float x, float y, float width, float height, Color c, float r = 7) {
        rect(x + r, y, width - 2 * r, height, c);
        rect(x, y + r, r, height - 2 * r, c);
        rect(x + width - r, y + r, r, height - 2 * r, c);
        for (int i = 0; i < 4; ++i) {
            const float cx = x + (i == 0 || i == 3 ? width - r : r), cy = y + (i < 2 ? height - r : r);
            auto p = [&](float a) { return point(cx + r * std::cos(a), cy + r * std::sin(a), c); };
            for (int j = 0; j < 6; ++j) {
                float a = (i * 6 + j) * float(kPi) / 12;
                verts.insert(verts.end(), {point(cx, cy, c), p(a), p(a + float(kPi) / 12)});
            }
        }
    }
    void line(float x, float y, float X, float Y, float size, Color c) {
        float f = .5f * size / std::max(.0001f, std::hypot(X - x, Y - y));
        float dx = (Y - y) * f, dy = (x - X) * f;
        quad(point(x + dx, y + dy, c), point(X + dx, Y + dy, c), point(X - dx, Y - dy, c),
             point(x - dx, y - dy, c));
    }
    void chevron(float x, float y, float dir, Color c) {
        line(x - dir * 3, y - 6, x + dir * 3, y, 2, c);
        line(x + dir * 3, y, x - dir * 3, y + 6, 2, c);
    }
    void hit(Action a, int i, float x, float y, float width, float height) {
        if (buttons)
            buttons->push_back({a, i, x / w, y / h, width / w, height / h});
    }
    float measure(std::string_view s, float size, Face face) {
        float total = 0;
        while (!s.empty())
            total += ride_glyph(next_character(s), face).advance * size;
        return total;
    }
    // Positions use a common baseline, including mixed Chinese / Latin labels.
    void text(float x, float baseline, float size, std::string_view s, Color c = white, Face face = Face::Body,
              float align = 0, float max_width = 10000) {
        if (align || max_width < 10000) {
            float width = measure(s, size, face);
            if (width > max_width)
                size *= max_width / width;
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
};

void icon(Canvas& c, Action a, float x, float y, Color col) {
    auto l = [&](float u, float v, float U, float V) { c.line(x + u, y + v, x + U, y + V, 1.85f, col); };
    switch (a) {
    case Action::Resume:
        l(-5, -8, 7, 0);
        l(7, 0, -5, 8);
        l(-5, 8, -5, -8);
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
        l(-6,-9,6,-9); l(6,-9,6,9); l(-6,9,6,9); l(-6,-9,-6,9); l(-2,6,2,6);
        break;
    case Action::Story:
        l(-9,-7,0,-5); l(0,-5,9,-7); l(-9,-7,-9,6); l(9,-7,9,6); l(-9,6,0,8); l(0,8,9,6); l(0,-5,0,8);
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
    case Action::Options:
        for (int i = -6; i <= 6; i += 6) {
            l(-9, i, 9, i);
            float k = i ? -4 : 4;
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
} // namespace

std::vector<MenuEntry> ride_menu(const HudState& s) {
    if (s.online_race) return {{Action::Resume,"继续比赛","Esc"},
                               {Action::Friends,"好友房间","F4"},
                               {Action::Leave,"退出比赛",""}};
    const bool free = !s.event && !(s.bus && s.bus->active()) && s.trial_phase == TrialPhase::FreeRide && s.practice_phase == PracticePhase::Off;
    if (s.options_open) {
        std::vector<MenuEntry> rows{{Action::Detail, "仪表信息",
                                     s.detail == 0   ? "自动"
                                     : s.detail == 1 ? "简略"
                                                     : "详细"},
                                    {Action::Camera, "视角", s.camera_label},
                                    {Action::TouchStyle, "触屏操控", s.touch_joystick ? "摇杆" : "双键与横滑"},
                                    {Action::TouchSide, "转向位置", s.touch_swapped ? "右手" : "左手"},
                                    {Action::Ghost, "个人最佳影子", s.ghost_enabled ? "开启" : "关闭"},
                                    {Action::Mute, "游戏声音", s.muted ? "关闭" : "开启"},
                                    {Action::Fullscreen, "全屏显示", s.fullscreen ? "开启" : "关闭"}};
        if (free) {
            rows.push_back({Action::Mode, "驾驶模式", mode(s)});
            rows.push_back({Action::Weather, "天气", weather(s)});
            constexpr const char* levels[]{"关闭","稀疏","标准","高峰","随时间变化"};
            rows.push_back({Action::Traffic, "道路车流", levels[s.traffic]});
            rows.push_back({Action::TrafficHints, "来车提示", s.traffic_hints ? "开启" : "关闭"});
        }
        rows.push_back({Action::Back, "返回", "Esc"});
        return rows;
    }
    std::vector<MenuEntry> rows{{Action::Resume, s.paused ? "返回暂停画面" : "继续" + ride(s), "Esc"}};
    if (free) {
        rows.push_back({Action::Routes, "计时与路线", "L"});
        rows.push_back({Action::Maps, "地图与旅行", "M"});
        rows.push_back({Action::Garage, "车库与调校", "Tab"});
        rows.push_back({Action::Place, "在此放置检查门", "C"});
        rows.push_back({Action::Rewind, "倒回练习", "Z"});
        rows.push_back({Action::Section, "区间练习", "F3"});
        rows.push_back({Action::Activities, "骑行活动", "J"});
        rows.push_back({Action::CityMapOpen, "查看大地图", "Y"});
        rows.push_back({Action::Phone, "手机", "I"});
        rows.push_back({Action::Story, "剧情与生涯", "Shift+I"});
        rows.push_back({Action::Challenges, "好友预算挑战", "Q"});
        rows.push_back({Action::Friends, "好友联机", "F4"});
        rows.push_back({Action::Playback, "骑行回放", "F2"});
    } else {
        if (s.bus && s.bus->active()) {
            if (!s.bus->primary().empty()) rows.push_back({Action::BusCommand, s.bus->primary(), "E"});
        } else if (s.event) {
            rows.push_back({Action::Retry, "重新开始", "R"});
            if (s.event->running()) rows.push_back({Action::CityMapOpen, "查看大地图", "Y"});
            if (s.event->phase()==ActivityPhase::Chasing) rows.push_back({Action::EventRecover, "回到路上", "F"});
        } else if (s.trial_phase == TrialPhase::Workshop) {
            rows.push_back({Action::Place, "放置检查门", "C"});
            rows.push_back({Action::Undo, "撤销上一道门", "Shift+C"});
            rows.push_back({Action::Start, "保存并挑战", "Enter"});
        } else if (s.practice_phase == PracticePhase::Off || s.practice_is_section) {
            if (s.practice_is_section && s.vehicle==VehicleId::Bike)
                rows.push_back({Action::Garage, "改车再试", "Tab"});
            rows.push_back({Action::Retry, "重新开始", "R"});
        }
        rows.push_back({Action::Leave, "退出到自由骑行", ""});
    }
    rows.push_back({Action::Options, "骑行设置", ""});
    if (free)
        rows.push_back({Action::Quit, "退出游戏", ""});
    return rows;
}

std::string format_race_time(double ms) {
    const int t = static_cast<int>(std::llround(std::max(0., ms)));
    return fmt("%02d:%02d.%03d", t / 60000, t / 1000 % 60, t % 1000);
}
std::string format_delta_time(double ms) { return fmt("%+.3f s", ms * .001); }

namespace {
void menu(Canvas& c, const HudState& s) {
    const auto rows=ride_menu(s);
    const bool settings=s.options_open && !s.online_race;
    const bool dual=rows.size()>9 && c.h<165+float(rows.size())*46;
    const int count=dual ? (int(rows.size())+1)/2 : int(rows.size());
    const float w=dual ? std::min(c.w,668.f) : c.w<520 ? c.w : 408.f;
    const bool tight=dual && w<530;
    const float left=(tight?22.f:36.f)-12*(1-s.reveal);
    c.rect(0, 0, c.w, c.h, {.01f, .025f, .05f, .28f * s.reveal});
    c.rect(0, 0, w, c.h, ink);
    c.rect(w - 1, 0, 1, c.h, hair);
    const float y=std::max(16.f,(c.h-165-count*52)*.38f);
    c.text(left, y + 38, 48, "FORZERO", white, Face::Sport);
    const float end = left + c.measure("FORZERO", 48, Face::Sport) + 12;
    c.quad(c.point(end + 8, y + 2, blue), c.point(end + 53, y + 2, blue), c.point(end + 45, y + 41, blue),
           c.point(end, y + 41, blue));
    c.text(end + 24, y + 36, 43, "2", white, Face::Sport, .5f);
    c.text(left+1,y+75,15,s.online_race?"好友联机":settings?"骑行设置":ride(s)+"已暂停",ice,Face::Bold);
    // Fill down each column in keyboard order. Keep every action accessible
    // by touch, including the last two rows on the shortest phone layout.
    const float pitch=std::min(55.f,(c.h-y-165)/count);
    const float column=(w-2*left+20)/(dual?2:1);
    if (dual) c.rect(w/2,y+100,1,count*pitch-4,hair);
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        const bool active = int(i) == s.focus;
        const float top=y+100+(int(i)%count)*pitch;
        const float bx=left-10+(int(i)/count)*column+4, bw=column-8;
        const float mid=top+pitch*.5f-2;
        const bool show_icon=!settings && !tight;
        if (active) c.box(bx,top,bw,pitch-4,blue);
        if (show_icon) icon(c,row.action,bx+22,mid,active?white:dim);
        const float label=bx+(show_icon?45:10);
        const auto detail=s.touch_ui && !settings ? std::string_view{} : std::string_view(row.detail);
        const float detail_size=tight?13.f:15.f;
        const float reserve=detail.empty()?0:std::min(c.measure(detail,detail_size,Face::Body),bw*.42f)+8;
        c.text(label,mid+6,tight?16:19,row.name,white,Face::Bold,0,bx+bw-label-10-reserve);
        c.text(bx+bw-10,mid+5,detail_size,detail,active?white:dim,Face::Body,1,bw*.42f);
        c.hit(row.action,int(i),bx,top,bw,pitch-4);
    }
    c.rect(left, c.h - 55, w - left - 36, 1, hair);
    if (s.toast_text.empty() && !s.loading_map)
        c.text(left,c.h-23,14,s.touch_ui?"轻触选择，滑出按钮取消":"↑ ↓ 选择      Enter 确认      Esc 返回",
               dim,Face::Body,0,w-left-24);
    if (c.w > w + 325) {
        c.box(c.w - 316, c.h - 132, 284, 102, panel);
        c.rect(c.w - 316, c.h - 112, 3, 62, ice);
        c.text(c.w - 292, c.h - 91, 23, s.map_label, white, Face::Bold);
        c.text(c.w - 292, c.h - 58, 15,
               string(s.vehicle == VehicleId::Bike ? "自行车" : "摩托车") + "，" + mode(s) + "模式", dim);
        c.text(c.w - 56, c.h - 58, 15, weather(s), ice, Face::Body, 1);
    }
}

#include "render/time_trial_ui.inl"
#include "render/garage.inl"
#include "render/route_editor.inl"
#include "render/city_map_ui.inl"
#include "render/activity_ui.inl"
#include "render/venue_ui.inl"
#include "render/skin_preview.inl"
#include "render/journey_ui.inl"
#include "render/playback_ui.inl"

void drawer(Canvas& c, const HudState& s) {
    const float w = std::min(c.w, 490.f), edge = w - 30;
    const float y = std::max(22.f, (c.h - 650) * .4f);
    c.rect(0, 0, c.w, c.h, {0, 0, .02f, .28f});
    c.rect(0, 0, w, c.h, ink);
    c.chevron(34, y + 19, -1, ice);
    c.text(57, y + 29, 26, s.maps_open ? "地图与旅行" : "车库与调校", white, Face::Bold);
    c.text(edge, y + 26, 15, s.touch_ui ? "返回" : "返回  Esc", dim, Face::Body, 1);
    c.hit(Action::Back, 0, 0, y - 6, w, 56);
    if (s.maps_open) {
        const int n = int(s.map_items.size());
        c.text(30, y + 70, 15, "选择骑行地点", ice);
        c.text(edge, y + 70, 15, fmt("第 %d 项，共 %d 项", s.map_cursor+1, n), dim, Face::Bold, 1);
        const float pitch = std::min(61.f, (c.h-y-157)/8);
        for (int i=0; i<n; ++i) {
            const float top=y+90+i*pitch;
            const bool selected=i==s.map_cursor;
            if (selected) c.box(21, top, w-42, pitch-4, blue);
            else c.rect(30, top+pitch-3, w-60, 1, hair);
            const auto& m=s.map_items[i];
            c.text(35,top+pitch/2+4,14,fmt("%02d",i+1),selected ? white : dim,Face::Bold);
            c.text(72,top+pitch/2+5,18,m.label,white,Face::Bold,0,w-225);
            c.text(edge-23,top+pitch/2+4,15,m.active ? "当前地点" : "前往",selected ? white : ice,Face::Body,1);
            c.chevron(edge-4,top+pitch/2-2,1,white);
            c.hit(Action::Select,i,21,top,w-42,pitch-4);
        }
        c.text(30,c.h-28,14,s.touch_ui ? "轻触列表选择，轻触顶部返回" : "↑ ↓ 选择     Enter 前往",dim);
        return;
    }
    const char* tabs[] = {"装车", "驾驶调校", "声音"};
    const float tw = (w - 48) / 3;
    for (int i = 0; i < 3; ++i) {
        float x = 24 + i * tw;
        if (s.garage_tab == i)
            c.rect(x, y + 100, tw, 3, blue);
        c.text(x + tw / 2, y + 85, 17, tabs[i], s.garage_tab == i ? white : dim, Face::Bold, .5f);
        c.hit(Action::Tab, i, x, y + 51, tw, 52);
    }
    const bool tune = s.garage_tab == 1, bike = s.vehicle == VehicleId::Bike;
    c.text(30, y + 138, 15, tune ? "调校不占用改装预算" : fmt("已载入 %d 个自定义音效", s.custom_wav_count),ice);
    c.text(edge, y + 138, 15, "恢复默认", white, Face::Bold, 1);
    c.hit(Action::Reset, 0, edge - 90, y + 107, 96, 45);
    const char* tuning[] = {"预设", "胎压", "制动力度", "转向响应", "传动微调"};
    const char* sound[] = {"音量", "静音", "音源", "试听", "重新扫描"};
    const float pitch = std::min(62.f, (c.h - y - 279) / 5);
    for (int i = 0; i < 5; ++i) {
        const float top = y + 156 + i * pitch;
        const bool sel = i == (tune ? s.tuning_row : s.audio_row);
        if (sel)
            c.box(20, top, w - 40, pitch - 3, {.09f, .21f, .44f, 1});
        string label = tune ? tuning[i] : sound[i], val;
        if (tune)
            val = i ? fmt("%+.0f%%", 100 * s.tuning.param(i - 1)) : s.tuning_preset_label;
        else if (i == 0)
            val = fmt("%.0f%%", 100 * s.audio_volume);
        else if (i == 1)
            val = s.muted ? "开启" : "关闭";
        else if (i == 2)
            val = s.audio_use_custom ? "优先使用自定义音效" : "原版音效";
        else
            val = i == 3 ? sound_slots[s.audio_preview_slot].name : "扫描 WAV 文件";
        c.text(33, top + pitch * .5f + 5, 16, label, sel ? white : dim);
        c.text((w + 98) * .5f, top + pitch * .5f + 5, 16, val, white, Face::Bold, .5f, w - 215);
        c.hit(Action::Select, i, 20, top, w - 40, pitch - 3);
        if (tune || i != 4)
            for (int d : {-1, 1}) {
                float x = d == -1 ? 145 : edge - 10;
                c.chevron(x, top + pitch * .5f - 1, float(d), sel ? white : dim);
                c.hit(Action::Adjust, (i + 1) * d, x - 22, top, 44, pitch - 3);
            }
    }
    if (tune) {
        const auto bt = build_tuned_vehicle(s.vehicle, s.parts, s.tuning);
        c.text(30, c.h - 83, 15,
               fmt("公路 %.1f    %s %.1f km/h", bt.road_speed * 3.6, bike ? "冲刺" : "增压", bt.sprint_speed * 3.6),
               ice);
        c.text(30, c.h - 56, 14,
               fmt("抓地 %.2f   制动 %.2f   转向 %.2f   动力 %.2f", bt.road_grip, bt.brake_power, bt.steer_scale,
                   bt.force),
               dim, Face::Body, 0, w - 60);
    }
    if (!s.toast_text.empty() || s.loading_map) return;
    c.text(30, c.h - 24, 14,
           s.touch_ui ? (tune ? "轻触箭头调整，轻触顶部返回" : "轻触箭头选声音，再点名称试听")
           : tune     ? "[ ] 切换分页    ← → 调整"
                      : "← → 调整    Enter 试听或扫描",
           dim);
}

// North-up view. Clip each road to the map rectangle, including segments with both ends outside.
void minimap(Canvas& c, const HudState& s, float x, float y, float size) {
    const float cx = x + size * .5f, cy = y + size * .5f, r = size * .5f - 7;
    c.box(x, y, size, size, panel, 10);
    const float ratio = r / 110;
    auto px = [&](double u) { return cx + float(u - s.position.x) * ratio; };
    auto py = [&](double v) { return cy + float(v - s.position.z) * ratio; };
    auto segment = [&](double x1, double z1, double x2, double z2, Color tint, float thickness) {
        chart_line(c,px(x1),py(z1),px(x2),py(z2),cx,cy,r,r,thickness,tint);
    };
    if (s.world)
        for (auto seg : s.world->nearby_roads(s.position.x, s.position.z, 110))
            segment(seg.x,seg.z,seg.end_x,seg.end_z,{.54f,.66f,.78f,1},3);
    if (s.world) {
        const auto sites=roadside_landmarks(s.world->campus(),s.world->map_revision());
        for (const auto& site : sites) {
            const auto u=px(site.x),v=py(site.z);
            if (std::abs(u-cx)>r-4 || std::abs(v-cy)>r-4) continue;
            c.box(u-4,v-4,8,8,ink,4);
            c.box(u-3,v-3,6,6,{1,.81f,.35f,1},3);
        }
        draw_city_minimap(c,s,cx,cy,r,px,py);
        if (const auto* site=nearest_roadside_landmark(sites,s.position.x,s.position.z)) {
            c.box(x+5,y+size-26,size-10,22,ink,6);
            c.text(cx,y+size-10,13,std::string(site->name),white,Face::Bold,.5f,size-16);
        }
    }
    if (s.route_preview) {
        const auto& points=s.route_preview->preview;
        for (size_t i=1;i<points.size();++i) {
            const auto& a=points[i-1];
            const auto& b=points[i];
            segment(a.x,a.z,b.x,b.z,ice,4);
        }
    }
    if (s.gates)
        for (size_t i = s.gates->size(); i-- > 0;) {
            // Draw the current gate last when a loop shares its start and finish.
            if (s.trial_phase != TrialPhase::Workshop && int(i) < s.gate_index) continue;
            const auto& p = (*s.gates)[i].pos;
            if (std::abs(px(p.x) - cx) < r && std::abs(py(p.z) - cy) < r)
                c.box(px(p.x) - 4, py(p.z) - 4, 8, 8, int(i) == s.gate_index ? warning : ice, 3);
        }
    if (s.guide_path)
        for (size_t i=1; i<s.guide_path->size(); ++i) {
            const auto& a=(*s.guide_path)[i-1];
            const auto& b=(*s.guide_path)[i];
            segment(a.x,a.z,b.x,b.z,ink,7);
            segment(a.x,a.z,b.x,b.z,ice,4);
        }
    if (s.navigation && s.marker && (!s.guide_path || s.guide_path->empty())) {
        // A dotted bearing is distinct from a navigable road route.
        const float dx=px(s.marker->x)-cx, dy=py(s.marker->z)-cy;
        const float len=std::hypot(dx,dy);
        for (float d=14;d<std::min(len,r-4);d+=8)
            c.box(cx+dx*d/len-2,cy+dy*d/len-2,4,4,ice,2);
    }
    const auto mark=[&](Vec3 p, float radius, Color col) {
        const float u=px(p.x)-cx, v=py(p.z)-cy;
        const float scale=std::max(1.f,std::max(std::abs(u),std::abs(v))/(r-radius));
        c.box(cx+u/scale-radius,cy+v/scale-radius,2*radius,2*radius,col,radius);
    };
    for (auto p : s.peer_points) mark(p,4,warning);
    if (s.marker) {
        if (s.event && s.event->chase()) {
            if (auto ping=s.event->ping()) {
                const float age=float(ping->age_ms/4200.);
                mark(*s.marker,8+age*13,{1,.596f,.322f,.5f*(1-age)});
            }
        }
        if (s.navigation) {
            mark(*s.marker,8,ink);
            mark(*s.marker,6,ice);
            mark(*s.marker,3,blue);
        } else mark(*s.marker,6,warning);
    }
    auto tip = [&](float a, float b, Color col) {
        float dx = std::cos(s.heading), dy = std::sin(s.heading);
        return c.point(cx + dx * a - dy * b, cy + dy * a + dx * b, col);
    };
    for (float k : {1.32f, 1.f}) {
        auto color = k > 1 ? white : blue;
        c.quad(tip(12 * k, 0, color), tip(-9 * k, 8 * k, color), tip(-5 * k, 0, color), tip(-9 * k, -8 * k, color));
    }
    c.text(x + 10, y + 21, 13, "N", ice, Face::Bold);
    c.hit(Action::CityMapOpen, 0, x, y, size, size);
}

void touch_controls(Canvas& c, const HudState& s, bool moto) {
    const TouchLayout layout(c.w, c.h, s.touch_swapped, s.touch_joystick);
    const Color plate{.025f, .048f, .084f, .71f};
    const Color red{.9f, .19f, .22f, 1.f};
    auto button = [&](TouchRect r, bool held, Color active) {
        c.box(r.x, r.y, r.w, r.h, held ? active : plate, 17);
        c.box(r.x + 1, r.y + 1, r.w - 2, r.h - 2, held ? active : hair, 16);
        c.box(r.x + 2, r.y + 2, r.w - 4, r.h - 4, held ? active : panel, 15);
    };
    auto pedal = [&](TouchRect r, bool held, Color active, std::string_view text) {
        button(r, held, active);
        c.text(r.cx(), r.cy() + 6, 20, text, white, Face::Bold, .5f);
        c.box(r.cx() - 15, r.bottom() - 13, 30, 3, held ? white : active, 1.5f);
    };
    pedal(layout.skill, s.touch_sprint || s.sprinting, blue, moto ? "增压" : "冲刺");
    if (!s.touch_joystick) {
        pedal(layout.gas, s.touch_gas, blue, "加速");
        pedal(layout.brake, s.touch_brake, red, "刹车");
        auto arrow = [&](TouchRect r, int sign) {
            const float amount = std::max(0.f, float(s.stick_x) * sign);
            button(r, amount > 0, blue);
            const float x = r.cx(), y = r.cy() - 3;
            c.line(x - sign * 7, y - 14, x + sign * 7, y, 5, white);
            c.line(x + sign * 7, y, x - sign * 7, y + 14, 5, white);
            c.rect(r.x + 13, r.bottom() - 14, r.w - 26, 4, hair);
            const float fill = (r.w - 26) * amount;
            c.rect(sign < 0 ? r.right() - 13 - fill : r.x + 13, r.bottom() - 14, fill, 4, ice);
        };
        arrow(layout.left, -1);
        arrow(layout.right, 1);
        return;
    }
    // Clamp only the visual indicator. Both axes can still reach full travel together.
    const float cx = layout.stick.cx(), cy = layout.stick.cy();
    const auto color = s.stick_y < 0 ? red : ice;
    c.box(layout.stick.x, layout.stick.y, 124, 124, panel, 62);
    c.line(cx - 49, cy, cx + 49, cy, 1, hair);
    c.line(cx, cy - 49, cx, cy + 49, 1, hair);
    const auto radius = std::max(1., std::hypot(s.stick_x, s.stick_y));
    const float tx = cx + float(43 * s.stick_x / radius), ty = cy - float(43 * s.stick_y / radius);
    if (s.touching_stick)
        c.line(cx, cy, tx, ty, 4, color);
    else {
        c.text(cx, cy - 32, 13, "加速", ice, Face::Bold, .5f);
        c.text(cx, cy + 42, 13, "刹车", dim, Face::Bold, .5f);
    }
    c.box(tx - 13, ty - 13, 26, 26, s.touching_stick ? color : white, 13);
}

void instruments(Canvas& c, const HudState& s) {
    const bool small = c.w < 650, moto = s.vehicle == VehicleId::Trail;
    const float pad = small ? 14 : 25, w = small ? 202 : 252, h = s.detail == 1 ? 96 : s.detail == 2 ? 180 : 145;
    const float x = pad, y = s.touch_ui || small ? pad + 58 : c.h - pad - h;
    const float size = small ? 120 : 158;
    minimap(c, s, c.w - size - pad, (s.touch_ui || small) ? pad + 58 : c.h - size - pad, size);
    if (s.touch_ui) touch_controls(c, s, moto);
    c.box(x, y, w, h, panel, 10);
    c.rect(x + 16, y, 46, 3, blue);
    c.text(x + 16, y + 62, 64, fmt("%.1f", std::abs(s.speed_kmh)), white, Face::Sport, 0, w - 94);
    c.text(x + w - 17, y + 58, 16, "km/h", dim, Face::Bold, 1);
    const float amount = std::clamp(float(s.energy01), 0.f, 1.f);
    c.rect(x + 17, y + 78, w - 34, 5, hair);
    c.rect(x + 17, y + 78, (w - 34) * amount, 5, s.boost_locked ? warning : s.sprinting ? blue : ice);
    if (s.detail != 1) {
        string status = moto ? fmt("%d 挡  %.0f rpm", s.gear + 1, s.rpm) : fmt("耐力 %.0f%%", amount * 100);
        c.text(x + 17, y + 108, 15, status, white, Face::Bold, 0, small ? 87 : 115);
        c.text(x + w - 17, y + 108, 14,
               s.boost_locked   ? "冷却"
               : s.skill_active ? s.skill_label
                                : fmt("坡度 %+.1f%%", 100 * s.grade),
               ice, Face::Body, 1, small ? 73 : 95);
        c.text(x + 17, y + 131, 13, mode(s) + "模式", dim);
        c.text(x + w - 17, y + 131, 13, fmt("抓地负载 %.0f%%", s.grip_load * 100), s.grip_load > 1 ? warning : dim,
               Face::Body, 1);
        if (s.detail == 2 && s.has_front_load) {
            c.rect(x + 17, y + 143, w - 34, 3, hair);
            c.rect(x + 17, y + 143, (w - 34) * float(clamp(1 - s.front_load, 0., 1.)), 3, blue);
            c.text(x + 17, y + 168, 14, fmt("后轮 %.0f%%", 100 * (1 - s.front_load)), white);
            c.text(x + w - 17, y + 168, 14, fmt("前轮 %.0f%%", 100 * s.front_load), white, Face::Body, 1);
        }
    }
    c.hit(Action::Detail, 0, x, y, w, h);
    if(s.can_shift && s.tuning.assembly) {
        const auto m=resolve_assembly(*s.tuning.assembly);
        if(m.chain && m.cogs.size()>1) {
            float yy=s.touch_ui || small?y+h+5:y-51;
            const float key=(w-76)/2;
            c.box(x,yy,w,46,panel);
            c.text(x+w*.5f,yy+29,16,fmt("%d 齿",m.cog),ice,Face::Bold,.5f);
            for(int i=0;i<2;++i) {
                const bool enabled=m.cog!=(i?m.cogs.front():m.cogs.back());
                garage_ui::button(c,i+1,i?x+w-key:x,yy,key,46,i?"加挡":"减挡",
                    enabled?garage_ui::selected:ink,enabled?Action::ShiftCog:Action::None);
            }
        }
    }
    c.box(pad, pad, 100, 44, panel);
    for (int i = 0; i < 3; ++i)
        c.rect(pad + 15, pad + 15 + i * 6, 18, 2, white);
    c.text(pad + 46, pad + 28, 16, "菜单", white, Face::Bold);
    c.hit(Action::Menu, 0, pad, pad, 100, 44);
    if (!small) {
        c.box(pad + 110, pad, 188, 44, panel);
        c.text(pad + 126, pad + 28, 16, s.map_label, white, Face::Bold);
    }
    c.box(c.w - pad - 114, pad, 114, 44, panel);
    c.text(c.w - pad - 57, pad + 28, 15, s.camera_label.empty() ? "第三人称" : s.camera_label, white, Face::Bold,
           .5f);
    c.hit(Action::Camera, 0, c.w - pad - 114, pad, 114, 44);
    if (s.touch_ui) {
        const float bx = c.w - pad - 196;
        c.box(bx, pad, 72, 44, panel);
        c.text(bx + 36, pad + 28, 16, "车铃", white, Face::Bold, .5f);
        c.hit(Action::Bell, 0, bx, pad, 72, 44);
    }
}

void race_info(Canvas& c, const HudState& s) {
    bool practice = s.practice_phase != PracticePhase::Off;
    if (!practice && s.trial_phase == TrialPhase::FreeRide)
        return;
    float w = std::min(375.f, c.w - 32), x = (c.w - w) / 2,
          y = (c.w < 650 || (s.touch_ui && c.w < 1050)) ? 270
              : c.w < 1050                              ? 83
                                                        : 25;
    const auto& stats = s.practice_stats;
    bool finish =
        practice ? s.practice_phase == PracticePhase::SectionFinished : s.trial_phase == TrialPhase::Finished;
    if (!practice && s.trial_phase == TrialPhase::Countdown) {
        c.box(c.w / 2 - 48, y + 60, 96, 98, panel);
        c.text(c.w / 2 - 4, y + 131, 69, to_string(std::max(1, (s.countdown_ticks + 119) / 120)), white,
               Face::Sport, .5f);
        return;
    }
    if (!practice && s.trial_phase == TrialPhase::Workshop) {
        c.box(x, y, w, 70, panel);
        c.text(c.w / 2, y + 28, 17, fmt("已放置 %d 道检查门", s.workshop_gate_count), ice, Face::Bold, .5f);
        c.text(c.w / 2, y + 54, 14,
               s.touch_ui ? "打开菜单放置、撤销或保存检查门" : "C 放置    Shift+C 撤销    Enter 保存并挑战", white,
               Face::Body, .5f);
        return;
    }
    c.box(x, y, w, finish ? 165 : 109, panel);
    c.rect(x + 16, y, 48, 3, ice);
    bool best = practice ? stats.new_best : s.last_new_pb;
    string label = practice ? "区间练习（不计成绩）"
                            : route_title(s.route_name) + "  " +
                                  fmt("第 %d 门，共 %d 门", s.gate_index - s.first_timed_gate + 1, s.gate_total);
    if (!practice && (s.laps>1 || s.reverse))
        label = string(s.reverse ? "反向  " : "") + (s.laps>1 ? fmt("第 %d 圈，共 %d 圈  ",s.lap,s.laps) : "") +
                fmt("第 %d 门",s.gate_index-s.first_timed_gate+1);
    if (s.team && s.laps==1)
        label=fmt("车队赛    第 %d 门，共 %d 门",s.gate_index-s.first_timed_gate+1,s.gate_total);
    if (s.online_race && s.gate_total==0) label=s.district_chase?"街区捉人":"多人捉人";
    if (finish)
        label = best ? "刷新个人最佳" : practice ? "练习完成" : "完赛";
    c.text(x + 17, y + 26, 15, label, ice, Face::Bold, 0, w - (s.team?166:145));
    const auto pb = practice ? stats.best_ms : s.pb_ms;
    if (pb)
        c.text(x + w - 16, y + 26, 14, "PB  " + format_race_time(*pb), dim, Face::Body, 1);
    string clock = format_race_time(practice ? (finish ? stats.section_ms : s.practice_elapsed_ms)
                                             : (finish ? s.last_finish_ms : s.elapsed_ms));
    if (s.practice_phase == PracticePhase::LeadInReplay)
        clock = fmt("%.1f 秒后接管", s.practice_lead_in_sec);
    c.text(x + 16, y + 65, 37, clock, white, Face::Sport);
    auto delta = practice ? std::optional<double>{} : finish ? s.last_finish_delta_ms : s.last_split_delta_ms;
    if (practice && finish)
        delta = stats.section_ms - stats.orig_section_ms;
    if (delta)
        c.text(x + w - 16, y + 61, 19, format_delta_time(*delta), *delta <= 0 ? ice : warning, Face::Bold, 1);
    string note = s.ghost_enabled ? (s.ghost_active ? "影子已启用" : "暂无影子") : "影子已关闭";
    if (s.team) {
        c.text(x+w-17,y+27,16,fmt("第 %d 名，共 %d 人",s.team_rank,s.team_size+1),white,Face::Bold,1);
        note = s.burst>0 ? fmt("弹弓加速 %.1f 秒",s.burst)
             : s.wake>=1 ? "侧切加速" : s.wake>0 ? fmt("尾流 %.0f%%",s.wake*100) : "跟车积累尾流";
        if (s.wake>0) c.rect(x+17,y+99,float(124*s.wake),3,ice);
    } else if (s.ghost_gap_m)
        note = std::abs(*s.ghost_gap_m)<.05 ? "与影子并排" : fmt("影子间距 %+.1f m", *s.ghost_gap_m);
    if (!s.online_race && !practice && s.route_preview && size_t(s.gate_index)<s.route_preview->gate_names.size() &&
        size_t(s.gate_index)<s.route_preview->gates.size()) {
        const auto& p=s.route_preview->gates[s.gate_index].pos;
        const auto target=s.route_preview->gate_names[s.gate_index]+fmt("  %.0f m",std::hypot(p.x-s.position.x,p.z-s.position.z));
        c.text(x+w-17,y+92,14,target,ice,Face::Bold,1,w-178);
    }
    if (practice && finish)
        note = fmt("入弯 %.1f    弯心 %.1f    出弯 %.1f km/h", stats.entry_speed_kmh, stats.min_apex_kmh,
                   stats.exit_speed_kmh);
    else if (s.practice_phase == PracticePhase::LeadInReplay)
        note = fmt("入弯 %.1f km/h    倾角 %+.0f°    区间 %.1f s", stats.entry_speed_kmh, s.practice_entry_lean_deg,
                   s.practice_entry_offset_sec);
    else if (practice)
        note = fmt("原段 %.3f s   ", stats.orig_section_ms * .001) + note + "   按 F4 或 F2 调整";
    if (s.online_race) {
        note=s.room_status;
        if (s.burst>0) note=fmt("弹弓加速还剩 %.1f 秒",s.burst);
        else if (s.wake>=1) note="向侧面切出即可加速";
        else if (s.wake>0) note=fmt("正在跟车，已积累 %.0f%% 尾流",s.wake*100);
        if (s.wake>0) c.rect(x+17,y+99,float((w-34)*s.wake),3,ice);
    }
    c.text(x + 17, y + 92, 14, note, dim, Face::Body, 0, practice || s.online_race ? w-34 : 142.f);
    if (finish) {
        c.box(x + 15, y + 108, w - 30, 43, blue);
        c.text(c.w / 2, y + 136, 17, s.online_race?"查看好友房间":s.touch_ui ? "立即重试" : "按 R 立即重试", white, Face::Bold, .5f);
        c.hit(s.online_race?Action::Friends:Action::Retry, 0, x + 15, y + 108, w - 30, 43);
    }
}
} // namespace

std::vector<HudVertex> build_game_hud(const HudState& s, int width, int height, std::vector<UiButton>* buttons) {
    if (buttons)
        buttons->clear();
    if (!s.visible || width <= 0 || height <= 0)
        return {};
    Canvas c(width, height, buttons);
    if (s.playback) draw_playback(c,s);
    else if (s.journey) draw_journey(c,s);
    else if (s.city_map) draw_city_map(c,s);
    else if (s.activities) draw_activity_panel(c,s);
    else if (s.bus && (s.bus->choosing() || (s.bus->active() && !s.menu_open && !s.paused)))
        draw_bus_ride(c,s);
    else if (s.editor)
        draw_route_editor(c,s);
    else if (s.routes_open && s.route_preview)
        route_library(c,s);
    else if (s.garage_open && s.garage_tab==0)
        garage_parts(c,s);
    else if (s.maps_open || s.routes_open || s.garage_open)
        drawer(c, s);
    else if (s.menu_open)
        menu(c, s);
    else if (s.result && !s.paused)
        trial_result(c,s);
    else {
        if (s.event && !s.event->running()) draw_event_result(c,s);
        else {
            instruments(c,s);
            race_info(c,s);
            if (s.event || s.navigation) draw_event_status(c,s);
            if (s.phone_available) journey_prompt(c,s);
            if (s.bus && !s.bus->active() && s.bus->nearby(s.position)>=0) draw_bus_prompt(c,s);
        }
        if (s.paused) {
            c.box(c.w / 2 - 107, c.h / 2 - 28, 214, 56, ink);
            c.text(c.w / 2, c.h / 2 + 7, 18, s.touch_ui ? "轻触继续骑行" : "按 P 继续骑行", white, Face::Bold, .5f);
            c.hit(Action::Unpause, 0, c.w / 2 - 107, c.h / 2 - 28, 214, 56);
        }
    }
    const string message = s.loading_map ? "正在加载" + s.loading_target : s.toast_text;
    if (!message.empty()) {
        float tw = std::min(c.w - 32, c.measure(message, 16, Face::Bold) + 42);
        const bool drawer_open = s.garage_open || s.maps_open || s.routes_open || s.menu_open;
        const bool free_ride = s.trial_phase == TrialPhase::FreeRide && s.practice_phase == PracticePhase::Off;
        const float y = s.garage_open && s.garage_tab==0 && s.vehicle==VehicleId::Bike && !s.loading_map ? c.h*.35f-22 : s.routes_open && c.w<810 ? c.h*.5f-22 : drawer_open ? c.h - 47 : s.touch_ui && c.w < tw + 645 ? (free_ride ? 272 : c.h - 285)
                                                   : s.touch_ui || c.w < 650 ? c.h - 69 : c.h - 201;
        c.box((c.w - tw) / 2, y, tw, 44, ink);
        c.text(c.w / 2, y + 28, 16, message, white, Face::Bold, .5f, tw - 24);
    }
    return std::move(c.verts);
}
} // namespace forzero
