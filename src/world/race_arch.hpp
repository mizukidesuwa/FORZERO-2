#pragma once
#include <cstdint>
#include <initializer_list>

namespace forzero::arch {
using Color=std::uint32_t;
constexpr Color iron=0x253443, ivory=0xf0ecd8, blue=0x225ef4, gold=0xffc143;

// One visual recipe. The caller owns placement and (for scenery only)
// collision. Sizes are metres, measured from the local road surface.
struct Layout {
    double post=3.65, clearance=3.83, thickness=1;
    Color crown=blue, lower=ivory;
};

template<class Box,class Board>
void build(const Layout& a,Box&& box,Board&& board) {
    const double t=a.thickness, stretch=a.clearance-3.83;
    for(double side:{-1.,1.}) {
        const double x=side*a.post;
        box(x,.16*t,.82*t,.32*t,.94*t,iron);
        box(x,2.1+stretch*.5,.39*t,3.92+stretch,.52*t,blue);
        box(x,2.16+stretch*.5,.41*t,1.2,.56*t,ivory);
        for(int k=0;k<3;++k) box(x,.6+k*.25,.42*t,.12,.56*t,gold);
    }
    board(2*(a.post+.35*t),4.24+stretch,.72,.58*t);
    box(0,4.61+stretch,2*(a.post+.41*t),.14,.67*t,a.crown);
    box(0,3.87+stretch,2*(a.post+.31*t),.08,.61*t,a.lower);
}
} // namespace forzero::arch
