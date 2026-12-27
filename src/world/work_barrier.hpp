#pragma once
#include "world/traffic_flow.hpp"
#include "sim/breakable.hpp"
#include <stdexcept>

namespace forzero::works {
// Stable content IDs are separate from the render pack order.
inline const joint::Stack& preset(WorkType type) {
    static const joint::Stack s({{.24,.08,.69},4,.69,.032,{.025,.36}},
                                {{.065,.39,.76},3,.42,.024,{.08,.23}},
                                {10.5,18,3,4.5});
    // Matching envelope isolates ballast, sole, face and joint response.
    static const joint::Stack weighted({{.24,.08,.69},15,.82,.045,{.015,.46}},
                                       {{.065,.39,.76},3,.46,.028,{.035,.28}},
                                       {65,110,19,28});
    switch (type) {
    case WorkType::Panel: return s;
    case WorkType::Ballast: return weighted;
    }
    throw std::invalid_argument("Unsupported work facility");
}
inline int cycle(const TrafficActor& a,double time) {
    if (a.work_site>=0)
        if (auto v=a.calendar->sites[a.work_site].retained(time)) return v->cycle;
    return int(std::floor((time+a.start)/a.schedule->period));
}
inline TrafficPose anchor(const TrafficActor& a,TrafficPose p) {
    // Inside safe_site's straight approach. Leave the tail marker and
    // the original four-metre test approach untouched.
    double d=a.at-10;
    auto x=a.path->along(d),f=a.path->forward(d);
    p.point={x.x-f.z*a.offset,0,x.z+f.x*a.offset};
    p.forward=f;
    return p;
}
inline rigid::Body placed(const TrafficPose& p,WorldQuery& world,const joint::Stack& s) {
    return light::place(s.whole,traffic_ground(world,p.point),p.forward);
}
inline rigid::Body piece(const WorkAssembly& g,int i,const joint::Stack& s) {
    return g.broken?g.bodies[i]:s.child(g.bodies[0],i);
}
inline const TrafficResponses::WorkTrack& track_for(const TrafficActor& a) {
    for (const auto& track:a.responses->works) if (track.id==a.index) return track;
    throw std::logic_error("Missing work track");
}
inline const TrafficResponses::WorkPose* sample(const TrafficActor& a,double time) {
    const auto& track=track_for(a);
    int tick=int(std::lround(time*TrafficResponses::hz));
    auto& h=track.poses;
    auto it=std::upper_bound(h.begin(),h.end(),tick,[](int t,const auto& p){return t<p.tick;});
    if (it!=h.begin() && (--it)->cycle==cycle(a,time)) return &*it;
    return nullptr;
}
struct Sweep {
    Rider* rider;
    Vec3 from,to;
    double c,h,kg,radius;
    bool collide;
};
void advance(WorkState&,TrafficResponses&,const std::vector<TrafficActor>&,Rider&,WorldQuery&,
             std::span<const Sweep>,double time,double dt,double gravity,NearTraffic* cars=nullptr);
}
