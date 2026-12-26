#pragma once
#include "sim/light_body.hpp"
#include <array>
#include <span>

namespace forzero::light {
// Surface values are world-space heights for this body's accessible layer.
// Use the same support impulses on continuous ground and on a clipped patch.
template<class Height>
void support_terrain(Body& b,const Shape& s,const Body& previous,double dt,Plane plane,Height height) {
    auto solve=[&](std::span<const Vec3> vertices){
        if(dt>0) support(b,s.material,vertices,plane,dt);
        else {
            double gap=0;
            for(auto v:vertices) gap=std::min(gap,dot(b.center+b.frame.world(v)-plane.point,plane.normal));
            b.center=b.center-plane.normal*gap;
        }
    };
    // Circumscribe the horizontal bounding circle with a diamond. Compare
    // sampled heights to the tangent, so an inclined flat road stays exact.
    const double r=s.radius*std::sqrt(2.);
    bool edge=false;
    for(Vec3 v:{Vec3{r,0,0},Vec3{-r,0,0},Vec3{0,0,r},Vec3{0,0,-r}}) {
        auto q=b.center+v;
        q.y=height(q);
        if(std::abs(dot(q-plane.point,plane.normal))>.015) {edge=true;break;}
    }
    if(!edge) {solve(s.vertices);return;}

    // Sweep vertices that crossed a sharp riser from below its lip.
    // A projection may push another vertex in, so repeat a bounded number
    // of times. Never create velocity during the final position-only pass.
    for(int pass=0;pass<3;++pass) {
        bool corrected=false;
        for(auto v:s.vertices) {
            const auto arm=b.frame.world(v);
            auto q=b.center+arm;
            const auto h=height(q);
            if(h<=q.y+1e-7) continue;
            auto lo=previous.center+previous.frame.world(v),hi=q;
            if(lo.y>=h || h<=height(lo)+.03) continue;
            for(int i=0;i<10;++i) {
                auto mid=(lo+hi)*.5;
                if(height(mid)>h-.01) hi=mid;else lo=mid;
            }
            const Vec3 ex{.002,0,0},ez{0,0,.002};
            const auto n=unit({height(lo-ex)-height(lo+ex),0,height(lo-ez)-height(lo+ez)});
            auto correction=n*std::max(0.,dot(lo-q,n)+1e-5);
            if(height(q+correction)>h-.01) correction={lo.x-q.x,0,lo.z-q.z};
            b.center=b.center+correction;
            corrected=true;
            if(dt>0) {
                const double vn=dot(b.speed(s.material,arm),n);
                if(vn<0) b.impulse(s.material,arm,n*(-vn/b.response(s.material,arm,n)));
            }
        }
        if(!corrected) break;
    }

    // Resolve only the actual supporting face. Vertices above empty space
    // must not balance the body after it tips over a ledge.
    std::array<Vec3,8> contacts{}; // bounded manifold, no per-step allocation
    double low=INFINITY, supportY=0;
    std::size_t count=0;
    for(auto v:s.vertices) {
        const auto q=b.center+b.frame.world(v);
        const double h=height(q),gap=q.y-h;
        if(gap<low) {
            if(low-gap>.001 || std::abs(supportY-h)>.001) count=0;
            low=gap;
            supportY=h;
            if(count==contacts.size()) --count;
        }
        if(gap<=low+.001 && std::abs(supportY-h)<=.001 && count<contacts.size())
            contacts[count++]=v;
    }
    plane.point.y=supportY;
    plane.normal={0,1,0};
    solve(std::span<const Vec3>(contacts.data(),count));
}
}
