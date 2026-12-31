#pragma once

#include "race/exploration.hpp"
#include "world/city_map.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

namespace forzero {

// A selected road stays attached to its directed stations, independent of
// subsequent map browsing. Only Exploration::step can advance or finish it.
struct SectionGuide {
    int index=-1;
    bool riding=false, retry=false;
    CourierGuide path;
    CustomRoute arrows;
    int station=0;
    std::string_view status, hint;

    const Exploration::Section* target(const CityMap& city,const Exploration& data) const {
        return city.entry_target && city.destination && index>=0 && index<int(data.sections().size())
             ? &data.sections()[index] : nullptr;
    }
    void start(CityMap& city,int id,const Exploration::Section& road,MapWorldQuery& world) {
        *this={};
        index=id;
        city.clear_destination();
        city.selected=-1;
        city.entry_target=true;
        city.destination=road.gates.front().pos;
        city.destination_name="路段入口  "+road.name;
        city.destination_radius=5;
        // Build a display-only route once, never a new timed attempt. The
        // arrow cache expects gate bases on the ground and a separate rise.
        arrows.name=road.name;
        arrows.gates=road.gates;
        arrows.preview.reserve(road.gates.size());
        for (auto& gate:arrows.gates) {
            arrows.preview.push_back(gate.pos);
            const double ground=world.ride_elevation(gate.pos.x,gate.pos.z)+kRoadY;
            gate.rise=std::max(0.,gate.pos.y-ground);
            gate.pos.y-=gate.rise;
        }
    }
    // Return true when we have local directions. For the trip to the
    // entrance, use the normal road network planner.
    bool update(CityMap& city,const Exploration::Section& road,Vec3 pos,std::size_t next) {
        const auto& gates=road.gates;
        const auto delta=[](Vec3 a,Vec3 b){ return Vec3{a.x-b.x,a.y-b.y,a.z-b.z}; };
        const auto project=[](Vec3 a,Vec3 b){ return a.x*b.x+a.z*b.z; };
        if (next>=gates.size()) return false;
        station=int(next);
        if (riding!=(next!=0)) {
            riding=next!=0;
            retry=!riding;
            city.destination=riding ? gates.back().pos : gates.front().pos;
            city.destination_name=riding ? road.name : "路段入口  "+road.name;
        }
        path.line.clear();
        hint={};
        if (!next) {
            status=retry ? "返回入口" : "";
            const auto& g=gates.front();
            const auto offset=delta(pos,g.pos);
            if (std::abs(offset.y)>=1.05 || std::hypot(offset.x,offset.z)>8) return false;
            if (project(offset,g.forward)>0 || std::abs(project(offset,g.side))>g.half_width) {
                status="调整方向";
                hint="绕回起点，顺向骑入";
                const Vec3 before{g.pos.x-6*g.forward.x,g.pos.y,g.pos.z-6*g.forward.z};
                path.line={pos,before,g.pos};
                path.heading=std::atan2(before.z-pos.z,before.x-pos.x);
                path.distance=std::hypot(before.x-pos.x,before.z-pos.z);
                return true;
            }
            status="路段入口";
            hint="沿箭头骑入，无需停车";
        } else status="沿路骑行";
        path.line.push_back(pos);
        path.distance=0;
        for (std::size_t i=next;i<gates.size();++i) {
            const auto d=delta(gates[i].pos,path.line.back());
            path.distance+=std::hypot(d.x,d.z);
            path.line.push_back(gates[i].pos);
        }
        // Look through a nearby station instead of swinging toward its
        // centre as the front wheel crosses on one side of the lane.
        const auto& gate=gates[next];
        auto dir=delta(gate.pos,pos);
        if (project(dir,gate.forward)<3)
            dir=next+1<gates.size() ? delta(gates[next+1].pos,pos) : gate.forward;
        path.heading=std::atan2(dir.z,dir.x);
        return true;
    }
};

// Snapshot only while the map is open. Discovery and its gates are owned by
// the active RacePrep. Never attach exploration to a free-placed map pin.
struct ExplorationMap {
    enum Filter { Nearby, Unknown, Known, All };
    struct Row {
        int index;
        double distance;
        bool discovered;
        std::optional<double> road_distance;
    };
    static constexpr int candidate_limit=6;
    std::vector<Row> items;
    std::vector<int> nearby;
    bool by_road=false;
    bool can_remember=false;
    int remembered=-1;
    std::vector<int> matches;
    int filter=Nearby, cursor=0, found=0;
    CityMap::Point previous_center{};
    float previous_zoom=1;
    int previous_selected=-1;
    std::optional<CityMap::Point> previous_pin;

    const Row* current() const {
        return cursor>=0 && cursor<int(matches.size()) ? &items[matches[cursor]] : nullptr;
    }
    int choice() const { return current() ? current()->index : -1; }
    void focus(CityMap& map,const Exploration& data, int next) {
        if (matches.empty()) return;
        cursor=(next+int(matches.size()))%int(matches.size());
        const auto& s=data.sections()[choice()];
        const auto& p=s.gates[s.gates.size()/2].pos;
        map.center={float(p.x),float(p.z)};
        const float span=std::max(map.hi.x-map.lo.x,map.hi.y-map.lo.y);
        map.zoom=std::clamp(float(span/std::max(140.,s.features.length*2.4)),1.6f,12.f);
        map.folded=false;
        map.fingers.clear();
        map.last_tap_ns=0;
    }
    void apply(CityMap& map,const Exploration& data, int next, bool center=true) {
        filter=(next+4)%4;
        cursor=0;
        matches.clear();
        if (filter==Nearby) matches=nearby;
        else for(int i=0;i<int(items.size());++i) {
            if (filter==All || items[i].discovered==(filter==Known)) matches.push_back(i);
        }
        if(center) focus(map,data,0);
    }
    // Compute only on opening. Do not modify the active destination or
    // compare a fallback straight-line distance against a planned route.
    void recommend(MapWorldQuery& world,const WorkshopNetwork* graph,const Exploration& data,const Rider& rider) {
        nearby.clear();
        ActivitySession preview;
        for (int i=0;i<int(items.size()) && int(nearby.size())<candidate_limit;++i) {
            auto& row=items[i];
            if (row.discovered) continue;
            nearby.push_back(i);
            if (!graph) continue;
            const auto& goal=data.sections()[row.index].gates.front().pos;
            preview.guide_to(rider,world,graph,goal);
            const auto& guide=preview.guide();
            if (!guide.line.empty()) row.road_distance=guide.distance;
        }
        by_road=!nearby.empty() && std::all_of(nearby.begin(),nearby.end(),[&](int i){
            return items[i].road_distance.has_value();
        });
        if (by_road) std::stable_sort(nearby.begin(),nearby.end(),[&](int a,int b){
            return *items[a].road_distance<*items[b].road_distance;
        });
        if (nearby.size()>3) nearby.resize(3);
    }
    void open(CityMap& map,const Exploration& data,const ActivityProgress& progress,const Rider& rider,
              MapWorldQuery& world,const WorkshopNetwork* graph,
              std::optional<std::string_view> saved={}) {
        can_remember=saved.has_value();
        remembered=-1;
        previous_center=map.center;
        previous_zoom=map.zoom;
        // Locate, overview and gestures can clear the navigation selection.
        previous_selected=map.selected;
        previous_pin=map.pin;
        map.popup=CityMap::Popup::None;
        map.exploring=true;
        map.folded=false;
        map.fingers.clear();
        map.last_tap_ns=0;
        map.probe.reset();
        items.clear();
        found=0;
        int i=0;
        for(const auto& section:data.sections()) {
            if (saved && section.id==*saved) remembered=i;
            const auto p=section.gates.front().pos;
            const bool known=data.discovered(progress,section);
            found+=known;
            const auto& pos=rider.position;
            items.push_back({i++,std::hypot(pos.x-p.x,pos.z-p.z,pos.y-p.y),known,{}});
        }
        std::stable_sort(items.begin(),items.end(),[](const auto& a,const auto& b){return a.distance<b.distance;});
        recommend(world,graph,data,rider);
        apply(map,data,found==int(items.size())?All:Nearby);
        if(items.empty()) map.command(CityMap::Overview);
    }
    void show(CityMap& map,const Exploration& data,int index) {
        auto it=std::find_if(items.begin(),items.end(),[&](const auto& item){return item.index==index;});
        if (it==items.end()) return;
        apply(map,data,All,false);
        focus(map,data,int(it-items.begin()));
    }
    void close(CityMap& map) const {
        map.exploring=false;
        map.center=previous_center;
        map.zoom=previous_zoom;
        map.selected=previous_selected;
        map.pin=previous_pin;
        map.fingers.clear();
        map.probe.reset();
        map.last_tap_ns=0;
    }
    // Resolve overlapping decks and opposite lanes to individual directed
    // entries. Repeated picks of the same line cycle the tied candidates.
    void pick(CityMap& map,const Exploration& data) {
        if(!map.probe) return;
        const auto p=*map.probe;
        map.probe.reset();
        double best=map.probe_radius;
        std::vector<int> hits;
        for(int i=0;i<int(items.size());++i) {
            const auto& gates=data.sections()[items[i].index].gates;
            double distance=INFINITY;
            for(std::size_t j=1;j<gates.size();++j) {
                const auto a=gates[j-1].pos,b=gates[j].pos;
                const double dx=b.x-a.x,dz=b.z-a.z;
                const double t=std::clamp(((p.x-a.x)*dx+(p.y-a.z)*dz)/std::max(.0001,dx*dx+dz*dz),0.,1.);
                distance=std::min(distance,std::hypot(p.x-a.x-t*dx,p.y-a.z-t*dz));
            }
            if(distance>map.probe_radius || distance>best+.25) continue;
            if(distance<best-.25) hits.clear();
            best=std::min(best,distance);
            hits.push_back(i);
        }
        if(hits.empty()) return;
        auto hit=std::find_if(hits.begin(),hits.end(),[&](int i){return items[i].index==choice();});
        const int selected=(hit==hits.end() || ++hit==hits.end()) ? hits.front() : *hit;
        if(std::find(matches.begin(),matches.end(),selected)==matches.end()) apply(map,data,All,false);
        cursor=int(std::find(matches.begin(),matches.end(),selected)-matches.begin());
        map.folded=false;
    }
};
}
