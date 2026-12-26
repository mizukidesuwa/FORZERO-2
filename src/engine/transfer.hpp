#pragma once

#include <array>
#include <cstdint>

namespace forzero::transfer {

// Sample a validated extinction volume in cell coordinates. Two elevations
// per cardinal sector approximate visibility of the lower and upper sky.
// A value of 255 is opaque. Skip the receiver cell to avoid self-occlusion.
constexpr std::array<std::array<int,2>,4> axes{{{1,0},{-1,0},{0,1},{0,-1}}};
template<class Extinction>
std::array<double,4> visibility(int x,int y,int z,Extinction density) {
    std::array<double,4> result{};
    for(unsigned i=0;i<axes.size();++i) {
        auto [dx,dz]=axes[i];
        double low=1,high=1;
        for(int s=1;s<=4;++s) {
            const auto a=x+dx*s,b=z+dz*s;
            low*=1-density(a,y+s/3,b)/255.;
            high*=1-density(a,y+s,b)/255.;
        }
        result[i]=(low+high)*0.5;
    }
    return result;
}

constexpr std::uint8_t encode(double visibility) {
    return std::uint8_t(1+int(visibility*254+.5));
}

} // namespace forzero::transfer
