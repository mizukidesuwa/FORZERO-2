#include "sim/swept_box.hpp"
#include <array>
#include <iostream>
#include <stdexcept>

using namespace forzero;

static void require(bool ok,const char* why) {
    if (!ok) throw std::runtime_error(why);
}

int main() try {
    using contact::Body;
    auto totals=[](const Body& a,const Body& b) {
        std::array<double,4> result{};
        for (const auto& p:{a,b}) {
            result[0]+=p.mass*p.velocity.x;
            result[1]+=p.mass*p.velocity.z;
            result[2]+=p.mass*(p.center.x*p.velocity.z-p.center.z*p.velocity.x)+p.inertia*p.spin;
            result[3]+=.5*(p.mass*(p.velocity.x*p.velocity.x+p.velocity.z*p.velocity.z)+p.inertia*p.spin*p.spin);
        }
        return result;
    };
    contact::SweepBox fast{{2,0},{1,0},{5,0},.4,.2}, thin{{0,0},{1,0},{},.05,.7};
    contact::Patch hit;
    require(contact::sweep(fast,thin,hit) && std::abs(hit.fraction-.51)<1e-10 &&
            hit.normal.x==-1 && std::abs(hit.point.z)<1e-9,"swept thin face");
    fast.center.z=1;
    require(!contact::sweep(fast,thin,hit),"near miss across thin face");
    fast.center={-.44,.65};
    fast.travel={.03,0};
    require(contact::sweep(fast,thin,hit) && hit.point.z>.45 && hit.point.z<.7,"clipped edge");
    int cases=0;
    for (double mass:{2.,87.,609.,3306.}) for (double offset:{0.,-.28,.28})
    for (double side:{-6.,0.,6.}) for (double bounce:{0.,.08,1.}) {
        Body a{{-1,0},{8,side},0,87,Body::rectangle(87,1,.46)};
        Body b{{1,0},{-2,0},0,mass,Body::rectangle(mass,1,.4)};
        const Vec2 point{0,offset}, normal{-1,0};
        const auto before=totals(a,b);
        auto j=contact::solve(a,b,point,normal,bounce,.17);
        const auto after=totals(a,b);
        require(j.normal>0 && std::abs(j.tangent)<=.17*j.normal,"contact friction cone");
        for (int i=0;i<3;++i) require(std::abs(before[i]-after[i])<1e-8,"momentum drift");
        require(after[3]<=before[3]+1e-8,"contact added energy");
        if (!side && offset) require(a.spin*b.spin<0,"missing angular impulse");
        auto again=contact::solve(a,b,point,normal,bounce,.17);
        require(again.approach<1e-9 && again.normal<1e-8,"separating pair stuck");
        ++cases;
    }
    // A separating pair with large tangential motion must not stick.
    Body a{{-1,0},{-1,9},0,87,30}, b{{1,0},{1,-9},0,2,.5};
    auto free=contact::solve(a,b,{0,0},{-1,0},.08,.17);
    require(free.normal==0 && free.tangent==0 && a.velocity.z==9 && b.velocity.z==-9,"separation friction");
    std::cout<<"two-body conservation, dissipation and release: "<<cases<<" cases\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
