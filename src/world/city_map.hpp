#pragma once

#include "world/bus_ride.hpp"
#include "world/map_world_query.hpp"
#include "core/touch_layout.hpp"

#include <span>
#include <string_view>

namespace forzero {

struct CityLabel {
    enum Kind { Station, Venue, Landmark, Place, Road, Viewpoint, KindCount } kind;
    std::string_view id, name;
    double x, z;
    double y = 0, radius = 0;
    std::string_view category = {};
    // x,z anchor the caption. Only surveyed lots have a distinct stop.
    enum Access { Direct, Outside, Roadside, Service, NoStop } access = Direct;
    double stop_x = 0, stop_z = 0;
    bool building() const { return kind == Place && category == "建筑"; }
    bool has_pin() const { return kind <= Landmark || kind == Viewpoint; }
    bool has_stop() const { return access!=Direct && access!=NoStop; }
    bool offers_stop() const { return has_stop() || kind==Venue || kind==Viewpoint; }
    bool at_stop(const MapWorldQuery& world,Vec3 position,double speed) const;
    Vec3 target(MapWorldQuery* world = nullptr) const {
        if (has_stop()) return {stop_x,y,stop_z};
        return {x,radius>0 ? y : (world ? world->ride_elevation(x,z) : 0)+kRoadY,z};
    }
};
std::span<const CityLabel> city_labels(const MapWorldQuery&);

struct CityMap {
    enum Command { ZoomIn, ZoomOut, Locate, Overview, Left, Right, Up, Down, Previous, Next, Focus, Filter, Navigate };
    struct Point { float x, y; };
    struct View {
        float w, h, top, bottom, scale;
        Point center;
        float left = 0;
        Point mid() const { return {(w + left) / 2, (top + bottom) / 2}; }
        Point pixel(Point p) const {
            return {mid().x + (p.x - center.x) * scale, mid().y + (p.y - center.y) * scale};
        }
        Point unproject(Point p) const {
            return {center.x + (p.x - mid().x) / scale, center.y + (p.y - mid().y) / scale};
        }
        bool contains(Point p, float margin = 0) const {
            return p.x >= left + margin && p.x < w - margin && p.y >= top + margin && p.y < bottom - margin;
        }
    };
    struct Pointer { std::uint64_t id; Point p; std::uint64_t down_ns=0; };
    struct Caption { int label; float x, y, half_width; };
    // The renderer decides which captions fit. Pick their drawn rectangles,
    // never hidden road names underneath an empty area of the map.
    mutable std::vector<Caption> captions;
    std::vector<Pointer> fingers;
    bool dragged = false, route_selection = false;
    std::uint64_t last_tap_ns = 0;
    Point last_tap{}, rider{}, center{}, lo{}, hi{};
    std::optional<Point> pin;
    static constexpr std::uint64_t double_tap_ns = 310000000;
    int selected = -1, filter = 0;
    enum class Popup { None, Categories, Spawn };
    Popup popup = Popup::None;
    int popup_cursor = 0;
    bool exploring = false, folded = false, entry_target = false;
    std::optional<Point> probe;
    float probe_radius = 0;
    bool has_filter(int kind) const;
    int next_filter(int from, int direction) const;
    void set_filter(int kind);
    float zoom = 1;
    std::span<const CityLabel> labels;
    std::vector<MapWorldQuery::RoadLine> roads;
    std::optional<Vec3> destination;
    std::string destination_name;
    double destination_radius = 0;
    int destination_index = -1;
    int last_stop = -1;
    // A placed object can move a building's entrance away from its survey pin.
    Vec3 last_stop_position{};
    Vec3 stop_target(int index) const {
        return index==last_stop ? last_stop_position : labels[index].target();
    }

    bool guiding_stop() const {
        return destination && !entry_target && destination_index>=0 && destination_index<int(labels.size()) &&
               labels[destination_index].offers_stop();
    }
    double stop_radius() const { return guiding_stop() ? destination_radius : 0; }
    bool arrived(MapWorldQuery&, Vec3 position, double speed) const;
    bool at_stop(const MapWorldQuery&, int index, Vec3 position, double speed) const;
    void complete_destination();
    bool can_route() const { return selected>=0 ? labels[selected].access!=CityLabel::NoStop : pin.has_value(); }
    // A building caption marks the lot. Only the approach and stop belong to the route.
    std::optional<Vec3> building_approach;
    int unavailable_building = -1;
    // Called after a local scene adds collision geometry. A true result
    // invalidates the current guide, even if no alternate stop exists.
    bool refresh_building(MapWorldQuery& world);
    bool arrived(Vec3 p,double speed,MapWorldQuery& world) const { return arrived(world,p,speed); }
    bool cancel_selected() const { return destination && !pin && (selected < 0 || selected == destination_index); }
    bool ready_to_navigate(std::uint64_t now);
    void clear_destination();
    void open(const MapWorldQuery&, Vec3 position);
    View canvas_view(float w, float h) const;
    void command(int index, MapWorldQuery* world = nullptr);
    void move_view(const View&, Point from, Point to, float factor);
    void tap(const View&, Point p, float radius, std::uint64_t time);
    bool visible(const CityLabel&) const;
    static Point at(const CityLabel& label) { return {float(label.x), float(label.z)}; }
};
} // namespace forzero
