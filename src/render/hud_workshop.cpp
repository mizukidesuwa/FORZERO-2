#include "render/hud_canvas.hpp"

#include "app/route_editor.hpp"
#include "app/ride_links.hpp"
#include "app/section_editor.hpp"
#include "app/scene_studio.hpp"
#include "race/activities.hpp"
#include "race/official_courses.hpp"
#include "sim/part_labels.hpp"
#include "world/bus_ride.hpp"
#include "world/city_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace forzero::hud {
namespace {
using std::string;
using std::to_string;

// Plot the saved path, including routes whose source network isn't loaded.
void course_diagram(Canvas& c, const HudState& s, const CustomRoute& route, float x, float y, float w, float h) {
    c.gradient(x, y, w, h, {.102f, .157f, .183f, 1}, {.053f, .088f, .115f, 1}, 12);
    if (route.gates.empty()) return;
    const int n = int(route.gates.size());
    const bool named = route.gate_names.size() == route.gates.size() && n > 1;
    const bool reference = named && s.race.medals && s.race.medals->splits_ms.size() == route.gates.size();
    const bool timeline = named && w >= 555 && h >= 176;
    const float key = timeline ? std::clamp(w * .32f, 202.f, 278.f) : 0;
    const float width = w - key;
    const float margin = h < 140 ? 13.f : 23.f;
    const CoursePlot plot(route, x + margin, y + margin, width - 2 * margin, h - 2 * margin);
    for (float i = x + 18; i < x + width - 10; i += 29)
        for (float j = y + 16; j < y + h - 10; j += 29) c.disc(i, j, 1.1f, {.60f, .78f, .82f, .15f});
    if (s.race.course_roads) {
        const float line = std::clamp(float(plot.scale) * 2, 1.25f, 4.f);
        for (const auto& seg : *s.race.course_roads) {
            const Vec3 a{seg.x, 0, seg.z}, b{seg.end_x, 0, seg.end_z};
            chart_line(c, plot.px(a), plot.py(a), plot.px(b), plot.py(b), x + width / 2, y + h / 2,
                       width / 2 - 5, h / 2 - 6, line, {.19f, .275f, .33f, 1});
        }
    }
    const float weight = std::clamp(h / 70, 2.5f, 5.f);
    plot.trace(c, weight + 4, ink);
    plot.trace(c, weight, accent);
    // Aim for a handful of arrows even with many hairpins or several laps.
    const float interval = std::max(85.f, float(plot.scale * route.length_m / std::max(1, route.laps)) * .17f);
    float remaining = interval * .43f;
    for (std::size_t i = 1; i < plot.count; ++i) {
        const auto a = plot.sample(i - 1), b = plot.sample(i);
        const float dx = plot.px(b) - plot.px(a), dy = plot.py(b) - plot.py(a);
        const float len = std::hypot(dx, dy);
        if (len < .001f) continue;
        while (remaining < len) {
            const float u = dx / len, v = dy / len;
            const float X = plot.px(a) + remaining * u, Y = plot.py(a) + remaining * v;
            for (float sign : {-1.f, 1.f})
                c.stroke(X - 6 * u - sign * 4 * v, Y - 6 * v + sign * 4 * u, X + u, Y + v, 2.5f, white);
            remaining += interval;
        }
        remaining -= len;
    }
    const float r = std::clamp(h / 56, 4.f, 7.f);
    const auto start = route.gates.front().pos, end = route.gates.back().pos;
    for (int i = 1; i < n - 1; ++i) {
        const auto& p = route.gates[i].pos;
        c.disc(plot.px(p), plot.py(p), weight * .78f, ink);
        c.disc(plot.px(p), plot.py(p), weight * .53f, white);
    }
    c.disc(plot.px(start), plot.py(start), r + 2, ink);
    c.disc(plot.px(start), plot.py(start), r, ice);
    c.disc(plot.px(start), plot.py(start), r * .48f, ink);
    if (std::hypot(plot.px(end) - plot.px(start), plot.py(end) - plot.py(start)) > r * 2 + 3) {
        const float a = plot.px(end), b = plot.py(end);
        c.box(a - r - 1, b - r - 1, 2 * r + 2, 2 * r + 2, white, 2);
        c.rect(a - r, b - r, r, r, ink);
        c.rect(a, b, r, r, ink);
    }
    const float north = x + width - 21;
    c.text(north, y + 22, 12, "N", dim, Face::Bold, .5f);
    c.stroke(north - 4, y + 35, north, y + 27, 2, dim);
    c.stroke(north, y + 27, north + 4, y + 35, 2, dim);
    if (timeline) {
        const float left = x + width + 19, right = x + w - 19;
        c.rect(x + width, y + 19, 1, h - 38, hair);
        c.text(left, y + 31, 14, "沿途检查门", dim, Face::Bold);
        if (reference) c.text(right, y + 31, 13, "参考用时", dim, Face::Bold, 1);
        const int rows = std::min(n, std::clamp(int((h - 48) / 46), 3, 6));
        const float first = y + 59, last = y + h - 27;
        c.rect(left + 4, first, 1.5f, last - first, hair);
        for (int i = 0; i < rows; ++i) {
            const int k = int(std::round(double(n - 1) * i / (rows - 1)));
            const float cy = first + (last - first) * i / (rows - 1);
            const Color color = i == 0 ? ice : i + 1 == rows ? accent : dim;
            c.disc(left + 5, cy, 7, {.078f, .12f, .15f, 1});
            c.disc(left + 5, cy, 4, color);
            const float maxW = right - left - 21 - (reference ? 80 : 0);
            c.text(left + 20, cy + 5, 16, route.gate_names[k], white, Face::Bold, 0, maxW);
            if (reference) c.text(right, cy + 5, 14, format_race_time(s.race.medals->splits_ms[k]), color, Face::Bold, 1, 75);
        }
    } else if (h >= 140 && named && route.gate_names.front() != "起点") {
        const string label = route.gate_names.front() + "  →  " + route.gate_names.back();
        const float bw = std::min(w * .62f, c.measure(label, 13, Face::Bold) + 22);
        c.box(x + 9, y + 9, bw, 27, ink, 6);
        c.text(x + 19, y + 27, 13, label, white, Face::Bold, 0, bw - 20);
    }
}

Color medal_color(const MedalTargets& m, double time) {
    if (time <= m.author_ms) return {.83f, .64f, 1, 1};
    if (time <= m.gold_ms) return {1, .82f, .38f, 1};
    if (time <= m.silver_ms) return {.84f, .9f, 1, 1};
    return {1, .66f, .46f, 1};
}

void city_button(Canvas& c, float x, float y, float w, std::string_view text, Action action, int param,
                 bool primary = false, std::string_view shortcut = {}) {
    c.box(x, y, w, 44, primary ? blue : Color{.09f, .145f, .235f, 1}, 9);
    const float extra=shortcut.empty()?0.f:std::max(25.f,c.measure(shortcut,13,Face::Bold)+14)+6;
    c.text(x + (w-extra) / 2, y + 28, 16, text, white, Face::Bold, .5f, w - extra - 12);
    if(!shortcut.empty()) keycap(c,x+w-6,y+22,shortcut);
    c.hit(action, param, x, y, w, 44);
}
} // namespace

void draw_route_library(Canvas& c, const HudState& s) {
    const bool wide = c.w >= 810;
    const float pad = wide ? std::clamp(c.w * .022f, 18.f, 32.f) : 15.f;
    const float top = wide ? 82.f : 112.f, bottom = c.h - (wide ? 52.f : 15.f);
    const float list = wide ? std::min(470.f, c.w * .39f) : c.w;
    const float inner = list - pad * 2, share_y = wide ? bottom - 43 : 62;
    const int n = int(s.race.route_items.size());
    const float pitch = wide ? std::clamp(c.h * .10f, 65.f, 83.f) : c.h > 760 ? 54.f : 48.f;
    const int rows = wide ? std::max(3, int((share_y - top - 45) / pitch)) : std::clamp(int((c.h - 500) / pitch), 2, 5);
    const bool pages = n > rows;
    const float page_space = !wide && pages ? 110.f : 0.f;
    const int base = std::clamp(s.race.route_cursor - rows / 2, 0, std::max(0, n - rows));

    c.rect(0, 0, c.w, c.h, {.028f, .045f, .06f, .93f});
    if (wide) {
        c.rect(0, 0, list, c.h, {.055f, .082f, .107f, .91f});
        c.rect(list, 0, 1, c.h, hair);
    }
    const float head = wide ? 39.f : 31.f;
    c.chevron(pad + 6, head, -1, ice);
    c.text(pad + 25, head + 9, wide ? 26.f : 23.f, s.race.my_routes?"我的路线":"赛事中心", white, Face::Bold);
    c.hit(Action::Back, 0, 0, 3, pad + 131, head * 2 - 5);
    if (s.race.choosing_route) {
        c.text(list - pad,head+6,16,s.race.room_route ? "房主选线" : "新挑战单",ice,Face::Bold,1,inner-137);
    } else if (s.race.workshop_available) {
        const float width = std::min(146.f, inner - 138);
        race_button(c, Action::OpenEditor, 0, list - pad - width, head - 21, width, 42,
                    s.race.draft_available ? "继续绘制" : "绘制新路线", false, ice);
        if(!s.input.touch_ui && width>=146) keycap(c,list-pad-5,head,s.input.controller?"X":"N",ice);
    }
    const float share = (inner - 8 - page_space) * .5f;
    if (s.race.choosing_route)
        c.text(pad,share_y+27,15,"选择赛道、方向与圈数",dim,Face::Body,0,inner-page_space);
    else {
        if(n) race_button(c, Action::RouteCopy, 0, pad, share_y, share, 42, "复制路线", false, dim);
        race_button(c, Action::RoutePaste, 0, n?pad+share+8:pad, share_y, n?share:inner, 42, "粘贴路线", false, dim);
    }
    if(!n) {
        const float l=wide?list+28:pad, w=c.w-l-pad;
        c.text(l,c.h*.43f,23,"本图还没有自制路线",white,Face::Bold,0,w);
        c.text(l,c.h*.43f+38,16,s.race.workshop_available?"从地图绘制、实骑设门或粘贴路线开始。":"当前地图可实骑设门，暂不支持地图绘制。",dim,Face::Body,0,w);
        race_button(c,Action::Place,0,l,c.h*.43f+68,std::min(224.f,w),48,"从当前位置设门",true);
        return;
    }
    for (int i = base; i < std::min(base + rows, n); ++i) {
        const auto& item = s.race.route_items[i];
        const auto& course = item.route;
        const bool selected = i == s.race.route_cursor;
        const float y = top + pitch * (i - base), mid = y + (pitch - 5) * .5f;
        if (selected) {
            c.gradient(pad, y, inner, pitch - 5, {.34f, .196f, .136f, 1}, {.253f, .133f, .09f, 1}, 9);
            c.box(pad, y + 9, 3, pitch - 23, accent, 1.5f);
        } else if (i + 1 < std::min(n, base + rows)) {
            c.rect(pad + 6, y + pitch - 3, inner - 12, 1, hair);
        }
        const string type = !course.package_distances.empty() ? "自制" :
            course.id.starts_with("designed-") ? "原创" : course.official ? "官方" : item.builtin ? "经典" : "自制";
        const auto label = item.builtin && course.package_distances.empty() ? route_title(course.name) : course.name;
        if (wide) {
            const float size = std::min(pitch - 19, 58.f);
            if (!course.gates.empty()) {
                const CoursePlot preview(course, pad + 12, mid - size / 2 + 3, size, size - 6);
                preview.trace(c, 2.5f, selected ? warning : Color{.60f, .75f, .80f, 1});
            }
            const float tx = pad + size + 24, end = list - pad - 12;
            c.text(tx, mid - 2, 18, label, white, Face::Bold, 0, end - tx);
            const auto detail = course.length_m > 0 ? fmt("%.2f km", course.length_m * .001)
                                                    : fmt("%d 道门", course.timed_gate_count());
            c.text(tx, mid + 19, 14, type + "   " + detail, selected ? warning : dim, Face::Bold, 0, (end - tx) * .55f);
            const auto score = item.pb_ms ? format_race_time(*item.pb_ms)
                                          : course.length_m > 0 ? fmt("%d 道门", course.timed_gate_count()) : string{};
            c.text(end, mid + 19, 14, score, item.pb_ms ? ice : dim, Face::Bold, 1, (end - tx) * .43f);
        } else {
            c.text(pad + 11, mid + 5, 13, type, selected ? warning : dim, Face::Bold);
            c.text(pad + 49, mid + 6, 17, label, white, Face::Bold, 0, inner - 157);
            c.text(list - pad - 11, mid + 5, 14,
                   item.pb_ms ? format_race_time(*item.pb_ms) : fmt("%d 道门", course.timed_gate_count()),
                   selected ? white : ice, Face::Bold, 1, 90);
        }
        c.hit(Action::RoutePick, i, pad, y, inner, pitch - 5);
    }
    const float foot = top + pitch * std::min(rows, n);
    if (pages) {
        if (wide) c.text(list * .5f, foot + 26, 14, fmt("第 %d 项，共 %d 项", s.race.route_cursor + 1, n), dim, Face::Body, .5f);
        for (int d : {-1, 1}) {
            const float bx = wide ? (d < 0 ? pad : list - pad - 74) : list - pad - (d < 0 ? 101 : 47);
            const float by = wide ? foot : share_y, bw = wide ? 74.f : 47.f;
            c.box(bx, by, bw, 42, {.12f, .165f, .196f, 1}, 8);
            c.chevron(bx + bw / 2, by + 21, float(d), ice);
            c.hit(Action::Page, d * rows, bx, by, bw, 42);
        }
    }
    if (!s.race.route_preview || !n) return;
    const auto& route = *s.race.route_preview;
    const auto& entry = s.race.route_items[s.race.route_cursor];
    const float x = wide ? list + pad : pad, w = c.w - x - pad;
    const float y = wide ? 28.f : foot + 10;
    const float mark = wide ? 37.f : 0.f;
    if (wide) race_flag(c, x + 4, y, 25, accent);
    c.text(x + mark, y + 21, wide ? 27.f : 21.f, route_title(route.name), white, Face::Bold, 0, w - mark - 106);
    const auto stat = route.length_m > 0 ? fmt("%.2f km", route.length_m * .001) : fmt("%d 道门", route.timed_gate_count());
    c.text(x + w, y + 20, wide ? 19.f : 16.f, stat, ice, Face::Bold, 1, 97);
    const auto budget = summarize_build(s.ride.vehicle, s.garage.parts, s.garage.budget_class, s.garage.tuning);
    const float action_y = bottom - 54;
    const float tools = action_y - 57;
    const float info = s.race.choosing_route ? action_y-80 : tools-80;
    const float graph_y = y + (wide ? 42 : 33), graph_h = info - graph_y - (s.race.can_reverse ? 59 : 10);
    if (s.race.can_reverse) {
        const float half = (w - 8) * .5f;
        race_button(c, Action::Direction, 0, x, info - 50, half, 42,
                    string(s.race.reverse ? "反向" : "正向") + (s.input.touch_ui ? "  ›" : "   ←"), false, ice);
        if (s.race.can_repeat)
            race_button(c, Action::Laps, 0, x + half + 8, info - 50, half, 42,
                        fmt("%d 圈", s.race.laps) +
                            (s.race.laps > 1 ? fmt("   每圈 %.2f km", route.length_m * .001 / s.race.laps) : string{}) +
                            (s.input.touch_ui ? "  ›" : "   →"),
                        false, ice);
        else
            c.text(x + half + 8 + half * .5f, info - 23, 15, "单程", dim, Face::Body, .5f);
    }
    if (graph_h >= 65) course_diagram(c, s, route, x, graph_y, w, graph_h);
    if(s.race.choosing_route) {
        const bool valid=!route.route_code.empty() && route.gates.size()>=2;
        c.text(x,info+22,17,valid ? (s.race.room_route?"确认后同步给全员":"只用于新建挑战单") : "本路线没有可用的路线码",
               valid ? ice : warning,Face::Bold,0,w);
        c.text(x,info+50,15,valid ? (s.race.room_route?"返回大厅后，请所有成员重新准备":"已创建的挑战单仍沿用原路线") : "请另选支持分享的路线",
               dim,Face::Body,0,w);
        const float bw=w*.34f;
        race_button(c,Action::Back,0,x,action_y,bw,54,"取消");
        if(valid) race_button(c,Action::Select,s.race.route_cursor,x+bw+8,action_y,w-bw-8,54,"使用此路线",true);
        else c.text(x+(w+bw)*.5f,action_y+32,17,"无法使用此路线",dim,Face::Bold,.5f);
        return;
    }
    constexpr const char* road_conditions[]{"无车流", "稀疏车流", "标准车流", "高峰车流"};
    const auto conditions = (w > 560 ? s.ride.map_label + "    " : string{}) + weather_text(s) + "    " + road_conditions[s.race.traffic];
    c.text(x, info + 16, 15, conditions, dim, Face::Body, 0, w * .55f);
    c.text(x + w, info + 16, 15, entry.pb_ms ? "最佳 " + format_race_time(*entry.pb_ms) : "暂无成绩", ice, Face::Bold, 1);
    const bool keys=!s.input.touch_ui && !s.input.controller;
    const float limit_w=std::min(w*.44f,keys?196.f:171.f);
    const float garage_w=w-limit_w-8;
    const float rule_x=x+garage_w+8;
    const string limit = budget.limit > 0 ? fmt("预算 ¥%d",budget.limit) : "不限预算";
    race_button(c,Action::Budget,1,rule_x,info+27,limit_w,45,limit+"  ›",false,ice);
    if(keys && limit_w>=184) keycap(c,x+w-9,info+49,"B");
    c.box(x, info + 27, garage_w, 45, {.088f, .132f, .158f, 1}, 8);
    icon(c,Action::Garage,x+20,info+49,ice);
    c.text(x+39,info+56,16,"车库",ice,Face::Bold);
    const bool hint=garage_w>=254 && !s.input.touch_ui;
    if(hint) keycap(c,x+124,info+49,keys?"Tab":"LB");
    const float parts=x+(hint?135:79);
    const auto detail=budget.over ? fmt("超预算 ¥%d",budget.over)
                      : budget.illegal ? string("娱乐改装不计榜")
                      : budget.limit>=0 ? fmt("整车 ¥%d",budget.total_price)
                      : string(s.ride.vehicle==VehicleId::Bike?"自行车":"摩托车");
    c.text(parts,info+56,15,detail,budget.over||budget.illegal?warning:white,Face::Body,0,x+garage_w-parts-26);
    c.chevron(x + garage_w - 16, info + 49, 1, ice);
    c.hit(Action::Garage, 0, x, info + 27, garage_w, 45);
    const bool edit = s.race.workshop_available && !route.waypoints.empty();
    if (!entry.builtin) {
        const float bw = (w - (edit ? 16 : 8)) / (edit ? 3 : 2);
        race_button(c, Action::RouteRename, 0, x, tools, bw, 46, "改名");
        if (edit) race_button(c, Action::OpenEditor, 1, x + bw + 8, tools, bw, 46, "编辑副本");
        race_button(c, Action::RouteDelete, 0, x + w - bw, tools, bw, 46, "删除", false, warning);
    } else if (s.race.medals) {
        const auto& m = *s.race.medals;
        if (m.eligible) {
            const double times[]{m.author_ms, m.gold_ms, m.silver_ms, m.bronze_ms};
            const auto earned = entry.pb_ms && entry.pb_ranked ? m.medal(*entry.pb_ms) : string{};
            for (int i = 0; i < 4; ++i) {
                const auto label = m.medal(times[i]);
                const float at = x + (i + .5f) * w / 4;
                const bool won = !earned.empty() && earned == label;
                const Color tone = medal_color(m, times[i]);
                if (won) c.box(x + i * w / 4 + 1, tools, w / 4 - 2, 47, blend_tint(ink, tone, .2f), 7);
                const float cx = at - 18;
                for (float sign : {-1.f, 1.f}) c.stroke(cx + 4 * sign, tools + 4, cx, tools + 11, 3.5f, tone);
                c.disc(cx, tools + 14, 5.5f, tone);
                if (!won) c.disc(cx, tools + 14, 3, ink);
                c.text(at + 8, tools + 17, 14, label, tone, Face::Bold, .5f);
                c.text(at, tools + 39, 14, format_race_time(times[i]), white, Face::Bold, .5f, w / 4 - 5);
            }
        } else {
            c.text(x, tools + 28, 15, "仅记录个人最佳    参考用时 " + format_race_time(m.benchmark_ms), dim, Face::Body, 0, w);
        }
    } else {
        c.text(x, tools + 29, 15,
               s.race.workshop_available ? "可在路线工坊绘制自己的路线" : "自由骑行时可以沿途放置检查门", dim);
    }
    const float side = (w - 16) * .29f, start_x = x + 2 * (side + 8);
    race_button(c,Action::Activities,0,x,action_y,side,54,"骑行活动");
    race_button(c,Action::SpeedChallenge,0,x+side+8,action_y,side,54,"保速挑战",false,ice);
    race_button(c,Action::Select,s.race.route_cursor,start_x,action_y,x+w-start_x,54,"开始计时",true);
    if(!s.input.touch_ui && side>171) {
        keycap(c,x+side-10,action_y+27,keys?"J":"RB");
        keycap(c,x+side*2-2,action_y+27,keys?"S":"RS");
        keycap(c,x+w-12,action_y+27,keys?"Enter":"A");
    }
    if (wide)
        c.text(pad, c.h - 22, 14,
               s.input.touch_ui ? "轻触预算切换上限" : s.input.controller ? "上下选线    LB 车库    RB 活动    按左摇杆切预算    按右摇杆保速" :
               "↑ ↓ 选线    B 预算    J 活动    S 保速    Ctrl+C 复制    Ctrl+V 收藏",
               dim, Face::Body, 0, inner);
    if (!s.race.confirm_delete && !s.race.renaming_route) return;
    if (c.buttons) c.buttons->clear();
    c.rect(0, 0, c.w, c.h, {0, 0, .02f, .75f});
    const float bw = std::min(430.f, c.w - 28), bx = (c.w - bw) * .5f, by = std::min(c.h * .29f, 230.f);
    c.box(bx, by, bw, 186, panel);
    c.text(bx + 20, by + 39, 21, s.race.renaming_route ? "路线名称" : "确定删除这条路线吗？", white, Face::Bold);
    c.box(bx + 18, by + 55, bw - 36, 47, ink);
    c.text(bx + 30, by + 85, 18, s.race.renaming_route ? s.race.route_input + "│" : route.name, ice, Face::Body, 0, bw - 60);
    race_button(c, Action::Back, 0, bx + 18, by + 119, bw * .5f - 24, 47, "取消");
    race_button(c, s.race.renaming_route ? Action::RouteRename : Action::RouteDelete, 1, bx + bw * .5f + 6, by + 119,
                bw * .5f - 24, 47, s.race.renaming_route ? "保存" : "确认删除", true);
}

void draw_trial_result(Canvas& c, const HudState& s) {
    const auto& run = *s.race.result;
    const int first = s.race.first_timed_gate, n = int(run.splits_ms.size());
    const int pages = std::max(1, (n - first + 4) / 5);
    const int page = std::clamp(s.race.split_page, 0, pages - 1);
    const bool named = s.race.route_preview && int(s.race.route_preview->gate_names.size()) == n;
    const auto* review=s.practice.result_sections;
    const bool official=s.race.medals && int(s.race.medals->splits_ms.size())==n;
    const bool personal=review && review->personal && int(review->reference_ms.size())==n;
    const bool use_best=personal && (!official || !review->official_column);
    const bool reference=use_best || official;
    const bool wide = c.w >= 768;
    const float w = std::min(c.w - 30, wide ? 670.f : 504.f), x = (c.w - w) * .5f;
    const float pad = wide ? 25.f : 17.f, left = x + pad, right = x + w - pad;
    const int slow=review?review->slowest_gate:-1;
    const auto loss=slow>0?review->difference(run,slow):std::nullopt;
    const float review_h=loss?36.f:0.f;
    const float header = wide ? 154.f : 145.f;
    const float rows=std::min(5, n-first);
    const float room=c.h-header-review_h-35-(pages>1?46:0)-(s.race.advice?48:0)-133-26;
    const float pitch=std::clamp(room/std::max(1.f,rows),27.f,wide?35.f:34.f);
    const float grid = review_h + 35 + pitch * rows;
    const float height = header + grid + (pages > 1 ? 46 : 0) + (s.race.advice ? 48 : 0) + 133;
    // Reuse part of the existing bottom padding when five splits, page controls
    // and setup advice already fill the shortest supported canvas.
    const float save_row = s.ride.save_notice.empty() ? 0.f : std::clamp(c.h - height - 20.f, 8.f, 24.f);
    const float y = (c.h - height - save_row) * .5f;
    c.rect(0, 0, c.w, c.h, {.016f, .03f, .05f, .58f});
    c.box(x, y, w, height + save_row, {.046f, .073f, .097f, .985f}, 15);
    c.gradient(x, y, w, header, {.155f, .218f, .24f, 1}, {.058f, .094f, .119f, 1}, 15);
    const auto cost = summarize_build(run.vehicle,run.parts,parse_budget_class(run.budget_class),run.tuning);
    const bool ranked = s.race.medals && !s.journey.isolated && !s.events.team && cost.valid && !cost.illegal;
    const auto medal = ranked ? s.race.medals->medal(run.time_ms) : string{};
    const auto heading = s.journey.isolated ? string("挑战完成")
                       : s.events.team ? fmt("车队赛第 %d 名", s.events.team_rank)
                       : s.race.last_new_pb ? string(s.race.last_finish_delta_ms ? "刷新个人最佳" : "首次完赛")
                                            : string("计时完成");
    const auto color = s.race.last_new_pb ? ice : accent;
    race_flag(c, left + 4, y + 19, 22, color);
    c.text(left + 35, y + 37, wide ? 22.f : 19.f, heading, color, Face::Bold, 0, w * .52f - 34);
    c.text(right, y + 36, 16, route_title(s.race.route_name), white, Face::Bold, 1, w * .44f - pad);
    const float right_clock = wide ? left + 275 : right - (!medal.empty() || s.race.last_finish_delta_ms ? 91 : 0);
    c.text(left - 2, y + 99, wide ? 52.f : 43.f, format_race_time(run.time_ms), white, Face::Sport, 0, right_clock - left);
    if (wide && s.race.route_preview && !s.race.route_preview->gates.empty()) {
        const CoursePlot preview(*s.race.route_preview, right - 135, y + 55, 132, header - 77);
        preview.trace(c, 3.5f, {.45f, .72f, .71f, 1});
        c.disc(preview.px(preview.sample(preview.count - 1)), preview.py(preview.sample(preview.count - 1)), 5, ice);
        c.disc(preview.px(preview.sample(0)), preview.py(preview.sample(0)), 5, accent);
    }
    const float info_end = wide ? right - 164 : right;
    if (!medal.empty()) {
        const Color tone = medal_color(*s.race.medals, run.time_ms);
        const float mid = y + (s.race.last_finish_delta_ms ? 68 : 84);
        c.box(info_end - 65, mid - 13, 65, 26, blend_tint(ink, tone, .19f), 6);
        c.text(info_end - 32.5f, mid + 5, 15, medal, tone, Face::Bold, .5f);
    }
    if (s.race.last_finish_delta_ms)
        c.text(info_end, y + (medal.empty() ? 94 : 106), wide ? 20.f : 16.f, format_delta_time(*s.race.last_finish_delta_ms),
               *s.race.last_finish_delta_ms <= 0 ? ice : warning, Face::Bold, 1, wide ? 124.f : 85.f);
    auto summary = s.race.speed_result ? speed_caption(*s.race.speed_result,run.vehicle,cost.illegal)
                       : s.journey.isolated ? s.journey.challenge_result
                       : cost.illegal ? "娱乐改装不计榜"
                       : s.events.team ? fmt("本赛道同档胜场 %d", s.events.team_wins)
                       : s.race.pb_ms ? "个人最佳  " + format_race_time(*s.race.pb_ms) : "首次完赛";
    const bool found = s.race.discoveries>0;
    const float summary_w = info_end - left - (found ? 105 : 83);
    if (ranked && s.race.last_new_pb && !s.race.speed_result) {
        if(auto gap=medal_gap(*s.race.medals,run.time_ms,summary_w>=289); !gap.empty()) summary=std::move(gap);
    }
    c.text(left, y + header - 18, 16, summary, dim, Face::Body, 0, summary_w);
    c.text(info_end, y + header - 18, 15, found?fmt("新发现 %d 段",s.race.discoveries):fmt("%d 道门", n - first),
           found?ice:dim, Face::Bold, 1, found?99.f:77.f);

    const float top = y + header + review_h, span = right - left;
    const float seg = left + span * (reference ? .516f : .63f), sum = reference ? left + span * .766f : right;
    const float name_w = span * (reference ? .26f : .345f);
    const auto ready=[&](int i) {
        return s.practice.from_result && review && s.practice.history &&
               review->range(*s.practice.history,i).has_value();
    };
    bool selectable=false;
    for(int i=first+page*5;i<std::min(n,first+(page+1)*5);++i) selectable|=ready(i);
    const bool solo_replay=review && s.events.timed_replay;
    const bool switch_segments=solo_replay && (selectable || (loss && ready(slow)));
    const bool watching=solo_replay && (!switch_segments || review->replay_segments);
    if(loss) {
        const bool train=ready(slow) && !watching;
        const bool watch=!train && solo_replay;
        const auto gates=slow==first ? string("起点 → 第 1 门") : fmt("第 %d → %d 门",slow-first,slow-first+1);
        const auto label=gates+(review->personal?"  比最佳局慢 ":"  比参考慢 ")+fmt("%.3f 秒",*loss*.001);
        const string action=train?"练这段":watch?"看这段":"仅复盘";
        const float action_w=c.measure(action,14,Face::Bold);
        c.box(left-7,top-review_h+3,span+14,review_h-4,{.10f,.19f,.20f,1},6);
        c.text(left+4,top-12,15,label,warning,Face::Bold,0,span-action_w-32);
        c.text(right-(train || watch?15:4),top-12,14,action,train || watch?ice:dim,Face::Bold,1);
        if(train || watch) {
            c.chevron(right-4,top-17,1,ice);
            c.hit(train?Action::SectionSplit:Action::ReplaySegment,slow,left-7,top-review_h,span+14,review_h);
        }
    }
    const auto ranks=s.events.gate_ranks;
    const bool team=s.events.team && n>first && int(ranks.size())==n;
    const bool replay=watching || (team && s.events.timed_replay);
    c.text(left, top + 23, 14, team?"过门名次":found?fmt("%d 道门",n-first):"检查门", dim, Face::Bold, 0, name_w);
    if (switch_segments) {
        const float start=left+name_w;
        c.box(start,top+3,seg-start,28,{.10f,.25f,.26f,1},6);
        c.text(seg-14,top+23,14,watching?"分段回看":"分段练习",ice,Face::Bold,1,seg-start-17);
        c.chevron(seg-5,top+17,1,ice);
        c.hit(Action::ResultSegments,0,start,top,seg-start+4,33);
    } else {
        c.text(seg, top + 23, 14, replay?(wide?"本段用时  点选回看":"分段回看"):
               selectable?(wide?"本段用时  点选练习":"分段练习"):"本段用时", dim, Face::Bold, 1,
               seg-left-name_w-2);
    }
    c.text(sum, top + 23, 14, "累计用时", dim, Face::Bold, 1);
    if (reference) {
        const bool switchable=personal && official;
        if (switchable) {
            c.box(sum+4,top+3,right-sum,28,{.10f,.25f,.26f,1},6);
            c.chevron(right-4,top+17,1,ice);
            c.hit(Action::ResultReference,0,sum,top,right-sum+7,33);
        }
        c.text(right-(switchable?13:0),top+23,14,use_best?"累计较最佳":"累计较参考",
               switchable?ice:dim,Face::Bold,1,right-sum-(switchable?18:5));
    }
    c.rect(left, top + 33, span, 1, hair);
    for (int i = first + page * 5; i < std::min(n, first + page * 5 + 5); ++i) {
        const float yy = top + 35 + pitch * ((i - first) % 5);
        const int stride = s.race.laps > 1 ? (n - 1) / s.race.laps : 0;
        const bool lap_end = stride > 0 && i > 0 && i % stride == 0;
        const bool finish = i == n - 1;
        const string label = lap_end ? fmt("第 %d 圈", i / stride)
                           : named && !s.race.route_preview->gate_names[i].empty() ? s.race.route_preview->gate_names[i]
                           : finish ? "终点" : fmt("第 %d 门", i - first + 1);
        if (finish) c.box(left - 7, yy + 1, span + 14, pitch - 2, {.093f, .196f, .195f, 1}, 6);
        else if ((i - first) % 5 != 4) c.rect(left, yy + pitch - .5f, span, .7f, hair);
        const float baseline = yy + pitch * .5f + 5;
        const float index_w = team ? 35.f : named && !lap_end && !finish && name_w >= 104 ? 29.f : 0.f;
        if (team) {
            const int prev=i>first?ranks[i-1]:0;
            const auto tone=!prev || !ranks[i] || prev==ranks[i]?dim:ranks[i]<prev?ice:warning;
            c.text(left,baseline,14,ranks[i]?fmt("%d名",ranks[i]):"—",tone,Face::Bold,0,index_w-4);
        } else if (index_w > 0) c.text(left, baseline, 13, fmt("%02d", i - first + 1), dim, Face::Bold, 0, index_w - 4);
        c.text(left + index_w, baseline, 16, label, finish ? ice : white, Face::Bold, 0, name_w - index_w);
        const bool link=ready(i) || replay;
        if(link) {
            c.box(seg-std::min(106.f,seg-left-name_w-1),yy+4,std::min(110.f,seg-left-name_w+3),pitch-8,
                  {.10f,.25f,.26f,1},6);
            c.chevron(seg-3,baseline-5,1,ice);
            c.hit(replay?Action::ReplaySegment:Action::SectionSplit,i,left-7,yy,span+14,pitch);
        }
        c.text(seg-(link?13:0), baseline, 16, format_race_time(run.splits_ms[i] - (i ? run.splits_ms[i - 1] : 0.)),
               link?ice:dim, Face::Body, 1, seg - left - name_w - (link?17:6));
        c.text(sum, baseline, 16, format_race_time(run.splits_ms[i]), white, Face::Bold, 1, sum - seg - 6);
        if (reference) {
            const auto& comparison_ms=use_best?review->reference_ms:s.race.medals->splits_ms;
            const double delta=run.splits_ms[i]-comparison_ms[i];
            c.text(right, baseline, 15, format_delta_time(delta), delta <= 0 ? ice : warning, Face::Bold, 1, right - sum - 5);
        }
    }
    if (pages > 1) {
        const float nav = y + header + grid + 4;
        c.text(c.w * .5f, nav + 26, 14, fmt("第 %d 页，共 %d 页", page + 1, pages), dim, Face::Body, .5f);
        if (page) race_button(c, Action::ResultPage, -1, left, nav, 80, 40, "上一页");
        if (page + 1 < pages) race_button(c, Action::ResultPage, 1, right - 80, nav, 80, 40, "下一页");
    }
    if (s.race.advice) {
        const auto& tip = *s.race.advice;
        const auto tip_cost = summarize_build(run.vehicle, tip.parts, parse_budget_class(run.budget_class), tip.tuning);
        auto name = part_labels::part_name(run.vehicle, tip.slot, tip.part);
        if (tip.tuning.assembly && tip.slot == 1 && run.vehicle == VehicleId::Bike) {
            const auto drive = resolve_assembly(*tip.tuning.assembly);
            name = fmt("前 %d 齿、后 %d 齿", drive.ring, drive.cog);
        }
        const auto label = fmt("%s占时 %d%%，试试", tip.slot ? "爬坡" : "碎石路", tip.percent) + name +
                           (tip_cost.limit < 0 ? string{} : tip_cost.over ? fmt("，超出预算 ¥%d", tip_cost.over)
                                                                        : fmt("，整车 ¥%d", tip_cost.total_price));
        race_button(c, Action::Garage, 1, x + 20, y + height - 170, w - 40, 40, label + "  ›");
    }
    const float row_y=y+height-124;
    const float cell=s.practice.from_result?(w-56)/3:w*.5f-24;
    race_button(c,Action::Playback,0,x+20,row_y,cell,50,"查看回放");
    if(s.practice.from_result) {
        auto hint=s.input.touch_ui?string{}:s.shortcut(s.input.controller?"按右摇杆":"F3");
        if(hint=="未绑定") hint=s.input.controller?"菜单":"";
        const bool key=!hint.empty() && cell>=116+2*c.measure(hint,13,Face::Bold);
        race_button(c,Action::Section,0,x+28+cell,row_y,cell,50,"练习本局",false,ice);
        if(key) keycap(c,x+20+2*cell,row_y+25,hint);
    }
    race_button(c,Action::Retry,0,x+w-20-cell,row_y,cell,50,"立即重试",true);
    if(!s.input.touch_ui && cell>=170) {
        keycap(c,x+w-28,y+height-99,s.input.controller?"A":s.shortcut("R"));
    }
    race_button(c, s.journey.isolated ? Action::Challenges : Action::Routes, 0, x + 20, y + height - 66, w * .5f - 24, 46,
                s.journey.isolated ? "返回挑战" : "选择路线");
    if (!s.journey.isolated && !s.input.touch_ui && !s.input.controller && w>=394)
        keycap(c,x+w*.5f-12,y+height-43,"L");
    race_button(c, Action::Leave, 0, x + w * .5f + 4, y + height - 66, w * .5f - 24, 46, "自由骑行");
    if (save_row > 0)
        c.text(c.w / 2, y + height + save_row * .5f - 8, 16, s.ride.save_notice, warning, Face::Bold, .5f, w - 40);
}

// Use the same projection, hit targets and route as the editor.
void draw_route_editor(Canvas& c, const HudState& s) {
    using E = RouteEditor;
    using Point = E::Point;
    const auto& e = *s.race.editor;
    const auto& r = e.route;
    const auto v = e.canvas_view(c.w, c.h);
    const bool compact = E::View::compact(c.w), empty = e.waypoints.empty(), ready = e.ready();
    const auto visible = e.visible_nodes(v);
    const float edge = v.edge();
    constexpr Color bar{.026f, .048f, .09f, 1}, key{.088f, .14f, .225f, 1}, quiet{.39f, .49f, .6f, 1},
        mint{.38f, 1, .74f, 1}, gold{1, .83f, .39f, 1}, road{.24f, .355f, .48f, 1},
        black{.02f, .05f, .08f, 1};
    const Color track = ready ? mint : warning;
    const auto at = [&](Vec3 p) { return v.pixel(E::map_point(p)); };
    auto dot = [&](Point p, float radius, Color color) {
        auto vertex = [&](float a) {
            return c.point(p.x + radius * std::cos(a), p.y + radius * std::sin(a), color);
        };
        const int n = radius > 6 ? 18 : 8;
        auto prev = vertex(0);
        for (int i = 1; i <= n; ++i) {
            auto next = vertex(i * float(kTau) / n);
            c.verts.insert(c.verts.end(), {c.point(p.x, p.y, color), prev, next});
            prev = next;
        }
    };
    auto diamond = [&](Point p, float radius, Color color) {
        c.quad(c.point(p.x, p.y - radius, color), c.point(p.x + radius, p.y, color),
               c.point(p.x, p.y + radius, color), c.point(p.x - radius, p.y, color));
    };

    c.rect(0, 0, c.w, c.h, {.043f, .082f, .139f, 1});
    // A metric grid and scale bar stay registered to the road network during a drag.
    const float step = v.grid_step();
    const float spacing = step * v.scale;
    const auto origin = v.pixel({});
    constexpr Color grid{.55f, .75f, 1, .075f};
    for (float x = std::fmod(origin.x, spacing); x < c.w; x += spacing) c.rect(x, v.top, 1, v.bottom - v.top, grid);
    for (float y = v.top + std::fmod(origin.y - v.top, spacing); y < v.bottom; y += spacing) c.rect(0, y, c.w, 1, grid);

    auto segment = [&](Point a, Point b, float size, Color color) {
        if (std::max(a.x, b.x) < -size || std::min(a.x, b.x) > c.w + size ||
            std::max(a.y, b.y) < v.top - size || std::min(a.y, b.y) > v.bottom + size)
            return;
        c.line(a.x, a.y, b.x, b.y, size, color);
    };
    const float road_width = std::clamp(2.f + v.scale * 1.7f, 2.f, 6.f);
    for (const auto& path : e.network.paths()) {
        auto a = at(path.front().p);
        for (std::size_t i = 1; i < path.size(); ++i) {
            auto b = at(path[i].p);
            if (i + 1 < path.size() && std::hypot(a.x - b.x, a.y - b.y) < 2) continue;
            segment(a, b, road_width, road);
            a = b;
        }
    }
    for (int i : visible) {
        const auto& n = e.nodes[i];
        if (n.selected) continue;
        const auto p = v.pixel(n.p);
        const float radius = n.adjacent ? 6.f : e.nodes.size() > 500 ? 3.4f : 4.5f;
        dot(p, radius + 1.5f, black);
        dot(p, radius, n.adjacent ? ice : dim);
    }

    // A few collision-free labels orient the rider without hiding any selectable junctions.
    std::vector<TouchRect> labels;
    std::vector<std::string_view> names;
    for (int i : visible) {
        const auto& n = e.nodes[i];
        if (labels.size() >= std::size_t(c.w / 140) + 3) break;
        if (n.label.empty() || n.selected || i == e.focus ||
            std::find(names.begin(), names.end(), n.label) != names.end())
            continue;
        auto p = v.pixel(n.p);
        const float w = std::min(165.f, c.measure(n.label, 13, Face::Body) + 14);
        TouchRect box{p.x - w / 2, p.y - 35, w, 23};
        if (box.x < 8 || box.right() > c.w - 70 || box.y < v.top + 10 || box.bottom() > v.bottom - 50) continue;
        bool occupied = false;
        for (auto other : labels)
            if (box.x < other.right() + 40 && box.right() > other.x - 40 && box.y < other.bottom() + 64 &&
                box.bottom() > other.y - 64)
                occupied = true;
        for (int j : visible) {
            auto q = v.pixel(e.nodes[j].p);
            if (q.x > box.x - 9 && q.x < box.right() + 9 && q.y > box.y - 9 && q.y < box.bottom() + 9) {
                occupied = true;
                break;
            }
        }
        if (occupied) continue;
        c.box(box.x, box.y, w, 23, panel, 5);
        c.text(p.x, box.y + 16, 13, n.label, dim, Face::Body, .5f, w - 10);
        labels.push_back(box);
        names.push_back(n.label);
    }
    // Decimate subpixel samples only for display. Gate and launch geometry is never resampled.
    const std::size_t count = r.path.empty() ? r.draft.size() : r.path.size();
    const auto sample = [&](std::size_t i) { return at(r.path.empty() ? r.draft[i] : r.path[i].p); };
    for (int pass = 0; pass < 2 && count > 1; ++pass) {
        auto a = sample(0);
        float since = 40;
        for (std::size_t i = 1; i < count; ++i) {
            auto b = sample(i);
            const float d = std::hypot(b.x - a.x, b.y - a.y);
            if (d < 3 && i + 1 < count) continue;
            segment(a, b, pass ? 5.f : 9.f, pass ? track : black);
            since += d;
            if (pass && since > 88 && d > 0) {
                since = 0;
                if (v.contains(b, 12)) {
                    const float x = (b.x - a.x) / d, y = (b.y - a.y) / d;
                    for (float sign : {-1.f, 1.f})
                        c.line(b.x - 7 * x + 6 * sign * y, b.y - 7 * y - 6 * sign * x, b.x + x, b.y + y, 3, white);
                }
            }
            a = b;
        }
    }
    for (std::size_t i = 1; i + 1 < r.gates.size(); ++i) {
        const auto p = at(r.gates[i].p);
        if (!v.contains(p)) continue;
        diamond(p, 7, black);
        diamond(p, 5, ice);
    }
    const auto rider = v.pixel(e.rider);
    if (v.contains(rider)) {
        dot(rider, 14, {.2f, .48f, 1, .35f});
        dot(rider, 8, white);
        dot(rider, 6, blue);
    }
    if (!r.gates.empty()) {
        // The timed start and finish can be inset from the chosen junctions.
        auto start = at(r.gates.front().p), finish = at(r.gates.back().p);
        if (v.contains(start)) {
            for (int i = 0; i < 20; ++i) {
                auto ring = [&](int j) {
                    const float a = float(kTau) * j / 20;
                    return Point{start.x + 14 * std::cos(a), start.y + 14 * std::sin(a)};
                };
                segment(ring(i), ring(i + 1), 2, mint);
            }
        }
        if (v.contains(finish)) {
            c.rect(finish.x - 2, finish.y - 34, 4, 34, black);
            c.rect(finish.x - 1, finish.y - 34, 2, 34, white);
            for (int i = 0; i < 12; ++i)
                c.rect(finish.x + 1 + (i % 4) * 4, finish.y - 34 + (i / 4) * 4, 4, 4, (i + i / 4) % 2 ? black : white);
        }
    }
    for (std::size_t i = 0; i < e.waypoints.size(); ++i) {
        if (r.loop && i + 1 == e.waypoints.size()) break;
        auto p = v.pixel(e.node(e.waypoints[i]).p);
        if (!v.contains(p)) continue;
        dot(p, 13, black);
        dot(p, 11, i ? gold : mint);
        c.text(p.x, p.y + 5, 14, to_string(i + 1), black, Face::Bold, .5f, 18);
    }
    if (e.focus >= 0) {
        auto p = v.pixel(e.nodes[e.focus].p);
        if (v.contains(p)) {
            for (float x : {-1.f, 1.f})
                for (float y : {-1.f, 1.f}) {
                    c.line(p.x + x * 16, p.y + y * 16, p.x + x * 16, p.y + y * 8, 2, white);
                    c.line(p.x + x * 16, p.y + y * 16, p.x + x * 8, p.y + y * 16, 2, white);
                }
        }
    }

    auto button = [&](float x, float y, float w, int cmd, const string& label, bool enabled = true) {
        const bool save = cmd == E::Save;
        c.box(x, y, w, 46, enabled ? (save ? blue : key) : Color{.067f, .103f, .162f, 1}, 8);
        const bool hint=save && !compact && !s.input.touch_ui;
        c.text(x + (w-(hint?54:0)) / 2, y + 29, 17, label, enabled ? white : quiet, Face::Bold, .5f, w - (hint?64:10));
        if(hint) keycap(c,x+w-8,y+23,s.input.controller?"Start":"Enter",enabled?white:quiet);
        if (enabled) c.hit(cmd < 0 ? Action::Back : Action::EditorCommand, cmd, x, y, w, 46);
    };
    const float scale_y = v.bottom - 18;
    c.box(edge - 5, scale_y - 22, spacing + 83, 32, panel);
    c.rect(edge, scale_y, spacing, 2, white);
    c.rect(edge, scale_y - 5, 2, 6, white);
    c.rect(edge + spacing - 2, scale_y - 5, 2, 6, white);
    c.text(edge + spacing / 2, scale_y - 6, 12, fmt("%.0f m", step), white, Face::Body, .5f);
    c.text(edge + spacing + 14, scale_y, 15, fmt("%.1fx", e.zoom), ice, Face::Bold);
    button(c.w - edge - 46, v.top + 16, 46, E::ZoomIn, "+", e.zoom < E::max_zoom);
    button(c.w - edge - 46, v.top + 68, 46, E::ZoomOut, "-", e.zoom > 1);

    c.rect(0, 0, c.w, v.top, bar);
    c.rect(0, v.top - 1, c.w, 1, hair);
    button(edge, 17, 65, -1, "返回");
    c.text(edge + 81, 35, 23, "路线工坊", white, Face::Bold);
    c.text(edge + 81, 59, 14, s.ride.map_label, ice, Face::Body, 0, compact ? c.w - 220 : 155);
    button(c.w - edge - (compact ? 100 : 156), 17, compact ? 100.f : 156.f, E::Save,
           compact ? "仅保存" : "仅保存路线",
           ready);
    const float x = compact ? edge : std::max(270.f, c.w * .35f), y = compact ? 96.f : 50.f;
    const double length = r.path.empty() ? r.span : r.path.back().distance;
    c.text(x, y, compact ? 20.f : 30.f, fmt("%.2f km", length / 1000), empty ? dim : track, Face::Sport);
    c.text(x + (compact ? 109 : 161), y - 1, compact ? 14.f : 16.f,
           fmt("%d 个选点      %d 道门      ", int(e.waypoints.size()), int(r.gates.size())) +
               (r.loop ? "闭环" : ready ? "开放路线" : "绘制中"),
           dim, Face::Bold, 0, compact ? c.w - 143 : c.w - x - 365);

    c.rect(0, v.bottom, c.w, c.h - v.bottom, bar);
    c.rect(0, v.bottom, c.w, 1, hair);
    c.rect(0, v.bottom, c.w * float(std::min(1., length / e.maximum)), 3, track);
    string status;
    switch (r.status) {
    case E::Status::NeedPoints:
        status = empty ? "选择起点，放大地图可见更多路口" : "选择下一个路口，再点末点可撤销";
        break;
    case E::Status::OutOfRange:
        status = fmt("路线需在 %.0f 米到 %.0f 公里之间", e.minimum, e.maximum / 1000);
        break;
    case E::Status::Disconnected:
        status = "路口无法连通，请撤销后换一个路口";
        break;
    case E::Status::CodeTooLong:
    case E::Status::TooManyEdges:
        status = "路段过多，请缩短路线";
        break;
    case E::Status::Ready:
        status = r.gates.front().name + "  →  " + r.gates.back().name;
        break;
    }
    if (e.focus >= 0 && (ready || e.waypoints.size() < 2)) {
        const auto& n = e.nodes[e.focus];
        status = "路口    " + (n.label.empty() ? n.id : n.label);
    }
    const bool stacked = c.w < 1000;
    const float group = std::min(c.w - 2 * edge, 560.f), pitch = (group + 6) / 6;
    const float left = stacked ? (c.w - group) / 2 : c.w - edge - group;
    const float row = stacked ? v.bottom + (compact ? 52 : 40) : v.bottom + 19;
    c.text(stacked ? c.w / 2 : edge, stacked ? v.bottom + 28 : v.bottom + 48, 17, status,
           (ready || e.waypoints.size() < 2) ? white : warning, Face::Bold, stacked ? .5f : 0.f,
           stacked ? c.w - 2 * edge : left - edge - 18);
    button(left, row, pitch - 6, E::Undo, "撤销", !empty);
    button(left + pitch, row, pitch - 6, E::Loop, "闭环", e.can_loop());
    button(left + 2 * pitch, row, pitch - 6, E::Reset, "清空", !empty);
    button(left + 3 * pitch, row, pitch - 6, E::Locate, "定位");
    button(left + 4 * pitch, row, pitch - 6, E::Fit, "预览", !empty);
    button(left + 5 * pitch, row, pitch - 6, E::Overview, "全图");
    const string controls =
        s.input.controller ? "方向键移动    A 选点    X 撤销    Y 闭环    肩键缩放    Start 保存"
        : s.input.touch_ui ? "轻触选点    拖动平移    双指缩放"
        : compact ? "方向键移动    空格选点    Z 撤销    C 闭环"
                  : "拖动平移    滚轮缩放    方向键移动    空格选点    Z 撤销    C 闭环    F 预览路线    R 定位";
    c.text(stacked ? c.w / 2 : edge, c.h - 16, 14, controls, dim, Face::Body, stacked ? .5f : 0.f,
           stacked ? c.w - 2 * edge : c.w - 380);
    if (!stacked) {
        dot({c.w - edge - 242, c.h - 20}, 6, blue);
        c.text(c.w - edge - 230, c.h - 15, 14, "骑手", dim);
        diamond({c.w - edge - 161, c.h - 20}, 6, ice);
        c.text(c.w - edge - 149, c.h - 15, 14, "检查门", dim);
        c.text(c.w - edge, c.h - 15, 14, fmt("上限 %.0f km", e.maximum / 1000), dim, Face::Body, 1);
    }
}

void draw_scene_studio(Canvas& c, const HudState& state) {
    using T = SceneTool;
    const auto& studio = *state.race.studio;
    const auto& scene = studio.project();
    const auto* item = studio.selection();
    const bool narrow = c.w < 720;
    const float pad = narrow ? 10.f : 20.f, w = std::min(912.f, c.w - 2 * pad), x = (c.w - w) / 2;
    const float gap = narrow ? 4.f : 7.f, row = narrow ? 50.f : 48.f;
    const float bottom = c.h - pad, tools = bottom - row * 3 - 10;
    const Color slate{.1f, .15f, .23f, .94f};
    c.hit(Action::SceneGround, 0, 0, 0, c.w, c.h);
    auto key = [&](float xx, float yy, float ww, float hh, std::string_view name, T tool,
                   bool usable = true, Color color = Color{0, 0, 0, 0}, float font = 16) {
        c.box(xx, yy, ww, hh, color.a > 0 ? color : slate, 8);
        c.text(xx + ww / 2, yy + hh * .5f + font * .33f, font, name, usable ? white : dim, Face::Bold, .5f, ww - 7);
        c.hit(usable ? Action::SceneTool : Action::SceneGround, usable ? int(tool) : -1, xx, yy, ww, hh);
    };
    if (studio.marker) {
        const auto& p = state.race.studio_marker;
        float mx = float(p.x) * c.w, my = float(p.y) * c.h;
        if (mx > 0 && mx < c.w && my > pad + 56 && my < tools) {
            for (float d : {-1.f, 1.f}) {
                c.line(mx + 9 * d, my, mx + 21 * d, my, 3, ice);
                c.line(mx, my + 9 * d, mx, my + 21 * d, 3, ice);
            }
            c.box(mx - 4, my - 4, 8, 8, white, 4);
            const auto text = Scenery::label(item->kind) + " " + std::to_string(item->id);
            const auto width = c.measure(text, 14, Face::Bold) + 20;
            const auto left = std::clamp(mx - width * .5f, pad, c.w - width - pad);
            c.box(left, my - 60, width, 30, ink, 7);
            c.hit(Action::SceneGround,-1,left,my-60,width,30);
            c.text(left + 10, my - 40, 14, text, ice, Face::Bold);
        }
    } else {
        const float cx = c.w * float(state.race.studio_marker.x), cy = c.h * float(state.race.studio_marker.y);
        c.line(cx - 12, cy, cx + 12, cy, 2, ice);
        c.line(cx, cy - 12, cx, cy + 12, 2, ice);
    }

    c.box(x, pad, w, 57, ink, 12);
    c.hit(Action::SceneGround, -1, x, pad, w, 57);
    const float kw = narrow ? 51.f : 76.f;
    key(x + 6, pad + 6, kw, 45, "返回", T::Back);
    const float info = x + kw + 17;
    const auto title = studio.dirty() ? (narrow ? "未保存" : "场景布置    未保存") : "场景布置";
    c.text(info, pad + 24, 18, title, studio.dirty()?warning:white, Face::Bold,0,w-kw*4-50);
    c.text(info, pad + 44, 13, std::to_string(scene.items.size()) + " 件  " + std::to_string(studio.triangles()) + " 面",
           dim, Face::Body, 0, w - kw * 4 - 50);
    float tx = x + w - kw * 3 - 2 * gap - 6;
    key(tx, pad + 6, kw, 45, studio.file_menu ? "工具" : "文件", T::Files, true, studio.file_menu ? blue : slate);
    key(tx + kw + gap, pad + 6, kw, 45, "分享", T::Share);
    key(tx + (kw + gap) * 2, pad + 6, kw, 45, narrow ? "保存" : "保存试骑", T::Play, true, blue);
    if (!narrow) {
        const std::string detail = scene.enabled ? "自由骑行中展示" : "布置已隐藏";
        c.text(tx - 16, pad + 25, 16, detail, ice, Face::Bold, 1);
        c.text(tx - 16, pad + 44, 13, "计时与好友房使用原图", dim, Face::Body, 1);
    }

    c.box(x, tools, w, bottom - tools, ink, 14);
    c.hit(Action::SceneGround, -1, x, tools, w, bottom - tools);
    auto cell = [&](int r, int i, int count, std::string_view label, T action, bool enabled = true, bool active = false) {
        const float width = (w - 16 - (count - 1) * gap) / count;
        key(x + 8 + i * (width + gap), tools + 8 + r * row, width, row - 6, label, action, enabled,
            active ? blue : slate, narrow ? 14.f : 16.f);
    };
    constexpr std::array short_names{"拱门", "路锥", "长椅", "松树", "花箱", "路障"};
    if (studio.file_menu) {
        cell(0, 0, 2, "导入场景文件", T::ImportScene);
        cell(0, 1, 2, "导入 GLB 模型", T::ImportModel);
        cell(1, 0, 2, "另存场景文件", T::ExportScene);
        cell(1, 1, 2, "粘贴场景", T::Paste);
        cell(2, 0, 1, "返回布置工具", T::Files, true, true);
    } else {
        for (int i = 0; i < int(Scenery::catalog.size()); ++i)
            cell(0, i, int(Scenery::catalog.size()), short_names[i], T(int(T::Add) + i), true,
                 state.input.controller ? studio.catalog_cursor==i : item && item->kind==Scenery::catalog[i]);
        cell(1, 0, 6, "上一件", T::Previous, item != nullptr);
        cell(1, 1, 6, "下一件", T::Next, item != nullptr);
        cell(1, 2, 6, "左转", T::TurnLeft, item != nullptr);
        cell(1, 3, 6, "右转", T::TurnRight, item != nullptr);
        cell(1, 4, 6, "缩小", T::Smaller, item != nullptr);
        cell(1, 5, 6, "放大", T::Larger, item != nullptr);
        cell(2, 0, 6, "复制", T::Duplicate, item != nullptr);
        cell(2, 1, 6, "移除", T::Remove, item != nullptr);
        cell(2, 2, 6, "撤销", T::Undo, studio.can_undo());
        cell(2, 3, 6, "重做", T::Redo, studio.can_redo());
        cell(2, 4, 6, item && !item->solid ? "装饰" : "碰撞", T::Solid, item != nullptr, item && item->solid);
        cell(2, 5, 6, scene.enabled ? "显示" : "隐藏", T::Toggle, true, scene.enabled);
    }
    const float side = narrow ? 54.f : 78.f;
    key(x + w - side, pad + 66, side, 42, "环视", T::Orbit, true, ink);
    key(x + w - side, pad + 114, side, 42, "远近", T::Zoom, true, ink);
    key(x + w - side, pad + 162, side, 42, "定位", T::Recenter, true, ink);
    if (item) {
        const float pw = narrow ? 164.f : 234.f;
        c.box(x, pad + 66, pw, 75, ink, 9);
        c.hit(Action::SceneGround,-1,x,pad+66,pw,75);
        auto kind=std::find(Scenery::catalog.begin(),Scenery::catalog.end(),item->kind);
        const auto name=kind==Scenery::catalog.end()?"自定义模型":short_names[kind-Scenery::catalog.begin()];
        c.text(x+10,pad+87,15,string(name)+(item->solid?"    有碰撞":"    仅装饰"),white,Face::Bold,0,pw-20);
        c.text(x + 10, pad + 109, 14, fmt("X %.1f    Z %.1f", item->x, item->z), dim, Face::Body, 0, pw - 20);
        c.text(x + 10, pad + 130, 14, fmt("%.0f°    %.0f%%", item->yaw * 180 / kPi, item->scale * 100), ice, Face::Body);
    }
    const string tip = studio.file_menu ? "场景需单独导出，不随地图原稿分享"
                     : !studio.notice().empty() ? studio.notice()
                     : state.input.controller ? "肩键选物件    X 添加    方向键移动    A 保存试骑"
                     : narrow ? (scene.enabled ? "仅本机自由骑行生效，计时与好友房用原图" : "场景已隐藏，保存后上路")
                     : state.input.touch_ui ? "点物件选中，点地面移动，试骑时保存"
                                            : "点物件选中，点地面移动   WASD 微调   拖入 GLB 或场景文件";
    const float tip_w = std::min(w, c.measure(tip, 15, Face::Body) + 32);
    c.box((c.w - tip_w) / 2, tools - 44, tip_w, 36, panel, 9);
    c.hit(Action::SceneGround,-1,(c.w-tip_w)/2,tools-44,tip_w,36);
    c.text(c.w / 2, tools - 21, 15, tip, studio.notice().empty() ? white : ice, Face::Body, .5f, tip_w - 20);
}

void draw_city_minimap(Canvas& c, const HudState& s, float cx, float cy, float r, float ratio) {
    const CityLabel* nearby = nullptr;
    double best = 42 * 42;
    for (const auto& l : city_labels(*s.ride.world)) {
        if (l.kind == CityLabel::Road) {
            const double x = s.ride.position.x - l.x, z = s.ride.position.z - l.z, dist = x * x + z * z;
            if (dist < best) {
                best = dist;
                nearby = &l;
            }
            continue;
        }
        if (l.kind > CityLabel::Venue) continue;
        const float x = cx + float(l.x - s.ride.position.x) * ratio;
        const float y = cy + float(l.z - s.ride.position.z) * ratio;
        if (std::abs(x - cx) > r - 6 || std::abs(y - cy) > r - 6) continue;
        const bool station = l.kind == CityLabel::Station;
        c.box(x - 5, y - 5, 10, 10, ink, station ? 1.f : 5.f);
        c.box(x - 4, y - 4, 8, 8, station ? Color{.34f, 1, .75f, 1} : Color{.84f, .7f, 1, 1}, station ? 1.f : 4.f);
        c.rect(x - 2, y - 2, 4, 4, ink);
    }
    if (nearby) {
        const float w = std::min(c.measure(nearby->name, 12, Face::Bold) + 8, 2 * r - 32);
        c.box(cx - w / 2 + 9, cy - r + 3, w, 19, ink, 4);
        c.text(cx + 9, cy - r + 17, 12, nearby->name, dim, Face::Bold, .5f, w - 6);
    }
}

void draw_city_map(Canvas& c, const HudState& s) {
    using M = CityMap;
    using P = M::Point;
    const auto& map = *s.events.city_map;
    map.captions.clear();
    const auto v = map.canvas_view(c.w, c.h);
    const bool compact = c.w < 850;
    const float edge = compact ? 14.f : 24.f;
    constexpr Color bar{.026f, .048f, .09f, 1}, road{.23f, .35f, .48f, 1}, grid{.52f, .74f, 1, .08f};
    constexpr Color mint{.34f, 1, .75f, 1}, gold{1, .83f, .4f, 1}, lilac{.84f, .7f, 1, 1};
    constexpr Color colors[]{mint, lilac, gold, white, dim, {1.f,.61f,.45f,1.f}};
    constexpr const char* kinds[]{"车站", "活动地点", "闪送地标", "地名", "道路", "沿途风景"};
    static_assert(std::size(colors)==CityLabel::KindCount && std::size(kinds)==CityLabel::KindCount);
    constexpr auto command = Action::CityMapCommand;
    c.rect(0, 0, c.w, c.h, {.043f, .082f, .139f, 1});
    const float unit = std::pow(10.f, std::floor(std::log10(100 / v.scale)));
    const float step = unit * (unit * v.scale < 20 ? 5 : unit * v.scale < 50 ? 2 : 1);
    const float spacing = step * v.scale;
    const auto origin = v.pixel({0, 0});
    for (float x = std::fmod(origin.x, spacing); x < c.w; x += spacing) c.rect(x, v.top, 1, v.bottom - v.top, grid);
    for (float y = v.top + std::fmod(origin.y - v.top, spacing); y < v.bottom; y += spacing) c.rect(0, y, c.w, 1, grid);

    auto segment = [&](P a, P b, float width, Color color) {
        if (std::max(a.x, b.x) < 0 || std::min(a.x, b.x) > c.w ||
            std::max(a.y, b.y) < v.top || std::min(a.y, b.y) > v.bottom)
            return;
        c.line(a.x, a.y, b.x, b.y, width, color);
    };
    auto at = [&](double x, double z) { return v.pixel({float(x), float(z)}); };
    float thickness = std::clamp(1.7f + v.scale * 1.8f, 2.f, 8.f);
    for (const auto& r : map.roads) segment(at(r.x, r.z), at(r.end_x, r.end_z), thickness, road);
    if (s.events.survey && s.events.exploration) {
        draw_exploration(c,s);
        draw_ride_links(c,s);
        return;
    }
    if (s.events.guide_path && !(s.events.can_navigate && map.pin)) {
        const auto& line = *s.events.guide_path;
        for (std::size_t i = 1; i < line.size(); ++i)
            segment(at(line[i - 1].x, line[i - 1].z), at(line[i].x, line[i].z), 4, ice);
    }
    for (auto peer : s.events.peer_points) {
        auto p = at(peer.x, peer.z);
        if (v.contains(p, 6)) c.box(p.x - 6, p.y - 6, 12, 12, warning, 6);
    }

    struct Space { float x, y, width, height; };
    std::vector<Space> occupied{{c.w - edge - 23, v.top + 64, 29, 54}, {edge + spacing / 2 + 28, v.bottom - 24, spacing / 2 + 32, 24},
                                {c.w - edge - 24, v.bottom - 22, 31, 18}};
    const auto rider = v.pixel(map.rider);
    occupied.push_back({rider.x, rider.y, 16, 16});
    auto marker = s.events.marker ? s.events.marker : s.events.can_navigate ? map.destination : std::nullopt;
    if (s.events.can_navigate && map.pin) marker = Vec3{map.pin->x, 0, map.pin->y};
    if (marker) {
        auto p = at(marker->x, marker->z);
        c.box(p.x - 13, p.y - 13, 26, 26, ink, 13);
        c.box(p.x - 10, p.y - 10, 20, 20, warning, 10);
        c.box(p.x - 5, p.y - 5, 10, 10, white, 5);
        occupied.push_back({p.x, p.y, 15, 15});
    }
    auto pin = [&](P p, CityLabel::Kind kind, bool chosen) {
        const float r = chosen ? 10.f : 6.f;
        Color col = chosen ? ice : colors[kind];
        const auto size = kind == CityLabel::Station ? 2.f : r;
        c.box(p.x - r, p.y - r, r * 2, r * 2, col, size);
        c.box(p.x - r + 2, p.y - r + 2, r * 2 - 4, r * 2 - 4, ink, std::max(1.f, size - 2));
        c.rect(p.x - 2, p.y - 2, 4, 4, col);
        occupied.push_back({p.x, p.y, r + 3, r + 3});
    };
    std::vector<int> visible;
    for (int i = 0; i < int(map.labels.size()); ++i) {
        const auto& l = map.labels[i];
        const auto p = v.pixel(M::at(l));
        if (!v.contains(p, 5) || (!map.visible(l) && i != map.selected)) continue;
        if (i != map.selected) visible.push_back(i);
    }
    // Several venue doors coincide with delivery landmarks. Reserve and paint
    // the pins back to front so entrances and shuttle stops stay visible.
    for (auto it = visible.rbegin(); it != visible.rend(); ++it) {
        const auto& l = map.labels[*it];
        if (l.has_pin()) pin(v.pixel(M::at(l)), l.kind, false);
    }
    if (map.selected >= 0) {
        const auto& l = map.labels[map.selected];
        const auto anchor=v.pixel(M::at(l));
        const auto goal=l.has_stop()?at(l.stop_x,l.stop_z):anchor;
        if (l.has_stop() && std::hypot(goal.x-anchor.x,goal.y-anchor.y)>16) {
            segment(anchor,goal,4,ink);
            segment(anchor,goal,1.5f,ice);
            c.box(anchor.x-3,anchor.y-3,6,6,ice,3);
        }
        pin(goal, l.kind, true);
        visible.insert(visible.begin(), map.selected);
    }
    std::vector<std::string_view> drawn;
    for (int i : visible) {
        const auto& l = map.labels[i];
        if (std::find(drawn.begin(), drawn.end(), l.name) != drawn.end()) continue;
        const auto p = v.pixel(M::at(l));
        const bool chosen = i == map.selected;
        const bool small = l.kind == CityLabel::Road;
        float font = chosen ? 17.f : small ? 13.f : 14.f;
        auto face = small ? Face::Body : Face::Bold;
        float width = std::min(c.measure(l.name, font, face), c.w * .54f);
        float half = width / 2 + 6;
        auto caption=[&](float x,float y) {
            if (x<half || x>c.w-half || y<v.top+12 || y>v.bottom-12) return false;
            if (std::any_of(occupied.begin(), occupied.end(), [&](auto a) {
                    return std::abs(a.x - x) < half + a.width && std::abs(a.y - y) < 11 + a.height;
                }))
                return false;
            c.box(x - half + 2, y - 10, half * 2 - 4, 20, panel, 4);
            c.text(x, y + font * .34f, font, l.name, chosen ? ice : colors[l.kind], face, .5f, width);
            map.captions.push_back({i, x, y, half - 2});
            occupied.push_back({x, y, half, 11});
            drawn.push_back(l.name);
            return true;
        };
        const float x=std::clamp(p.x,half,c.w-half);
        const bool pinned=l.has_pin() || chosen;
        if (caption(x,p.y+(pinned?-23.f:0.f)) || caption(x,p.y+23) ||
            caption(x,p.y-27) || caption(x,p.y+28)) continue;
        // In a dense row of entrances the rider and the next pin can
        // occupy both vertical slots, even at maximum zoom.
        if (pinned && (map.filter || chosen) && !caption(p.x+half+16,p.y)) {
            caption(p.x-half-16,p.y);
        }
    }
    if (v.contains(rider)) {
        float fx = float(std::cos(s.ride.heading)), fy = float(std::sin(s.ride.heading));
        auto arrow = [&](float r, Color col) { return c.point(rider.x + fx * r, rider.y + fy * r, col); };
        c.box(rider.x - 12, rider.y - 12, 24, 24, blue, 12);
        c.quad(arrow(16, white), c.point(rider.x - fx * 8 - fy * 8, rider.y - fy * 8 + fx * 8, white), arrow(-4, white),
               c.point(rider.x - fx * 8 + fy * 8, rider.y - fy * 8 - fx * 8, white));
    }

    c.rect(0, 0, c.w, v.top, bar);
    c.rect(0, v.bottom, c.w, c.h - v.bottom, bar);
    const float head=compact?25.f:38.f, y = compact ? 51.f : 16.f;
    const float back=compact?64:92, right=c.w-edge;
    const float start=compact?edge:right-back-383;
    const float end=compact?right-back-8:start-10;
    const float change=!s.ride.can_travel?0.f:s.input.touch_ui?110.f:142.f;
    const float font=compact?18.f:21.f;
    const float title=std::min(c.measure(s.ride.map_label,font,Face::Bold),end-edge-change-12);
    c.text(edge,head+font*.36f,font,s.ride.map_label,white,Face::Bold,0,title);
    if(change>0) {
        const float bx=edge+title+12;
        c.box(bx,head-21,change,42,garage_selected);
        for(float d : {-1.f,1.f}) {
            const float py=head-4*d;
            c.stroke(bx+11,py,bx+27,py,2,ice);
            c.stroke(bx+19+8*d,py,bx+19+4*d,py-4*d,2,ice);
        }
        c.text(bx+37,head+5.5f,15,"切换地图",ice,Face::Bold);
        if(s.input.controller) {
            const float a=bx+change-24;
            for(float d : {0.f,5.f}) {
                c.rect(a-8+d,head-7+d,12,9,white);
                c.rect(a-6+d,head-5+d,8,5,garage_selected);
            }
        } else if(!s.input.touch_ui) keycap(c,bx+change-9,head,"T");
        c.hit(Action::Maps,0,bx,head-21,change,42);
    }
    const float unit_w=compact ? std::min(1.f,(right-start)/372.f) : 1.f;
    city_button(c,start,y,114*unit_w,map.filter ? kinds[map.filter-1] : "全部地点",Action::CityFilters,0);
    c.stroke(start+94*unit_w,y+20,start+98*unit_w,y+24,1.8f,ice);
    c.stroke(start+98*unit_w,y+24,start+102*unit_w,y+20,1.8f,ice);
    city_button(c,start+122*unit_w,y,68*unit_w,"定位",command,M::Locate);
    city_button(c,start+198*unit_w,y,68*unit_w,"全图",command,M::Overview);
    if(s.events.can_navigate)
        city_button(c,start+274*unit_w,y,98*unit_w,"探索图层",Action::Explore,0);
    city_button(c,right-back,head-22,back,"返回",Action::Back,0);
    if (s.ride.can_travel && !s.env.weather_locked) {
        c.box(edge,v.bottom-96,120,44,ink);
        c.text(edge+60,v.bottom-68,15,"返回出生点",warning,Face::Bold,.5f);
        c.hit(Action::Spawn,0,edge,v.bottom-96,120,44);
    }
    city_button(c, c.w - edge - 46, v.top + 16, 46, "+", command, M::ZoomIn);
    city_button(c, c.w - edge - 46, v.top + 68, 46, "−", command, M::ZoomOut);
    c.box(edge - 5, v.bottom - 39, spacing + 77, 31, ink);
    c.rect(edge, v.bottom - 23, spacing, 2, white);
    for (float x : {edge, edge + spacing}) c.rect(x, v.bottom - 28, 2, 7, white);
    c.text(edge + spacing + 9, v.bottom - 18, 13, fmt("%.0f 米", step), white, Face::Bold);
    c.box(c.w - edge - 51, v.bottom - 39, 56, 31, ink);
    c.text(c.w - edge, v.bottom - 18, 14, fmt("%.1fx", map.zoom), white, Face::Bold, 1);
    const bool unavailable = map.selected>=0 && map.unavailable_building==map.selected;
    const bool nav = s.events.can_navigate && !unavailable && (map.can_route() || map.cancel_selected());
    const bool orders=s.events.links && s.events.links->orders() && s.events.active && s.events.active->target();
    const bool linked = orders || (s.events.links && s.events.can_navigate);
    const bool nearby = linked && s.events.links->near_rider;
    const float room = c.w - edge * 2 - (compact ? 0 : linked && nav ? 382 : linked || nav ? 249 : 125);
    if (map.selected >= 0) {
        const auto& l = map.labels[map.selected];
        c.text(edge, v.bottom + 35, 21, l.name, white, Face::Bold, 0, room);
        const auto target=l.target();
        const auto type=l.access==CityLabel::Outside?"室外停靠点":
                        l.access==CityLabel::Roadside?"附近路边":
                        l.access==CityLabel::Service?"可互动的停靠点":
                        l.category.empty()?std::string_view(kinds[l.kind]):l.category;
        auto msg = unavailable ? string("未确认楼旁停车点，请点地图空白处") : l.access==CityLabel::NoStop ? string("暂无停靠点，可在路上手动选点") :
                   string(type)+fmt("    直线 %.0f 米", std::hypot(s.ride.position.x-target.x,s.ride.position.z-target.z));
        c.text(edge, v.bottom + 61, 15, msg, colors[l.kind], Face::Bold, 0, room);
        c.hit(command, M::Focus, edge, v.bottom + 4, room, compact ? 64.f : 78.f);
    } else if (s.events.can_navigate && (map.pin || map.destination)) {
        auto point = map.pin ? *map.pin : P{float(map.destination->x), float(map.destination->z)};
        c.text(edge, v.bottom + 35, 21, map.pin ? "地图标记" : map.destination_name, white, Face::Bold, 0, room);
        auto msg = fmt("距你 %.0f 米    坐标 %.0f，%.0f",
                       std::hypot(s.ride.position.x - point.x, s.ride.position.z - point.y), point.x, point.y);
        c.text(edge, v.bottom + 61, 15, msg, ice, Face::Bold, 0, room);
    } else if(orders) {
        const auto& activity=*s.events.active;
        const auto& g=activity.guide();
        const string prefix=activity.priority()?"优先送达  ":"自动指引  ";
        c.text(edge,v.bottom+35,19,prefix+string(activity.target()->name),white,Face::Bold,0,room);
        c.text(edge,v.bottom+61,14,fmt(g.line.empty()?"直线 %.0f 米    剩余 %.1f 秒":"沿路约 %.0f 米    剩余 %.1f 秒",
               g.distance,activity.remaining_sec()),ice,Face::Body,0,room);
    } else if(nearby) {
        const bool here=s.events.links->at_stop;
        c.text(edge,v.bottom+35,20,(here?"已停靠  ":"附近  ")+s.events.links->title,white,Face::Bold,0,room);
        c.text(edge,v.bottom+61,14,here?"查看附近路段和下一处停靠点":s.input.controller?"A 定位地点    X 选地点    Start 导航":
               s.input.touch_ui?"轻点导航，长按地点查看玩法":"单击导航，长按地点查看玩法    X 探索",dim,Face::Body,0,room);
    } else {
        c.text(edge, v.bottom + 34, 17, s.events.can_navigate && !s.input.controller ? "轻点导航，长按查看详情" : "选择地点查看距离", white,
               Face::Bold, 0, room);
        c.text(edge, v.bottom + 59, 14,
               s.input.touch_ui ? "拖动平移，双指或双击缩放"
               : s.input.controller ? (s.events.can_navigate ? "肩键缩放    Y 切换类别    X 选地点    Start 导航"
                                                              : "肩键缩放    Y 切换类别    X 选地点    A 定位地点")
               : !s.events.can_navigate ? "滚轮缩放    R 定位    Tab 筛选    翻页键选地点"
               : compact        ? "滚轮缩放    R 定位    Tab 筛选    X 探索"
                                : "滚轮缩放    方向键平移    R 定位    Tab 筛选    翻页键选地点    X 探索",
               dim, Face::Body, 0, room);
    }
    const float controls = v.bottom + (compact ? 73 : 22);
    if(linked) {
        const float bw=compact && nav?std::min(125.f,c.w-2*edge-248):125;
        const float left=compact?(nav?edge+125:edge):c.w-edge-(nav?372:247);
        city_button(c,left,controls,bw,orders?"闪送订单":s.events.links->at_stop?"下一站":bw<88?"玩法":nearby?"附近玩法":"地点玩法",
                    Action::ShowRideLinks,0,false,bw<110 || s.input.touch_ui?"":s.input.controller?"A":"J");
    }
    if (nav) {
        const bool cancel = map.cancel_selected();
        city_button(c, compact ? edge : c.w - edge - 239, controls, 117, cancel ? "取消导航" : "导航到此",
                    command, M::Navigate, !cancel, s.input.touch_ui ? "" : s.input.controller ? "Start" : "N");
    }
    city_button(c, c.w - edge - 114, controls, 53, "上个", command, M::Previous);
    city_button(c, c.w - edge - 53, controls, 53, "下个", command, M::Next);
    draw_ride_links(c,s);
    if(map.popup!=M::Popup::None) {
        if(c.buttons) c.buttons->clear();
        c.rect(0,0,c.w,c.h,{0,0,0,.56f});
        c.hit(Action::Back,0,0,0,c.w,c.h);
        const bool filter=map.popup==M::Popup::Categories;
        int count=0;
        for(int i=0;i<=CityLabel::KindCount;++i) if(map.has_filter(i)) ++count;
        const float pitch=std::min(54.f,(c.h-94.f)/count);
        const float pw=std::min(414.f,c.w-32), ph=filter?82.f+count*pitch:202.f;
        const float px=(c.w-pw)*.5f,py=(c.h-ph)*.5f;
        c.box(px,py,pw,ph,ink,14);
        c.hit(Action::None,0,px,py,pw,ph);
        c.text(px+22,py+40,21,filter?"选择地点分类":"返回出生点？",white,Face::Bold);
        if(filter) {
            city_button(c,px+pw-90,py+10,74,"取消",Action::Back,0);
            int k=0;
            for(int i=0;i<=CityLabel::KindCount;++i) if(map.has_filter(i)) {
                const float line=py+63+pitch*k++, height=pitch-std::min(6.f,pitch*.1f);
                const float middle=line+height*.5f;
                bool active=i==map.popup_cursor;
                c.box(px+16,line,pw-32,height,active?garage_selected:garage_slate);
                c.disc(px+35,middle,4,i?colors[i-1]:white);
                c.text(px+52,middle+6,17,i?kinds[i-1]:"全部地点",active?ice:white,Face::Bold);
                if(i==map.filter) c.text(px+pw-31,middle+6,15,"当前",ice,Face::Bold,1);
                c.hit(Action::CityFilterPick,i,px+16,line,pw-32,height);
            }
        } else {
            c.text(px+22,py+80,16,"当前骑行会停下，回到本图出生点。",white,Face::Body,0,pw-44);
            c.text(px+22,py+107,15,"近期倒回和练习选段历史将清空。",warning,Face::Body,0,pw-44);
            const float bw=(pw-48)/2;
            race_button(c,Action::Back,0,px+18,py+132,bw,51,"留在这里",!map.popup_cursor);
            race_button(c,Action::Spawn,1,px+30+bw,py+132,bw,51,"确认复位",map.popup_cursor);
        }
    }
}

void draw_bus_prompt(Canvas& c, const HudState& s) {
    const auto& b = *s.events.bus;
    const auto& stop = b.stops()[b.nearby(s.ride.position)];
    const string text = stop.name + "    " + b.primary();
    const TouchDashboard f(c, s);
    const float width = std::min(s.input.touch_ui ? f.notice_w : c.w - 30, c.measure(text, 17, Face::Bold) + (s.input.touch_ui ? 38 : 66));
    const float y = s.input.touch_ui ? f.notice_y
                                     : s.events.navigation ? (c.w < 650 ? 368.f : 190.f) : c.w < 650 ? 280.f : c.h - 118;
    city_button(c, (c.w - width) / 2, y, width, text, Action::BusCommand, BusRide::Action, true,
                s.input.touch_ui ? "" : s.input.controller ? "A" : "E");
}

void draw_bus_ride(Canvas& c, const HudState& s) {
    const auto& b = *s.events.bus;
    const float w = std::min(480.f, c.w - 28), x = (c.w - w) / 2;
    if (b.choosing()) {
        const float pitch = 57, height = 158 + float(b.stops().size() - 1) * pitch, y = (c.h - height) / 2;
        c.rect(0, 0, c.w, c.h, {0, 0, 0, .54f});
        c.box(x, y, w, height, ink, 14);
        c.text(x + 22, y + 39, 23, b.service(), white, Face::Bold);
        c.text(x + w - 22, y + 38, 16, b.stops()[b.origin()].name, ice, Face::Bold, 1, w - 166);
        c.text(x + 22, y + 70, 15, "选择目的站", dim, Face::Body);
        int row = 0;
        for (int i = 0; i < int(b.stops().size()); ++i) {
            if (i == b.origin()) continue;
            const float top = y + 84 + pitch * row++;
            bool active = b.cursor() == i;
            c.box(x+12,top,w-24,50,active?garage_selected:garage_slate);
            if(active) c.box(x+12,top+8,3,34,accent,1.5f);
            c.text(x + 26, top + 32, 18, b.stops()[i].name, white, Face::Bold, 0, w - 205);
            c.text(x + w - 25, top + 31, 15, b.detail(i), active ? white : dim, Face::Body, 1, 147);
            c.hit(Action::BusCommand, BusRide::Select + i, x + 12, top, w - 24, 50);
        }
        city_button(c, x + 12, y + height - 59, w - 24, "继续骑行", Action::BusCommand, BusRide::Cancel,
                    false, s.input.touch_ui ? "" : s.input.controller ? "B" : "Esc");
        return;
    }
    const float y = 22;
    c.box(x, y, w, 142, ink, 14);
    c.text(x + 20, y + 35, 21, string(b.service()) + "  前往" + b.stops()[b.destination()].name, white, Face::Bold, 0, w - 40);
    c.text(x + 20, y + 66, 16, b.hint(), ice, Face::Bold, 0, w - 40);
    city_button(c, x + 14, y + 84, 94, "暂停", Action::Menu, 0);
    if (b.waiting()) city_button(c, x + 116, y + 84, 88, "取消", Action::BusCommand, BusRide::Cancel);
    if (!b.primary().empty())
        city_button(c, x + w - 142, y + 84, 128, b.primary(), Action::BusCommand, BusRide::Action, true,
                    s.input.touch_ui ? "" : s.input.controller ? "A" : "E");
}

void draw_activity_panel(Canvas& c, const HudState& s) {
    const float w=std::min(c.w-24,628.f), x=(c.w-w)*.5f;
    const float y=(c.h-508)*.5f, l = x + 20, r = x + w - 20, inner = w - 40;
    c.rect(0, 0, c.w, c.h, {0, .02f, .04f, .46f});
    c.box(x, y, w, 508, ink, 14);
    c.chevron(l + 6, y + 38, -1, ice);
    c.text(l + 26, y + 46, 23, "骑行活动", white, Face::Bold);
    c.hit(Action::Back, 0, x, y, 172, 62);
    c.text(r, y + 44, 15, s.ride.map_label, dim, Face::Body, 1, inner - 156);
    if (!s.ride.save_notice.empty())
        c.text(r, y + 66, 16, s.ride.save_notice, warning, Face::Bold, 1, inner);
    const char* names[]{"车队赛", "影子追捕", "闪送", "保速挑战"};
    const float span = (inner + 8) / 4;
    for (int i = 0; i < 4; ++i)
        race_button(c, Action::EventTab, i, l + i * span, y + 75, span - 8, 48, names[i], s.events.tab == i);
    const int tab = s.events.tab;
    const auto& p = *s.events.progress;
    if (tab==3) c.text(l,y+160,15,"选择保速路线",ice,Face::Bold,0,inner);
    else {
        c.text(l, y + 160, 15, tab == 2 ? "送达地点" : "比赛路线", dim);
        c.text(r, y + 160, 15,
               tab == 0 ? fmt("同档胜场 %d", s.events.team_wins)
                        : tab == 1 ? fmt("已追上 %d 次", p.wins) : fmt("已送达 %d 单", p.total_deliveries),
               ice, Face::Bold, 1);
    }
    c.box(l,y+174,inner,77,garage_selected,10);
    for (int i : {-1, 1}) {
        c.chevron(i < 0 ? l + 21 : r - 21, y + 212, float(i), ice);
        c.hit(Action::EventChoice, i, i<0?l:l+inner/2, y+174, inner/2,77);
    }
    c.text(c.w / 2, y + 207, 21, route_title(s.events.title), white, Face::Bold, .5f, inner - 98);
    c.text(c.w / 2, y + 232, 14, s.events.note, dim, Face::Body, .5f, inner - 98);
    constexpr const char* levels[]{"标准", "强劲", "精英", "个人最佳"};
    if (tab==3) {
        c.box(l,y+264,inner,55,garage_selected);
        c.text(l+14,y+298,17,"首门至终点",white,Face::Bold);
        c.text(r-14,y+299,21,fmt("至少 %d km/h",speed_target(s.ride.vehicle)),ice,Face::Bold,1,inner-142);
        const bool unranked=summarize_build(s.ride.vehicle,s.garage.parts,s.garage.budget_class,s.garage.tuning).illegal;
        c.text(l,y+346,15,unranked?"娱乐改装不计入保速成就和排行榜。":"自行车 10 km/h，摩托车 20 km/h，多圈全程保持。",
               unranked?warning:dim,Face::Body,0,inner);
        c.text(l,y+374,15,s.events.unavailable.empty()?"前进速度低于目标或复位会中断保速，计时继续。":s.events.unavailable,
               s.events.unavailable.empty()?white:warning,Face::Body,0,inner);
        race_button(c,Action::EventStart,0,l,y+396,inner,56,"开始保速挑战",s.events.unavailable.empty());
        c.text(c.w/2,y+485,14,s.input.touch_ui?"轻触两侧箭头切换路线":s.input.controller?"左右换活动    上下换路线    A 开始":"左右换活动    上下换路线    Enter 开始",
               dim,Face::Body,.5f,inner);
        return;
    }
    if (!tab) {
        race_button(c, Action::EventOption, 0, l, y + 268, inner * .5f - 4, 48, fmt("%d 名对手", s.events.team_size));
        race_button(c, Action::EventOption, 1, l + inner * .5f + 4, y + 268, inner * .5f - 4, 48,
                    levels[s.events.difficulty], false, ice);
    } else if (tab == 1) {
        race_button(c, Action::EventOption, 1, l, y + 268, inner, 48, s.events.strong ? "强力追捕" : "标准追捕", false, ice);
    } else {
        c.text(l, y + 298, 16, fmt("最长连续送达 %d 单", p.best_streak), white, Face::Bold);
    }
    const bool personal=!tab && s.events.difficulty==3 && s.events.unavailable.empty();
    if (personal) {
        const auto basis=s.events.pace_personal?"按个人最佳配速  ":
                         s.events.pace_has_record?"个人最佳未超过精英，沿用精英配速  ":"暂无个人最佳，按精英配速  ";
        const auto info=s.events.pace_ms>0?basis+format_race_time(s.events.pace_ms):string("配速基准暂不可用");
        c.text(l,y+341,16,info,ice,Face::Bold,0,inner);
    }
    c.text(l, y + (personal?362:348), personal?15:16,
           tab == 0 ? "紧跟前车积累尾流，蓄满后向侧面切出。"
                    : tab == 1 ? "目标先出发三秒，贴近并跟住它。" : "沿导航送到地标，连续接单时碰撞会扣时。",
           white, Face::Body, 0, inner);
    c.text(l, y + (personal?383:375), 15,
           !s.events.unavailable.empty()?s.events.unavailable:tab == 0 ? "车队赛只记胜场，个人计时成绩不变。"
                    : tab == 1 ? "目标离开视线后，地图会短暂保留线索。" : "默认按直线距离指引，可在大地图选择优先订单。",
           s.events.unavailable.empty()?dim:warning, Face::Body, 0, inner);
    if (tab == 2 && !s.events.unavailable.empty()) {
        c.box(l, y + 396, inner, 56, {.12f, .165f, .196f, 1}, 9);
        c.text(c.w / 2, y + 430, 16, "暂无可接订单", dim, Face::Bold, .5f, inner);
    } else {
        race_button(c, Action::EventStart, 0, l, y + 396, inner, 56,
                    tab == 0 ? "参加车队赛" : tab == 1 ? "开始追捕" :
                    s.events.choose_next_stop ? "选择下一站" : "原地接单", s.events.unavailable.empty());
    }
    c.text(c.w / 2, y + 485, 14,
           s.input.touch_ui ? (tab==2 ? "轻触两侧箭头切换送达地点" : "轻触选项切换设置")
           : tab==2 && !s.events.unavailable.empty() ? "左右换活动    上下换地点"
           : tab==2 && s.events.choose_next_stop ? (s.input.controller ? "上下换地点    A 选择下一站" : "上下换地点    Enter 选择下一站")
           : tab==2 ? (s.input.controller ? "左右换活动    上下换地点    A 接单" : "左右换活动    上下换地点    Enter 接单")
           : s.input.controller ? "左右换活动    上下换路线    肩键调整    A 开始"
           : "左右换活动    上下换路线    Q 和 E 调整    Enter 开始",
           dim, Face::Body, .5f, inner);
}

void draw_event_status(Canvas& c, const HudState& s) {
    const auto* activity = s.events.active;
    const TouchDashboard f(c, s);
    const bool compact = s.input.touch_ui;
    string title, detail;
    double angle = 0;
    bool arrow = false;
    if (activity && activity->chase()) {
        const auto& e = *activity;
        title = e.strong() ? "强力追捕" : "影子追捕";
        if (e.countdown()) detail = fmt("等目标先走，%d 秒后出发", int(std::ceil(e.countdown_ms() * .001)));
        else if (e.visible_runner())
            detail = e.lock_ms() > 0 ? fmt("锁定 %d%%", int(e.lock_ms() / 6.5)) : fmt("目标在视线内    %.1f 米", e.distance());
        else if (const auto ping = e.ping())
            detail = ping->landmark.empty() ? "留意地图上的最后位置" : "上次出现于" + string(ping->landmark);
        else
            detail = "寻找逃跑影子";
    } else {
        const auto& g = s.events.navigation ? *s.events.navigation : activity->guide();
        title = s.events.navigation ? s.events.destination_name : activity->target() ? string(activity->target()->name) : "闪送";
        if (activity && activity->priority()) title="优先  "+title;
        angle = g.heading - s.ride.heading;
        arrow = true;
        detail = fmt(g.line.empty()?"直线 %.0f 米":"沿路约 %.0f 米", g.distance);
        if (!s.events.guide_hint.empty()) detail = s.events.guide_hint;
        else if (g.turn_now) detail += g.turn > 0 ? "    现在右转" : "    现在左转";
        else if (g.turn_distance > 0)
            detail += fmt("    %.0f 米后", std::ceil(g.turn_distance / 5) * 5) + string(g.turn > 0 ? "右转" : "左转");
    }
    if (activity && activity->must_leave_stop()) {
        detail = "请先离开本站，再返回送达";
        arrow = false;
    }
    const auto status = !s.events.guide_status.empty() ? string(s.events.guide_status) :
                        s.events.navigation ? (s.events.navigation->line.empty() ? "直线指引" : "导航中") :
                        activity->chase() ? format_race_time(activity->elapsed_ms()) : fmt("剩余 %.1f 秒", activity->remaining_sec());
    const Color tone = activity && !activity->chase() && activity->remaining_sec() < 10 ? warning : ice;
    // Leave a view of both kerbs in a portrait window. Use the full card
    // for long names and directions, without shrinking the type or arrow.
    constexpr float small=284, title_space=164, arrow_space=68;
    const bool narrow=!compact && c.w<650 && s.events.navigation &&
        c.measure(title,20,Face::Bold)<=small-title_space && c.measure(detail,16,Face::Body)<=small-arrow_space;
    const float w = compact ? f.timer_w : std::min(narrow?small:372.f, c.w - 32);
    const float x = compact ? f.timer_x : (c.w - w) * .5f;
    const float y = compact ? f.timer_y : c.w < 650 ? 262.f : c.w < 1050 ? 84.f : 25.f;
    c.box(x, y, w, compact ? f.row : 94.f, compact ? Color{.021f, .05f, .076f, .82f} : panel, 10);
    if (!compact) c.rect(x + 16, y, 48, 3, ice);
    if (compact) {
        const float u = f.u, left = x + (arrow ? 42 : 11) * u;
        const float end = x + w - 11 * u;
        c.text(left, y + 17 * u, 14 * u, title, white, Face::Bold, 0, end - left - c.measure(status, 13 * u, Face::Bold) - 7 * u);
        c.text(end, y + 17 * u, 13 * u, status, tone, Face::Bold, 1);
        c.text(left, y + 36 * u, 15 * u, detail, dim, Face::Bold, 0, end - left);
    } else {
        c.text(x + 16, y + 32, 20, title, white, Face::Bold, 0, w - title_space);
        c.text(x + w - 16, y + 32, 18, status, tone, Face::Bold, 1);
        c.text(x + 16, y + 71, 16, detail, dim, Face::Body, 0, w - arrow_space);
    }
    if (arrow) {
        const float a = float(angle), dx = std::sin(a), dy = -std::cos(a);
        const float u = compact ? f.u : 1.f, X = compact ? x + 21 * u : x + w - 33, Y = compact ? y + 22 * u : y + 65;
        c.stroke(X - dx * 11 * u, Y - dy * 11 * u, X + dx * 12 * u, Y + dy * 12 * u, 3 * u, ice);
        for (float k : {-1.f, 1.f})
            c.stroke(X - dy * k * 9 * u, Y + dx * k * 9 * u, X + dx * 12 * u, Y + dy * 12 * u, 3 * u, ice);
    }
}

void draw_event_result(Canvas& c, const HudState& s) {
    const auto& e = *s.events.active;
    const auto* review=e.chase_review();
    const float extra=review?100.f:0.f;
    const float w=std::min(c.w-32,424.f),x=(c.w-w)/2,y=(c.h-290-extra)/2;
    const bool won = e.phase() == ActivityPhase::Caught || e.phase() == ActivityPhase::Delivered;
    c.rect(0, 0, c.w, c.h, {0, 0, .02f, .4f});
    c.box(x, y, w, 290+extra, ink, 12);
    c.rect(x + 20, y, 70, 4, won ? ice : warning);
    c.text(x + 22, y + 48, 24, e.chase() ? (won ? "追捕成功" : "目标逃脱") : (won ? "已送达" : "配送时间到"),
           won ? ice : warning, Face::Bold);
    if(s.race.discoveries>0)
        c.text(x+w-22,y+46,15,fmt("新发现 %d 段",s.race.discoveries),ice,Face::Bold,1,w-186);
    c.text(x + 20, y + 111, 37, e.chase() ? format_race_time(e.elapsed_ms()) : fmt("本次送达 %d 单", e.deliveries()),
           white, Face::Bold);
    const auto& p = *s.events.progress;
    c.text(x + 22, y + 152, 16,
           e.unranked() ? "娱乐改装不计榜"
                        : e.chase() ? (e.new_best() ? "刷新追捕纪录" : fmt("参加 %d 次，成功 %d 次", p.attempts, p.wins))
                                    : fmt("累计送达 %d 单，最长连续 %d 单", p.total_deliveries, p.best_streak),
           dim, Face::Body, 0, w - 42);
    if (review) {
        auto moment=[&](int index,string label,std::optional<double> ms) {
            const float top=y+168+50*index;
            const bool play=ms && s.events.pursuit_replay;
            c.box(x+20,top,w-40,46,play?garage_selected:garage_slate,6);
            c.text(x+32,top+29,15,label,ms?white:dim,Face::Body,0,w-(ms?181:64));
            if (ms) c.text(x+w-46,top+29,15,format_race_time(*ms),ice,Face::Bold,1,96);
            if (play) {
                c.chevron(x+w-32,top+23,1,ice);
                c.hit(Action::ChaseMoment,index,x+20,top,w-40,46);
            }
        };
        string seen=review->sight_ms?"最后目击":"没有目击目标";
        if (!review->landmark.empty()) seen+="  "+string(review->landmark)+"附近";
        moment(0,seen,review->sight_ms);
        if (auto lost=review->last_break) {
            using Why=ChaseReview::Reason;
            const auto reason=lost->reason==Why::Rejoin?"复位":lost->reason==Why::Height?"高度差":
                              lost->reason==Why::Obstructed?"遮挡":"距离拉开";
            moment(1,fmt("锁定 %.3f 秒后因%s中断",lost->held_ms*.001,reason),lost->at_ms);
        } else {
            const auto status=won?(e.distance()<=.85?"贴近目标，直接抓获":"连续锁定成功"):
                              e.lock_ms()>0?"已锁定，持续时间不足":"未锁定，需贴近并连续跟住 0.65 秒";
            moment(1,status,{});
        }
    }
    const float span = (w - 32) / 3;
    race_button(c, Action::Leave, 0, x + 20, y + extra + 189, span - 8, 54, "自由骑行");
    race_button(c, Action::Playback, 0, x + 20 + span, y + extra + 189, span - 8, 54, "查看回放");
    race_button(c, Action::Retry, 0, x + 20 + 2 * span, y + extra + 189, span - 8, 54,
                e.phase()==ActivityPhase::Delivered ? "选择下一站" : "再来一次", true);
    if (!s.ride.save_notice.empty())
        c.text(c.w / 2, y + extra + 275, 16, s.ride.save_notice, warning, Face::Bold, .5f, w - 40);
}

} // namespace forzero::hud
