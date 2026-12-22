#pragma once
#include "render/hud_overlay.hpp"

#include <SDL3/SDL.h>
#include <charconv>
#include <chrono>
#include <stdexcept>
#include <string_view>

namespace forzero {

// Apply only specified fields, leaving the other saved preferences intact.
class GraphicsOptions {
    int tier_=-1,scale_=-1,fps_=-1;
public:
    bool parse(std::string_view arg) {
        auto number=[](std::string_view text) {
            int v=0;
            const auto end=text.data()+text.size();
            const auto result=std::from_chars(text.data(),end,v);
            if(result.ec!=std::errc{} || result.ptr!=end) throw std::runtime_error("Invalid graphics value");
            return v;
        };
        if(arg.starts_with("--quality=")) {
            auto it=std::find(graphics_names.begin(),graphics_names.end(),arg.substr(10));
            if(it==graphics_names.end()) throw std::runtime_error("Use --quality=auto|economy|standard|clear|ultra|custom");
            tier_=int(it-graphics_names.begin());
        } else if(arg.starts_with("--render-scale=")) {
            scale_=number(arg.substr(15));
            if(scale_<50 || scale_>100 || scale_%5) throw std::runtime_error("Use --render-scale=50..100 in steps of 5");
        } else if(arg.starts_with("--fps-limit=")) {
            fps_=number(arg.substr(12));
            if(std::find(frame_limits.begin(),frame_limits.end(),fps_)==frame_limits.end())
                throw std::runtime_error("Use --fps-limit=0,30,60,90,120,144");
        } else return false;
        return true;
    }
    void apply(GraphicsSettings& s) const {
        if(tier_>=0) s.mode=GraphicsMode(tier_);
        if(scale_>=0) s.scale=scale_;
        if(fps_>=0) s.fps=fps_;
    }
};

inline void adjust_graphics(GraphicsSettings& s,UiAction action,int direction,const RenderChoice& current) {
    auto cycle=[direction](GraphicsMode m) { return GraphicsMode(1+(int(m)-1+direction+4)%4); };
    auto& d=s.custom;
    // The first edit freezes the actual auto-selected settings, including its current scale.
    if(action>=UiAction::Fxaa && action<=UiAction::Scenery && s.mode!=GraphicsMode::Custom) {
        d=current.details();
        s.scale=current.scale;
        s.mode=GraphicsMode::Custom;
    }
    switch(action) {
    case UiAction::Fxaa: d.fxaa=!d.fxaa; break;
    case UiAction::Shadows: d.shadows=cycle(d.shadows); break;
    case UiAction::Reflections: d.reflections=cycle(d.reflections); break;
    case UiAction::Scenery: d.scenery=cycle(d.scenery); break;
    case UiAction::Occlusion: d.ao=(d.ao+direction+3)%3; break;
    case UiAction::VolumeLight: d.volume=!d.volume; break;
    case UiAction::Bloom: d.bloom=(d.bloom+direction+3)%3; break;
    case UiAction::Quality:
        s.mode=GraphicsMode((int(s.mode)+direction+int(graphics_names.size()))%int(graphics_names.size()));
        break;
    case UiAction::RenderScale:
        s.scale=std::clamp(s.scale+direction*5,50,100);
        break;
    case UiAction::FrameLimit: {
        const int i=int(std::find(frame_limits.begin(),frame_limits.end(),s.fps)-frame_limits.begin());
        s.fps=frame_limits[(i+direction+int(frame_limits.size()))%int(frame_limits.size())];
        break;
    }
    case UiAction::ResetGraphics: s={}; break;
    default: break;
    }
}

class FramePacer {
    using Clock=std::chrono::steady_clock;
    Clock::time_point next_{};
    double target_=1./60;
public:
    void refresh(SDL_Window* window,int fps) {
        const auto* display=SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
        const double refresh=display && display->refresh_rate>=20.f?display->refresh_rate:60.;
        target_=1./(fps?std::min(refresh,double(fps)):refresh);
        next_=Clock::now();
    }
    double target() const { return target_; }
    void wait() {
        const auto wait=std::chrono::duration_cast<std::chrono::nanoseconds>(next_-Clock::now()).count();
        if(wait>0) SDL_DelayPrecise(Uint64(wait));
        const auto span=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(target_));
        next_=std::max(next_+span,Clock::now());
    }
};
} // namespace forzero
