#pragma once
#include <array>
#include <cmath>
#include <string_view>

namespace forzero::room_rules {

// FORZERO-6 src/data/district-scenes.cjs, district-rules.cjs (revision 1).
struct DistrictZone {
    const char *id,*name;
    double x,z,radius;
};
struct DistrictScene {
    const char *map,*revision,*course;
    double x,z,heading;
    std::array<DistrictZone,4> zones; // Trigger pair, then exit pair.
};
inline constexpr DistrictScene districts[]={
    {"shunde2","2.6.6fork-b7","shunde2-lake",0,-14,-3.141592653589793,{{
        {"1","栖霭西堤弯",-108,106,10},
        {"2","槿港引道",210,13,10},
        {"A","苇汐桥口",399,90,10},
        {"B","栖霭西堤北口",-78,285,10},
    }}},
    {"gdut","gdut-1","tuanknot",381.6,6.36,0,{{
        {"1","教学中路",468.52,-114.48,9},
        {"2","勤奋广场南路",468.52,89.04,9},
        {"A","教学西廊",235.32,-114.48,9},
        {"B","工学三号馆",610.56,169.6,9},
    }}},
    {"zzu","zzu-1","heyuan",62.1,4.05,-1.5707963267948966,{{
        {"1","毓秀路",66.15,-87.75,9},
        {"2","元和广场",178.2,12.15,9},
        {"A","岁寒桥",-85.05,-183.6,9},
        {"B","凌波桥东",-109.35,101.25,9},
    }}},
    {"whut","whut-1","lake-ring",399.84,-10.88,0.16,{{
        {"1","鉴湖东门",497.76,5.44,9},
        {"2","鉴湖站",242.08,-35.36,9},
        {"A","北院球场",380.8,-227.12,10},
        {"B","鉴湖大门",365.84,121.04,9},
    }}},
    {"yuehai","yuehai-p6","wenshan",-61.9,33.7,2.99,{{
        {"1","文山湖北岸",-175.3,49.5,10},
        {"2","南馆东路口",49.2,12.8,10},
        {"A","杜鹃山西坡",-109.4,165.5,10},
        {"B","汇智楼东",153.3,-24.7,10},
    }}},
    {"bloomsbury","bloomsbury-p6","quad",25.8,170.2,-0.584,{{
        {"1","UCL 主门",-107,-27.6,10},
        {"2","戈登广场",125.2,10.4,10},
        {"A","亨特利街",-116.3,114,10},
        {"B","马利特街",123.5,188.5,10},
    }}},

};
inline const DistrictScene* district_scene(std::string_view map,std::string_view revision) {
    for (const auto& d:districts) if (d.map==map && d.revision==revision) return &d;
    return nullptr;
}
constexpr int district_lead=4000,district_limit=85000,clue_ms=3000;
constexpr double reveal_distance=28,catch_distance=3.2;
struct DistrictRound {
    int runner=-1,trigger=-1,at=0,exit=-1,winner=-1;
    bool sample(const DistrictScene& scene,double x,double z,int t) {
        if (t<0 || t>=district_limit || exit>=0) return false;
        const int first=trigger<0?0:2;
        for (int i=first;i<first+2;++i) {
            const auto& zone=scene.zones[i];
            if (std::hypot(x-zone.x,z-zone.z)>zone.radius) continue;
            if (i<2) { trigger=i; at=t; }
            else exit=i;
            return true;
        }
        return false;
    }
};
} // namespace forzero::room_rules
