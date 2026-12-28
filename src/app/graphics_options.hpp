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
    int tier_=-1,scale_=-1,fps_=-1,fxaa_=-1,fsr_=-1,sharpness_=-1,algorithm_=-1,generation_=-1;
    bool sky_lighting_=false,surface_response_=false;
    bool temporal_=false,motion_filter_=false,place_dressing_=false;
    bool transfer_lighting_=false;
public:
    bool parse(std::string_view arg) {
        auto number=[](std::string_view text) {
            int v=0;
            const auto end=text.data()+text.size();
            const auto result=std::from_chars(text.data(),end,v);
            if(result.ec!=std::errc{} || result.ptr!=end) throw std::runtime_error("Invalid graphics value");
            return v;
        };
        if(arg=="--frame-generation") generation_=1;
        else if(arg=="--no-frame-generation") generation_=0;
        else if(arg=="--sky-lighting") sky_lighting_=true;
        else if(arg=="--temporal") temporal_=true;
        else if(arg=="--motion-filter") motion_filter_=true;
        else if(arg=="--place-dressing") place_dressing_=true;
        else if(arg=="--transfer-lighting") transfer_lighting_=true;
        else if(arg=="--surface-response") surface_response_=true;
        else if(arg.starts_with("--quality=")) {
            auto it=std::find(graphics_names.begin(),graphics_names.end(),arg.substr(10));
            if(it==graphics_names.end()) throw std::runtime_error("Use --quality=auto|economy|standard|clear|ultra|custom");
            tier_=int(it-graphics_names.begin());
        } else if(arg.starts_with("--fsr=")) {
            auto it=std::find(fsr_names.begin(),fsr_names.end(),arg.substr(6));
            if(it==fsr_names.end()) throw std::runtime_error("Use --fsr=off|ultra-quality|quality|balanced|performance|custom");
            fsr_=int(it-fsr_names.begin());
        } else if(arg.starts_with("--fsr-algorithm=")) {
            auto it=std::find(fsr_algorithm_names.begin(),fsr_algorithm_names.end(),arg.substr(16));
            if(it==fsr_algorithm_names.end()) throw std::runtime_error("Use --fsr-algorithm=fsr1|fsr31");
            algorithm_=int(it-fsr_algorithm_names.begin());
        } else if(arg.starts_with("--fsr-sharpness=")) {
            sharpness_=number(arg.substr(16));
            if(sharpness_<0 || sharpness_>100) throw std::runtime_error("Use --fsr-sharpness=0..100");
        } else if(arg.starts_with("--fxaa=")) {
            auto it=std::find(fxaa_names.begin(),fxaa_names.end(),arg.substr(7));
            if(it==fxaa_names.end()) throw std::runtime_error("Use --fxaa=off|low|medium|high|ultra");
            fxaa_=int(it-fxaa_names.begin());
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
        if(fsr_>=0) s.fsr=FsrMode(fsr_);
        if(algorithm_>=0) s.fsr_algorithm=FsrAlgorithm(algorithm_);
        if(sharpness_>=0) s.sharpness=sharpness_;
        if(generation_>=0) s.frame_generation=generation_!=0;
        if(fps_>=0) s.fps=fps_;
        if(sky_lighting_) s.sky_lighting=true;
        if(surface_response_) s.surface_response=true;
        if(temporal_) s.temporal=true;
        if(motion_filter_) s.motion_filter=true;
        if(place_dressing_) s.place_dressing=true;
        if(transfer_lighting_) s.transfer_lighting=true;
        if(fxaa_>=0) {
            s.custom=AutoGraphics(s).choice().details();
            s.custom.fxaa=FxaaQuality(fxaa_);
            s.mode=GraphicsMode::Custom;
        }
    }
};

inline void adjust_graphics(GraphicsSettings& s,UiAction action,int direction,const RenderChoice& current) {
    auto cycle=[direction](GraphicsMode m) { return GraphicsMode(1+(int(m)-1+direction+4)%4); };
    auto& d=s.custom;
    // The first edit freezes the actual auto-selected settings, including its current scale.
    if(action>=UiAction::Fxaa && action<=UiAction::Scenery && s.mode!=GraphicsMode::Custom) {
        d=current.details();
        if(!fsr_ratio(s.fsr)) s.scale=current.scale;
        s.mode=GraphicsMode::Custom;
    }
    switch(action) {
    case UiAction::SkyLighting: s.sky_lighting=!s.sky_lighting; break;
    case UiAction::SurfaceResponse: s.surface_response=!s.surface_response; break;
    case UiAction::Temporal: s.temporal=!s.temporal; break;
    case UiAction::MotionFilter: s.motion_filter=!s.motion_filter; break;
    case UiAction::PlaceDressing: s.place_dressing=!s.place_dressing; break;
    case UiAction::TransferLighting: s.transfer_lighting=!s.transfer_lighting; break;
    case UiAction::Fxaa: {
        constexpr int count=int(fxaa_names.size());
        d.fxaa=FxaaQuality((int(d.fxaa)+direction+count)%count);
        break;
    }
    case UiAction::Shadows: d.shadows=cycle(d.shadows); break;
    case UiAction::Reflections: d.reflections=cycle(d.reflections); break;
    case UiAction::Scenery: d.scenery=cycle(d.scenery); break;
    case UiAction::Occlusion: d.ao=(d.ao+direction+3)%3; break;
    case UiAction::VolumeLight: d.volume=!d.volume; break;
    case UiAction::Bloom: d.bloom=(d.bloom+direction+3)%3; break;
    case UiAction::Quality:
        s.mode=GraphicsMode((int(s.mode)+direction+int(graphics_names.size()))%int(graphics_names.size()));
        break;
    case UiAction::Fsr: {
        constexpr int count=int(fsr_names.size());
        s.fsr=FsrMode((int(s.fsr)+direction+count)%count);
        break;
    }
    case UiAction::FrameGeneration: s.frame_generation=!s.frame_generation; break;
    case UiAction::FsrSharpness:
        s.sharpness=std::clamp(s.sharpness+direction*5,0,100);
        break;
    case UiAction::FsrAlgorithm:
        s.fsr_algorithm=s.fsr_algorithm==FsrAlgorithm::Fsr1 ? FsrAlgorithm::Fsr31 : FsrAlgorithm::Fsr1;
        break;
    case UiAction::RenderScale:
        if(fsr_ratio(s.fsr)) {
            s.fsr=FsrMode::Custom;
            s.scale=direction>0 ? current.scale/5*5 : (current.scale+4)/5*5;
        }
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
