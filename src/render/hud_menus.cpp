#include "render/hud_canvas.hpp"
#include "render/hud_overlay.hpp"
#include "app/work_collection.hpp"

#include "race/activities.hpp"
#include "race/ride_journal.hpp"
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
                {Action::Friends, "实时联机", "F4"},
                {Action::Leave, "退出本轮", ""}};
    const bool free = !s.events.active && !(s.events.bus && s.events.bus->active()) &&
                      s.race.phase == TrialPhase::FreeRide && s.practice.phase == PracticePhase::Off;
    if (free && s.menu.section == SettingsPage::RideTools) {
        return {{Action::Section, "区间练习", "F3"}, {Action::Rewind, "倒回", "Z"},
                {Action::Playback, "骑行回放", "F2"}, {Action::Back, "返回", "Esc"}};
    }
    if (free && s.menu.section == SettingsPage::Create) {
        return {{Action::RouteCreation,"路线创作","实骑设门与地图绘制"},
            {Action::Library,"地图创作","离线编辑器与本机安装"},
            {Action::SceneStudio,"场景布置","在当前地图摆放物件"},
            {Action::StoryStudio,"剧情工坊","导入作品，试演或游玩"},
            {Action::Skins,"骑手皮肤","试穿与导出创作模板"},
            {Action::Sounds,"自定义声音","导入与试听 WAV"},
            {Action::Works,"我的作品",""}, {Action::Back,"返回",""}};
    }
    if(free && s.menu.section==SettingsPage::RouteCreation) {
        return {{Action::Place,"实骑设门","C"}, {Action::DrawRoute,s.race.draft_available?"继续绘制":"地图绘制",""},
            {Action::MyRoutes,"我的路线",""},{Action::Back,"返回",""}};
    }
    if(free && s.menu.section==SettingsPage::Works && s.menu.works) {
        const auto& v=*s.menu.works;
        std::vector<MenuEntry> rows{{Action::WorkType,WorkCollection::names[v.kind],""},
                                   {Action::WorkMap,v.map?v.maps[v.map-1].label:"全部地图",""}};
        if(!v.loading) {
            for(int i=0;v.at(i);++i) {
                const auto& e=*v.at(i);
                rows.push_back({Action::WorkOpen,e.title,e.problem.empty()?e.detail:e.problem});
            }
            if(v.pages()>1) rows.push_back({Action::WorkPage,"翻页",""});
        }
        rows.push_back({Action::WorkRefresh,"刷新",""});
        rows.push_back({Action::Back,"返回",""});
        return rows;
    }
    if (free && s.menu.section == SettingsPage::Community)
        return {{Action::Friends, "实时联机", "F4"}, {Action::Challenges, "友人对战", "Q"}, {Action::Back, "返回", "Esc"}};
    if (s.menu.section == SettingsPage::Bindings && !s.input.binding_rows.empty()) return s.input.binding_rows;
    if(s.menu.section==SettingsPage::Guide || s.menu.section==SettingsPage::Shortcuts)
        return {{Action::Back,"返回","Esc"}};
    if (s.menu.section == SettingsPage::Environment && free) {
        std::vector<MenuEntry> rows;
        if(!s.env.weather_locked) rows={{Action::Weather, "天气", hud::weather_text(s)},
                {Action::Hour, "小时", s.env.clock_label},
                {Action::Minute, "分钟", s.env.clock_label},
                {Action::DayLength, "昼夜周期", s.env.cycle_label},
                {Action::WindSpeed, "风速", s.env.wind_speed},
                {Action::WindDirection, "风向", s.env.wind_direction},
                {Action::Gusts, "风力变化", s.env.gusts ? "阵风" : "稳定"}};
        constexpr const char* levels[]{"关闭","稀疏","标准","高峰","按时段自动"};
        rows.push_back({Action::Traffic,"道路车流",levels[s.race.traffic]});
        rows.push_back({Action::Back,"返回",""});
        return rows;
    }
    if (s.menu.section == SettingsPage::Library) {
        std::vector<MenuEntry> rows{{Action::MapImport,"安装地图","JSON"},{Action::MapNew,"新建地图","离线编辑器"}};
        if(!s.menu.local_name.empty()) {
            rows.push_back({Action::MapCycle,"选择修订",s.menu.local_count});
            rows.push_back({Action::MapRide,"前往骑行",s.menu.local_name});
            rows.push_back({Action::MapEdit,"编辑副本","导出 HTML"});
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
    if (s.menu.section == SettingsPage::Graphics) return hud::display_options(s);
    if (s.menu.section == SettingsPage::Sizes) {
        return {{Action::ButtonSize, "按键大小", std::to_string(s.input.sizes.buttons) + "%"},
                {Action::StickSize, "摇杆大小", std::to_string(s.input.sizes.stick) + "%"},
                {Action::InstrumentSize, "仪表大小",
                 s.input.sizes.hud ? std::to_string(s.input.sizes.hud) + "%" : "自动"},
                {Action::ResetSizes, "恢复默认尺寸", ""},
                {Action::Back, "返回", "Esc"}};
    }
    if(s.menu.section==SettingsPage::Controls) {
        std::vector<MenuEntry> rows;
        if(s.menu.controls_tab==2) rows={{Action::TouchStyle,"触屏操控",s.input.touch_joystick?"摇杆":"双键与横滑"},
            {Action::TouchSide,"转向位置",s.input.touch_swapped?"右手":"左手"},
            {Action::Sizes,"控件尺寸","按键、摇杆与仪表"}};
        else rows.push_back({Action::Bindings,"按键绑定",s.menu.controls_tab==1?"手柄":"键盘"});
        if(free) rows.push_back({Action::Mode,"驾驶模式",hud::mode_text(s)});
        rows.push_back({Action::Back,"返回",""});
        return rows;
    }
    if(s.menu.section==SettingsPage::Interface) {
        return {{Action::Detail,"仪表信息",s.menu.detail==0?"自动":s.menu.detail==1?"简略":"详细"},
                {Action::Camera,"视角",s.ride.camera_label},
                {Action::Ghost,"个人最佳影子",""},
                {Action::TrafficHints,"来车提示",""},
                {Action::HonorNotice,"探索与成就通知",""},
                {Action::RideNotices,"普通骑行通知",""},
                {Action::Back,"返回",""}};
    }
    if(s.menu.section==SettingsPage::About) return {{Action::Back,"返回",""}};
    if (s.menu.options_open) {
        return {{Action::Graphics,"显示与画质",graphics_labels[int(s.menu.graphics.mode)]},
                {Action::Controls,"操控与驾驶","键鼠、手柄、触屏"},
                {Action::Environment,"骑行环境",free?(s.env.weather_locked?"道路车流":s.env.clock_label+"  "+hud::weather_text(s)):"仅自由骑行"},
                {Action::Sounds,"声音",s.ride.muted?"已静音":"音量与自定义音效"},
                {Action::Interface,"界面与提示","仪表、视角与通知"},
                {Action::Storage,"作品与存档",!free?"仅自由骑行":s.env.weather_locked?"当前环境锁定":"备份与恢复"},
                {Action::Guide,"操作与帮助","离线指南"},
                {Action::About,"关于游戏",s.menu.release},
                {Action::Bindings,"按键绑定","键鼠与手柄"},
                {Action::Sizes,"控件尺寸","触控与仪表"},
                free?MenuEntry{Action::Mode,"驾驶模式",hud::mode_text(s)}:MenuEntry{Action::Camera,"视角",s.ride.camera_label},
                {Action::Mute,"静音",s.ride.muted?"已开启":"已关闭"},
                {Action::Back,"返回",""}};
    }
    std::vector<MenuEntry> rows{{Action::Resume, s.ride.paused ? "返回暂停画面" : "继续" + hud::ride_text(s), "Esc"}};
    if (free) {
        rows.insert(rows.end(), {
            {Action::Routes, "赛事中心", "L"}, {Action::Garage, "车库", "Tab"},
            {Action::CityMapOpen, "地图与旅行", "M"}, {Action::RideTools, "练习与回放", ""},
            {Action::Create, "创作工坊", ""}, {Action::Activities, "骑行活动", "J"},
            {Action::Story, "剧情与生涯", "Shift+I"}, {Action::Community, "联机", ""},
            {Action::Options, "设置", ""}, {Action::Phone, "手机", "I"},
            {Action::Explore, "探索", ""}, {Action::Honors, "成就", ""},
            {Action::ReturnToTrack,"返回赛道",""}});
        if (s.menu.can_quit) rows.push_back({Action::Quit, "退出游戏", ""});
        return rows;
    } else {
        if (s.events.bus && s.events.bus->active()) {
            if (!s.events.bus->primary().empty()) rows.push_back({Action::BusCommand, s.events.bus->primary(), ""});
        } else if (s.events.active) {
            rows.push_back({Action::Retry, "重新开始", "R"});
            if (s.events.active->running()) rows.push_back({Action::CityMapOpen, "查看大地图", ""});
            if (s.events.active->phase() == ActivityPhase::Chasing) rows.push_back({Action::EventRecover, "返回赛道", "+2 秒"});
        } else if (s.race.phase == TrialPhase::Workshop) {
            rows.push_back({Action::Place, "放置检查门", "C"});
            rows.push_back({Action::Undo, "撤销上一道门", "Shift+C"});
            rows.push_back({Action::Start, "保存并挑战", "Enter"});
            rows.push_back({Action::SaveRoute, "仅保存路线，不发车", ""});
        } else if (s.practice.phase == PracticePhase::Off || s.practice.is_section) {
            if (s.race.phase==TrialPhase::Racing && s.practice.phase==PracticePhase::Off)
                rows.push_back({Action::ReturnToTrack,"返回赛道","+2 秒"});
            if (s.practice.is_section) {
                rows.push_back({Action::Section, "调整区间", "F3"});
                rows.push_back({Action::Garage, "改车再试", "Tab"});
            }
            rows.push_back({Action::Retry, "重新开始", "R"});
            if(s.race.phase==TrialPhase::Finished && s.practice.from_result)
                rows.push_back({Action::Section,"练习本局",s.shortcut("F3")});
        }
        rows.push_back({Action::Leave, s.race.phase==TrialPhase::ResultPractice ? "结束练习，返回结算" :
            s.practice.is_section ? "结束练习，返回骑行" :
            s.menu.discard_gates ? "确认放弃已设的检查门" : "退出到自由骑行", ""});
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
        if(s.menu.home_best) {
            const auto best="最佳  "+format_race_time(*s.menu.home_best);
            const auto gap=s.menu.home_medals?medal_gap(*s.menu.home_medals,*s.menu.home_best,false):string{};
            if(short_card && h>159) {
                c.text(x+pad,head+35,14,best,white,Face::Bold,0,maxW);
                if(!gap.empty()) stats=gap;
            } else if(short_card) stats=gap.empty()?best:gap;
            else if(!gap.empty()) stats=best+"    "+gap;
            else stats+="    "+best;
        }
        c.text(x + pad, base, short_card ? 14.f : 17.f, stats, {1, .815f, .67f, 1}, Face::Bold, 0, maxW);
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
    const float top = Y + (tall ? std::max(116.f, H * .17f) : std::clamp(H * .16f, 94.f, 147.f)) + drift * 12;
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
    const bool compact_header=tall || W<875;
    const float phone = compact_header ? 48.f : 115.f,
                resume = compact_header ? 107.f : 172.f;
    const float phoneX = R - resume - phone - 10;
    const float quickW=tall?76.f:tight?82.f:low?105.f:94.f;
    const float quickSize=low?19.f:16.f;
    const float quickX=(tall?R+10:phoneX)-3*(quickW+10)-2*quickSize;
    const float quickY=tall?header+52:header;
    {
        const float loc = tall ? X : X + 1.67f * logo + c.measure("FORZERO2", 1.37f * logo, Face::Sport) + 49,
                    mid = tall ? quickY-9 : header;
        const float available = quickX-loc-12;
        if (available>60) {
            if (!tall) c.rect(loc - 20, mid - 14, 1, 28, {1, 1, 1, .32f});
            c.disc(loc + 6, mid - 2, 5.8f, ice);
            c.disc(loc + 6, mid - 2, 2.3f, ink);
            c.stroke(loc + 2, mid + 1, loc + 6, mid + 8, 1.8f, ice);
            c.stroke(loc + 10, mid + 1, loc + 6, mid + 8, 1.8f, ice);
            const float size = tall ? 14.f : low ? 19.f : 16.f;
            const bool stacked=tall || available<290;
            const float label = std::min(c.measure(s.ride.map_label, size, Face::Bold), available - (stacked?20:142));
            c.text(loc+20,mid+size*.36f-(stacked&&!tall?10:0),size,s.ride.map_label,white,Face::Bold,0,label);
            c.text(stacked?loc+20:loc+label+36,mid+size*.36f+(stacked?(tall?19:12):0),
                   stacked?14:size,s.env.clock_label+"   "+weather_text(s),stacked?dim:white,Face::Body,0,
                   stacked?available-20:available-label-36);
        }
    }
    auto frame = [&](int i, float x, float y, float w, float h, float radius) {
        const bool active = s.menu.focus == i;
        c.box(x, y + 4, w, h, {.012f, .024f, .043f, .2f}, radius);
        if (active) c.box(x - 2.2f, y - 2.2f, w + 4.4f, h + 4.4f, accent, radius + 2);
        else c.box(x - 1, y - 1, w + 2, h + 2, {.85f, .93f, 1, .17f}, radius + 1);
        c.hit(rows[i].action, i, x, y, w, h);
    };
    const float bh = s.input.touch_ui && !tall ? std::min(76.f,top-Y-12) : low ? 57.f : 46.f;
    float qx=quickX;
    for(int i:{13,11,12}) {
        const float qw=quickW+(i==13?2*quickSize:0),qh=tall?44.f:bh;
        const bool active=s.menu.focus==i;
        frame(i,qx,quickY-qh/2,qw,qh,9);
        c.box(qx,quickY-qh/2,qw,qh,active?lit:surface,9);
        icon(c,rows[i].action,qx+quickW*.25f,quickY,active?accent:ice,low?1.17f:.97f);
        c.text(qx+quickW*.44f,quickY+(low?7:6),quickSize,rows[i].name,white,Face::Bold);
        qx+=qw+10;
    }
    frame(10, phoneX, header - bh * .5f, phone, bh, 9);
    c.box(phoneX, header - bh * .5f, phone, bh, s.menu.focus == 10 ? lit : surface, 9);
    icon(c, Action::Phone, phoneX + (compact_header ? 24.f : low && !keys ? 28.f : 20.f), header, white, low ? 1.18f : 1.f);
    if (!compact_header) c.text(phoneX + (low && !keys ? 49.f : 36.f), header + (low ? 7.f : 6.f), low && !keys ? 20.f : 16.f, "手机", white, Face::Bold);
    if (!compact_header && keys) keycap(c, phoneX + phone - 11, header, rows[10].detail);
    if (s.journey.unread > 0) c.disc(phoneX + (compact_header ? 31.f : 27.f), header - 9, 4, accent);
    frame(0, R - resume, header - bh * .5f, resume, bh, 9);
    const bool live = s.menu.focus == 0;
    c.box(R - resume, header - bh * .5f, resume, bh, live ? accent : surface, 9);
    const Color back = live ? ink : white;
    const float play = R - resume + (compact_header || s.input.controller ? 13.f : low && !keys ? 28.f : 19.f);
    c.verts.insert(c.verts.end(), {c.point(play, header - 7, back), c.point(play + 11, header, back), c.point(play, header + 7, back)});
    c.text(play + 19, header + (low ? 7.f : 6.f), compact_header ? 15.f : low && !keys ? 20.f : 17.f,
           s.ride.paused ? "返回暂停" : "返回骑行", back, Face::Bold);
    if (keys && !compact_header) keycap(c, R - 12, header, rows[0].detail);
    if (s.input.controller && !compact_header) keycap(c, R - 10, header, "B");

    frame(1, X, top, posterW, posterH, 13);
    race_poster(c, s, X, top, posterW, posterH, tall, s.menu.focus == 1, keys ? rows[1].detail : "");
    string captions[] = {
        s.ride.vehicle == VehicleId::Bike ? "自行车改装与调校" : "摩托车改装与调校", "切换地图与导航",
        "选段、倒回与回放", "路线、地图与作品"};
    if(const auto* journal=s.menu.journal) {
        const auto it=journal->maps.find(journal->current);
        if(it!=journal->maps.end() && it->second.found>0 && it->second.total>0)
            captions[1]=fmt("已发现 %d 段，共 %d 段",it->second.found,it->second.total);
    }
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
    const bool quit=rows.back().action==Action::Quit;
    const int exit=int(rows.size())-1;
    const float ver = R - (quit ? 142.f : 0.f);
    const bool align_left=tall || s.input.touch_ui;
    const auto version=s.menu.new_version?"查看更新    "+s.menu.release:s.menu.release;
    const float size=low?17.f:14.f, room=W-(quit?136:0)-(align_left?0:298);
    c.text(align_left?X:ver,foot,size,version,s.menu.new_version?ice:dim,Face::Body,align_left?0.f:1.f,room);
    const float link=std::min(room,c.measure(version,size,Face::Body)+12);
    c.hit(Action::VersionLink,9,align_left?X:ver-link,foot-26,link,42);
    if (quit) {
        if (s.menu.focus == exit) c.box(R - 120, foot - 27, 120, 42, lit);
        icon(c, Action::Quit, R - 97, foot - 6, s.menu.focus == exit ? accent : dim, .86f);
        c.text(R - 11, foot, 16, "退出游戏", white, Face::Bold, 1);
        c.hit(Action::Quit, exit, R - 120, foot - 27, 120, 42);
    }
}


string menu_title(const HudState& s) {
    if (s.journey.online_race) return "联机比赛仍在计时";
    switch (s.menu.section) {
    case SettingsPage::RideTools: return "练习与回放";
    case SettingsPage::Create: return "创作工坊";
    case SettingsPage::Community: return "联机";
    case SettingsPage::Environment: return "骑行环境";
    case SettingsPage::Controls: return "操控与驾驶";
    case SettingsPage::Interface: return "界面与提示";
    case SettingsPage::About: return "关于游戏";
    case SettingsPage::Library: return "本机地图";
    case SettingsPage::Storage: return "作品与存档";
    case SettingsPage::Bindings: return "按键绑定";
    default: return s.menu.options_open ? "骑行设置" : ride_text(s) + "已暂停";
    }
}

} // namespace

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
    case Action::RideNotices: case Action::HonorNotice: case Action::Ghost: case Action::TrafficHints: {
        const bool on = action==Action::RideNotices?s.menu.ride_notices:action==Action::Ghost ? s.race.ghost_enabled :
            action==Action::TrafficHints ? s.race.traffic_hints : s.menu.journal && s.menu.journal->notices;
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
    case Action::Mode: {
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

namespace {
void ride_tools(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows) {
    const bool wide=c.w>=750;
    const float gap=12, w=std::min(c.w-36,wide?1008.f:504.f);
    const float cw=wide?(w-2*gap)/3:w;
    const float ch=wide?std::min(360.f,cw*.96f):std::min(156.f,(c.h-150)/3);
    const float x=(c.w-w)/2,y=(c.h-(wide?ch:3*ch+2*gap)-72)/2;
    c.rect(0,0,c.w,c.h,{.008f,.022f,.036f,.61f});
    c.box(x-12,y-6,w+24,(wide?ch:3*ch+2*gap)+90,ink,15);
    c.chevron(x+11,y+30,-1,s.menu.focus==3?accent:ice);
    c.text(x+32,y+38,24,"练习与回放",white,Face::Bold);
    c.hit(Action::Back,3,x,y,182,60);
    c.rect(x,y+60,w,1,hair);
    constexpr const char* notes[]{"选一段刚骑过的路，反复练习","回到刚才的位置，重新过弯","录制骑行、观看与导出记录"};
    for(int i=0;i<3;++i) {
        const float a=x+(wide?i*(cw+gap):0),b=y+72+(wide?0:i*(ch+gap));
        const float aw=wide?cw-8:std::min(cw*.39f,ch*1.25f),ah=wide?ch-100:ch-8;
        const float left=wide?a+15:a+aw+16,base=wide?b+ch-54:b+ch*.5f-6;
        const bool focus=i==s.menu.focus;
        c.box(a,b,cw,ch,focus?garage_selected:garage_slate,11);
        draw_work_art(c,6+i,a+4,b+4,aw,ah);
        if(focus) c.box(a,base-19,4,49,accent,2);
        c.text(left,base,20,rows[i].name,white,Face::Bold,0,a+cw-left-67);
        if(!s.input.touch_ui && !s.input.controller) keycap(c,a+cw-13,base-7,rows[i].detail);
        else c.chevron(a+cw-20,base-7,1,ice);
        c.text(left,base+29,15,notes[i],focus?ice:dim,Face::Body,0,a+cw-left-10);
        c.hit(rows[i].action,i,a,b,cw,ch);
    }
}

void community(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows) {
    const bool wide=c.w>=702;
    const float gap=wide?18:12;
    const float w=std::min(c.w-36,wide?958.f:492.f),cw=wide?(w-gap)*.5f:w;
    const float ch=std::min(wide?330.f:228.f,wide?c.h-136:(c.h-106-gap)*.5f);
    const float x=(c.w-w)*.5f, y=(c.h-(wide?ch:ch*2+gap)+62)*.5f;
    c.rect(0,0,c.w,c.h,{.012f,.027f,.045f,.80f});
    c.box(x,y-65,46,46,s.menu.focus==2?accent:panel,10);
    c.chevron(x+22,y-42,-1,s.menu.focus==2?ink:white);
    c.hit(Action::Back,2,x,y-65,46,46);
    c.text(x+62,y-33,27,"联机",white,Face::Bold);
    for(int i=0;i<2;++i) {
        const float l=x+(wide?i*(cw+gap):0), t=y+(wide?0:i*(ch+gap)),r=l+cw,b=t+ch;
        const bool active=s.menu.focus==i;
        const auto hue=i?warning:ice;
        if(active) c.box(l-2,t-2,cw+4,ch+4,hue,17);
        c.gradient(l,t,cw,ch,i?Color{.28f,.174f,.125f,1}:Color{.062f,.222f,.244f,1},ink,15);
        const float mx=l+cw*.51f,my=t+(ch-119)*.5f;
        const float k=std::clamp((ch-133)/112.f,.38f,1.24f);
        const auto line=[&](float a,float q,float d,float e,float thick,Color tone) {
            c.stroke(mx+a*k,my+q*k,mx+d*k,my+e*k,thick*k,tone);
        };
        if(i==0) {
            for(int j=-1;j<=1;++j) {
                const float dx=j*76.f,dy=j==0?-18:9;
                if(j) line(0,-6,dx,20,3,hue);
                c.disc(mx+dx*k,my+dy*k,27*k,ink);
                c.disc(mx+dx*k,my+dy*k,23*k,j?white:hue);
                c.disc(mx+dx*k,my+(dy-6)*k,7*k,ink);
                c.box(mx+(dx-12)*k,my+(dy+3)*k,24*k,11*k,ink,5*k);
            }
        } else {
            c.box(mx-58*k,my-36*k,94*k,66*k,hue,7*k);
            c.box(mx-53*k,my-31*k,84*k,56*k,ink,4*k);
            for(int n=0;n<3;++n) {
                line(-40,-19+n*16,-31,-19+n*16,4,hue);
                line(-22,-19+n*16,n==2?0:17,-19+n*16,4,white);
            }
            c.disc(mx+35*k,my+15*k,31*k,ink);
            c.disc(mx+35*k,my+15*k,26*k,hue);
            line(35,0,35,15,4,ink);line(35,15,47,21,4,ink);
        }
        c.text(l+20,b-92,23,rows[i].name,white,Face::Bold);
        if(!s.input.touch_ui && !s.input.controller) keycap(c,r-20,b-100,rows[i].detail,hue);
        c.text(l+20,b-59,16,i?"离线自赛或交换挑战文件":"同一局域网内 2 至 4 人直连",hue,Face::Bold,0,cw-38);
        c.text(l+20,b-28,15,i?"选好路线和档案，各自配车比用时":"可自由同游，也能准备后一同发车",white,Face::Body,0,cw-52);
        c.chevron(r-20,b-33,1,hue);
        c.hit(rows[i].action,i,l,t,cw,ch);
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
    if(s.menu.options_open && !s.journey.online_race &&
       (s.menu.section==SettingsPage::Root || s.menu.section==SettingsPage::Graphics ||
        s.menu.section==SettingsPage::Environment || s.menu.section==SettingsPage::Controls)) {
        draw_settings(c,s,rows);
        return;
    }
    if ((s.menu.section==SettingsPage::Works && s.menu.works) ||
        s.menu.section==SettingsPage::Library || (s.menu.section==SettingsPage::Create && rows.size()==8) ||
        (s.menu.section==SettingsPage::RouteCreation && rows.size()==4)) {
        draw_creation(c,s,rows);
        return;
    }
    if (!s.menu.options_open)
        for (auto& row : rows) row.detail = s.shortcut(row.detail);
    if (rows.size() > 1 && rows[1].action == Action::Routes && rows[0].action == Action::Resume) {
        ride_home(c, s, rows);
        return;
    }
    const bool settings = s.menu.options_open && !s.journey.online_race;
    if(s.menu.section==SettingsPage::RideTools && rows.size()==4 && rows[0].action==Action::Section) {
        ride_tools(c,s,rows);
        return;
    }
    if(s.menu.section==SettingsPage::Community && rows.size()==3 && rows[0].action==Action::Friends) {
        community(c,s,rows);
        return;
    }
    const bool back = !rows.empty() && rows.back().action == Action::Back;
    const int n = int(rows.size()) - int(back);
    const bool dual = n>9 && (c.w>=640 || c.h<735);
    const float panelWidth = dual ? std::min(c.h < 676 ? 866.f : 790.f, c.w) : c.w < 570 ? c.w : 472.f;
    const bool small = panelWidth < 490, narrow = dual && panelWidth < 550;
    const float pad = narrow ? 12.f : small ? 20.f : 32.f;
    const float x = pad - 9 * (1 - s.menu.reveal);
    const float content = panelWidth - 2 * pad;
    const float gap = dual ? (narrow ? 10.f : 29.f) : 0.f;
    const float column = dual ? (content - gap) / 2 : content;
    const float header = small ? 70.f : 87.f;
    const float hints = small ? 48.f : 63.f;
    const int split = dual?(n+1)/2:n;
    const int lines = std::max(split, n - split);
    const float pitch = std::min(settings ? 62.f : 72.f, (c.h - header - hints) / std::max(1, lines));
    const float inset = (c.h - header - hints - pitch * lines) * (settings ? .18f : .4f);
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
    c.rect(x, start + header - 2, content, 1, hair);
    float top = start + header;
    for (int i = 0; i < n; ++i) {
        const auto& row = rows[i];
        if (i == split) top = start + header;
        const float left = x + (i >= split ? column + gap : 0);

        if (settings) option_row(c, s, row, i, left, top, column, pitch);
        else {
            const float mid = top + pitch * .5f;
            const bool active = i == s.menu.focus;
            if (active) c.gradient(left, top + 3, column, pitch - 6, {1, .566f, .29f, 1}, accent, 10);
            else c.rect(left + 14, top + pitch - 1, column - 28, 1, hair);
            icon(c, row.action, left + 30, mid, active ? ink : ice, 1.1f);
            const bool penalty=row.action==Action::ReturnToTrack || row.action==Action::EventRecover;
            const bool key = !penalty && !s.input.touch_ui && !s.input.controller && !row.detail.empty();
            c.text(left + 59, mid + 7, 20, row.name, active ? ink : white, Face::Bold, 0, column - (key || penalty ? 158 : 98));
            if(penalty) c.text(left+column-46,mid+6,16,row.detail,active?ink:dim,Face::Bold,1);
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
    if(s.menu.section==SettingsPage::Interface && s.menu.focus>=0 && s.menu.focus<n) {
        switch(rows[s.menu.focus].action) {
        case Action::HonorNotice: hint="关闭新发现与徽章提示后，仍会记录进度";break;
        case Action::RideNotices: hint="控制切图、返回、消息预览与版本提醒";break;
        case Action::TrafficHints: hint="只影响来车标记，车流与碰撞保持不变";break;
        default:break;
        }
    }
    c.text(pad, c.h - hints * .5f + 8, 14, hint, dim, Face::Body, 0, content);
}

void draw_sizes_preview(Canvas& c, const HudState& s, int width, int height) {
    // Preview the real layout without registering any live driving controls.
    c.verts.clear();
    Canvas preview(width,height,nullptr,c.verts);
    const float unit = s.input.sizes.scale(width, height);
    preview.w = width / unit;
    preview.h = height / unit;
    auto sample = s;
    sample.input.touch_ui = true;
    sample.input.touch_joystick = s.menu.focus == 1 || (s.menu.focus != 0 && s.input.touch_joystick);
    draw_instruments(preview, sample);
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
