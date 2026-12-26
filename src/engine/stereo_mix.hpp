#pragma once

#include <algorithm>
#include <cmath>

// Device-independent, one instance per output. Sources are linear floats at
// 48 kHz. No game state, file I/O, callbacks or allocation on the render path.
namespace forzero::audio {

struct Stereo {
    float left=0, right=0;
    constexpr Stereo operator+(Stereo b) const { return {left+b.left,right+b.right}; }
    constexpr Stereo operator*(float g) const { return {left*g,right*g}; }
    constexpr Stereo& operator+=(Stereo b) { return *this=*this+b; }
};
inline constexpr Stereo centre{1,1};

inline Stereo spatial_gain(float metres, float lateral, float reference=4, float range=60) {
    if(!std::isfinite(metres) || !std::isfinite(lateral) || metres>=range ||
       !(reference>0) || !(range>reference) || metres<0) return {};
    const float pan=.85f*std::clamp(lateral,-1.f,1.f);
    const float rolloff=reference/std::max(reference,metres);
    const float fade=std::min(1.f,(range-metres)/(range*.25f));
    const float gain=fade*rolloff;
    return {gain*std::sqrt(1-pan),gain*std::sqrt(1+pan)};
}

struct Ramp {
    float value=0;
    float next(float target, float rate=.002f) {
        const float delta=target-value;
        value=std::abs(delta)<.00002f ? target : value+delta*rate;
        return value;
    }
};

struct OutputStage {
    Ramp duck{1};
    float limiter=1;
    // A short foreground cue only moves the backing layers a little. Release
    // together on both channels to keep the stereo image fixed.
    Stereo render(Stereo foreground, Stereo backing, float master, bool priority) {
        const float pad=duck.next(priority?.76f:1.f,priority?.0017f:.000115f);
        const auto mix=(foreground+backing*pad)*master;
        const float peak=std::max(std::abs(mix.left),std::abs(mix.right));
        if(!std::isfinite(peak)) return {};
        constexpr float ceiling=.42f;
        const float wanted=peak>ceiling ? ceiling/peak : 1.f;
        limiter=std::min(wanted,limiter+.00018f*(1.f-limiter));
        return mix*limiter;
    }
};

} // namespace forzero::audio
