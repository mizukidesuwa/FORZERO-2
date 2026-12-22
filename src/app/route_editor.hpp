#pragma once

#include "core/touch_layout.hpp"
#include "race/workshop_network.hpp"

#include <cstdint>
#include <limits>

namespace forzero {

// Drafts own their network. No references into the JSON or into the player's saved routes.
struct RouteEditor {
    enum Command {
        Undo,
        Loop,
        Reset,
        Save,
        Locate,
        Fit,
        Overview,
        ZoomIn,
        ZoomOut,
        Pick,
        Left,
        Right,
        Up,
        Down
    };
    using Status = WorkshopRoute::Status;
    struct Point {
        float x = 0, y = 0;
    };
    struct Node {
        std::string id, label;
        Point p;
        std::vector<int> next;
        bool adjacent = false, selected = false, landmark = false;
    };
    struct Bounds {
        Point lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
        void add(Point p) {
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
        }
        Point center() const { return {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2}; }
        float scale(float w, float h) const {
            return std::min(w / std::max(1.f, hi.x - lo.x), h / std::max(1.f, hi.y - lo.y));
        }
    };
    struct View {
        float w, h, top, bottom, scale;
        Point center;
        static bool compact(float width) { return width < 880; }
        float edge() const { return compact(w) ? 14 : 26; }
        float grid_step() const {
            const float meters = std::pow(10.f, std::floor(std::log10(100 / scale)));
            return meters * (meters * scale < 20 ? 5 : meters * scale < 50 ? 2 : 1);
        }
        bool beneath_controls(Point p, float ruler_width) const {
            const bool zoom = p.x >= w - edge() - 46 && p.x <= w - edge() && p.y >= top + 16 &&
                              p.y <= top + 114;
            const bool ruler = p.x >= edge() - 5 && p.x <= edge() + ruler_width + 78 &&
                               p.y >= bottom - 40 && p.y <= bottom - 8;
            return zoom || ruler;
        }
        Point mid() const { return {w / 2, (top + bottom) / 2}; }
        Point pixel(Point p) const {
            return {mid().x + (p.x - center.x) * scale, mid().y + (p.y - center.y) * scale};
        }
        Point project(Point p) const {
            const auto a = pixel(p);
            return {a.x / w, a.y / h};
        }
        bool contains(Point p, float margin = 0) const {
            return p.x >= margin && p.y >= top + margin && p.x <= w - margin && p.y <= bottom - margin;
        }
    };

    WorkshopNetwork network;
    std::string campus;
    std::vector<Node> nodes;
    std::unordered_map<std::string, int> indices;
    std::vector<std::string> waypoints;
    WorkshopRoute route;
    double minimum, maximum;
    Bounds bounds;
    Point rider, center;
    // From 6.x src/data/map-navigation.js, in HUD units.
    static constexpr float max_zoom = 12, step = 1.65f, locate_zoom = 4;
    float zoom = 1;
    int focus = -1;
    bool keyboard = false, gamepad = false;

    static Point map_point(Vec3 p) { return {float(p.x), float(p.z)}; }
    const Node& node(const std::string& id) const { return nodes[indices.at(id)]; }
    explicit RouteEditor(const JsonValue& data, Vec3 position)
        : network(data), campus(data.at("campus").as_string()), minimum(data.at("minimum").as_number()),
          maximum(data.at("maximum").as_number()), rider(map_point(position)) {
        for (const auto& [id, location] : data.at("points").as_object()) {
            const auto& xy = location.as_array();
            Point p{float(xy[0].as_number()), float(xy[1].as_number())};
            indices.emplace(id, int(nodes.size()));
            nodes.push_back({id, {}, p, {}});
            bounds.add(p);
        }
        for (const auto& [id, label] : data.at("endpoints").as_object()) {
            auto& node = nodes[indices.at(id)];
            node.label = label.as_string();
            node.landmark = true;
        }
        if (const auto* names = data.find("roadNames"))
            for (const auto& [id, name] : names->as_object()) {
                auto& label = nodes[indices.at(id)].label;
                if (label.empty())
                    label = name.as_string() + "路口";
            }
        for (const auto& edge : data.at("edges").as_array())
            nodes[indices.at(edge.at("from").as_string())].next.push_back(
                indices.at(edge.at("to").as_string()));
        for (const auto& path : network.paths())
            for (const auto& row : path)
                bounds.add(map_point(row.p));
        center = bounds.center();
    }

    View canvas_view(float w, float h) const {
        const float top = View::compact(w) ? 110 : 82, bottom = h - (View::compact(w) ? 148 : 118);
        return {w, h, top, bottom, bounds.scale(w - 88, bottom - top - 68) * zoom, center};
    }
    View view(int width, int height) const {
        const float scale = hud_scale(std::max(1, width), std::max(1, height));
        return canvas_view(std::max(1, width) / scale, std::max(1, height) / scale);
    }

    // The overview declutters dense networks just as minimap.js does. Picking and rendering
    // share this list so a hidden junction never steals a tap from the visible one.
    std::vector<int> visible_nodes(const View& v) const {
        std::vector<int> result;
        const bool detailed = zoom >= 2.2f, dense = nodes.size() > 500;
        const int grid = detailed ? 20 : 55, columns = int(v.w / grid) + 1;
        const float ruler_width = v.grid_step() * v.scale;
        std::vector<bool> used(columns * (int(v.h / grid) + 1));
        for (int i = 0; i < int(nodes.size()); ++i) {
            const auto& n = nodes[i];
            const auto p = v.pixel(n.p);
            if (n.next.empty() || !v.contains(p) || v.beneath_controls(p, ruler_width))
                continue;
            if (zoom < 4 && !n.adjacent && !n.selected && !(keyboard && i == focus)) {
                if (!detailed && n.next.size() < 3 && (dense || !n.landmark))
                    continue;
                const int cell = int(p.y / grid) * columns + int(p.x / grid);
                if (used[cell])
                    continue;
                used[cell] = true;
            }
            result.push_back(i);
        }
        return result;
    }

    void refresh() {
        for (auto& n : nodes)
            n.selected = n.adjacent = false;
        for (const auto& id : waypoints)
            nodes[indices.at(id)].selected = true;
        if (!waypoints.empty())
            for (int i : node(waypoints.back()).next)
                nodes[i].adjacent = true;
        route = network.build(waypoints);
    }
    bool restore(std::vector<std::string> ids) {
        for (const auto& id : ids)
            if (!indices.contains(id))
                return false;
        waypoints = std::move(ids);
        refresh();
        return true;
    }
    void select(int index) {
        const auto& id = nodes[index].id;
        if (!waypoints.empty() && waypoints.back() == id)
            waypoints.pop_back();
        else
            waypoints.push_back(id);
        refresh();
    }
    bool ready() const { return route.status == Status::Ready; }
    bool can_loop() const { return waypoints.size() >= 2 && waypoints.front() != waypoints.back(); }
    int nearest(const View& v, Point p, float radius) const {
        if (v.beneath_controls(p, v.grid_step() * v.scale))
            return -1;
        int found = -1;
        for (int i : visible_nodes(v)) {
            auto a = v.pixel(nodes[i].p);
            float d = std::hypot(p.x - a.x, p.y - a.y);
            if (d < radius) {
                radius = d;
                found = i;
            }
        }
        return found;
    }
    void move_view(const View& v, Point from, Point to, float factor) {
        const float next = std::clamp(zoom * factor, 1.f, max_zoom);
        const float scale = v.scale * next / zoom;
        auto axis = [&](float start, float end, float origin, float mid, float lo, float hi) {
            const float pos = origin + (start - mid) / v.scale - (end - mid) / scale;
            return std::clamp(pos, lo, hi);
        };
        center = {axis(from.x, to.x, v.center.x, v.mid().x, bounds.lo.x, bounds.hi.x),
                  axis(from.y, to.y, v.center.y, v.mid().y, bounds.lo.y, bounds.hi.y)};
        zoom = next;
        if (zoom == 1)
            center = bounds.center();
    }
    void navigate(const View& v, int dx, int dy) {
        if (focus < 0 || !v.contains(v.pixel(nodes[focus].p))) {
            focus = nearest(v, v.mid(), v.w + v.h);
            if (focus < 0) {
                command(Overview);
                auto full = canvas_view(v.w, v.h);
                focus = nearest(full, full.mid(), v.w + v.h);
            }
            return;
        }
        auto p = v.pixel(nodes[focus].p);
        float best = std::numeric_limits<float>::max();
        int target = -1;
        auto search = [&](const View& viewport) {
            for (int i : visible_nodes(viewport)) {
                auto a = v.pixel(nodes[i].p);
                float along = (a.x - p.x) * dx + (a.y - p.y) * dy,
                      side = std::abs((a.x - p.x) * dy - (a.y - p.y) * dx);
                float score = along + side * 2;
                if (along > 0 && side < along * 2 && score < best) {
                    best = score;
                    target = i;
                }
            }
        };
        search(v);
        if (target < 0 && zoom > 1) {
            move_view(v, p, v.mid(), 1);
            search(canvas_view(v.w, v.h));
        }
        if (target >= 0)
            focus = target;
    }

    // A true return requests saving. App code owns persistence and page transitions.
    bool command(int op, int width = 1280, int height = 720) {
        const auto v = view(width, height);
        switch (op) {
        case Save:
            return ready();
        case Undo:
            if (!waypoints.empty()) {
                waypoints.pop_back();
                refresh();
            }
            break;
        case Reset:
            waypoints.clear();
            refresh();
            break;
        case Loop:
            if (can_loop()) {
                waypoints.push_back(waypoints.front());
                refresh();
            }
            break;
        case Overview:
            center = bounds.center();
            zoom = 1;
            focus = -1;
            break;
        case Locate:
            center = rider;
            zoom = std::max(zoom, locate_zoom);
            focus = -1;
            break;
        case Fit:
            if (!waypoints.empty()) {
                Bounds area;
                for (const auto& id : waypoints)
                    area.add(node(id).p);
                for (const auto& row : route.path)
                    area.add(map_point(row.p));
                for (const auto& p : route.draft)
                    area.add(map_point(p));
                center = area.center();
                zoom = waypoints.size() == 1
                           ? std::max(zoom, locate_zoom)
                           : std::clamp(.74f * area.scale(v.w, v.bottom - v.top) * zoom / v.scale, 1.f,
                                        max_zoom);
                if (zoom == 1)
                    center = bounds.center();
                focus = -1;
            }
            break;
        case ZoomIn:
        case ZoomOut: {
            const auto p = keyboard && focus >= 0 ? v.pixel(nodes[focus].p) : v.mid();
            move_view(v, p, v.mid(), op == ZoomIn ? step : 1 / step);
            if (!keyboard)
                focus = -1;
            break;
        }
        case Left:
        case Right:
        case Up:
        case Down:
            navigate(v, (op == Right) - (op == Left), (op == Down) - (op == Up));
            break;
        case Pick:
            if (focus < 0 || !v.contains(v.pixel(nodes[focus].p)))
                focus = nearest(v, v.mid(), v.w + v.h);
            if (focus >= 0)
                select(focus);
            break;
        }
        return false;
    }

    struct Pointer {
        std::uint64_t id;
        Point p;
    };
    std::vector<Pointer> pointers;
    bool dragged = false;
    Point last_tap;
    std::uint64_t last_tap_ns = 0;
    void cancel_pointer() {
        pointers.clear();
        dragged = false;
        last_tap_ns = 0;
    }
    void resume(Vec3 position) {
        cancel_pointer();
        rider = map_point(position);
        focus = -1;
    }
};
} // namespace forzero
