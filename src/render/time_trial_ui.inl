void chart_line(Canvas &c, float x, float y, float X, float Y, float cx, float cy, float rx, float ry,
                float thickness, Color color) {
    float lo = 0, hi = 1;
    const float dx = X - x, dy = Y - y;
    const auto clip = [&](float p, float d, float r) {
        if (std::abs(d) < .001f)
            return std::abs(p) <= r;
        const float u = (-r - p) / d, v = (r - p) / d;
        lo = std::max(lo, std::min(u, v));
        hi = std::min(hi, std::max(u, v));
        return hi > lo;
    };
    if (clip(x - cx, dx, rx) && clip(y - cy, dy, ry))
        c.line(x + lo * dx, y + lo * dy, x + hi * dx, y + hi * dy, thickness, color);
}

// Draw from the saved course itself. The original network need not be loaded to ride it.
void course_diagram(Canvas &c, const HudState &s, const CustomRoute &route, float x, float y, float w, float h) {
    c.box(x, y, w, h, {.035f, .078f, .13f, 1}, 11);
    for (float a = x + 24; a < x + w - 8; a += 32)
        c.rect(a, y + 6, 1, h - 12, {.15f, .27f, .4f, .35f});
    for (float a = y + 24; a < y + h - 8; a += 32)
        c.rect(x + 6, a, w - 12, 1, {.15f, .27f, .4f, .35f});
    if (route.gates.empty())
        return;
    const bool network = route.preview.size() > 1;
    const auto count = network ? route.preview.size() : route.gates.size();
    auto sample = [&](size_t i) { return network ? route.preview[i] : route.gates[i].pos; };
    Vec3 lo = sample(0), hi = lo;
    for (size_t i = 1; i < count; ++i) {
        const auto p = sample(i);
        lo.x = std::min(lo.x, p.x);
        lo.z = std::min(lo.z, p.z);
        hi.x = std::max(hi.x, p.x);
        hi.z = std::max(hi.z, p.z);
    }
    const bool loop=s.can_repeat;
    const bool named=route.gate_names.size()>1 && route.gate_names.front()!="起点" &&
                     route.gate_names.front()!=route.gate_names.back();
    const float caption = (loop || named) && h>120 ? 36.f : 0.f;
    const double scale = std::min((w - 54) / std::max(1., hi.x - lo.x), (h - 42 - caption) / std::max(1., hi.z - lo.z));
    auto px = [&](Vec3 p) { return x + w * .5f + float((p.x - (lo.x + hi.x) * .5) * scale); };
    auto py = [&](Vec3 p) { return y + (h+caption) * .5f + float((p.z - (lo.z + hi.z) * .5) * scale); };
    if (s.course_roads) {
        const float line = std::clamp(float(scale) * 2, 1.25f, 4.f);
        for (auto seg : *s.course_roads) {
            const Vec3 a{seg.x, 0, seg.z}, b{seg.end_x, 0, seg.end_z};
            chart_line(c, px(a), py(a), px(b), py(b), x + w / 2, y + h / 2, w / 2 - 5, h / 2 - 5, line,
                       {.14f, .23f, .34f, 1});
        }
    }
    for (int pass = 0; pass < 2; ++pass) {
        auto prev = sample(0);
        for (size_t i = 1; i < count; ++i) {
            const auto p = sample(i);
            if (i + 1 < count && std::hypot(px(p) - px(prev), py(p) - py(prev)) < 1.2f)
                continue;
            c.line(px(prev), py(prev), px(p), py(p), pass ? 3.5f : 8.f, pass ? ice : blue);
            prev = p;
        }
    }
    // Direction matters most on loops, where both ends occupy one marker.
    float remaining=35.f;
    for (size_t i=1; i<count; ++i) {
        const auto a=sample(i-1),b=sample(i);
        const auto dx=px(b)-px(a),dy=py(b)-py(a);
        const float len=std::hypot(dx,dy);
        if (len<.001f) continue;
        while (remaining<len) {
            const auto u=dx/len,v=dy/len;
            const float X=px(a)+remaining*u,Y=py(a)+remaining*v;
            for (float sign:{-1.f,1.f})
                c.line(X-6*u-sign*4*v,Y-6*v+sign*4*u,X+u,Y+v,2.6f,white);
            remaining+=83.f;
        }
        remaining-=len;
    }
    for (const auto &g : route.gates)
        c.box(px(g.pos) - 3, py(g.pos) - 3, 6, 6, white, 3);
    const auto a = route.gates.front().pos, b = route.gates.back().pos;
    c.box(px(a) - 8, py(a) - 8, 16, 16, ice, 8);
    c.box(px(a) - 4, py(a) - 4, 8, 8, ink, 4);
    if (std::hypot(px(b) - px(a), py(b) - py(a)) > 16) {
        c.box(px(b) - 7, py(b) - 7, 14, 14, white, 2);
        c.rect(px(b) - 6, py(b) - 6, 6, 6, ink);
        c.rect(px(b), py(b), 6, 6, ink);
    }
    c.text(x + w - 15, y + 21, 12, "北", dim, Face::Bold, 1);
    if (caption > 0) {
        const auto path = loop ? fmt("每圈 %.2f km",route.length_m*.001/route.laps)
                               : route.gate_names.front() + "  →  " + route.gate_names.back();
        float bw = std::min(w - 56, c.measure(path, 14, Face::Bold) + 24);
        c.box(x + 9, y + 8, bw, 30, ink);
        c.text(x + 21, y + 28, 14, path, white, Face::Bold, 0, bw - 24);
    }
}

void race_button(Canvas &c, Action action, int i, float x, float y, float w, float h, const string &text,
                 bool primary = false, Color color = white) {
    c.box(x, y, w, h, primary ? blue : Color{.085f, .143f, .222f, 1});
    c.text(x + w * .5f, y + h * .5f + 6, primary ? 19 : 16, text, color, Face::Bold, .5f, w - 16);
    c.hit(action, i, x, y, w, h);
}

void route_library(Canvas &c, const HudState &s) {
    const bool wide = c.w >= 810;
    const float pad = wide ? 30.f : 16.f, top = 76, bottom = c.h - (wide ? 58 : 18);
    const float list = wide ? std::min(448.f, c.w * .39f) : c.w;
    c.rect(0, 0, c.w, c.h, ink);
    c.chevron(pad + 6, 38, -1, ice);
    c.text(pad + 26, 47, 24, "计时与路线", white, Face::Bold);
    c.hit(Action::Back, 0, 0, 4, 172, 62);
    if (s.workshop_available)
        race_button(c, Action::OpenEditor, 0, list - pad - 146, 16, 146, 44,
                    string(s.draft_available ? "继续绘制" : "绘制新路线") + (s.touch_ui ? "" : "   N"), false, ice);
    const int n = int(s.route_items.size());
    const int rows = wide ? std::max(3, int((bottom - top - 58) / 62)) : std::clamp(int((c.h - 525) / 50), 2, 5);
    const float pitch = wide ? 62.f : 47.f;
    const int base = std::clamp(s.route_cursor - rows / 2, 0, std::max(0, n - rows));
    for (int i = base; i < std::min(base + rows, n); ++i) {
        const auto &item = s.route_items[i];
        const bool selected = i == s.route_cursor;
        const float y = top + pitch * (i - base);
        if (selected)
            c.box(pad, y, list - pad * 2, pitch - 4, blue);
        else
            c.rect(pad, y + pitch - 4, list - 2 * pad, 1, hair);
        const bool original=item.id.starts_with("designed-");
        const bool official=item.id.starts_with("official-");
        c.text(pad + 10, y + pitch * .5f + 3, 13, original ? "原创" : official ? "官方" : fmt("%02d",i+1),
               selected ? white : original ? ice : dim,Face::Bold);
        c.text(pad + 47, y + pitch * .5f + 4, 17, item.builtin ? route_title(item.name) : item.name, white,
               Face::Bold, 0, list - 2 * pad - 152);
        c.text(list - pad - 12, y + pitch * .5f + 3, 14,
               item.pb_ms ? format_race_time(*item.pb_ms) : fmt("%d 道门", item.gates), selected ? white : ice,
               Face::Body, 1);
        c.hit(Action::RoutePick, i, pad, y, list - 2 * pad, pitch - 4);
    }
    const float foot = top + pitch * std::min(rows, n);
    if (n > rows) {
        c.text(list * .5f, foot + 26, 14, fmt("第 %d 项，共 %d 项", s.route_cursor + 1, n), dim, Face::Body, .5f);
        for (int d : {-1, 1}) {
            float bx = d < 0 ? pad : list - pad - 74;
            c.chevron(bx + 37, foot + 21, float(d), ice);
            c.hit(Action::Page, d * rows, bx, foot, 74, 42);
        }
    }
    if (!s.route_preview || n == 0)
        return;
    const auto &route = *s.route_preview;
    const auto &entry = s.route_items[s.route_cursor];
    const float x = wide ? list + pad : pad, w = c.w - x - pad;
    const float y = wide ? 29 : foot + (n > rows ? 47 : 12);
    if (wide)
        c.rect(list, 30, 1, c.h - 65, hair);
    c.text(x, y + 21, wide ? 27 : 21, route_title(route.name), white, Face::Bold, 0, w - 116);
    c.text(x + w, y + 20, 15,
           route.length_m > 0 ? fmt("%.2f km", route.length_m * .001) : fmt("%d 道门", entry.gates), ice, Face::Bold,
           1);
    const auto budget = build_cost(s.vehicle, s.parts, s.budget_class,s.tuning);
    const float action_y = bottom - 54;
    const float tools = action_y - 57;
    const float info = tools - 80;
    const float graph_y = y + 38, graph_h = info - graph_y - (s.can_reverse ? 63 : 12);
    if (s.can_reverse) {
        const float half = (w-8)*.5f;
        race_button(c,Action::Direction,0,x,info-50,half,42,
                    string(s.reverse ? "反向" : "正向") + (s.touch_ui ? "  ›" : "   ←"),false,ice);
        if (s.can_repeat)
            race_button(c,Action::Laps,0,x+half+8,info-50,half,42,
                        fmt("%d 圈",s.laps) + string(s.touch_ui ? "  ›" : "   →"),false,ice);
        else
            c.text(x+half+8+half*.5f,info-23,15,"单程",dim,Face::Body,.5f);
    }
    if (graph_h >= 65)
        course_diagram(c, s, route, x, graph_y, w, graph_h);
    constexpr const char* road_conditions[]{"无车流","稀疏车流","标准车流","高峰车流"};
    const auto conditions=(w>560 ? s.map_label+"    " : string{}) + weather(s)+"    "+road_conditions[s.traffic];
    c.text(x, info + 16, 15, conditions, dim, Face::Body, 0, w * .55f);
    c.text(x + w, info + 16, 15, entry.pb_ms ? "最佳 " + format_race_time(*entry.pb_ms) : "暂无成绩", ice, Face::Bold,
           1);
    const string limit = budget.limit > 0                       ? fmt("预算 %d 元", budget.limit)
                         : s.budget_class == BudgetClass::Party ? "派对组"
                                                                : "不限预算";
    c.box(x, info + 27, w, 45, {.055f, .10f, .17f, 1});
    c.text(x + 12, info + 56, 16, string(s.vehicle == VehicleId::Bike ? "自行车" : "摩托车") + "    " + limit, white,
           Face::Bold, 0, w * .55f);
    c.text(x + w - 32, info + 56, 16, fmt("装车 %d 元", budget.total_price), budget.valid ? ice : warning, Face::Bold,
           1, w * .38f);
    c.chevron(x + w - 16, info + 49, 1, ice);
    c.hit(Action::Garage, 0, x, info + 27, w, 45);
    const bool edit = s.workshop_available && !route.waypoints.empty();
    if (!entry.builtin) {
        const float bw = (w - (edit ? 16 : 8)) / (edit ? 3 : 2);
        race_button(c, Action::RouteRename, 0, x, tools, bw, 46, "改名");
        if (edit)
            race_button(c, Action::OpenEditor, 1, x + bw + 8, tools, bw, 46, "编辑副本");
        race_button(c, Action::RouteDelete, 0, x + w - bw, tools, bw, 46, "删除", false, warning);
    } else if (s.medals) {
        const auto& m=*s.medals;
        if (m.eligible) {
            const double times[]{m.author_ms,m.gold_ms,m.silver_ms,m.bronze_ms};
            const Color colors[]{{.83f,.64f,1,1},{1,.82f,.38f,1},{.84f,.9f,1,1},{1,.66f,.46f,1}};
            const auto earned=entry.pb_ms ? m.medal(*entry.pb_ms) : string{};
            for (int i=0;i<4;++i) {
                const auto label=m.medal(times[i]);
                const float at=x+(i+.5f)*w/4;
                if (!earned.empty() && earned==label) c.box(x+i*w/4+1,tools,w/4-2,47,{.11f,.2f,.35f,1},6);
                c.text(at,tools+17,14,label,colors[i],Face::Bold,.5f);
                c.text(at,tools+39,14,format_race_time(times[i]),white,Face::Bold,.5f,w/4-5);
            }
        } else c.text(x,tools+28,15,"仅记录个人最佳    参考用时 "+format_race_time(m.benchmark_ms),dim,Face::Body,0,w);
    } else
        c.text(x, tools + 29, 15,
               s.workshop_available ? "可在路线工坊绘制自己的路线" : "自由骑行时可以沿途放置检查门", dim);
    const float side = (w - 16) * .29f, start_x = x + 2 * (side + 8);
    race_button(c, Action::Garage, 0, x, action_y, side, 54, s.touch_ui ? "进车库" : "车库   Tab");
    race_button(c, Action::Activities, 0, x + side + 8, action_y, side, 54, s.touch_ui ? "更多玩法" : "更多玩法   J");
    race_button(c, Action::Select, s.route_cursor, start_x, action_y, x + w - start_x, 54,
                s.touch_ui ? "开始计时" : "开始计时   Enter", true);
    if (wide)
        c.text(pad, c.h - 22, 14,
               s.touch_ui ? "轻触配装栏进入车库" : "↑ ↓ 选择路线    Tab 车库    F2 改名    Esc 返回", dim);
    if (!s.confirm_delete && !s.renaming_route)
        return;
    if (c.buttons)
        c.buttons->clear();
    c.rect(0, 0, c.w, c.h, {0, 0, .02f, .75f});
    const float bw = std::min(430.f, c.w - 28), bx = (c.w - bw) * .5f, by = std::min(c.h * .29f, 230.f);
    c.box(bx, by, bw, 186, panel);
    c.text(bx + 20, by + 39, 21, s.renaming_route ? "路线名称" : "确定删除这条路线吗？", white, Face::Bold);
    c.box(bx + 18, by + 55, bw - 36, 47, ink);
    c.text(bx + 30, by + 85, 18, s.renaming_route ? s.route_input + "│" : route.name, ice, Face::Body, 0, bw - 60);
    race_button(c, Action::Back, 0, bx + 18, by + 119, bw * .5f - 24, 47, "取消");
    race_button(c, s.renaming_route ? Action::RouteRename : Action::RouteDelete, 1, bx + bw * .5f + 6, by + 119,
                bw * .5f - 24, 47, s.renaming_route ? "保存" : "确认删除", true);
}

void trial_result(Canvas &c, const HudState &s) {
    const auto &run = *s.result;
    const int first = s.first_timed_gate, n = int(run.splits_ms.size());
    const int pages = std::max(1, (n - first + 4) / 5);
    const int page = std::clamp(s.split_page, 0, pages - 1);
    const float w = std::min(c.w - 32, 480.f), x = (c.w - w) * .5f;
    const float height = 554 + (s.advice?46:0) - 33 * std::max(0, 5 - (n - first)) - (pages == 1 ? 32 : 0);
    const float y = (c.h - height) * .5f;
    c.rect(0, 0, c.w, c.h, {0, .02f, .04f, .45f});
    c.box(x, y, w, height, ink, 12);
    c.rect(x + 24, y, 64, 4, ice);
    const auto medal=s.medals ? s.medals->medal(run.time_ms) : string{};
    const auto heading=s.isolated ? string("挑战完成") : s.team ? fmt("车队赛第 %d 名",s.team_rank) : string(s.last_new_pb ? "刷新个人最佳" : "计时完成") + (medal.empty() ? "" : "  "+medal);
    c.text(x + 24, y + 42, 22, heading, ice, Face::Bold,0,w*.55f);
    c.text(x + w - 24, y + 41, 16, route_title(s.route_name), dim, Face::Bold, 1, w*.45f-52);
    c.text(x + 22, y + 106, 49, format_race_time(run.time_ms), white, Face::Sport, 0, w - 142);
    if (s.last_finish_delta_ms)
        c.text(x + w - 22, y + 101, 18, format_delta_time(*s.last_finish_delta_ms), s.last_new_pb ? ice : warning,
               Face::Bold, 1, 105);
    c.text(x + 24, y + 142, 16, s.isolated ? s.challenge_result : s.team_unranked ? "娱乐改装不计榜" : s.team ? fmt("本赛道同档胜场 %d",s.team_wins) : s.pb_ms ? "个人最佳  " + format_race_time(*s.pb_ms) : "首次完赛", dim, Face::Body, 0, w-134);
    c.text(x + w - 24, y + 142, 15, fmt("%d 道门", n - first), dim, Face::Body, 1);
    c.rect(x + 24, y + 162, w - 48, 1, hair);
    c.text(x + 25, y + 192, 14, "检查门", dim);
    c.text(x + w * .55f, y + 192, 14, "本段用时", dim, Face::Body, 1);
    c.text(x + w - 25, y + 192, 14, "累计用时", dim, Face::Body, 1);
    for (int i = first + page * 5; i < std::min(n, first + page * 5 + 5); ++i) {
        const float yy = y + 226 + 33 * ((i - first) % 5);
        const int stride=s.laps>1 ? (n-1)/s.laps : 0;
        const bool lap_end=stride>0 && i>0 && i%stride==0;
        c.text(x + 25, yy, 16, lap_end ? fmt("第 %d 圈",i/stride) :
               i == n - 1 ? "终点" : fmt("第 %d 门", i - first + 1), white, Face::Bold);
        c.text(x + w * .55f, yy, 16, format_race_time(run.splits_ms[i] - (i ? run.splits_ms[i - 1] : 0.)), ice,
               Face::Bold, 1);
        c.text(x + w - 25, yy, 16, format_race_time(run.splits_ms[i]), white, Face::Body, 1);
    }
    if (pages > 1) {
        c.text(c.w * .5f, y + 401, 14, fmt("第 %d 页，共 %d 页", page + 1, pages), dim, Face::Body, .5f);
        if (page)
            race_button(c, Action::ResultPage, -1, x + 23, y + 375, 80, 40, "上一页");
        if (page + 1 < pages)
            race_button(c, Action::ResultPage, 1, x + w - 103, y + 375, 80, 40, "下一页");
    }
    if (s.advice) {
        const auto& tip=*s.advice;
        auto candidate=run.parts;
        candidate.slot(tip.slot)=tip.part;
        const auto cost=build_cost(run.vehicle,candidate,parse_budget_class(run.budget_class),run.tuning);
        const auto label=fmt("%s占时 %d%%，试试",tip.slot?"爬坡":"碎石路",tip.percent)
            +part_labels::part_name(run.vehicle,tip.slot,tip.part)
            +(cost.over?fmt("，超出预算 ¥%d",cost.over):fmt("，整车 ¥%d",cost.total_price));
        race_button(c,Action::Garage,1,x+20,y+height-170,w-40,40,label+"  ›");
    }
    race_button(c, Action::Playback, 0, x + 20, y + height - 124, w * .5f - 24, 50,
                s.touch_ui ? "查看回放" : "查看回放   F2");
    race_button(c, Action::Retry, 0, x + w * .5f + 4, y + height - 124, w * .5f - 24, 50,
                s.touch_ui ? "立即重试" : "立即重试   R", true);
    race_button(c, s.isolated ? Action::Challenges : Action::Routes, 0, x + 20, y + height - 66, w * .5f - 24, 46, s.isolated ? "返回挑战" : "赛前准备");
    race_button(c, Action::Leave, 0, x + w * .5f + 4, y + height - 66, w * .5f - 24, 46, "自由骑行");
}
