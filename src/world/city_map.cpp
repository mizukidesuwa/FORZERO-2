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
    if (items.data()==labels.data()) fresh.last_stop=last_stop;
    if (items.data() == labels.data() && destination) {
        fresh.destination = destination;
        fresh.destination_name = destination_name;
        fresh.destination_radius = destination_radius;
        fresh.entry_target = entry_target;
        fresh.selected = fresh.destination_index = destination_index;
    }
    *this = std::move(fresh);
    rider = {float(position.x), float(position.z)};
    labels = items;
    const auto* data = dataset(world);
    // A player map has no generated LabelSet. Project it using the validated
    // world file's extent, including maps far away from the coordinate origin.
    const auto [left,right,top,bottom] = world.map_bounds();
    lo = {float(data ? data->bounds.left : left), float(data ? data->bounds.top : top)};
    hi = {float(data ? data->bounds.right : right), float(data ? data->bounds.bottom : bottom)};
    if (hi.x<=lo.x || hi.y<=lo.y) {
        lo={rider.x-50,rider.y-50};
        hi={rider.x+50,rider.y+50};
    }
    center = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2};
    roads = world.road_overview();
}

CityMap::View CityMap::canvas_view(float w, float h) const {
    float top = w < 850 ? 102 : 76, bottom = h - (w < 850 ? 130 : 88);
    const float left=exploring && w>=810 ? std::clamp(w*.32f,314.f,420.f) : 0;
    if(exploring) {
        top=68;
        bottom=h-(left>0 ? 52.f : folded ? 72.f : std::min(332.f,h*.49f));
    }
    float scale = std::min((w - left - 64) / std::max(1.f, hi.x - lo.x),
                           (bottom - top - 52) / std::max(1.f, hi.y - lo.y));
    return {w, h, top, bottom, std::max(.0001f,scale) * zoom, center, left};
}

bool CityMap::at_stop(const MapWorldQuery& world,int index,Vec3 position,double speed) const {
    return index>=0 && index<int(labels.size()) && labels[index].at_stop(world,position,speed);
}

bool CityLabel::at_stop(const MapWorldQuery& world,Vec3 position,double speed) const {
    if (!offers_stop() || !(std::abs(speed)<=venue_stop_speed)) return false;
    const auto p=target();
    const double distance=std::hypot(position.x-p.x,position.z-p.z);
    if (!(std::abs(position.y-p.y)<1.05 && distance<=radius)) return false;
    // A nearby wall or tree can separate the rider from a stop. Reuse
    // the same short sightline for navigation and the local map actions.
    const int n=std::max(1,int(std::ceil(distance/.25)));
    for (int i=0;i<=n;++i) {
        const double f=double(i)/n;
        const double x=std::lerp(position.x,p.x,f), z=std::lerp(position.z,p.z,f);
        if (world.is_camera_blocked(x,z,.16,std::lerp(position.y,p.y,f)+.45) ||
            world.is_tree_blocked(x,z,.2)) return false;
    }
    return true;
}

bool CityMap::arrived(const MapWorldQuery& world, Vec3 position, double speed) const {
    if (!destination || !(std::abs(speed) <= venue_stop_speed &&
        std::hypot(position.x-destination->x, position.z-destination->z) <= destination_radius)) return false;
    const auto vertical = std::abs(position.y-destination->y);
    if (entry_target) return vertical < 1.05;
    if (destination_index < 0) return true;
    const auto& label = labels[destination_index];
    if (label.offers_stop()) return at_stop(world,destination_index,position,speed);
    const auto kind = label.kind;
    if (kind == CityLabel::Viewpoint) return vertical < 1.05;
    return kind != CityLabel::Landmark || vertical < 3;
}

void CityMap::complete_destination() {
    last_stop=guiding_stop() ? destination_index : -1;
    clear_destination();
}

void CityMap::clear_destination() {
    entry_target = false;
    pin.reset();
    last_tap_ns = 0;
    destination.reset();
    destination_name.clear();
    destination_radius = 0;
    destination_index = -1;
}

bool CityMap::visible(const CityLabel& l) const {
    if (filter) return int(l.kind) == filter - 1;
    if (l.kind == CityLabel::Viewpoint) return zoom >= 2.2f;
    return zoom >= 2.2f || (l.kind != CityLabel::Road && l.category != "建筑");
}

bool CityMap::ready_to_navigate(std::uint64_t now) {
    if (exploring || popup!=Popup::None || !can_route()) return false;
    if ((!pin && !(route_selection && selected>=0 && !cancel_selected())) || !fingers.empty() || !last_tap_ns || now < last_tap_ns || now-last_tap_ns < double_tap_ns)
        return false;
    last_tap_ns = 0;
    return true;
}

bool CityMap::has_filter(int kind) const {
    return kind==0 || std::any_of(labels.begin(),labels.end(),[kind](const auto& l){return int(l.kind)==kind-1;});
}
int CityMap::next_filter(int from,int direction) const {
    constexpr int count=CityLabel::KindCount+1;
    do from=(from+count+(direction<0?-1:1))%count;
    while(!has_filter(from));
    return from;
}
void CityMap::set_filter(int kind) {
    if(!has_filter(kind)) return;
    filter=kind;
    selected=-1;
    last_tap_ns=0;
    captions.clear();
    pin.reset();
    popup=Popup::None;
    // The overlook might be outside a zoomed-in map. Preview it, but leave
    // the existing route alone until the rider explicitly chooses Navigate.
    if (kind == CityLabel::Viewpoint+1) command(Next);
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
            entry_target=false;
            const auto* l = selected >= 0 ? &labels[selected] : nullptr;
            destination = l ? l->target(world) :
                Vec3{pin->x,(world ? world->ride_elevation(pin->x,pin->y) : 0)+kRoadY,pin->y};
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
        set_filter(next_filter(filter,1));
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
            if (!visible(labels[i]) || (!filter && !labels[i].has_pin())) continue;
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
    if(exploring) {
        probe=v.unproject(p);
        probe_radius=radius/v.scale;
        return;
    }
    for (const auto& c : captions) {
        if (std::abs(c.x-p.x) <= c.half_width && std::abs(c.y-p.y) <= 10) {
            selected = c.label;
            return;
        }
    }
    int hit = -1;
    for (int i = 0; i < int(labels.size()); ++i) {
        if (i != selected && (!visible(labels[i]) || !labels[i].has_pin())) continue;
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
