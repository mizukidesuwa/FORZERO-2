#pragma once

#include "race/exploration.hpp"
#include "world/city_map.hpp"
#include <algorithm>
#include <cmath>

namespace forzero {

// Snapshot only while the map is open. Discovery and its gates are owned by
// the active RacePrep. Never attach exploration to a free-placed map pin.
struct ExplorationMap {
    enum Filter { Nearby, Unknown, Known, All };
    struct Row { int index; double distance; bool discovered; };
    std::vector<Row> items;
    std::vector<int> matches;
    int filter=Nearby, cursor=0, found=0;
    CityMap::Point previous_center{};
    float previous_zoom=1;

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
        for(int i=0;i<int(items.size());++i) {
            const auto& row=items[i];
            if (filter==All || row.discovered==(filter==Known)) matches.push_back(i);
            if (filter==Nearby && matches.size()==3) break;
        }
        if(center) focus(map,data,0);
    }
    void open(CityMap& map,const Exploration& data,const ActivityProgress& progress,Vec3 rider) {
        previous_center=map.center;
        previous_zoom=map.zoom;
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
            const auto p=section.gates.front().pos;
            const bool known=data.discovered(progress,section);
            found+=known;
            items.push_back({i++,std::hypot(rider.x-p.x,rider.z-p.z,rider.y-p.y),known});
        }
        std::stable_sort(items.begin(),items.end(),[](const auto& a,const auto& b){return a.distance<b.distance;});
        apply(map,data,found==int(items.size())?All:Nearby);
        if(items.empty()) map.command(CityMap::Overview);
    }
    void close(CityMap& map) const {
        map.exploring=false;
        map.center=previous_center;
        map.zoom=previous_zoom;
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
