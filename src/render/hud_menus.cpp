#include "render/hud_canvas.hpp"
#include "render/hud_overlay.hpp"

#include "race/activities.hpp"
#include "world/bus_ride.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace forzero {

std::vector<MenuEntry> ride_menu(const HudState& s) {
    using Action = UiAction;
    if (s.journey.online_race)
        return {{Action::Resume, "继续比赛", "Esc"},
                {Action::Friends, "好友房间", "F4"},
                {Action::Leave, "退出比赛", ""}};
    const bool free = !s.events.active && !(s.events.bus && s.events.bus->active()) &&
                      s.race.phase == TrialPhase::FreeRide && s.practice.phase == PracticePhase::Off;
    if (free && s.menu.section == SettingsPage::RideTools) {
        return {{Action::Section, "区间练习", "F3"}, {Action::Rewind, "倒回", "Z"},
                {Action::Playback, "骑行回放", "F2"}, {Action::Back, "返回", "Esc"}};
    }
    if (free && s.menu.section == SettingsPage::Create) {
        std::vector<MenuEntry> tools{{Action::Place, "在此放置检查门", "C"}, {Action::Routes, "路线与工坊", "L"}};
        if (!s.env.weather_locked) tools.push_back({Action::SceneStudio, "地图布置", "F12"});
        tools.push_back({Action::Back, "返回", "Esc"});
        return tools;
    }
    if (free && s.menu.section == SettingsPage::Community)
        return {{Action::Friends, "好友联机", "F4"}, {Action::Challenges, "好友预算挑战", "Q"}, {Action::Back, "返回", "Esc"}};
    if (s.menu.section == SettingsPage::Bindings && !s.input.binding_rows.empty()) return s.input.binding_rows;
    if (s.menu.section == SettingsPage::Guide) return {{Action::Back, "返回", "Esc"}};
    if (s.menu.section == SettingsPage::Environment && free && !s.env.weather_locked) {
        return {{Action::Weather, "天气", hud::weather_text(s)},
                {Action::Hour, "小时", s.env.clock_label},
                {Action::Minute, "分钟", s.env.clock_label},
                {Action::DayLength, "昼夜周期", s.env.cycle_label},
                {Action::WindSpeed, "风速", s.env.wind_speed},
                {Action::WindDirection, "风向", s.env.wind_direction},
                {Action::Gusts, "风力变化", s.env.gusts ? "阵风" : "稳定"},
                {Action::Back, "返回", "Esc"}};
    }
    if (s.menu.section == SettingsPage::Library) {
        std::vector<MenuEntry> rows{{Action::MapImport,"安装地图","JSON"},{Action::MapNew,"新建地图","离线编辑器"}};
        if(!s.menu.local_name.empty()) {
            rows.push_back({Action::MapCycle,"选择修订",s.menu.local_count});
            rows.push_back({Action::MapRide,"前往",s.menu.local_name});
            rows.push_back({Action::MapEdit,"编辑副本","另存新修订"});
            rows.push_back({Action::MapExport,"导出原稿","JSON"});
            rows.push_back({Action::MapDelete,s.menu.local_delete?"再次确认删除":"删除此修订",s.menu.local_delete?"5 秒内确认":"保留纪录"});
        }
        rows.push_back({Action::Back,"返回","Esc"});
        return rows;
    }
    if (s.menu.section == SettingsPage::Storage) {
        std::vector<MenuEntry> rows{{Action::ProfileCycle, "下次启动", s.menu.next_profile},
                {Action::Backup, "导出当前档案", "ZIP"},
                {Action::Restore, "从备份恢复", "另存为新档案"},
                {Action::ProfileNew, "新建空白档案", "保留原档案"},
                {Action::StoryImport, "安装剧情", "JSON"},
#ifdef __ANDROID__
                {Action::RepairContent, "检查并修复资源", "仅官方资源"},
#endif
        };
        if(s.menu.local_enabled) rows.push_back({Action::Library,"本机地图",s.menu.local_count});
        rows.push_back({Action::Back,"返回","Esc"});
        return rows;
    }
    if (s.menu.section == SettingsPage::Graphics) {
        const auto d = s.menu.actual_graphics.details();
        constexpr const char* levels[]{"", "低", "中", "高", "极致"};
        constexpr const char* effects[]{"关闭", "低", "高"};
        return {{Action::Quality, "画质档位", graphics_labels[int(s.menu.graphics.mode)]},
                {Action::RenderScale, s.menu.graphics.mode == GraphicsMode::Auto ? "比例上限" : "渲染比例",
                 std::to_string(s.menu.graphics.scale) + "%"},
                {Action::FrameLimit, "帧率上限",
                 s.menu.graphics.fps ? std::to_string(s.menu.graphics.fps) + " FPS" : "跟随屏幕"},
                {Action::Fxaa, "抗锯齿", ""},
                {Action::Shadows, "阴影质量", levels[int(d.shadows)]},
                {Action::Reflections, "反射质量", levels[int(d.reflections)]},
                {Action::Occlusion, "环境光遮蔽", effects[d.ao]},
                {Action::VolumeLight, "间接光照", ""},
                {Action::Bloom, "泛光效果", effects[d.bloom]},
                {Action::Scenery, "远景细节", levels[int(d.scenery)]},
                {Action::AirMotes, "空气粒子", ""},
                {Action::ShowFps, "显示帧率", ""},
                {Action::Developer, "开发者模式", ""},
                {Action::ResetGraphics, "恢复默认画质", ""},
                {Action::Back, "返回", "Esc"}};
    }
    if (s.menu.section == SettingsPage::Sizes) {
        return {{Action::ButtonSize, "按键大小", std::to_string(s.input.sizes.buttons) + "%"},
                {Action::StickSize, "摇杆大小", std::to_string(s.input.sizes.stick) + "%"},
                {Action::InstrumentSize, "仪表大小",
                 s.input.sizes.hud ? std::to_string(s.input.sizes.hud) + "%" : "自动"},
                {Action::ResetSizes, "恢复默认尺寸", ""},
                {Action::Back, "返回", "Esc"}};
    }
    if (s.menu.options_open) {
        std::vector<MenuEntry> rows{{Action::Detail, "仪表信息",
                                     s.menu.detail == 0   ? "自动"
                                     : s.menu.detail == 1 ? "简略"
                                                          : "详细"},
                                    {Action::Camera, "视角", s.ride.camera_label},
                                    {Action::Graphics, "画质与帧率", graphics_labels[int(s.menu.graphics.mode)]},
                                    {Action::Fullscreen, "全屏显示", s.menu.fullscreen ? "开启" : "关闭"},
                                    {Action::TouchStyle, "触屏操控", s.input.touch_joystick ? "摇杆" : "双键与横滑"},
                                    {Action::TouchSide, "转向位置", s.input.touch_swapped ? "右手" : "左手"},
                                    {Action::Sizes, "控件尺寸", "按键、摇杆与仪表"},
                                    {Action::Bindings, "按键绑定", "键盘与手柄"},
                                    {Action::Ghost, "个人最佳影子", s.race.ghost_enabled ? "开启" : "关闭"}};
        if (free) {
            rows.push_back({Action::Mode, "驾驶模式", hud::mode_text(s)});
            if (!s.env.weather_locked) {
                rows.push_back({Action::Environment, "骑行环境", s.env.clock_label + "  " + hud::weather_text(s)});
            }
            constexpr const char* levels[]{"关闭", "稀疏", "标准", "高峰", "随时间变化"};
            rows.push_back({Action::Traffic, "道路车流", levels[s.race.traffic]});
            rows.push_back({Action::TrafficHints, "来车提示", s.race.traffic_hints ? "开启" : "关闭"});
        }
        rows.push_back({Action::Mute, "游戏声音", s.ride.muted ? "关闭" : "开启"});
        if (free && !s.env.weather_locked) rows.push_back({Action::Storage, "作品与存档", "备份与恢复"});
        rows.push_back({Action::Guide, "操作指南", "键鼠、手柄与触屏"});
        rows.push_back({Action::Back, "返回", "Esc"});
        return rows;
    }
    std::vector<MenuEntry> rows{{Action::Resume, s.ride.paused ? "返回暂停画面" : "继续" + hud::ride_text(s), "Esc"}};
    if (free) {
        rows.insert(rows.end(), {
            {Action::Routes, "赛事中心", "L"}, {Action::Garage, "车库", "Tab"},
            {Action::CityMapOpen, "地图与旅行", "M"}, {Action::RideTools, "练习与回放", ""},
            {Action::Create, "创作工坊", ""}, {Action::Activities, "骑行活动", "J"},
            {Action::Story, "剧情与生涯", "Shift+I"}, {Action::Community, "好友联机", ""},
            {Action::Options, "设置", ""}, {Action::Phone, "手机", "I"}});
        if (s.menu.can_quit) rows.push_back({Action::Quit, "退出游戏", ""});
        return rows;
    } else {
        if (s.events.bus && s.events.bus->active()) {
            if (!s.events.bus->primary().empty()) rows.push_back({Action::BusCommand, s.events.bus->primary(), "E"});
        } else if (s.events.active) {
            rows.push_back({Action::Retry, "重新开始", "R"});
            if (s.events.active->running()) rows.push_back({Action::CityMapOpen, "查看大地图", "M"});
            if (s.events.active->phase() == ActivityPhase::Chasing) rows.push_back({Action::EventRecover, "回到路上", "F"});
        } else if (s.race.phase == TrialPhase::Workshop) {
            rows.push_back({Action::Place, "放置检查门", "C"});
            rows.push_back({Action::Undo, "撤销上一道门", "Shift+C"});
            rows.push_back({Action::Start, "保存并挑战", "Enter"});
        } else if (s.practice.phase == PracticePhase::Off || s.practice.is_section) {
            if (s.practice.is_section) {
                rows.push_back({Action::Section, "调整区间", "F3"});
                rows.push_back({Action::Garage, "改车再试", "Tab"});
            }
            rows.push_back({Action::Retry, "重新开始", "R"});
        }
        rows.push_back({Action::Leave, s.practice.is_section ? "结束练习，返回骑行" : "退出到自由骑行", ""});
    }
    rows.push_back({Action::Options, "骑行设置", ""});
    return rows;
}

namespace hud {
namespace {
using std::string;

// Main menu. The race diagram follows the same saved gates as the route library.
void wordmark(Canvas& c, float x, float y, float h) {
    auto stripe = [&](float u, float v, float w, float d, Color col) {
        auto p = [&](float a, float b) { return c.point(x + (a + .22f * (1 - b)) * h, y + b * h, col); };
        c.quad(p(u, v), p(u + w, v), p(u + w, v + d), p(u, v + d));
    };
    stripe(0, 0, 1.13f, .24f, accent);
    stripe(0, .38f, .78f, .23f, accent);
    stripe(0, .61f, .28f, .39f, accent);
    stripe(.45f, .76f, .56f, .24f, white);
    const float left = x + 1.46f * h;
    c.text(left, y + h, h * 1.37f, "FOR", white, Face::Sport);
    const float mid = left + c.measure("FOR", h * 1.37f, Face::Sport);
    c.text(mid, y + h, h * 1.37f, "ZERO", accent, Face::Sport);
    c.text(mid + c.measure("ZERO", h * 1.37f, Face::Sport) + h * .21f, y + h, h * 1.37f, "2", white, Face::Sport);
}

// Cut-paper dusk behind the saved course. Landscape and course share no
// coordinates, so even a short player-made sprint always fits the poster.
void race_poster(Canvas& c, const HudState& s, float x, float y, float w, float h, bool short_card,
                 bool selected, const string& key) {
    const float pad = short_card ? 18.f : std::clamp(.068f * w, 20.f, 32.f);
    c.gradient(x, y, w, h, {.39f, .153f, .105f, 1}, {.99f, .431f, .202f, 1}, 13);
    const float horizon = y + h * .73f;
    const float sun = std::min(h * (short_card ? .128f : .139f), w * .136f);
    const float sx = x + w * (short_card ? .46f : .825f), sy = horizon - sun * 1.08f;
    c.disc(sx, sy, sun, {1.f, .735f, .413f, .86f});
    auto ridge = [&](Color col, std::initializer_list<float> profile) {
        const float step = w / float(profile.size() - 1);
        float u = x, v = y + h * .87f;
        for (auto i = profile.begin() + 1; i != profile.end(); ++i) {
            c.quad(c.point(u, horizon - h * i[-1], col), c.point(u + step, horizon - h * (*i), col),
                   c.point(u + step, v, col), c.point(u, v, col));
            u += step;
        }
    };
    ridge({.763f, .326f, .187f, 1}, {.23f, .19f, .14f, .15f, .12f, .04f, .08f, .155f, .113f, .14f, .08f, .122f, .19f});
    ridge({.47f, .19f, .136f, 1}, {.128f, .17f, .16f, .087f, .073f, .042f, .028f, .035f, .07f, .055f, .098f, .13f});
    // A tiny viaduct below the ridge, inspired by the reservoir crossing.
    const Color bridge{.27f, .132f, .107f, 1};
    if (s.menu.home_course && s.menu.home_course->campus == "tai-tam-tuk") {
        const float deck = horizon - h * .097f;
        c.rect(x, deck, w * .38f, h * .009f, bridge);
        for (int i = 0; i < 7; ++i) {
            const float u = x + w * (.04f + i * .052f);
            c.rect(u, deck, w * .007f, h * .1f, bridge);
            c.rect(u - w * .006f, deck, w * .019f, h * .018f, bridge);
            if (i % 2) {
                c.stroke(u, deck, u, deck - h * .027f, 1.5f, bridge);
                c.disc(u, deck - h * .027f, 1.7f, {1, .77f, .46f, 1});
            }
        }
    }
    ridge({.195f, .114f, .102f, 1}, {.15f, .092f, .068f, .07f, .039f, .022f, .014f, .01f, .039f, .05f, .096f});
    c.gradient(x, horizon - 1, w, h * .1f, {.195f, .114f, .102f, 1}, {.15f, .10f, .093f, 1});
    c.gradient(x, horizon + h * .07f, w, h * .20f, {.15f, .10f, .093f, 1}, {.064f, .076f, .091f, 1}, 13);
    c.gradient(x, y, w, h * .49f, {.065f, .057f, .058f, .56f}, {.09f, .062f, .042f, 0}, 13);
    const auto* r = s.menu.home_course;
    const float head = y + pad + (short_card ? 14.f : 18.f);
    race_flag(c, x + pad + 2, head - (short_card ? 10.f : 13.f), short_card ? 19.f : 26.f, {1, .70f, .44f, 1});
    c.text(x + pad + (short_card ? 30.f : 41.f), head + (short_card ? 9.f : 12.f), short_card ? 26.f : 34.f,
           "赛事中心", white, Face::Bold);
    if (!short_card) {
        if (!key.empty()) keycap(c, x + w - pad, head, key);
        else c.chevron(x + w - pad - 4, head, 1, white);
    }
    if (r && !r->gates.empty()) {
        float diagramTop = short_card ? y + 21 : head + 39;
        float diagramHeight = short_card ? h - 42 : horizon - diagramTop - 29;
        const CoursePlot plot(*r, short_card ? x + w * .567f : x + pad, diagramTop,
                              short_card ? w * .36f : w - pad * 2, diagramHeight);
        const float weight = short_card ? 3.5f : std::clamp(h / 88, 3.6f, 5.6f);
        const Color shadow{.208f, .107f, .077f, 1};
        plot.trace(c, weight + 3.5f, shadow, 1);
        plot.trace(c, weight, {1, .945f, .8f, 1});
        const float startX = plot.px(r->gates.front().pos), startY = plot.py(r->gates.front().pos);
        c.disc(startX, startY, 2.14f * weight, shadow);
        c.disc(startX, startY, 1.69f * weight, white);
        c.disc(startX, startY, .97f * weight, accent);
        const auto end = r->gates.back().pos;
        if (std::hypot(plot.px(end) - startX, plot.py(end) - startY) > weight * 5) {
            c.disc(plot.px(end), plot.py(end), 1.7f * weight, shadow);
            c.disc(plot.px(end), plot.py(end), 1.2f * weight, ice);
        }
    }
    const float maxW = short_card ? w * .49f : w - 2 * pad;
    const float base = y + h - (short_card ? 18.f : pad * .94f);
    if (r) {
        c.text(x + pad, base - (short_card ? 24.f : 33.f), short_card ? 18.f : 24.f, route_title(r->name), white,
               Face::Bold, 0, maxW);
        string distance = r->length_m > 0 ? fmt("%.2f km    ", r->length_m * .001) : "";
        auto stats = distance + fmt("%d 道门", r->timed_gate_count());
        if (!short_card && s.menu.home_best) stats += "    最佳  " + format_race_time(*s.menu.home_best);
        c.text(x + pad, base, short_card ? 14.f : 17.f, stats, {1, .815f, .67f, 1}, Face::Bold, 0, maxW);
        if (short_card && s.menu.home_best && h > 159)
            c.text(x + pad, head + 35, 13, "最佳  " + format_race_time(*s.menu.home_best), white, Face::Body, 0, maxW);
    } else {
        c.text(x + pad, base, 17, "选择路线", white, Face::Bold);
    }
    if (selected) c.rect(x + pad, y + h - 3, 56, 3, accent);
}

// Large, two-tone wayfinding symbols for the four frequent destinations.
void home_symbol(Canvas& c, int item, float x, float y, float k, Color color, bool bike) {
    auto l = [&](float a, float b, float u, float v, Color col, float width = 2.1f) {
        c.stroke(x + a * k, y + b * k, x + u * k, y + v * k, width * k, col);
        c.disc(x + a * k, y + b * k, width * k / 2, col);
        c.disc(x + u * k, y + v * k, width * k / 2, col);
    };
    auto ring = [&](float a, float b, float r, float start, float end, Color col) {
        const int n = std::max(10, int((end - start) * .105f));
        for (int i = 0; i < n; ++i) {
            const float t = float(kPi / 180) * (start + i * (end - start) / n),
                        v = t + float(kPi / 180) * (end - start) / n;
            c.stroke(x + (a + r * std::cos(t)) * k, y + (b + r * std::sin(t)) * k,
                     x + (a + r * std::cos(v)) * k, y + (b + r * std::sin(v)) * k, 2.1f * k, col);
        }
    };
    switch (item) {
    case 2:
        ring(-13, 6, 8, 0, 360, dim);
        ring(13, 6, 8, 0, 360, dim);
        l(13, 6, 6, -12, color);
        l(6, -12, 11, -12, color);
        if (bike) {
            l(-13, 6, -6, -6, color);
            l(-6, -6, 8, -7, color);
            l(-13, 6, -1, 6, color);
            l(-1, 6, 8, -6, color);
            l(-1, 6, -7, -10, color);
            l(-10, -10, -4, -10, white);
            l(-1, 6, 1, 9, white);
        } else {
            l(-13, 6, -4, 4, color);
            l(-4, 4, 2, 4, color, 4);
            l(2, 4, 7, -4, color, 4);
            l(7, -4, 1, -5, color, 4);
            l(1, -5, -3, -3, color, 4);
            l(-3, -3, -16, -6, white, 3);
            l(10, -4, 16, -4, white);
        }
        break;
    case 3:
        l(-17, -8, -6, -13, dim);
        l(-6, -13, 0, -10, dim);
        l(-17, -8, -17, 15, dim);
        l(-17, 15, -6, 10, dim);
        l(-6, 10, 6, 15, dim);
        l(6, 15, 17, 10, dim);
        l(17, 10, 17, 1, dim);
        l(-6, -13, -6, 10, dim);
        l(6, 15, 6, 10, dim);
        ring(9, -9, 8, 146, 394, color);
        l(2.4f, -4.5f, 9, 6, color);
        l(15.6f, -4.5f, 9, 6, color);
        c.disc(x + 9 * k, y - 9 * k, 2.65f * k, color);
        break;
    case 4:
        ring(0, 0, 16, 188, 512, dim);
        l(-16, -2, -19, -10, dim);
        l(-16, -2, -8, -6, dim);
        l(-4, -7, 7, 0, color);
        l(7, 0, -4, 7, color);
        l(-4, 7, -4, -7, color);
        break;
    default:
        l(0, -17, 17, -8, dim);
        l(17, -8, 0, 1, color);
        l(0, 1, -17, -8, color);
        l(-17, -8, 0, -17, dim);
        l(0, 1, 0, 18, dim);
        l(-17, -8, -17, 9, dim);
        l(-17, 9, 0, 18, dim);
        l(0, 18, 17, 9, dim);
        l(17, 9, 17, -8, dim);
        l(-8, -12, 8.5f, -3, color);
        l(8.5f, -3, 8.5f, 4, color);
        break;
    }
}

void home_shortcut_icon(Canvas& c, Action a, float x, float y, Color color) {
    if (a == Action::Community) {
        for (int j = 0; j < 2; ++j) {
            float u = x - 6 + j * 12;
            c.disc(u, y - 5, 4.5f, color);
            c.disc(u, y - 5, 2.6f, ink);
            c.stroke(u - 5.5f, y + 8, u - 4, y + 3, 2, color);
            c.stroke(u - 4.5f, y + 3, u + 4.5f, y + 3, 2, color);
            c.stroke(u + 4, y + 3, u + 5.5f, y + 8, 2, color);
        }
    } else {
        icon(c, a, x, y, color, 1.13f);
    }
}

void ride_home(Canvas& c, const HudState& s, const std::vector<MenuEntry>& rows) {
    const bool tall = c.w < 830, tight = c.w < 1050, low = !tall && c.h < 676;
    const float W = std::min(1520.f, c.w * (low ? .946f : tall ? .925f : .905f)), X = (c.w - W) / 2, R = X + W;
    const float H = std::min(c.h - 22, tall ? 865.f : 812.f), Y = (c.h - H) * .5f;
    const float gap = tall ? 11.f : 18.f, railH = tall ? std::min(130.f, H * .184f) : std::clamp(H * .112f, 64.f, 86.f);
    const float rail = Y + H - (tall ? 50.f : 59.f) - railH, bot = rail - gap;
    const float drift = 1 - s.menu.reveal;
    const float top = Y + (tall ? std::max(92.f, H * .17f) : std::clamp(H * .16f, 94.f, 147.f)) + drift * 12;
    const float posterW = tall ? W : std::min(W * .367f, 470.f), posterH = tall ? (bot - top - gap) * .455f : bot - top;
    const float side = tall ? (W - gap) / 2 : std::min(W * .332f, 424.f);
    const bool keys = !s.input.touch_ui && !s.input.controller;
    const Color shade{.017f, .044f, .073f, .84f}, clear{.017f, .044f, .073f, 0};
    const Color surface{.056f, .092f, .12f, .93f}, lit{.125f, .184f, .224f, .94f};
    // Keep the road and the rider visible. Only the backplate extends into
    // display cutouts. All hit rectangles are relative to the safe viewport.
    const float left = -c.w * c.margins.left, full = c.w * (1 + c.margins.left + c.margins.right);
    const float above = -c.h * c.margins.top, below = c.h * (1 + c.margins.bottom);
    c.rect(0, 0, c.w, c.h, {.024f, .047f, .071f, (tall ? .36f : .13f) * s.menu.reveal});
    c.gradient(left, above, full, top + 95 - above, shade, clear);
    c.gradient(left, bot - 25, full, below - bot + 25, clear, shade);
    const float header = Y + (tall ? 35.f : top - Y > 114 ? 56.f : 42.f);
    const float logo = tall ? std::min(25.f, (W - 177) / 9.2f) : tight ? 25.f : 32.f;
    wordmark(c, X, header - logo * .5f, logo);
    const float phone = tall ? 48.f : keys ? 115.f : low ? 111.f : 94.f,
                resume = tall ? 107.f : keys ? 172.f : low ? 160.f : 141.f;
    const float phoneX = R - resume - phone - 10;
    if (!tight || tall) {
        const float loc = tall ? X : X + 1.67f * logo + c.measure("FORZERO2", 1.37f * logo, Face::Sport) + 49,
                    mid = tall ? header + 38 : header;
        const float available = (tall ? R : phoneX) - loc;
        if (!tall) c.rect(loc - 20, mid - 14, 1, 28, {1, 1, 1, .32f});
        c.disc(loc + 6, mid - 2, 5.8f, ice);
        c.disc(loc + 6, mid - 2, 2.3f, ink);
        c.stroke(loc + 2, mid + 1, loc + 6, mid + 8, 1.8f, ice);
        c.stroke(loc + 10, mid + 1, loc + 6, mid + 8, 1.8f, ice);
        const float size = tall ? 14.f : low ? 19.f : 16.f;
        const float label = std::min(c.measure(s.ride.map_label, size, Face::Bold), available - 155);
        c.text(loc + 20, mid + size * .36f, size, s.ride.map_label, white, Face::Bold, 0, label);
        c.text(loc + label + 36, mid + size * .36f, size, s.env.clock_label + "   " + weather_text(s), white,
               Face::Body, 0, available - label - 44);
    }
    auto frame = [&](int i, float x, float y, float w, float h, float radius) {
        const bool active = s.menu.focus == i;
        c.box(x, y + 4, w, h, {.012f, .024f, .043f, .2f}, radius);
        if (active) c.box(x - 2.2f, y - 2.2f, w + 4.4f, h + 4.4f, accent, radius + 2);
        else c.box(x - 1, y - 1, w + 2, h + 2, {.85f, .93f, 1, .17f}, radius + 1);
        c.hit(rows[i].action, i, x, y, w, h);
    };
    const float bh = low ? 57.f : 46.f;
    frame(10, phoneX, header - bh * .5f, phone, bh, 9);
    c.box(phoneX, header - bh * .5f, phone, bh, s.menu.focus == 10 ? lit : surface, 9);
    icon(c, Action::Phone, phoneX + (tall ? 24.f : low && !keys ? 28.f : 20.f), header, white, low ? 1.18f : 1.f);
    if (!tall) c.text(phoneX + (low && !keys ? 49.f : 36.f), header + (low ? 7.f : 6.f), low && !keys ? 20.f : 16.f, "手机", white, Face::Bold);
    if (!tall && keys) keycap(c, phoneX + phone - 11, header, rows[10].detail);
    if (s.journey.unread > 0) c.disc(phoneX + (tall ? 31.f : 27.f), header - 9, 4, accent);
    frame(0, R - resume, header - bh * .5f, resume, bh, 9);
    const bool live = s.menu.focus == 0;
    c.box(R - resume, header - bh * .5f, resume, bh, live ? accent : surface, 9);
    const Color back = live ? ink : white;
    const float play = R - resume + (tall ? 13.f : low && !keys && !s.input.controller ? 28.f : 19.f);
    c.verts.insert(c.verts.end(), {c.point(play, header - 7, back), c.point(play + 11, header, back), c.point(play, header + 7, back)});
    c.text(play + 19, header + (low ? 7.f : 6.f), tall ? 15.f : low && !keys ? 20.f : 17.f,
           s.ride.paused ? "返回暂停" : "返回骑行", back, Face::Bold);
    if (keys && !tall) keycap(c, R - 12, header, rows[0].detail);
    if (s.input.controller && !tall) c.text(R - 15, header + 6, 15, "B", back, Face::Bold, 1);

    frame(1, X, top, posterW, posterH, 13);
    race_poster(c, s, X, top, posterW, posterH, tall, s.menu.focus == 1, keys ? rows[1].detail : "");
    const string captions[] = {
        s.ride.vehicle == VehicleId::Bike ? "自行车改装" : "摩托车改装", s.ride.map_label,
        s.ride.history_sec >= 2 ? fmt("最近 %.0f 秒", s.ride.history_sec) : "选段、倒回与回放", "路线与场景"};
    const float colTop = top + (tall ? posterH + gap : 0);
    const float gutter = tall ? gap : 10.f, tileH = (bot - colTop + gutter) / (tall ? 2 : 4) - gutter;
    for (int k = 0; k < 4; ++k) {
        const int i = k + 2;
        const float x = tall ? X + (k % 2) * (side + gap) : R - side;
        const float y = colTop + (tall ? k / 2 : k) * (tileH + gutter), cy = y + tileH / 2;
        const bool active = s.menu.focus == i, stack = tall && tileH > 99;
        frame(i, x, y, side, tileH, 11);
        c.gradient(x, y, side, tileH, active ? Color{.245f, .204f, .18f, .99f} : lit, surface, 11);
        const float offset = stack ? 34.f : tall ? 25.f : tight ? 36.f : 51.f;
        home_symbol(c, i, x + offset, stack ? cy - 25 : cy, stack ? .90f : tall ? .63f : tight ? .89f : 1.13f,
                    active ? accent : ice, s.ride.vehicle == VehicleId::Bike);
        const float a = x + (stack ? 16.f : tall ? 48.f : tight ? 72.f : 94.f);
        const float title = stack ? cy + 15 : cy - (tall ? 3.f : 1.f);
        const float room = x + side - a - (tall ? 9.f : tight ? 32.f : 64.f);
        c.text(a, title, tall ? 18.f : tight ? 20.f : low ? 26.f : 24.f, rows[i].name, white, Face::Bold, 0, room);
        c.text(a, title + (tall ? 20.f : 26.f), tall ? 13.f : low ? 18.f : 15.f, captions[k], dim, Face::Body, 0, room);
        if (keys && (!tight || stack) && !rows[i].detail.empty()) keycap(c, x + side - 17, stack ? y + 30 : cy, rows[i].detail);
        else if (!tall || stack) c.chevron(x + side - (tall ? 19.f : 24.f), stack ? y + 29 : cy, 1, active ? accent : dim);
    }

    const Color bar{.075f, .111f, .144f, .96f};
    c.gradient(X, rail, posterW, railH, bar, surface, 11);
    if (!tall) c.gradient(R - side, rail, side, railH, bar, surface, 11);
    const float dy = railH / (tall ? 2 : 1);
    if (tall) c.rect(X + 14, rail + dy, W - 28, 1, hair);
    for (int k = 0; k < 4; ++k) {
        const int i = k + 6;
        const bool right = !tall && k >= 2;
        const float column = (right ? side : posterW) * .5f;
        const float x = (right ? R - side : X) + (k % 2) * column, y = rail + (tall ? k / 2 : 0) * dy;
        const float cy = y + dy / 2;
        const bool active = s.menu.focus == i;
        if (k % 2) c.rect(x, cy - dy * .25f, 1, dy * .5f, hair);
        if (active) {
            c.box(x + 1, y + 1, column - 2, dy - 2, accent, 10);
            c.box(x + 3, y + 3, column - 6, dy - 6, {.157f, .155f, .152f, 1}, 8);
        }
        const float size = tall ? 16.f : tight ? 17.f : low ? 22.f : 20.f;
        const float a = x + column * .5f - (c.measure(rows[i].name, size, Face::Bold) + 37) * .5f;
        home_shortcut_icon(c, rows[i].action, a + 11, cy, active ? accent : dim);
        c.text(a + 37, cy + size * .37f, size, rows[i].name, white, Face::Bold);
        c.hit(rows[i].action, i, x, y, column, dy);
    }
    const float foot = rail + railH + (tall ? 30.f : 34.f);
    if (!s.input.touch_ui && !tall) {
        c.text(X, foot, 14,
               s.input.controller ? "方向键选择      A 确认      B 返回" : "方向键选择      Enter 确认      Esc 返回",
               white, Face::Body);
    }
    const float ver = R - (rows.size() > 11 ? 142.f : 0.f);
    c.text(tall || s.input.touch_ui ? X : ver, foot, low ? 17.f : 14.f, s.menu.release, dim, Face::Body,
           tall || s.input.touch_ui ? 0.f : 1.f, W - 130);
    if (rows.size() > 11) {
        if (s.menu.focus == 11) c.box(R - 120, foot - 27, 120, 42, lit);
        icon(c, Action::Quit, R - 97, foot - 6, s.menu.focus == 11 ? accent : dim, .86f);
        c.text(R - 11, foot, 16, "退出游戏", white, Face::Bold, 1);
        c.hit(Action::Quit, 11, R - 120, foot - 27, 120, 42);
    }
}

// Keep the options in reading order. Only the independent Back control
// lives in the header. The same indices are used by touch and keyboard.
std::string_view settings_heading(Action action) {
    switch (action) {
    case Action::Detail: return "画面";
    case Action::TouchStyle: return "操控";
    case Action::Ghost: return "骑行";
    case Action::Mute: return "系统";
    default: return {};
    }
}

string menu_title(const HudState& s) {
    if (s.journey.online_race) return "好友联机";
    switch (s.menu.section) {
    case SettingsPage::RideTools: return "练习与回放";
    case SettingsPage::Create: return "创作工坊";
    case SettingsPage::Community: return "好友与挑战";
    case SettingsPage::Environment: return "骑行环境";
    case SettingsPage::Graphics: return "画质与帧率";
    case SettingsPage::Library: return "本机地图";
    case SettingsPage::Storage: return "作品与存档";
    case SettingsPage::Bindings: return "按键绑定";
    default: return s.menu.options_open ? "骑行设置" : ride_text(s) + "已暂停";
    }
}

void option_row(Canvas& c, const HudState& s, const MenuEntry& row, int i, float x, float y, float w, float h) {
    const bool active = i == s.menu.focus;
    const bool narrow = w < 240, low = c.h < 676 && !narrow;
    const float mid = y + h * .5f, left = x + (narrow ? 9.f : 14.f), right = x + w - (narrow ? 10.f : 15.f);
    const float size = narrow ? 15.f : low ? 18.f : h < 43 ? 16.f : 17.f;
    const auto action = row.action;
    const Color fg = active ? warning : ice;
    if (active) {
        c.gradient(x, y + 1, w, h - 2, {.264f, .176f, .132f, 1}, {.209f, .143f, .12f, 1}, 8);
        c.box(x, y + h * .22f, 3.5f, h * .56f, accent, 1.75f);
    } else {
        c.rect(left, y + h - 1, right - left, 1, {.71f, .83f, .87f, .11f});
    }
    c.hit(action, i, x, y, w, h);
    const auto detail = std::string_view(row.detail);
    const float line = mid + size * .36f;
    if (menu_adjustable(action)) {
        // RideNavigation treats the left part of the row as decrement.
        c.box(left - 3, mid - 15, 30, 30, {1, 1, 1, .085f}, 6);
        c.box(right - 27, mid - 15, 30, 30, {1, 1, 1, .085f}, 6);
        for (float a : {left + 12, right - 12}) c.stroke(a - 5, mid, a + 5, mid, 2, fg);
        c.stroke(right - 12, mid - 5, right - 12, mid + 5, 2, fg);
        c.text(left + 40, line, size, row.name, white, Face::Bold, 0, (w - 108) * .44f);
        c.text(right - 40, line, size - 1, detail, fg, Face::Bold, 1, (w - 108) * .51f);
        return;
    }
    switch (action) {
    case Action::Fxaa: case Action::VolumeLight: case Action::AirMotes: case Action::ShowFps: case Action::Developer:
    case Action::Fullscreen: case Action::Ghost: case Action::Mute: case Action::TrafficHints: {
        const bool on = action == Action::Fxaa ? s.menu.actual_graphics.details().fxaa
                      : action == Action::VolumeLight ? s.menu.actual_graphics.details().volume
                      : action == Action::AirMotes ? s.menu.graphics.air_motes
                      : action == Action::ShowFps ? s.menu.graphics.show_fps
                      : action == Action::Developer ? s.menu.graphics.developer
                      : action == Action::Fullscreen ? s.menu.fullscreen
                      : action == Action::Ghost ? s.race.ghost_enabled
                      : action == Action::TrafficHints ? s.race.traffic_hints : !s.ride.muted;
        const float scale = h < 36 ? .82f : 1.f;
        c.text(left, line, size, row.name, white, Face::Bold, 0, right - left - 44);
        c.box(right - 40 * scale, mid - 11 * scale, 40 * scale, 22 * scale, on ? ice : Color{.24f, .30f, .34f, 1}, 11 * scale);
        c.disc(right - (on ? 11 : 29) * scale, mid, 8 * scale, on ? ink : white);
        break;
    }
    case Action::Bindings: case Action::Environment: case Action::Storage: case Action::Library:
    case Action::Guide: case Action::Sizes: case Action::Graphics: {
        const float l = narrow ? mid - 4 : line;
        const float tw = narrow ? right - left - 20 : (right - left - 24) * .5f;
        c.text(left, l, size, row.name, white, Face::Bold, 0, tw);
        c.text(narrow ? left : right - 21, narrow ? mid + 14 : line - 1, narrow ? 13.f : 15.f, detail, dim, Face::Body,
               narrow ? 0.f : 1.f, tw - 4);
        c.chevron(right - 3, mid, 1, fg);
        break;
    }
    case Action::Detail: case Action::Camera: case Action::TouchStyle: case Action::TouchSide:
    case Action::Mode: case Action::Traffic: {
        const float text = narrow ? 13.f : 15.f;
        const float bh = std::min(31.f, h - 8);
        const float bw = std::min(w * (narrow ? .51f : .52f),
                                  std::max(narrow ? 66.f : 104.f, c.measure(detail, text, Face::Bold) + (narrow ? 19.f : 35.f)));
        c.text(left, line, size, row.name, white, Face::Bold, 0, right - left - bw - 4);
        c.box(right - bw, mid - bh / 2, bw, bh, {.8f, .87f, .94f, .085f}, 6);
        c.text(right - ((narrow ? 12.f : 17.f) + bw) * .5f, mid + text * .36f, text, detail, fg, Face::Bold, .5f,
               bw - (narrow ? 20.f : 32.f));
        const float dot = right - (narrow ? 11.f : 15.f);
        c.stroke(dot - 4, mid - 2, dot, mid + 2, 1.7f, fg);
        c.stroke(dot, mid + 2, dot + 4, mid - 2, 1.7f, fg);
        break;
    }
    case Action::Bind:
        c.text(left, line, size, row.name, white, Face::Bold, 0, right - left - 85);
        keycap(c, right, mid, detail, detail == "未绑定" && !active ? dim : fg);
        break;
    default: {
        c.text(left, line, size, row.name, white, Face::Bold, 0, (right - left) * (detail.empty() ? 1.f : .55f));
        c.text(right, line, 15, detail, fg, Face::Body, 1, (right - left) * .43f);
        break;
    }
    }
}
} // namespace

void draw_menu(Canvas& c, const HudState& s) {
    // On a short display spend any spare canvas width on legibility. The
    // inputs use normalized hit boxes, independent of this page's scale.
    const float zoom = std::max(1.f, std::min({c.w / 390.f, c.h / 620.f, c.w / c.pixels}));
    c.w /= zoom;
    c.h /= zoom;
    auto rows = ride_menu(s);
    if (!s.menu.options_open)
        for (auto& row : rows) row.detail = s.shortcut(row.detail);
    if (rows.size() > 1 && rows[1].action == Action::Routes && rows[0].action == Action::Resume) {
        ride_home(c, s, rows);
        return;
    }
    const bool settings = s.menu.options_open && !s.journey.online_race;
    const bool main = settings && s.menu.section == SettingsPage::Root;
    const bool back = !rows.empty() && rows.back().action == Action::Back;
    const int n = int(rows.size()) - int(back);
    const bool dual = main ? c.w >= 636 || c.h < 763
                           : n > 9 && (c.w >= 640 || c.h < (s.menu.section == SettingsPage::Graphics ? 575 : 735));
    const float panelWidth = dual ? std::min(c.h < 676 ? 866.f : 790.f, c.w) : c.w < 570 ? c.w : 472.f;
    const bool small = panelWidth < 490, narrow = dual && panelWidth < 550;
    const float pad = narrow ? 12.f : small ? 20.f : 32.f;
    const float x = pad - 9 * (1 - s.menu.reveal);
    const float content = panelWidth - 2 * pad;
    const float gap = dual ? (narrow ? 10.f : 29.f) : 0.f;
    const float column = dual ? (content - gap) / 2 : content;
    const float header = small ? 70.f : 87.f;
    const float hints = small ? 48.f : 63.f;
    const float banner = main ? (dual ? 36.f : 23.f) : 0.f;
    int split = n;
    if (dual) {
        split = (n + 1) / 2;
        if (main)
            for (int i = 0; i < n; ++i)
                if (rows[i].action == Action::Ghost) {
                    split = i;
                    break;
                }
    }
    const int lines = std::max(split, n - split);
    const float pitch = std::min(settings ? 62.f : 72.f, (c.h - header - hints - banner * (dual ? 2 : 4)) / std::max(1, lines));
    const float inset = (c.h - header - hints - banner * (dual ? 2 : 4) - pitch * lines) * (settings ? .18f : .4f);
    const float start = std::max(0.f, inset);
    c.rect(0, 0, c.w, c.h, {.013f, .033f, .052f, .19f * s.menu.reveal});
    c.rect(0, 0, panelWidth, c.h, {.045f, .067f, .087f, .978f});
    const float l = c.w * c.margins.left, t = c.h * c.margins.top;
    c.gradient(-l, -t, panelWidth + l + (c.w == panelWidth ? c.margins.right * c.w : 0), t + c.h * .62f,
               {.135f, .19f, .226f, .7f}, {.10f, .135f, .16f, 0});
    c.rect(panelWidth - 1, 0, 1, c.h, hair);
    if (c.w > panelWidth + 285) {
        const float edge = c.w - 32;
        const Color shade{.01f, .04f, .06f, .81f};
        c.gradient(panelWidth, c.h - 171, c.w - panelWidth + c.margins.right * c.w, 171 + c.margins.bottom * c.h,
                   {.01f, .04f, .06f, 0}, shade);
        const float room = c.w - panelWidth - 64;
        c.text(edge, c.h - 63, 25, s.ride.map_label, white, Face::Bold, 1, room);
        const auto vehicle = string(s.ride.vehicle == VehicleId::Bike ? "自行车" : "摩托车");
        c.text(edge, c.h - 33, 16, vehicle + "    " + mode_text(s) + "模式    " + s.env.clock_label + "    " + weather_text(s),
               white, Face::Body, 1, room);
    }
    const float titleMid = start + header * .51f;
    c.stroke(x + 4, titleMid + 13, x + 9, titleMid - 13, 6, accent);
    c.text(x + 24, titleMid + 10, small ? 26.f : 30.f, menu_title(s), white, Face::Bold, 0, content - (back ? 142 : 40));
    if (back) {
        const bool active = s.menu.focus == n;
        const float bw = small ? 85.f : 107.f, bx = x + content - bw;
        c.box(bx, titleMid - 21, bw, 42, active ? accent : Color{.85f, .9f, .98f, .10f}, 8);
        c.chevron(bx + 19, titleMid, -1, active ? ink : white);
        c.text(bx + bw * .5f + 7, titleMid + 6, 16, "返回", active ? ink : white, Face::Bold, .5f);
        c.hit(Action::Back, n, bx, titleMid - 22, bw, 44);
    }
    if (!main) c.rect(x, start + header - 2, content, 1, hair);
    float top = start + header;
    for (int i = 0; i < n; ++i) {
        const auto& row = rows[i];
        if (i == split) top = start + header;
        const float left = x + (i >= split ? column + gap : 0);
        if (main) {
            const auto group = settings_heading(row.action);
            if (!group.empty()) {
                c.text(left + 4, top + banner - 6, dual ? 15.f : 14.f, group, ice, Face::Bold);
                c.rect(left + 47, top + banner - 11, column - 51, 1, hair);
                top += banner;
            }
        }
        if (settings) option_row(c, s, row, i, left, top, column, pitch);
        else {
            const float mid = top + pitch * .5f;
            const bool active = i == s.menu.focus;
            if (active) c.gradient(left, top + 3, column, pitch - 6, {1, .566f, .29f, 1}, accent, 10);
            else c.rect(left + 14, top + pitch - 1, column - 28, 1, hair);
            icon(c, row.action, left + 30, mid, active ? ink : ice, 1.1f);
            const bool key = !s.input.touch_ui && !s.input.controller && !row.detail.empty();
            c.text(left + 59, mid + 7, 20, row.name, active ? ink : white, Face::Bold, 0, column - (key ? 158 : 98));
            if (key) keycap(c, left + column - 16, mid, row.detail);
            else c.chevron(left + column - 24, mid, 1, active ? ink : dim);
            c.hit(row.action, i, left, top, column, pitch);
        }
        top += pitch;
    }
    c.rect(pad, c.h - hints + 4, content, 1, hair);
    if (!s.ride.toast_text.empty() || s.ride.loading_map) return;
    string hint = s.input.touch_ui ? "轻触选择，滑出按钮取消"
                                   : s.input.controller ? "方向键选择      A 确认      B 返回"
                                                        : "方向键选择      Enter 确认      Esc 返回";
    if (s.menu.section == SettingsPage::Bindings) {
        const bool pad = !s.input.binding_rows.empty() && s.input.binding_rows[0].detail.starts_with("手柄");
        hint = pad ? "A 修改    View 恢复单项    B 取消" : "选择后按新键    退格恢复单项    Esc 取消";
    }
    if (s.menu.section == SettingsPage::Library)
        hint = s.menu.transfer_busy ? "正在处理地图…" : s.menu.local_version.empty() ?
            "安装地图 JSON，或另存 HTML 在浏览器中制图" : s.menu.local_version;
    if (s.menu.section == SettingsPage::Storage)
        hint = s.menu.transfer_busy ? "正在处理文件…" : "使用中  " + s.menu.current_profile + "    重启切换";
    if (s.menu.section == SettingsPage::Environment) hint = "左右调整，计时按发车环境记录";
    if (s.menu.section == SettingsPage::Graphics)
        hint = fmt("当前 %s  %d × %d", graphics_labels[int(s.menu.actual_graphics.quality)],
                   s.menu.world_width, s.menu.world_height) +
               (s.menu.frame_rate > 0 ? fmt("    %d FPS", s.menu.frame_rate) : "");
    c.text(pad, c.h - hints * .5f + 8, 14, hint, dim, Face::Body, 0, content - (main ? 122 : 0));
    if (main) c.text(panelWidth - pad, c.h - hints * .5f + 8, 13, s.menu.release, dim, Face::Body, 1, 110);
}

void draw_sizes_preview(Canvas& c, const HudState& s, int width, int height) {
    // Preview the real layout without registering any live driving controls.
    Canvas preview(width, height, nullptr);
    const float unit = s.input.sizes.scale(width, height);
    preview.w = width / unit;
    preview.h = height / unit;
    auto sample = s;
    sample.input.touch_ui = true;
    sample.input.touch_joystick = s.menu.focus == 1 || (s.menu.focus != 0 && s.input.touch_joystick);
    draw_instruments(preview, sample);
    c.verts = std::move(preview.verts);
    const float panel_width = std::min(c.w - 24, 378.f);
    const float x = (c.w - panel_width) / 2;
    const float y = c.w < 840 ? std::min(c.h * .33f, 252.f) : 18.f;
    const float pitch = std::clamp((c.h - y - 190) / 5.f, 40.f, 54.f);
    c.box(x, y, panel_width, 62 + 5 * pitch, ink, 14);
    c.text(x + 20, y + 35, 21, "控件尺寸", white, Face::Bold);
    c.text(x + panel_width - 18, y + 34, 13, "实时预览", ice, Face::Bold, 1);
    const auto rows = ride_menu(s);
    for (int i = 0; i < int(rows.size()); ++i) {
        const auto& row = rows[i];
        const float top = y + 50 + i * pitch, mid = top + pitch * .5f + 4;
        const bool active = i == s.menu.focus;
        const bool adjustable = row.action != Action::Back && row.action != Action::ResetSizes;
        if (active) c.box(x + 9, top, panel_width - 18, pitch - 3, blue);
        c.text(x + (adjustable ? 51 : 21), mid, 17, row.name, white, Face::Bold);
        if (adjustable) {
            c.text(x + 21, mid, 18, "−", active ? white : ice, Face::Bold);
            c.text(x + panel_width - 21, mid, 18, "+", active ? white : ice, Face::Bold, 1);
            c.text(x + panel_width - 54, mid, 16, row.detail, active ? white : ice, Face::Body, 1);
        }
        c.hit(row.action, i, x + 9, top, panel_width - 18, pitch - 3);
    }
}

} // namespace hud
} // namespace forzero
