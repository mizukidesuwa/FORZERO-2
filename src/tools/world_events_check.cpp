#include "engine/world_events.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

using namespace forzero::world_events;

static void require(bool ok,const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}
int main() {
    constexpr std::array starts{20,400,900};
    constexpr std::array history{Clock{0,1439,2},Clock{12,23,0},Clock{40,520,0}};
    require(band(minute_at(history,.49),starts)==3 && minute_at(history,.5)==0 &&
        band(minute_at(history,10.5),starts)==1,"midnight and boundary");
    require(minute_at(history,38)==23 && minute_at(history,40)==520 &&
        minute_at(history,.5)==0 && band(minute_at({},4),starts)==-1,"pause, edit and rewind");
    const Footprint site{{2,1},4};
    constexpr Preset repeat{12,3};
    const auto first=evaluate(true,repeat,5,5,site,{},{});
    const std::array busy{first.lease};
    require(first.phase==Phase::Started && evaluate(true,repeat,5,6,site,first.lease,{}).phase==Phase::Continuing,
        "duplicate trigger");
    require(evaluate(true,repeat,6,7,{{5,1},2},{},busy).phase==Phase::Blocked &&
        evaluate(true,repeat,6,8,{{5,1},2},{},busy).phase==Phase::Started,"conflict and expiry");
    require(evaluate(true,repeat,5,8,site,first.lease,{}).phase==Phase::Released &&
        evaluate(false,repeat,5,6,site,first.lease,{}).phase==Phase::Released &&
        evaluate(true,repeat,5,17,site,first.lease,{}).phase==Phase::Started,"retire, off and next cycle");
    require(!active({0,3},0,0) && !active({4,2},0,NAN) && active({4,2},1,-3)->age==0,"invalid and negative");
    Candidate item{3,site,1.5,2,.03,.07,true};
    const std::array keep{Footprint{{1,1},1}};
    const std::array views{Corridor{{-10,3},{10,3},.5}};
    require(select(1,1,item,{},{})==Selection::Accepted &&
        select(1,4,item,{},{})==Selection::Incompatible &&
        select(1,0,item,{},{})==Selection::Missing &&
        select(2,2,item,{},{})==Selection::Unsupported,"place types and version");
    require(select(1,2,item,keep,{})==Selection::Obstructed &&
        select(1,2,item,{},views)==Selection::Obstructed,"overlap and sightline");
    item.headroom=1.1;
    require(select(1,1,item,{},{})==Selection::Obstructed,"clearance");
    std::cout<<"[PASS] Event windows, occupancy, clocks and place selection\n";
}
