#include "world/city_map.hpp"
#include "world/map_library.hpp"
#include "world/roadside.hpp"
#include <array>

namespace forzero {
namespace {
struct LabelSet {
    std::string_view campus, revision;
    struct { double left, right, top, bottom; } bounds;
    std::span<const CityLabel> labels;
};
#include "world/city_map_labels.inc"

const LabelSet* dataset(const MapWorldQuery& world) {
    for (const auto& set : label_sets)
        if (world.campus() == set.campus && world.map_revision() == set.revision) return &set;
    return nullptr;
}
} // namespace

std::span<const CityLabel> city_labels(const MapWorldQuery& world) {
    // Keep landmark ownership with roadside.cpp. Pins precede plain text when labels compete.
    static const auto all = [] {
        std::array<std::vector<CityLabel>, std::size(label_sets)> maps;
        for (size_t i = 0; i < maps.size(); ++i) {
            const auto& set = label_sets[i];
            auto& list = maps[i];
            for (const auto& l : set.labels) if (l.kind <= CityLabel::Venue) list.push_back(l);
            for (const auto& l : roadside_landmarks(set.campus, set.revision))
                list.push_back({CityLabel::Landmark, l.id, l.name, l.x, l.z, l.y, 7.8});
            for (const auto& l : set.labels) if (l.kind > CityLabel::Venue) list.push_back(l);
        }
        return maps;
    }();
    if(auto map=installed_map(world.campus(),world.map_revision())) return map->labels;
    if (auto set = dataset(world)) return all[set - label_sets];
    return {};
}

void CityMap::open(const MapWorldQuery& world, Vec3 position) {
    const auto items = city_labels(world);
    CityMap fresh;
    if (items.data() == labels.data() && destination) {
        fresh.destination = destination;
        fresh.destination_name = destination_name;
        fresh.destination_radius = destination_radius;
        fresh.selected = fresh.destination_index = destination_index;
    }
    *this = std::move(fresh);
    rider = {float(position.x), float(position.z)};
    labels = items;
    const auto* data = dataset(world);
    if (!data) return;
    const auto b = data->bounds;
    lo = {float(b.left), float(b.top)};
    hi = {float(b.right), float(b.bottom)};
    center = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2};
    roads = world.nearby_roads(center.x, center.y, std::max(b.right - b.left, b.bottom - b.top) / 2);
}

CityMap::View CityMap::canvas_view(float w, float h) const {
    float top = w < 710 ? 102 : 76, bottom = h - (w < 710 ? 130 : 88);
    float scale = std::min((w - 64) / std::max(1.f, hi.x - lo.x),
                           (bottom - top - 52) / std::max(1.f, hi.y - lo.y));
    return {w, h, top, bottom, scale * zoom, center};
}

bool CityMap::arrived(Vec3 position, double speed) const {
    return destination && std::abs(speed) <= venue_stop_speed &&
        std::hypot(position.x-destination->x, position.z-destination->z) <= destination_radius &&
        (destination_index < 0 || labels[destination_index].kind != CityLabel::Landmark ||
         std::abs(position.y-destination->y)<3);
}

void CityMap::clear_destination() {
    pin.reset();
    last_tap_ns = 0;
    destination.reset();
    destination_name.clear();
    destination_radius = 0;
    destination_index = -1;
}

bool CityMap::visible(const CityLabel& l) const {
    if (filter) return int(l.kind) == filter - 1;
    return zoom >= 2.2f || (l.kind != CityLabel::Road && l.category != "建筑");
}

bool CityMap::ready_to_navigate(std::uint64_t now) {
    if ((!pin && !(route_selection && selected>=0 && !cancel_selected())) || !fingers.empty() || !last_tap_ns || now < last_tap_ns || now-last_tap_ns < double_tap_ns)
        return false;
    last_tap_ns = 0;
    return true;
}

void CityMap::command(int index, MapWorldQuery* world) {
    last_tap_ns = 0;
    captions.clear();
    if (index != Navigate && index != Focus) pin.reset();
    auto reset = [&] { center = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2}; };
    switch (index) {
    case Navigate:
        if (cancel_selected()) clear_destination();
        else if (can_route()) {
            const auto* l = selected >= 0 ? &labels[selected] : nullptr;
            const double x = l ? l->x : pin->x, z = l ? l->z : pin->y;
            const double y = l && l->radius > 0 ? l->y : (world ? world->ride_elevation(x,z) : 0) + kRoadY;
            destination = Vec3{x,y,z};
            destination_name = l ? l->name : "地图标记";
            destination_radius = l && l->radius > 0 ? l->radius : 7.8;
            destination_index = selected;
            pin.reset();
        }
        break;
    case ZoomIn: zoom = std::min(12.f, zoom * 1.65f); break;
    case ZoomOut:
        zoom = std::max(1.f, zoom / 1.65f);
        if (zoom == 1) reset();
        break;
    case Locate: center = rider; zoom = std::max(4.f, zoom); selected = -1; break;
    case Overview: zoom = 1; reset(); selected = -1; break;
    case Left: case Right: case Up: case Down: {
        if (zoom == 1) zoom = 1.65f;
        float step = std::max(hi.x - lo.x, hi.y - lo.y) * .16f / zoom;
        center.x = std::clamp(center.x + ((index == Right) - (index == Left)) * step, lo.x, hi.x);
        center.y = std::clamp(center.y + ((index == Down) - (index == Up)) * step, lo.y, hi.y);
        break;
    }
    case Filter:
        selected = -1;
        do filter = (filter + 1) % 6;
        while (filter && std::none_of(labels.begin(), labels.end(), [this](const auto& l) { return visible(l); }));
        break;
    case Focus:
        if (selected >= 0 || pin) {
            center = pin ? *pin : at(labels[selected]);
            zoom = std::max(4.f, zoom);
            break;
        }
        [[fallthrough]];
    case Previous: case Next: {
        int n = int(labels.size()), i = selected;
        if (i < 0 && index == Previous) i = 0;
        for (int count = 0; count < n; ++count) {
            i = (i + (index == Previous ? n - 1 : 1)) % n;
            if (!visible(labels[i]) || (!filter && labels[i].kind > CityLabel::Landmark)) continue;
            selected = i;
            center = at(labels[i]);
            zoom = std::max(4.f, zoom);
            break;
        }
        break;
    }
    }
}

void CityMap::move_view(const View& v, Point from, Point to, float factor) {
    last_tap_ns = 0;
    pin.reset();
    captions.clear();
    const float next = std::clamp(zoom * factor, 1.f, 12.f);
    const float scale = v.scale * next / zoom;
    auto axis = [&](float a, float b, float origin, float mid, float low, float high) {
        return std::clamp(origin + (a - mid) / v.scale - (b - mid) / scale, low, high);
    };
    center = {axis(from.x, to.x, v.center.x, v.mid().x, lo.x, hi.x),
              axis(from.y, to.y, v.center.y, v.mid().y, lo.y, hi.y)};
    zoom = next;
    if (zoom == 1) command(Overview);
}

void CityMap::tap(const View& v, Point p, float radius, std::uint64_t time) {
    if (!v.contains(p) || v.scale <= 0) return;
    if (last_tap_ns && time >= last_tap_ns && time-last_tap_ns < double_tap_ns &&
        std::hypot(last_tap.x-p.x,last_tap.y-p.y)<24) {
        move_view(v,p,p,2);
        return;
    }
    route_selection = false;
    last_tap_ns = time;
    last_tap = p;
    pin.reset();
    for (const auto& c : captions) {
        if (std::abs(c.x-p.x) <= c.half_width && std::abs(c.y-p.y) <= 10) {
            selected = c.label;
            return;
        }
    }
    int hit = -1;
    for (int i = 0; i < int(labels.size()); ++i) {
        if (i != selected && (!visible(labels[i]) || labels[i].kind > CityLabel::Landmark)) continue;
        auto a = v.pixel(at(labels[i]));
        float d = std::hypot(p.x - a.x, p.y - a.y);
        // map-controls.js uses a 16 px pick radius around venue entrances.
        if (labels[i].kind==CityLabel::Venue && d<=16 && v.contains(a) &&
            (hit<0 || labels[hit].kind!=CityLabel::Venue || d<radius)) {
            hit = i; radius = d;
            continue;
        }
        if (hit>=0 && labels[hit].kind==CityLabel::Venue) continue;
        if (d < radius && v.contains(a)) { hit = i; radius = d; }
    }
    selected = hit;
    if (hit >= 0) return;
    const auto point = v.unproject(p);
    if (point.x >= lo.x && point.x <= hi.x && point.y >= lo.y && point.y <= hi.y) pin = point;
}
} // namespace forzero
