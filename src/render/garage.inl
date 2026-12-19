// Included in hud_overlay.cpp after Canvas.
namespace garage_ui {
using G = GarageState;
constexpr Color slate{.075f, .121f, .188f, 1};
constexpr Color selected{.09f, .206f, .415f, 1};

using part_labels::slot_name;
using part_labels::part_name;

void button(Canvas &c, int code, float x, float y, float w, float h, const string &title, Color bg = slate,
            Action action = Action::GarageCommand) {
    c.box(x, y, w, h, bg);
    c.text(x + w / 2, y + h / 2 + 5, 16, title, white, Face::Bold, .5f, w - 12);
    if (action != Action::None)
        c.hit(action, code, x, y, w, h);
}

void diagram(Canvas &c, const HudState &s, const G &g, const BikeParts &preview, Color paint, float x, float y,
             float w, float h, int slot) {
    const bool bike = s.vehicle == VehicleId::Bike;
    const float k = std::min(w / 604, h / 306), mid = x + w / 2;
    auto px = [&](float a) { return mid + (a - 302) * k; };
    auto py = [&](float b) { return y + h / 2 + (b - 151) * k; };
    const float horizon=py(197);
    c.box(x,y,w,h,{.56f,.67f,.76f,1},10);
    for (int i=0;i<36;++i) {
        const float t=i/36.f;
        c.rect(x,y+10+(horizon-y-10)*t,w,(horizon-y-10)/36+1,
               {.56f+.30f*t,.67f+.24f*t,.76f+.19f*t,1});
    }
    c.rect(x,horizon-4,w,4,{.94f,.98f,1,1});
    for (int i=-3;i<=3;++i) {
        const float u=i*w/6;
        c.line(mid+u*.53f,horizon,mid+u,y+h-10,1,{.85f,.95f,1,.35f});
    }
    if (bike && g.models && g.models->bike.empty()) {
        c.text(mid,py(137),18,"选择车架或车轮开始组装",ink,Face::Bold,.5f,w-24);
        return;
    }
    // A rotor or a loose cassette has no tyre contact patch.
    const bool rear_contact=!bike || !g.models || g.models->rear_tyre;
    const bool front_contact=!bike || !g.models || g.models->front_tyre;
    const auto rear=GarageModels::side(bike?-.55f:-.72f,0,0,g.angle);
    const auto front=GarageModels::side(bike?.55f:.72f,0,0,g.angle);
    for (int j=0;j<5;++j) {
        const Color shade{.018f,.05f,.105f,.085f};
        if (!bike || !g.models || g.models->frame)
            c.line(px(rear.x),py(rear.y+1),px(front.x),py(front.y+1),(22-4*j)*k,shade);
        auto contact=[&](GarageModels::Point p) {
            c.box(px(p.x-42+7*j),py(p.y-7+j*1.5f),(84-14*j)*k,(15-3*j)*k,shade,4*k);
        };
        if (rear_contact) contact(rear);
        if (front_contact) contact(front);
    }
    if (!bike && !g.styling && h - 306 * k > 106) {
        const float span = (w - 20) / 5;
        for (int i = 0; i < 5; ++i) {
            const float cx = x + 10 + span * (i + .5f);
            const bool changed = preview.slot(i) != s.parts.slot(i);
            c.text(cx, y + h - 27, 15, part_name(s.vehicle, i, preview.slot(i)), changed ? Color{.03f,.16f,.39f,1} : ink, Face::Bold,
                   .5f, span - 8);
            c.hit(Action::GarageCommand, G::part + i, cx - span / 2, y + h - 53, span, 46);
        }
        c.text(x + 19, y + 33, 15, slot < 0 || preview != s.parts ? "整车预览" : "当前配装", ink, Face::Bold);
        c.text(x + w - 19, y + 33, 15, g.in_library ? g.selection(s.vehicle).name : "选择部件查看性能", ink,
               Face::Body, 1, w - 160);
    }
    if (g.models) {
        const auto &model = g.models->get(s.vehicle);
        c.verts.reserve(c.verts.size() + 3 * model.size() + 3500);
        for (const auto &t : model) {
            const Color color{t.r + t.tint * paint.r, t.g + t.tint * paint.g, t.b + t.tint * paint.b, 1};
            for (const auto &p : t.p)
                c.verts.push_back(c.point(px(p.x), py(p.y), color));
        }
    }
    if (g.styling || (bike && g.candidate_tuning(s.vehicle,s.tuning).assembly)) return;
    // Part anchors in model space, labels in the reference 604 x 302 view.
    struct Anchor {
        float x, y, z, u, v;
    };
    constexpr Anchor targets[][5] = {{{1.03f, .32f, 0, 542, 219},
                                      {-.08f, .44f, .12f, 198, 273},
                                      {.58f, .56f, .09f, 361, 32},
                                      {.75f, .32f, .09f, 535, 70},
                                      {-.62f, .34f, .07f, 66, 96}},
                                     {{.92f, .45f, 0, 539, 221},
                                      {-.57f, .36f, .08f, 68, 228},
                                      {.58f, .68f, .07f, 516, 56},
                                      {.08f, .82f, 0, 291, 29},
                                      {-.07f, .35f, .08f, 310, 273}}};
    for (int i = 0; i < 5; ++i) {
        const auto &a = targets[bike][i];
        const auto p = GarageModels::side(a.x, a.y, a.z,g.angle);
        const float u = px(a.u), v = py(a.v), ax = px(p.x), ay = py(p.y);
        const bool active = slot == i;
        const Color accent = active ? ice : white;
        const float bw = std::clamp(78 * k, 60.f, 100.f), bh = std::clamp(38 * k, 31.f, 48.f);
        c.line(ax, ay, u, v, 4, ink);
        c.line(ax, ay, u, v, 1.6f, accent);
        c.box(ax - 6, ay - 6, 12, 12, ink, 6);
        c.box(ax - 4, ay - 4, 8, 8, accent, 4);
        c.box(u - bw / 2, v - bh / 2, bw, bh, active ? ice : ink, 6);
        c.text(u, v + 5, 16, slot_name(bike, i), active ? ink : white, Face::Bold, .5f);
        c.hit(Action::GarageCommand, G::part + i, u - bw / 2, v - std::max(19.f, bh / 2), bw, std::max(38.f, bh));
        c.hit(Action::GarageCommand, G::part + i, ax - 19, ay - 19, 38, 38);
    }
}

// Same per-slot metrics as workshop-layout.js. Use the simulation's wet and
// gravel functions so the comparison follows the loaded physics parameters.
struct Metric {
    const char *label;
    double before, after;
    bool lower;
    const char *suffix;
};
std::vector<Metric> compare(const HudState &s, const G &g, const BikeParts &candidate, int slot) {
    const bool bike = s.vehicle == VehicleId::Bike;
    const auto before = build_tuned_vehicle(s.vehicle, s.parts, s.tuning);
    const auto after = build_tuned_vehicle(s.vehicle, candidate, s.tuning);
    const auto stock = build_vehicle_tuning(s.vehicle, {});
    std::vector<Metric> rows;
    auto percent = [&](const char *label, auto f, bool lower = false) {
        rows.push_back({label, 100 * f(before) / f(stock), 100 * f(after) / f(stock), lower, "%"});
    };
    auto speed = [&](const char *label, auto f) {
        rows.push_back({label, 3.6 * f(before), 3.6 * f(after), false, ""});
    };
    const bool rain = g.params && g.params->weathers.contains("rain");
    auto road = [&] { speed("铺装极速", [](const auto &a) { return a.road_speed; }); };
    auto gravel = [&] {
        speed("碎石极速", [bike](const auto &a) { return bike ? bicycle_gravel_speed(a) : a.gravel_speed; });
    };
    auto climb = [&] {
        if (g.params)
            speed("8% 坡极速", [&](const auto &a) {
                return a.road_speed * uphill_speed_scale(*g.params, .08, a.uphill_loss_scale);
            });
    };
    auto wet = [&] {
        if (rain)
            percent("雨地抓地", [&](const auto &a) {
                return a.road_grip * wet_grip_scale(*g.params, a, g.params->weather_for("rain").grip_scale) *
                       a.rain_grip;
            });
    };
    auto brake = [&] { percent("直线制动", [](const auto &a) { return a.brake_power; }); };
    auto loose = [&] { percent("碎石抓地", [](const auto &a) { return a.gravel_grip; }); };
    if (slot < 0) {
        road();
        gravel();
        climb();
        wet();
        brake();
    } else if (slot == 0) {
        if (bike)
            road();
        gravel();
        if (bike)
            percent("铺装抓地", [](const auto &a) { return a.road_grip; });
        else
            loose();
        wet();
        if (!bike) {
            speed("草地极速", [](const auto &a) { return a.grass_speed; });
            percent("铺装滚阻", [](const auto &a) { return a.rolling; }, true);
        }
    } else if (slot == 1 || (bike && slot == 3)) {
        road();
        climb();
        percent("低速推力", [](const auto &a) { return a.force; });
        if (!bike)
            percent("高速推力", [](const auto &a) { return a.high_force; });
    } else if (slot == (bike ? 2 : 3)) {
        brake();
        rows.push_back({"带刹转向损失", 100 * before.brake_turn_loss, 100 * after.brake_turn_loss, true, "%"});
        if (rain)
            percent("雨地制动", [&](const auto &a) {
                return a.brake_power * wet_brake_scale(a, g.params->weather_for("rain").brake_scale);
            });
    } else if (slot == 2) {
        loose();
        percent("转向响应", [](const auto &a) { return a.steer_scale; });
        brake();
    } else if (bike) {
        speed("冲刺极速", [](const auto &a) { return a.sprint_speed; });
        percent("冲刺耗能", [](const auto &a) { return a.sprint_drain; }, true);
        percent("体力恢复", [](const auto &a) { return a.sprint_recover; });
    } else {
        percent("中段增压推力", [](const auto &a) { return a.skill_tuning.mid_force; });
        percent("增压消耗", [](const auto &a) { return a.skill_tuning.drain; }, true);
        percent("回充速度", [](const auto &a) { return a.skill_tuning.recovery; });
    }
    return rows;
}

void metrics(Canvas &c, const std::vector<Metric> &rows, float x, float y, float w, float h) {
    const float pitch = std::min(37.f, (h - 46) / rows.size());
    const float a = x + w * .53f, b = x + w * .76f, d = x + w;
    c.text(x, y + 16, 14, "性能对比", dim, Face::Bold);
    c.text(a, y + 16, 14, "当前", dim, Face::Body, 1);
    c.text(b, y + 16, 14, "预选", ice, Face::Body, 1);
    c.text(d, y + 16, 14, "差值", dim, Face::Body, 1);
    y += 24;
    for (const auto &row : rows) {
        const auto delta = (std::round(row.after * 10) - std::round(row.before * 10)) / 10;
        const auto color = delta == 0 ? dim : (delta < 0) == row.lower ? ice : warning;
        c.rect(x, y, w, 1, hair);
        const float line = y + pitch * .5f + 5;
        c.text(x, line, 15, row.label, white, Face::Body, 0, w * .31f);
        c.text(a, line, 15, fmt("%.1f%s", row.before, row.suffix), dim, Face::Body, 1);
        c.text(b, line, 15, fmt("%.1f%s", row.after, row.suffix), white, Face::Bold, 1);
        c.text(d, line, 15, delta ? fmt("%+.1f", delta) : "—", color, Face::Bold, 1);
        y += pitch;
    }
    c.text(x, y + 17, 12, "极速单位 km/h，抓地、推力等以原厂为 100%", dim, Face::Body, 0, w);
}
#include "render/bike_workbench.inl"
} // namespace garage_ui

void garage_parts(Canvas &c, const HudState &s) {
    using namespace garage_ui;
    // Near-square windows can be too short for a stacked layout. Scale both
    // dimensions together so normalized pointer coordinates remain unchanged.
    const float canvas_w = c.w, canvas_h = c.h;
    if (c.w < 860 && c.h < 884) {
        const float factor = std::min(860.f / c.w, 884.f / c.h);
        c.w *= factor;
        c.h *= factor;
    }
    const GarageState empty{};
    const auto &g = s.garage_state ? *s.garage_state : empty;
    const auto v = s.vehicle;
    const bool bike = v == VehicleId::Bike;
    if(bike && !g.styling) {
        c.w=canvas_w;
        c.h=canvas_h;
        return bike_workspace(c,s,g);
    }
    const bool wide = c.w >= 859;
    const bool full_build = g.in_library || g.pending == G::stock || g.pending == G::personal_best || g.pending==G::opponent;
    const int slot = s.garage_slot >= 1 && s.garage_slot <= 5 ? s.garage_slot - 1 : 0;
    const auto candidate = g.preview(v, s.parts, slot);
    const auto budget = summarize_budget(v, candidate, s.budget_class);
    const int spent = summarize_budget(v, s.parts, s.budget_class).total_price;
    const auto swap = budget_swap(v, candidate, g.in_library ? -1 : slot, s.budget_class);
    const string cap =
        budget.limit < 0 ? (s.budget_class == BudgetClass::Party ? "派对" : "不限") : fmt("¥%d", budget.limit);

    const float w = std::min(wide ? c.w - 64 : c.w - 28, wide ? 1360.f : 600.f);
    const float h = std::min(c.h - 44, wide ? 772.f : 910.f);
    const float x = (c.w - w) / 2, y = std::max(0.f, (c.h - h - 44) / 2);
    const float top = y + 68, bottom = y + h;
    const float left_w = wide ? w * .54f : w;
    const float right_x = wide ? x + left_w + 30 : x;
    const float right_w = w - (right_x - x);
    const float left_h = wide ? bottom - top : std::min(351.f, h - 540);
    const float right_y = wide ? top : top + left_h + 9;
    const float right_h = bottom - right_y;

    c.rect(0, 0, c.w, c.h, ink);
    c.chevron(x + 7, y + 31, -1, ice);
    c.text(x + 24, y + 39, wide ? 24 : 19, "车库", white, Face::Bold);
    c.hit(Action::Back, 0, x - 6, y + 5, 94, 51);
    if (g.styling) {
        auto cmd=[&](int code,float a,float b,float width,float height,const string& title,Color bg=slate) {
            button(c,code,a,b,width,height,title,bg,Action::Style);
        };
        c.text(x+w,y+38,19,"自行车外观",white,Face::Bold,1);
        const auto paint=find_bike_paint(g.pending_paint);
        diagram(c,s,g,s.parts,{paint.r,paint.g,paint.b,1},x,top,left_w,left_h-56,-1);
        cmd(G::rotate_left,x,top+left_h-48,88,44,"向左转");
        cmd(G::rotate_right,x+left_w-88,top+left_h-48,88,44,"向右转");
        c.text(x+left_w/2,top+left_h-20,16,styles[0].names[g.pending_style[0]],white,Face::Bold,.5f,left_w-184);
        const float rx=right_x, rw=right_w, pitch=std::min(66.f,(right_h-215)/5);
        for (int i=0;i<5;++i) {
            float row=right_y+i*pitch;
            const auto& item=styles[i];
            c.box(rx,row,rw,pitch-5,i==g.style_row?selected:slate);
            c.text(rx+16,row+pitch*.5f+3,16,item.title,dim,Face::Body,0,rw*.38f);
            c.text(rx+rw-45,row+pitch*.5f+3,17,item.names[g.pending_style[i]],white,Face::Bold,1,rw*.44f);
            c.chevron(rx+rw-23,row+pitch*.5f-2,1,ice);
            c.hit(Action::Style,-(i+1),rx,row,rw*.4f,pitch-5);
            c.hit(Action::Style,i+1,rx+rw*.4f,row,rw*.6f,pitch-5);
        }
        const float py=right_y+5*pitch+13;
        c.text(rx,py+19,17,"车架涂装",g.style_row==5?ice:white,Face::Bold);
        c.text(rx+rw,py+19,17,paint.name,white,Face::Bold,1);
        const auto colors=bike_paints();
        const float gap=(rw+6)/colors.size();
        for (size_t i=0;i<colors.size();++i) {
            const auto& p=colors[i];
            const auto px=rx+i*gap;
            c.box(px,py+34,gap-6,52,paint.id==p.id?ice:slate);
            c.box(px+4,py+38,gap-14,44,{p.r,p.g,p.b,1},5);
            if (!g.awards.allowed(p.id)) {
                c.box(px+gap/2-14,py+47,22,25,ink);
                c.text(px+gap/2-3,py+65,13,"锁",white,Face::Bold,.5f);
            }
            c.hit(Action::Style,G::color_start+int(i),px,py+34,gap-6,52);
        }
        string note=g.awards.allowed(paint.id)?"保存后上路，外观不会改变性能":
            paint.id=="amethyst"?fmt("已获 %d 枚金牌，集齐 6 枚或取得作者奖牌解锁",g.awards.gold)
                              :"取得一枚作者奖牌解锁暗曜金";
        c.text(rx,py+116,15,note,dim,Face::Body,0,rw);
        cmd(G::cancel_style,rx,bottom-52,rw*.36f,52,"取消");
        cmd(G::apply_style,rx+rw*.36f+8,bottom-52,rw*.64f-8,52,
            g.awards.allowed(paint.id)?"保存外观":"保留原涂装并保存",blue);
        c.w=canvas_w;
        c.h=canvas_h;
        return;
    }
    if (!s.room_status.empty()) {
        const float available=w-98-4*std::min(132.f,(w-98)/4);
        if (available>130) c.text(x+101,y+37,16,s.room_status,ice,Face::Bold,0,available-8);
        else if (s.toast_text.empty()) c.text(x+w/2,bottom+28,14,s.room_status,ice,Face::Bold,.5f,w-8);
    }
    const char *tabs[] = {"装车", "驾驶调校", "声音", "骑手皮肤"};
    const float tab_w = std::min(132.f, (w - 98) / 4);
    for (int i = 0; i < 4; ++i) {
        const float tx = x + w - (4 - i) * tab_w;
        c.text(tx + tab_w / 2, y + 37, 16, tabs[i], i ? dim : white, Face::Bold, .5f,tab_w-5);
        if (!i)
            c.rect(tx + 6, y + 53, tab_w - 12, 3, ice);
        c.hit(i==3?Action::Skins:Action::Tab, i==3?0:i, tx, y + 5, tab_w, 51);
    }
    c.rect(x, y + 56, w, 1, hair);

    const float cell = (left_w - 12) / 3;
    button(c, 1, x, top, cell, 42, bike ? "自行车  ›" : "摩托车  ›", s.garage_slot == 0 ? selected : slate,
           Action::Adjust);
    auto paint = s.paint_swatch;
    if (bike) {
        auto paint_name = s.paint_name;
        if (g.in_library) {
            const auto p = find_bike_paint(g.selection(v).paint_id);
            paint = {p.r, p.g, p.b, 1};
            paint_name = p.name;
        }
        const float bx = x + cell + 6;
        c.box(bx, top, cell, 42, s.garage_slot == 6 ? selected : slate);
        c.box(bx + 10, top + 13, 18, 16, paint, 4);
        c.text(bx + cell / 2 + 10, top + 26, 15, g.in_library ? paint_name : "外观与涂装  ›", white, Face::Bold, .5f,
               cell - 44);
        if (!g.in_library)
            c.hit(Action::Style, G::open_style, bx, top, cell, 42);
    } else {
        c.text(x + 1.5f * cell + 6, top + 26, 14, "原厂配色", dim, Face::Body, .5f);
    }
    button(c, 1, x + 2 * cell + 12, top, cell, 42, (s.room_status.empty()?"预算 ":"个人预算 ") + cap + "  ›", slate, Action::Budget);
    diagram(c, s, g, candidate, paint, x, top + 50, left_w, left_h - 100, full_build ? -1 : slot);
    const float tools = top + left_h - 42;
    const float tool_w=g.rival?(left_w-18)/4:cell;
    button(c, G::library_page, x, tools, tool_w, 42, g.in_library ? "返回装车" : "配装库", g.in_library ? blue : slate);
    button(c, G::stock, x + tool_w + 6, tools, tool_w, 42, "恢复原厂", g.pending == G::stock ? selected : slate);
    button(c, G::personal_best, x + 2 * tool_w + 12, tools, tool_w, 42, "个人最佳",
           g.pending == G::personal_best ? selected : slate);

    if (g.rival) button(c,G::opponent,x+3*tool_w+18,tools,tool_w,42,"对手配装",g.pending==G::opponent?selected:slate);
    const float rx = right_x, rw = right_w, ry = right_y;
    const string title = g.in_library                    ? "配装库"
                         : g.pending == G::opponent      ? "对手配装"
                         : g.pending == G::stock         ? "原厂整车"
                         : g.pending == G::personal_best ? "个人最佳"
                                                         : slot_name(bike, slot);
    c.text(rx, ry + 23, 21, title, white, Face::Bold);
    c.text(rx + rw, ry + 22, 15,
           s.room_cap>=0 ? fmt("预选 ¥%d    房间%s ¥%d",budget.total_price,
               budget.total_price>s.room_cap?"超出":"余款",std::abs(s.room_cap-budget.total_price)) :
           fmt("当前 ¥%d    预选 ¥%d    %s", spent, budget.total_price,
               budget.limit < 0
                   ? fmt("差价 %+d 元", budget.total_price - spent).c_str()
                   : (budget.over ? fmt("超出 ¥%d", budget.over) : fmt("余款 ¥%d", budget.limit - budget.total_price))
                         .c_str()),
           budget.valid && (s.room_cap<0 || budget.total_price<=s.room_cap) ? ice : warning, Face::Bold, 1, rw - 98);
    const float list_y = ry + 33;
    const float pitch = std::min(57.f, (right_h - 278) / 5);
    float chart_y = list_y;
    if (g.in_library) {
        const auto &slots = (g.library ? *g.library : default_loadouts()).slots(v);
        for (int i = 0; i < 4; ++i) {
            const auto &item = slots[i];
            const auto cost = summarize_budget(v, item.parts, s.budget_class);
            const bool active = i == g.selected;
            const float row = list_y + i * pitch;
            c.box(rx, row, rw, pitch - 3, active ? selected : slate);
            c.text(rx + 12, row + pitch / 2 + 4, 15, fmt("%02d", i + 1), active ? ice : dim, Face::Bold);
            const auto p = find_bike_paint(item.paint_id);
            if (bike)
                c.box(rx + 40, row + pitch / 2 - 9, 16, 16, {p.r, p.g, p.b, 1}, 4);
            const bool fitted = item.parts == s.parts && (!bike || (p.name == s.paint_name && item.look==g.equipped_style));
            if (fitted)
                c.text(rx + rw - 91, row + pitch / 2 + 4, 14, "已装", ice, Face::Body, 1);
            c.text(rx + (bike ? 68 : 48), row + pitch / 2 + 4, 16, item.name, white, Face::Bold, 0,
                   rw - (fitted ? 203 : 153));
            c.text(rx + rw - 13, row + pitch / 2 + 4, 15, fmt("¥%d", cost.total_price), cost.valid ? ice : warning,
                   Face::Bold, 1);
            c.hit(Action::GarageCommand, G::loadout + i, rx, row, rw, pitch - 3);
        }
        const float cw = (rw - 12) / 3;
        button(c, G::save, rx, list_y + 4 * pitch, cw, pitch - 2, "保存当前");
        button(c, G::rename, rx + cw + 6, list_y + 4 * pitch, cw, pitch - 2, "重命名");
        button(c, G::restore, rx + 2 * cw + 12, list_y + 4 * pitch, cw, pitch - 2, "恢复默认");
        chart_y += 5 * pitch + 7;
    } else if (!full_build) {
        const auto options = slot_option_keys(v, slot);
        for (size_t i = 0; i < options.size(); ++i) {
            const auto &key = options[i];
            const bool active = candidate.slot(slot) == key;
            const bool installed = s.parts.slot(slot) == key;
            const bool party = part_is_illegal(key);
            const float row = list_y + i * pitch;
            c.box(rx, row, rw, pitch - 3, active ? selected : slate);
            if (active)
                c.rect(rx, row + 6, 3, pitch - 15, ice);
            c.text(rx + 14, row + pitch / 2 + 4, 16, part_name(v, slot, key), white, Face::Bold, 0, rw - 180);
            c.text(rx + rw - 94, row + pitch / 2 + 4, 14,
                   installed ? "已装"
                   : party   ? "派对限定"
                   : active  ? "预选"
                             : "",
                   party ? warning : ice, Face::Body, 1);
            c.text(rx + rw - 13, row + pitch / 2 + 4, 16, fmt("¥%d", part_price(v, slot, key)), white, Face::Bold, 1);
            c.hit(Action::GarageCommand, G::option + int(i), rx, row, rw, pitch - 3);
        }
        chart_y += options.size() * pitch + 9;
    } else {
        for (int i = 0; i < 5; ++i) {
            const float row = list_y + i * pitch;
            c.rect(rx, row + pitch - 4, rw, 1, hair);
            c.text(rx, row + pitch / 2 + 4, 15, slot_name(bike, i), dim);
            c.text(rx + rw, row + pitch / 2 + 4, 16, part_name(v, i, candidate.slot(i)), white, Face::Bold, 1);
        }
        chart_y += 5 * pitch + 7;
    }
    const float footer = bottom - 75;
    metrics(c, compare(s, g, candidate, full_build ? -1 : slot), rx, chart_y, rw, footer - chart_y);
    const bool writing = g.pending == G::save || g.pending == G::restore;
    string hint, submit;
    int code = G::confirm;
    if (writing) {
        hint = fmt("第 %d 槽", g.selected + 1) + string("  ") + g.selection(v).name;
        submit = g.pending == G::save ? "确认覆盖" : "确认恢复默认";
    } else if (swap) {
        hint = "退回原厂";
        for (int i = 0; i < 5; ++i)
            if (swap->slot(i) != candidate.slot(i))
                hint += "  " + string(slot_name(bike, i));
        submit = fmt("换件装上   ¥%d", summarize_budget(v, *swap, s.budget_class).total_price);
        code = G::rebalance;
    } else if (!budget.valid) {
        hint = budget.illegal ? "仅限派对组，切换预算后可装上" : "请调整预算或改选其他零件";
        submit = budget.illegal ? "派对限定" : "超出预算";
    } else if (full_build) {
        hint = g.in_library ? g.selection(v).name : "确认后替换当前五件零件";
        submit = "应用配装";
    } else {
        hint = candidate == s.parts
                   ? "选中零件后可查看换装差值"
                   : part_name(v, slot, s.parts.slot(slot)) + "   →   " + part_name(v, slot, candidate.slot(slot));
        submit = candidate == s.parts ? "已装上" : "确认装上";
    }
    c.text(rx, footer + 17, 14, hint, budget.valid || writing ? dim : warning, Face::Body, 0, rw);
    const bool enable = writing || bool(swap) || (budget.valid && (full_build || candidate != s.parts));
    button(c, G::cancel, rx, bottom - 46, rw * .3f, 46, "取消");
    button(c, code, rx + rw * .3f + 7, bottom - 46, rw * .7f - 7, 46, submit, enable ? blue : slate,
           enable ? Action::GarageCommand : Action::None);
    if (s.toast_text.empty() && !s.touch_ui && s.room_status.empty())
        c.text(x, bottom + 29, 14,
               g.in_library ? "↑ ↓ 选配装    Enter 应用    S 保存    F2 重命名"
                            : "↑ ↓ 选部位    ← → 预选    Enter 装上    A 换件装上    Q 或 E 预算    Backspace 配装库",
               dim, Face::Body, 0, w);
    if (g.naming) {
        if (c.buttons)
            c.buttons->clear();
        c.rect(0, 0, c.w, c.h, {0, 0, 0, .65f});
        float mw = std::min(w, 456.f), mx = (c.w - mw) / 2, my = y + 67;
        c.box(mx, my, mw, 198, slate, 12);
        c.text(mx + 20, my + 36, 18, "配装名称", white, Face::Bold);
        c.text(mx + mw - 20, my + 36, 14, "最多 16 字", dim, Face::Body, 1);
        c.box(mx + 18, my + 55, mw - 36, 54, ink);
        c.text(mx + 32, my + 89, 18, g.name.empty() ? "留空恢复默认名称" : g.name + "|", g.name.empty() ? dim : ice,
               Face::Body, 0, mw - 64);
        button(c, G::cancel, mx + 18, my + 132, mw / 2 - 22, 46, "取消", ink);
        button(c, G::confirm, mx + mw / 2 + 4, my + 132, mw / 2 - 22, 46, "保存名称", blue);
    }
    c.w = canvas_w;
    c.h = canvas_h;
}
