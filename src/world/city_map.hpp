#pragma once

#include "world/bus_ride.hpp"
#include "world/map_world_query.hpp"
#include "core/touch_layout.hpp"

#include <span>
#include <string_view>

namespace forzero {

struct CityLabel {
    enum Kind { Station, Venue, Landmark, Place, Road } kind;
    std::string_view id, name;
    double x, z;
    double y = 0, radius = 0;
    std::string_view category = {};
};
std::span<const CityLabel> city_labels(const MapWorldQuery&);

struct CityMap {
    enum Command { ZoomIn, ZoomOut, Locate, Overview, Left, Right, Up, Down, Previous, Next, Focus, Filter, Navigate };
    struct Point { float x, y; };
    struct View {
        float w, h, top, bottom, scale;
        Point center;
        Point mid() const { return {w / 2, (top + bottom) / 2}; }
        Point pixel(Point p) const {
            return {mid().x + (p.x - center.x) * scale, mid().y + (p.y - center.y) * scale};
        }
        bool contains(Point p, float margin = 0) const {
            return p.x >= margin && p.x < w - margin && p.y >= top + margin && p.y < bottom - margin;
        }
    };
    struct Pointer { std::uint64_t id; Point p; };
    std::vector<Pointer> fingers;
    bool dragged = false;
    std::uint64_t last_tap_ns = 0;
    Point last_tap{}, rider{}, center{}, lo{}, hi{};
    int selected = -1, filter = 0;
    float zoom = 1;
    std::span<const CityLabel> labels;
    std::vector<MapWorldQuery::RoadLine> roads;
    std::optional<Vec3> destination;
    std::string destination_name;
    double destination_radius = 0;
    int destination_index = -1;

    bool arrived(Vec3 position, double speed) const;
    bool can_route() const { return selected >= 0 && labels[selected].radius > 0; }
    void clear_destination();
    void open(const MapWorldQuery&, Vec3 position);
    View canvas_view(float w, float h) const;
    void command(int index);
    void move_view(const View&, Point from, Point to, float factor);
    void tap(const View&, Point p, float radius, std::uint64_t time);
    bool visible(const CityLabel&) const;
    static Point at(const CityLabel& label) { return {float(label.x), float(label.z)}; }
};
} // namespace forzero
