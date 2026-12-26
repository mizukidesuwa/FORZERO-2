#pragma once

#include "world/traffic.hpp"
#include <string_view>

namespace forzero::cars {
// Body dimensions in metres. Front is +X. Roof endpoints and the foot of
// each windscreen are fractions of the half length, measured from centre.
enum Style { Sedan, Crossover, Van, Hatch, Saloon, Estate, Utility, People, Pickup, Coupe, Count };
struct Body {
    const char* name;
    double height, belt, wheel, axle, back, roof_back, roof_front, front;
    std::array<int,6> paints;
};
inline constexpr Body bodies[Count]{
    {"sedan",  1.42,.84,.292,.616,-.71,-.39,.245,.64,{0,1,2,3,4,5}},
    {"suv",    1.65,.96,.329,.630,-.91,-.75,.302,.68,{0,2,3,6,7,8}},
    {"van",    1.94,1.02,.315,.661,-.94,-.913,.501,.84,{0,1,4,9,10,11}},
    {"hatch",  1.47,.86,.285,.647,-.923,-.72,.185,.65,{0,4,6,7,10,12}},
    {"saloon", 1.46,.89,.301,.601,-.62,-.405,.23,.551,{1,2,3,5,8,13}},
    {"estate", 1.49,.87,.302,.622,-.95,-.80,.215,.61,{0,1,2,5,6,13}},
    {"4x4",    1.79,1.04,.355,.645,-.932,-.88,.278,.47,{2,3,5,8,9,11}},
    {"mpv",    1.73,.94,.309,.663,-.944,-.86,.402,.81,{0,1,3,5,9,13}},
    {"pickup", 1.68,.96,.337,.653,-.26,-.22,.272,.59,{0,2,4,8,9,11}},
    {"coupe",  1.24,.746,.291,.606,-.79,-.25,.122,.595,{2,4,6,7,10,12}}
};
// Packed sRGB fits exactly in a 32-bit float. Zero is reserved for unpainted traffic.
inline constexpr unsigned palette[]{
    0xecece5,0xb5bdc2,0x495461,0x232932,0xac3730,0x284566,0x327dac,
    0x2c716f,0x48594c,0xd0b995,0xf3ad32,0x985433,0xe66b39,0x622e40
};
using Mix=std::array<unsigned,Count>;
// One hundred shares per row. Only ordinary passenger traffic is varied.
inline constexpr Mix campus{27,20,4,17,10,6,4,10,1,1};
inline constexpr Mix arterial{22,23,12,6,13,5,6,6,6,1};
inline constexpr Mix london{12,13,10,27,6,21,3,5,2,1};
inline constexpr Mix local{24,19,7,15,9,9,6,7,3,1};

struct Finish {
    int mesh=-1;
    unsigned paint=0;
    double height=0;
};
inline Finish finish(const TrafficActor& a,std::size_t ordinal,std::string_view city) {
    // Some sightseeing shuttles are historically labelled "car". Only the
    // two passenger footprints qualify, never service or signalling actors.
    if (a.kind!="car" || a.role!=TrafficActor::None || a.signal>=0) return {};
    const bool large=a.half_l==2.25 && a.half_w==.96;
    if (!large && !(a.half_l==2 && a.half_w==.84)) return {};
    const auto& weights=city=="bloomsbury" ? london : large ? arterial : a.schedule ? campus : local;
    // Formation order, launch phase and model are stable even on legacy replays
    // without contact indices. Never consume the simulation's random stream.
    std::uint32_t key=(std::uint32_t(ordinal)+1)*0x9e3779b9u ^ std::uint32_t(a.model)*0x85ebca6bu;
    key^=std::uint32_t(std::llround(a.start*16))*0xc2b2ae35u;
    key^=key>>16; key*=0x7feb352du; key^=key>>15; key*=0x846ca68bu; key^=key>>16;
    unsigned ticket=key%100;
    int i=0;
    while (i<Count-1 && ticket>=weights[i]) ticket-=weights[i++];
    const auto& b=bodies[i];
    return {i+(large?Count:0),palette[b.paints[(key>>16)%b.paints.size()]],b.height+.036};
}
} // namespace forzero::cars
