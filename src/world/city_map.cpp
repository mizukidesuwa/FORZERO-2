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
// A clear line on the ground is required both for the last leg off the road
// and for a stop inside the arrival circle. A deck above it is ambiguous.
bool clear_ground(MapWorldQuery& world, Vec3 a, Vec3 b) {
    constexpr double step = .25;
    const int steps = std::max(1, int(std::ceil(std::hypot(a.x-b.x, a.z-b.z)/step)));
    double previous = a.y;
    for (int i=0; i<=steps; ++i) {
        const double t = double(i)/steps;
        const double x = a.x + (b.x-a.x)*t, z = a.z + (b.z-a.z)*t;
        const double y = world.ride_elevation(x,z) + kRoadY;
        if (std::abs(previous-y) > .25 || !world.safe_to_ride(x,z,true,false) ||
            world.is_tree_blocked(x,z,.8)) return false;
        if (auto deck=world.flyover_at(x,z); deck && std::abs(*deck-y)>=1.05) return false;
        previous = y;
    }
    return std::abs(previous-b.y) < .25;
}

struct Approach { Vec3 road, stop; };

std::optional<Approach> building_stop(MapWorldQuery& world, const CityLabel& label) {
    // A projection on a nearby road gives a direction to try, not an entrance.
    // Try either side of a blocked projection, keeping the shortest approaches first.
    // Reject remote snaps. This bounds the search on a click, not the
    // arrival radius. A detour out of the block needs a manual pin.
    constexpr double search = 150;
    struct Candidate { double x,z,distance; };
    std::vector<Candidate> candidates;
    for (const auto& r:world.nearby_roads(label.x,label.z,search)) {
        const auto dx=r.end_x-r.x, dz=r.end_z-r.z;
        const double length=std::hypot(dx,dz);
        if (length<.01) continue;
        const auto foot=std::clamp(((label.x-r.x)*dx+(label.z-r.z)*dz)/length,0.,length);
        for (int offset=-36; offset<=36; offset+=6) {
            if (foot+offset<0 || foot+offset>length) continue;
            const double t=(foot+offset)/length;
            const double x=r.x+dx*t, z=r.z+dz*t, d=std::hypot(label.x-x,label.z-z);
            if (d>.01 && d<=search) candidates.push_back({x,z,d});
        }
    }
    std::stable_sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){return a.distance<b.distance;});
    // Prefer the surveyed outdoor stop. Recompute the road leg against live scenery.
    if (label.has_stop()) {
        const auto stop=label.target();
        if (clear_ground(world,stop,stop)) {
            // The caption may be on the far side of a large building.
            for (auto& c:candidates) c.distance=std::hypot(c.x-stop.x,c.z-stop.z);
            std::stable_sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){return a.distance<b.distance;});
            for (const auto& c:candidates) {
                Vec3 road{c.x,world.ride_elevation(c.x,c.z)+kRoadY,c.z};
                if (clear_ground(world,road,stop)) return Approach{road,stop};
            }
            return Approach{stop,stop};
        }
    }
    for (const auto& c:candidates) {
        auto point=[&](double distance) {
            const double t=distance/c.distance;
            const double x=label.x+(c.x-label.x)*t, z=label.z+(c.z-label.z)*t;
            return Vec3{x,world.ride_elevation(x,z)+kRoadY,z};
        };
        // Only leave the contiguous footprint containing the caption. Never
        // skip a second obstruction, a courtyard wall, water or a tree line.
        double edge=0;
        for (; edge<c.distance; edge+=.35) {
            const auto p=point(edge);
            if (!world.is_camera_blocked(p.x,p.z,0,p.y)) break;
        }
        if (edge>0 && c.distance-edge<2.) continue;
        const auto road=point(c.distance);
        const auto stop=point(std::min(c.distance,edge>0 ? edge+3 : 0.));
        // Leave braking space outside the facade and reject a second wall
        // between the facade and the marker, even if the road side is clear.
        if (!clear_ground(world,road,stop) ||
            (edge>0 && !clear_ground(world,stop,point(edge+1)))) continue;
        return Approach{road,stop};
    }
    return {};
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
    if (items.data()==labels.data() && at_stop(world,last_stop,position,0)) {
        fresh.last_stop=last_stop;
        fresh.last_stop_position=last_stop_position;
    }
    if (items.data() == labels.data() && destination) {
        fresh.destination = destination;
        fresh.destination_name = destination_name;
        fresh.destination_radius = destination_radius;
        fresh.entry_target = entry_target;
        fresh.building_approach = building_approach;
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

static bool stop_in_reach(const MapWorldQuery& world,Vec3 position,double speed,Vec3 p,double radius) {
    if (!(std::abs(speed)<=venue_stop_speed)) return false;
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

bool CityLabel::at_stop(const MapWorldQuery& world,Vec3 position,double speed) const {
    return offers_stop() && stop_in_reach(world,position,speed,target(),radius);
}

bool CityMap::at_stop(const MapWorldQuery& world,int index,Vec3 position,double speed) const {
    return index>=0 && index<int(labels.size()) && labels[index].offers_stop() &&
           stop_in_reach(world,position,speed,stop_target(index),labels[index].radius);
}

bool CityMap::refresh_building(MapWorldQuery& world) {
    if (!building_approach || !destination || clear_ground(world,*building_approach,*destination)) return false;
    const int index=destination_index;
    if (auto replacement=building_stop(world,labels[index])) {
        building_approach=replacement->road;
        destination=replacement->stop;
    } else {
        clear_destination();
        unavailable_building=index;
    }
    return true;
}

bool CityMap::arrived(MapWorldQuery& world, Vec3 position, double speed) const {
    if (!destination || !(std::abs(speed) <= venue_stop_speed &&
        std::hypot(position.x-destination->x, position.z-destination->z) <= destination_radius)) return false;
    const auto vertical = std::abs(position.y-destination->y);
    if (building_approach) return vertical < 1.05 && clear_ground(world,position,*destination);
    if (entry_target) return vertical < 1.05;
    if (destination_index < 0) return true;
    const auto& label = labels[destination_index];
    if (label.offers_stop()) return label.at_stop(world,position,speed);
    return label.kind != CityLabel::Landmark || vertical < 3;
}

void CityMap::complete_destination() {
    last_stop=guiding_stop() ? destination_index : -1;
    if(last_stop>=0) last_stop_position=*destination;
    clear_destination();
}

void CityMap::clear_destination() {
    entry_target = false;
    pin.reset();
    last_tap_ns = 0;
    destination.reset();
    building_approach.reset();
    unavailable_building = -1;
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
        else if (selected>=0 && labels[selected].access==CityLabel::NoStop) unavailable_building=selected;
        else if (can_route()) {
            const auto* l = selected >= 0 ? &labels[selected] : nullptr;
            std::optional<Approach> approach;
            if (l && l->building()) {
                if (world) approach = building_stop(*world,*l);
                if (!approach) {
                    unavailable_building = selected;
                    return; // Preserve an existing route if this request cannot be resolved.
                }
            }
            entry_target=false;
            unavailable_building=-1;
            building_approach.reset();
            destination = l ? l->target(world) :
                Vec3{pin->x,(world ? world->ride_elevation(pin->x,pin->y) : 0)+kRoadY,pin->y};
            destination_name = l ? l->name : "地图标记";
            destination_radius = l && l->radius > 0 ? l->radius : 7.8;
            destination_index = selected;
            if (approach) {
                building_approach = approach->road;
                destination = approach->stop;
                if (!l->has_stop()) destination_name += "附近";
            }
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
