#pragma once

#include "app/exploration_map.hpp"
#include "world/roadside.hpp"
#include <array>

namespace forzero {

// Resolve only the selected map item. A link opens an existing preparation
// screen, never moves the rider, starts a race or grants a discovery.
struct RideLinks {
    enum Kind { Trial, Delivery, Road };
    struct Row {
        Kind kind;
        int index;
        std::string name, note;
    };
    std::array<Row,3> rows{};
    std::string title;
    int count=0,cursor=0,selection=-1;
    bool exploring=false,open=false,near_rider=false;

    static double nearby(Vec3 a,Vec3 b) {
        return std::abs(a.y-b.y)<1.05 ? std::hypot(a.x-b.x,a.z-b.z) : INFINITY;
    }

    void update(MapWorldQuery& world,const CityMap& city,const ExplorationMap& survey,
                const Exploration& roads,const ActivityProgress& progress,std::span<const OfficialCourse> courses,
                Vec3 rider) {
        int index=city.exploring?survey.choice():city.pin?-1:city.selected;
        // The minimap already names a nearby entrance. Offer that place on
        // the full map without selecting anything or changing navigation.
        const bool around=!city.exploring && index<0 && !city.pin && !city.destination && !city.filter;
        if(around) {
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
        }
        if(selection==index && exploring==city.exploring && near_rider==around) return;
        *this={};
        near_rider=around;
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
            if(point.kind==CityLabel::Road) return;
            title=point.name;
            location={point.x,point.radius>0?point.y:world.ride_elevation(point.x,point.z)+kRoadY,point.z};
            if(point.kind==CityLabel::Landmark) {
                for(int i=0;i<int(sites.size());++i) if(sites[i].id==point.id) { site=i; break; }
            }
            double best=42.;
            for(int i=0;i<int(sections.size());++i) {
                const auto& road=sections[i];
                const double d=nearby(location,road.gates.front().pos);
                if(d<best) { best=d; entry=i; }
            }
        }
        double closest=24.;
        for(int i=0;i<int(courses.size());++i) {
            const auto& c=courses[i];
            const auto& r=c.route;
            if(c.laps!=1 || r.map_revision!=world.map_revision() || r.campus!=world.campus()) continue;
            if(segment) {
                if((course<0 || r.length_m<courses[course].route.length_m) && Exploration::follows(world,r,*segment))
                    course=i;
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
        if(course>=0) {
            const auto& r=courses[course].route;
            rows[count++]={Trial,course,r.name,std::string(segment?"经过本段":"附近有检查门")+
                           (r.reversed?"    反向":"    正向")+"    "+std::to_string(int(std::round(r.length_m)))+" 米"};
        }
        if(site>=0) rows[count++]={Delivery,site,std::string(sites[site].name),segment?"路旁的送达点":"指定这里为送达点"};
        if(entry>=0) {
            const auto& road=sections[entry];
            rows[count++]={Road,entry,road.name,std::string(roads.discovered(progress,road)?"已发现":"未发现")+
                "    入口距此 "+std::to_string(int(std::round(nearby(location,road.gates.front().pos))))+" 米"};
        }
    }
};
} // namespace forzero
