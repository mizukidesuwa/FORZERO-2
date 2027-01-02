#pragma once

#include "app/exploration_map.hpp"
#include "race/activities.hpp"
#include "world/roadside.hpp"
#include <algorithm>
#include <vector>

namespace forzero {

// Resolve only the selected map item. A link opens an existing preparation
// screen, never moves the rider, starts a race or grants a discovery.
struct RideLinks {
    enum Kind { Trial, Delivery, Road, Priority, Destination };
    struct Row {
        Kind kind;
        int index;
        std::string name, note;
    };
    std::vector<Row> rows;
    static constexpr int page_size=3;
    int size() const { return int(rows.size()); }
    bool orders() const { return !rows.empty() && rows.front().kind==Priority; }
    int pages() const { return (size()+page_size-1)/page_size; }
    int page() const { return cursor/page_size; }
    void turn_page(int direction) {
        if(!open || pages()<2) return;
        cursor=std::clamp(page()+direction,0,pages()-1)*page_size;
    }
    std::string title;
    int cursor=0,selection=-1;
    bool exploring=false,open=false,near_rider=false,at_stop=false;

    static double nearby(Vec3 a,Vec3 b) {
        return std::abs(a.y-b.y)<1.05 ? std::hypot(a.x-b.x,a.z-b.z) : INFINITY;
    }

    static std::string distances(Vec3 from,Vec3 to,const CourierGuide& guide) {
        const auto direct=std::hypot(to.x-from.x,to.z-from.z);
        std::string note="直线 "+std::to_string(std::lround(direct))+" 米";
        if(!guide.line.empty())
            note="沿路约 "+std::to_string(std::lround(guide.distance))+" 米    "+note;
        return note;
    }

    void update(MapWorldQuery& world,const CityMap& city,const ExplorationMap& survey,
                const Exploration& roads,const ActivityProgress& progress,std::span<const OfficialCourse> courses,
                const Rider& vehicle,const WorkshopNetwork* graph) {
        const auto rider=vehicle.position;
        const auto speed=std::hypot(vehicle.speed,vehicle.lateral_speed);
        int index=city.exploring?survey.choice():city.pin?-1:city.selected;
        // The minimap already names a nearby entrance. Offer that place on
        // the full map without selecting anything or changing navigation.
        const bool around=!city.exploring && index<0 && !city.pin && !city.destination && !city.filter;
        if(around && city.at_stop(world,city.last_stop,rider,speed)) index=city.last_stop;
        if(around && index<0) {
            const auto sites=roadside_landmarks(world.campus(),world.map_revision());
            const auto* site=nearest_roadside_landmark(sites,rider.x,rider.z);
            const bool by_site=site && std::abs(site->y-rider.y)<1.05;
            double best=INFINITY;
            for(int i=0;i<int(city.labels.size());++i) {
                const auto& p=city.labels[i];
                if(by_site && p.kind==CityLabel::Landmark && p.id==site->id) { index=i; break; }
                // Inside an overlook's actual arrival area the rider can
                // continue along a nearby route even without a courier site.
                if(p.kind!=CityLabel::Viewpoint) continue;
                const auto d=nearby(rider,{p.x,p.y,p.z});
                if(d<=p.radius && d<best) { best=d; index=i; }
            }
            if(index<0) for(int i=0;i<int(city.labels.size());++i) {
                const auto& p=city.labels[i];
                if(!p.offers_stop()) continue;
                const auto target=city.stop_target(i);
                if(std::abs(target.x-rider.x)>p.radius || std::abs(target.z-rider.z)>p.radius) continue;
                const auto d=nearby(rider,target);
                if(d<best && city.at_stop(world,i,rider,speed)) { best=d; index=i; }
            }
        }
        const bool here=!city.exploring && city.at_stop(world,index,rider,speed);
        if(selection==index && exploring==city.exploring && near_rider==around && here==at_stop) return;
        *this={};
        near_rider=around;
        at_stop=here;
        exploring=city.exploring;
        if(index<0) return;
        selection=index;
        const auto sites=roadside_landmarks(world.campus(),world.map_revision());
        const auto& sections=roads.sections();
        const Exploration::Section* segment=nullptr;
        Vec3 location{};
        int site=-1,course=-1,entry=-1;
        if(exploring) {
            if(index>=int(sections.size())) return;
            segment=&sections[index];
            title=segment->name;
            double best=24.;
            for(int i=0;i<int(sites.size());++i) {
                const auto& p=sites[i];
                for(const auto& gate:segment->gates) {
                    const double d=nearby(gate.pos,{p.x,p.y,p.z});
                    if(d<best) { best=d; site=i; }
                }
            }
        } else {
            if(index>=int(city.labels.size())) return;
            const auto& point=city.labels[index];
            if(point.kind==CityLabel::Road || point.access==CityLabel::NoStop) return;
            title=point.name;
            location=here ? city.stop_target(index) : point.target(&world);
            if(point.kind==CityLabel::Landmark) {
                for(int i=0;i<int(sites.size());++i) if(sites[i].id==point.id) { site=i; break; }
            }
            double best=here?220.:42.;
            double new_distance=here?180.:0.;
            int unvisited=-1;
            for(int i=0;i<int(sections.size());++i) {
                const auto& road=sections[i];
                const double d=nearby(location,road.gates.front().pos);
                if(d<best) { best=d; entry=i; }
                if(d<new_distance && !roads.discovered(progress,road)) { new_distance=d; unvisited=i; }
            }
            if(unvisited>=0) entry=unvisited;
        }
        auto add_course=[&](int i) {
            const auto& r=courses[i].route;
            rows.push_back({Trial,i,r.name,std::string(segment?"同向经过本段":"附近有检查门")+
                "    全程 "+std::to_string(int(std::round(r.length_m)))+" 米"});
        };
        double closest=24.;
        for(int i=0;i<int(courses.size());++i) {
            const auto& c=courses[i];
            const auto& r=c.route;
            if(c.laps!=1 || r.map_revision!=world.map_revision() || r.campus!=world.campus()) continue;
            if(segment) {
                if(Exploration::follows(world,r,*segment)) add_course(i);
            } else if(!c.reverse) {
                for(const auto& gate:r.gates) {
                    const auto& p=gate.pos;
                    const double d=nearby(location,{p.x,p.y+gate.rise,p.z});
                    if(d<closest || (d==closest && course>=0 && r.length_m<courses[course].route.length_m)) {
                        closest=d;
                        course=i;
                    }
                }
            }
        }
        if(course>=0) add_course(course);
        if(segment && rows.size()>1) {
            // Keep the previous shortest match first, including catalogue order on ties.
            std::sort(rows.begin(),rows.end(),[&](const Row& a,const Row& b) {
                const double x=courses[a.index].route.length_m,y=courses[b.index].route.length_m;
                return x==y?a.index<b.index:x<y;
            });
        }
        if(site>=0) {
            // A nearby delivery stays on page one even on popular shared roads.
            rows.insert(rows.begin()+std::min(1,size()),Row{Delivery,site,std::string(sites[site].name),
                        segment?"路旁的送达点":"指定这里为送达点"});
        }
        if(entry>=0) {
            const auto& road=sections[entry];
            rows.push_back({Road,entry,road.name,std::string(roads.discovered(progress,road)?"已发现":"未发现")+
                "    入口距此 "+std::to_string(int(std::round(nearby(location,road.gates.front().pos))))+" 米"});
        }
        if(at_stop) {
            // Offer a different outdoor destination a short ride away.
            // Prefer a usable place, landmark or viewpoint over another lot.
            int next=-1, fallback=-1;
            double best=INFINITY,nearest=INFINITY;
            for(int i=0;i<int(city.labels.size());++i) {
                const auto& p=city.labels[i];
                const bool visit=p.kind==CityLabel::Venue || p.kind==CityLabel::Landmark ||
                                 p.kind==CityLabel::Viewpoint || p.access==CityLabel::Service;
                if((!visit && !p.has_stop()) || p.name==title) continue;
                const auto target=p.target(&world);
                const double d=std::hypot(location.x-target.x,location.z-target.z);
                if(d<75) continue;
                // Hilly and sparsely labelled streets may have no nearby
                // stop on this level. A separate ride can cross levels.
                if(visit && d<nearest) { fallback=i; nearest=d; }
                if(d>650 || std::abs(location.y-target.y)>=1.05) continue;
                const double cost=d+(visit?0:220);
                if(cost<best) { next=i; best=cost; }
            }
            if(next<0) next=fallback;
            if(next>=0) {
                // Resolve the same entrance and final leg as Navigate, once
                // per menu selection, without changing the rider's guide.
                CityMap preview;
                preview.labels=city.labels;
                preview.selected=next;
                preview.command(CityMap::Navigate,&world);
                if(!preview.destination) return;
                ActivitySession route;
                route.guide_to(vehicle,world,graph,*preview.destination,preview.building_approach,preview.stop_radius());
                const auto& p=city.labels[next];
                const char* type=p.kind==CityLabel::Landmark?"地标":p.kind==CityLabel::Viewpoint?"观景点":
                    p.kind==CityLabel::Venue || p.access==CityLabel::Service?"可停靠互动":"室外停靠点";
                rows.push_back({Destination,next,std::string(p.name),std::string(type)+"    "+
                    distances(rider,*preview.destination,route.guide())});
            }
        }
    }
};
} // namespace forzero
