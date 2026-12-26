#pragma once
#include "sim/planar_contact.hpp"

namespace forzero::contact {

// End pose and translation over one step. Axes are unit length, with
// rotation sampled at the end of the step. No route or material policy.
struct SweepBox {
    Vec2 center, forward, travel;
    double length, width; // half extents
    Vec2 side() const { return {-forward.z,forward.x}; }
    static double dot(Vec2 a,Vec2 b) { return a.x*b.x+a.z*b.z; }
    double radius(Vec2 axis) const {
        return length*std::abs(dot(forward,axis))+width*std::abs(dot(side(),axis));
    }
};
struct Patch {
    Vec2 normal, point;
    double depth, fraction;
};

// Intersect the four contact time intervals. Keep the entry face through
// the whole step, even if the end centres have already exchanged sides.
inline bool sweep(const SweepBox& a,const SweepBox& b,Patch& hit) {
    Vec2 d{a.center.x-b.center.x,a.center.z-b.center.z};
    Vec2 travel{a.travel.x-b.travel.x,a.travel.z-b.travel.z};
    double enter=0,leave=1,best=INFINITY;
    Vec2 n{};
    for (auto axis:{a.forward,a.side(),b.forward,b.side()}) {
        const double reach=a.radius(axis)+b.radius(axis);
        const double end=SweepBox::dot(d,axis),v=SweepBox::dot(travel,axis),start=end-v;
        if (std::abs(v)<1e-12) {
            if (std::abs(start)>reach) return false;
        } else {
            double lo=(-reach-start)/v,hi=(reach-start)/v;
            if (lo>hi) std::swap(lo,hi);
            leave=std::min(leave,hi);
            if (lo>enter) {
                enter=lo;
                n=v>0?Vec2{-axis.x,-axis.z}:axis;
            }
            if (leave<enter) return false;
        }
        if (!enter && reach-std::abs(start)<best) {
            best=reach-std::abs(start);
            n=start<0?Vec2{-axis.x,-axis.z}:axis;
        }
    }
    const double depth=a.radius(n)+b.radius(n)-SweepBox::dot(d,n);
    if (depth<0) return false;
    // Clip the incident edge to the reference face. Using the midpoint
    // of the entire body would introduce a torque on a centred impact.
    const Vec2 t{-n.z,n.x};
    auto edge=[&](const SweepBox& box,double sign) {
        Vec2 p=box.center;
        double span=0;
        auto support=[&](Vec2 axis,double extent) {
            double h=SweepBox::dot(axis,n);
            if (std::abs(h)<1e-6) span+=extent;
            else {
                p.x+=axis.x*sign*std::copysign(extent,h);
                p.z+=axis.z*sign*std::copysign(extent,h);
            }
        };
        support(box.forward,box.length);
        support(box.side(),box.width);
        double mid=SweepBox::dot(p,t);
        return std::pair{mid-span,mid+span};
    };
    auto [al,ar]=edge(a,-1);
    auto [bl,br]=edge(b,1);
    const double along=(std::max(al,bl)+std::min(ar,br))*.5;
    const double face=SweepBox::dot(a.center,n)-a.radius(n)+depth*.5;
    hit={n,{n.x*face+t.x*along,n.z*face+t.z*along},depth,enter};
    return true;
}
} // namespace forzero::contact
