#pragma once
#include "core/math.hpp"
#include <array>
#include <span>

namespace forzero::arcade {
// FORZERO-6 src/data/whut-arcade.js. Each hand has an independent time offset.
struct Pad { double y,z; };
struct Frame { double time; int left,right; };
#include "race/venue_beats.inc"
struct Hit { int pad; double age; };
struct Pose {
    std::array<Vec3,2> hands{};
    double weight=0,dip=0,turn=0,look=0,phone=0;
    std::array<Hit,2> hits{};
    int count=0;
};
inline auto frames(bool second) {
    return second ? std::span<const Frame>(encore) : std::span<const Frame>(opening);
}
inline double offset(bool second,int side) { return (side==1)!=second?.18:0; }
inline int pad_id(const Frame& f,int side,bool partner) {
    const auto id=side<0?f.left:f.right;
    return partner && id==-2 ? (side<0?3:4) : id;
}
inline double ease(double x) {
    x=clamp(x,0,1);
    return x*x*(3-2*x);
}
inline Pose pose(double t,bool replay,bool partner=false) {
    const bool second=replay!=partner;
    const auto track=frames(second);
    Pose p;
    p.phone=partner?0:ease((t-16.4)/1.04);
    for (int side:{-1,1}) {
        const double when=t-offset(second,side);
        auto grip=[&](int id)->Vec3 {
            if(id==-1)return {.163,.807,.223*side};
            if(id==-2)return {.39,1.38,.516*side};
            return {.618-.045,pads[id].y,pads[id].z};
        };
        std::size_t i=0;
        while(i+1<track.size() && track[i+1].time<=when)++i;
        const auto& a=track[i];
        const auto& b=track[std::min(i+1,track.size()-1)];
        const double f=&a==&b ? 0 : clamp((when-a.time-.045)/(b.time-a.time-.075),0,1);
        const int pad=pad_id(a,side,partner),next=pad_id(b,side,false);
        const auto u=grip(pad),v=grip(pad_id(b,side,partner));
        auto blend=[](Vec3 a,Vec3 b,double f)->Vec3 {return {mix(a.x,b.x,f),mix(a.y,b.y,f),mix(a.z,b.z,f)};};
        auto point=blend(u,v,ease(f));
        const bool sweep=pad_id(a,side,false)>=0 && next>=0 && signum(u.z)!=signum(v.z);
        point.x-=std::sin(f*kPi)*(sweep?.028:.135);
        if(sweep)point.y+=(side<0?.11:-.1)*std::sin(f*kPi);
        if(pad>=0 && std::abs(pad-next)==1 && !sweep) {
            const double dy=point.y-1.355,r=.42/std::hypot(dy,point.z);
            point={.618-.045,1.355+dy*r,point.z*r};
        }
        if(pad>=0 && when-a.time<.26 && std::hypot(point.x-u.x,point.y-u.y,point.z-u.z)<.049)
            p.hits[p.count++]={pad,when-a.time};
        p.hands[side>0]=partner?blend(point,{.15,.87,.24*side},ease((t-16.55)/1.1))
            :blend(point,side>0?Vec3{.29,1.228,.329}:Vec3{.10,.8,-.2},p.phone);
    }
    p.weight=(p.hands[0].z+p.hands[1].z)*.24+.025*std::sin(t*3.8);
    p.dip=.018+.018*std::cos(t*5.6)+.063*ease((t-13.7)/.6)*(1-ease((t-14.3)/.73));
    p.turn=-p.weight*1.6-.63*p.phone+(partner?.67*ease((t-17.8)/1.1):0);
    p.look=-.17*std::cos(t*3)-.63*p.phone;
    return p;
}

// Crossing a time interval counts a contact once even on a slow frame.
// The other cabinet and the deliberate miss never trigger a sound.
inline void cues(bool second,double before,double after,auto play) {
    for(auto f:frames(second))for(int side:{-1,1}) {
        const double time=f.time+offset(second,side);
        if(time>before && time<=after && pad_id(f,side,false)>=0)play(false);
    }
    if(before<16.4 && after>=16.4)play(true);
}
} // namespace forzero::arcade
