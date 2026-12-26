#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace forzero::view_history {

// One history per active render view. A camera switch invalidates its slot,
// so inactive views do not hold a pair of full-resolution textures.
struct Frame {
    unsigned view=0, scene=0, width=0, height=0;
    double seconds=0.;
    std::array<double,3> eye{},back{};
    bool reset=false;
};

// A cut can arrive on a frame that never acquires a drawable. Invalidate
// immediately so a later successful frame cannot reuse the old view.
inline void begin_frame(Frame& previous,unsigned view,unsigned scene,bool reset) {
    if (reset || previous.view!=view || previous.scene!=scene) previous={};
}

inline bool reusable(const Frame& previous,const Frame& current) {
    if (!current.width || !current.height || current.reset || previous.reset ||
        previous.view!=current.view || previous.scene!=current.scene ||
        previous.width!=current.width || previous.height!=current.height) return false;
    const auto dt=current.seconds-previous.seconds;
    if (!(dt>=0. && dt<.2)) return false;
    double displacement=0, cosine=0;
    for (int i=0;i<3;++i) {
        const double d=current.eye[i]-previous.eye[i];
        displacement+=d*d;
        cosine+=current.back[i]*previous.back[i];
    }
    return displacement<36. && cosine>.94 && cosine<1.001;
}

// Conservative screen-space tile coverage for moving objects. A negative
// depth in history prevents newly revealed tiles from reusing their colour.
struct Mask {
    static constexpr int columns=32, rows=20;
    std::array<std::uint32_t,rows> bits{};
    void cover(float x0,float y0,float x1,float y1) {
        if (!(std::isfinite(x0) && std::isfinite(x1) && std::isfinite(y0) && std::isfinite(y1))) {
            bits.fill(~0u);
            return;
        }
        if (x1<0 || y1<0 || x0>1 || y0>1 || x0>x1 || y0>y1) return;
        auto tile=[](float v,int count) {
            return std::min(int(std::clamp(v,0.f,1.f)*count),count-1);
        };
        const unsigned left=tile(x0,columns), right=tile(x1,columns);
        const std::uint32_t row=(~0u<<left)&(~0u>>(columns-1-right));
        const auto bottom=tile(y1,rows);
        for (int i=tile(y0,rows);i<=bottom;++i) bits[i]|=row;
    }
};
static_assert(sizeof(Mask)==80);

} // namespace forzero::view_history
