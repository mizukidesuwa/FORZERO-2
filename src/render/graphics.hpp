#pragma once
#include "core/graphics_settings.hpp"
#include <cstdint>

namespace forzero {

struct RenderBudget {
    std::uint32_t near_shadow,far_shadow;
    double mirror_scale,mirror_edge,mirror_interval;
    float fade_start,fade_end;
    int ao_step;
    bool volume,full_bloom,far_focus;
};

// Full placement density, common ride geometry and the same light transport
// model. Only sampling, refresh cadence and distant decoration change.
constexpr RenderBudget render_budget(GraphicsMode mode) {
    switch(mode) {
    case GraphicsMode::Economy: return {640,896,.33,384,1./20,46,62,0,false,false,false};
    case GraphicsMode::Standard:return {1024,1536,.44,640,1./30,64,84,3,true,false,false};
    case GraphicsMode::Ultra:   return {2560,3072,.875,1600,1./120,142,182,2,true,true,false};
    default:                   return {2048,1536,.5,960,1./30,96,128,2,true,true,false};
    }
}

struct RenderChoice {
    GraphicsMode quality=GraphicsMode::Clear;
    int scale=100;
    GraphicsDetail custom{};
    bool air_motes=GraphicsSettings{}.air_motes;
    bool sky_lighting=false, surface_response=false;
    bool temporal=false, motion_filter=false;
    bool transfer_lighting=false;
    FsrMode fsr=FsrMode::Off;
    int sharpness=25;
    FsrAlgorithm fsr_algorithm=FsrAlgorithm::Fsr1;
    bool frame_generation=false;
    unsigned scene_edge(unsigned edge) const {
        const unsigned ratio=fsr_ratio(fsr);
        return std::max(1u,ratio ? (edge*10u+ratio/2)/ratio : (edge*unsigned(scale)+50u)/100u);
    }
    GraphicsDetail details() const {
        if(quality==GraphicsMode::Custom) return custom;
        const auto b=render_budget(quality);
        const auto aa=quality==GraphicsMode::Economy?FxaaQuality::Low:
                      quality==GraphicsMode::Standard?FxaaQuality::Medium:
                      quality==GraphicsMode::Ultra?FxaaQuality::Ultra:FxaaQuality::High;
        return {quality,quality,quality,b.ao_step==0?0:b.ao_step==3?1:2,b.full_bloom?2:1,b.volume,aa};
    }
    RenderBudget budget() const {
        if(quality!=GraphicsMode::Custom) return render_budget(quality);
        auto b=render_budget(custom.scenery);
        const auto shadow=render_budget(custom.shadows), mirror=render_budget(custom.reflections);
        b.near_shadow=shadow.near_shadow;
        b.far_shadow=shadow.far_shadow;
        b.mirror_scale=mirror.mirror_scale;
        b.mirror_edge=mirror.mirror_edge;
        b.mirror_interval=mirror.mirror_interval;
        b.ao_step=custom.ao==0?0:render_budget(custom.ao==1?GraphicsMode::Standard:GraphicsMode::Clear).ao_step;
        b.full_bloom=custom.bloom==2;
        b.volume=custom.volume;
        return b;
    }
    bool operator==(const RenderChoice&) const = default;
};

// A single long frame, a paused menu or an asset upload must not be enough
// to downshift. Raise quality more slowly than lowering it so near-budget
// displays do not churn their render targets.
class AutoGraphics {
    GraphicsSettings settings_;
    RenderChoice current_;
    double slow_=0,spare_=0,cooldown_=0;
public:
    explicit AutoGraphics(GraphicsSettings settings={}) { configure(settings); }
    void configure(GraphicsSettings settings) {
        settings_=settings;
        current_={settings.mode==GraphicsMode::Auto?GraphicsMode::Clear:settings.mode,
                  fsr_percent(settings.fsr,settings.scale),
                  settings.custom,settings.air_motes,settings.sky_lighting,settings.surface_response,
                  settings.temporal,settings.motion_filter,settings.transfer_lighting,settings.fsr,settings.sharpness,
                  settings.fsr_algorithm,settings.frame_generation};
        slow_=spare_=0;
        cooldown_=1.;
    }
    void set_air_motes(bool enabled) {
        settings_.air_motes=enabled;
        current_.air_motes=enabled;
    }
    RenderChoice choice() const {return current_;}
    void sample(double interval,double work,double target,bool riding) {
        if(settings_.mode!=GraphicsMode::Auto || !riding || !(interval>0 && interval<.2 && target>0)) return;
        if(cooldown_>0) {cooldown_-=interval;return;}
        const bool late=interval>target*1.15;
        slow_=std::max(0.,slow_+interval*(late?1:-.6));
        spare_=std::max(0.,spare_+interval*(!late && work<target*.7?1:-4));
        if(slow_>.7) {
            if(current_.quality==GraphicsMode::Clear) current_.quality=GraphicsMode::Standard;
            else if(!fsr_ratio(current_.fsr) && current_.scale>std::max(80,settings_.scale-15)) current_.scale-=5;
            else if(current_.quality==GraphicsMode::Standard) current_.quality=GraphicsMode::Economy;
            else if(!fsr_ratio(current_.fsr) && current_.scale>65) current_.scale-=5;
            else return;
            cooldown_=1.5;
        } else if(spare_>10.) {
            if(!fsr_ratio(current_.fsr) && current_.scale<settings_.scale) current_.scale+=5;
            else if(current_.quality==GraphicsMode::Economy) current_.quality=GraphicsMode::Standard;
            else if(current_.quality==GraphicsMode::Standard) current_.quality=GraphicsMode::Clear;
            else return;
            cooldown_=3.;
        } else return;
        spare_=slow_=0;
    }
};

// Toggle only ambient air motes without resetting tier, scale, or auto-quality history.
inline void toggle_air_motes(GraphicsSettings& settings, AutoGraphics& controller) {
    settings.air_motes=!settings.air_motes;
    controller.set_air_motes(settings.air_motes);
}
} // namespace forzero
