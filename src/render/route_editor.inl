// Included beside Canvas. Use the same projection, hit targets and route as the editor.
void draw_route_editor(Canvas& c, const HudState& s) {
    using E = RouteEditor;
    using Point = E::Point;
    const auto& e = *s.editor;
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
    for (float x = std::fmod(origin.x, spacing); x < c.w; x += spacing)
        c.rect(x, v.top, 1, v.bottom - v.top, grid);
    for (float y = v.top + std::fmod(origin.y - v.top, spacing); y < v.bottom; y += spacing)
        c.rect(0, y, c.w, 1, grid);

    auto segment = [&](Point a, Point b, float size, Color color) {
        if (std::max(a.x, b.x) < -size || std::min(a.x, b.x) > c.w + size ||
            std::max(a.y, b.y) < v.top - size || std::min(a.y, b.y) > v.bottom + size)
            return;
        c.line(a.x, a.y, b.x, b.y, size, color);
    };
    const float road_width = std::clamp(2.f + v.scale * 1.7f, 2.f, 6.f);
    for (const auto& path : e.network.paths()) {
        auto a = at(path.front().p);
        for (size_t i = 1; i < path.size(); ++i) {
            auto b = at(path[i].p);
            if (i + 1 < path.size() && std::hypot(a.x - b.x, a.y - b.y) < 2)
                continue;
            segment(a, b, road_width, road);
            a = b;
        }
    }
    for (int i : visible) {
        const auto& n = e.nodes[i];
        if (n.selected)
            continue;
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
        if (labels.size() >= size_t(c.w / 140) + 3)
            break;
        if (n.label.empty() || n.selected || i == e.focus ||
            std::find(names.begin(), names.end(), n.label) != names.end())
            continue;
        auto p = v.pixel(n.p);
        const float w = std::min(165.f, c.measure(n.label, 13, Face::Body) + 14);
        TouchRect box{p.x - w / 2, p.y - 35, w, 23};
        if (box.x < 8 || box.right() > c.w - 70 || box.y < v.top + 10 || box.bottom() > v.bottom - 50)
            continue;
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
        if (occupied)
            continue;
        c.box(box.x, box.y, w, 23, panel, 5);
        c.text(p.x, box.y + 16, 13, n.label, dim, Face::Body, .5f, w - 10);
        labels.push_back(box);
        names.push_back(n.label);
    }
    // Decimate subpixel samples only for display. Gate and launch geometry is never resampled.
    const size_t count = r.path.empty() ? r.draft.size() : r.path.size();
    const auto sample = [&](size_t i) { return at(r.path.empty() ? r.draft[i] : r.path[i].p); };
    for (int pass = 0; pass < 2 && count > 1; ++pass) {
        auto a = sample(0);
        float since = 40;
        for (size_t i = 1; i < count; ++i) {
            auto b = sample(i);
            const float d = std::hypot(b.x - a.x, b.y - a.y);
            if (d < 3 && i + 1 < count)
                continue;
            segment(a, b, pass ? 5 : 9, pass ? track : black);
            since += d;
            if (pass && since > 88 && d > 0) {
                since = 0;
                if (v.contains(b, 12)) {
                    const float x = (b.x - a.x) / d, y = (b.y - a.y) / d;
                    for (float sign : {-1.f, 1.f})
                        c.line(b.x - 7 * x + 6 * sign * y, b.y - 7 * y - 6 * sign * x, b.x + x, b.y + y, 3,
                               white);
                }
            }
            a = b;
        }
    }
    for (size_t i = 1; i + 1 < r.gates.size(); ++i) {
        const auto p = at(r.gates[i].p);
        if (!v.contains(p))
            continue;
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
                c.rect(finish.x + 1 + (i % 4) * 4, finish.y - 34 + (i / 4) * 4, 4, 4,
                       (i + i / 4) % 2 ? black : white);
        }
    }
    for (size_t i = 0; i < e.waypoints.size(); ++i) {
        if (r.loop && i + 1 == e.waypoints.size())
            break;
        auto p = v.pixel(e.node(e.waypoints[i]).p);
        if (!v.contains(p))
            continue;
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
        c.text(x + w / 2, y + 29, 17, label, enabled ? white : quiet, Face::Bold, .5f, w - 10);
        if (enabled)
            c.hit(cmd < 0 ? Action::Back : Action::EditorCommand, cmd, x, y, w, 46);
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
    c.text(edge + 81, 59, 14, s.map_label, ice, Face::Body, 0, compact ? c.w - 220 : 155);
    button(c.w - edge - (compact ? 100 : 156), 17, compact ? 100 : 156, E::Save,
           compact      ? "保存路线"
           : e.gamepad  ? "Start  保存路线"
           : s.touch_ui ? "保存路线"
                        : "Enter  保存路线",
           ready);
    const float x = compact ? edge : std::max(270.f, c.w * .35f), y = compact ? 96 : 50;
    const double length = r.path.empty() ? r.span : r.path.back().distance;
    c.text(x, y, compact ? 20 : 30, fmt("%.2f km", length / 1000), empty ? dim : track, Face::Sport);
    c.text(x + (compact ? 109 : 161), y - 1, compact ? 14 : 16,
           fmt("%d 个选点      %d 道门      ", int(e.waypoints.size()), int(r.gates.size())) +
               (r.loop  ? "闭环"
                : ready ? "开放路线"
                        : "绘制中"),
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
           (ready || e.waypoints.size() < 2) ? white : warning, Face::Bold, stacked ? .5f : 0,
           stacked ? c.w - 2 * edge : left - edge - 18);
    button(left, row, pitch - 6, E::Undo, "撤销", !empty);
    button(left + pitch, row, pitch - 6, E::Loop, "闭环", e.can_loop());
    button(left + 2 * pitch, row, pitch - 6, E::Reset, "清空", !empty);
    button(left + 3 * pitch, row, pitch - 6, E::Locate, "定位");
    button(left + 4 * pitch, row, pitch - 6, E::Fit, "预览", !empty);
    button(left + 5 * pitch, row, pitch - 6, E::Overview, "全图");
    const string controls =
        e.gamepad    ? "方向键移动    A 选点    X 撤销    Y 闭环    肩键缩放    Start 保存"
        : s.touch_ui ? "轻触选点    拖动平移    双指缩放"
        : compact
            ? "方向键移动    空格选点    Z 撤销    C 闭环"
            : "拖动平移    滚轮缩放    方向键移动    空格选点    Z 撤销    C 闭环    F 预览路线    R 定位";
    c.text(stacked ? c.w / 2 : edge, c.h - 16, 14, controls, dim, Face::Body, stacked ? .5f : 0,
           stacked ? c.w - 2 * edge : c.w - 380);
    if (!stacked) {
        dot({c.w - edge - 242, c.h - 20}, 6, blue);
        c.text(c.w - edge - 230, c.h - 15, 14, "骑手", dim);
        diamond({c.w - edge - 161, c.h - 20}, 6, ice);
        c.text(c.w - edge - 149, c.h - 15, 14, "检查门", dim);
        c.text(c.w - edge, c.h - 15, 14, fmt("上限 %.0f km", e.maximum / 1000), dim, Face::Body, 1);
    }
}
