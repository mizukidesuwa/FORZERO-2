#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace forzero {

enum class GraphicsMode : int { Auto, Economy, Standard, Clear, Ultra, Custom };
inline constexpr std::array graphics_names{"auto","economy","standard","clear","ultra","custom"};
inline constexpr std::array graphics_labels{"自动","节能","均衡","清晰","极致","自定义"};
inline constexpr std::array frame_limits{0,30,60,90,120,144};
enum class FxaaQuality : int { Off, Low, Medium, High, Ultra };
inline constexpr std::array fxaa_names{"off","low","medium","high","ultra"};

struct GraphicsDetail {
    GraphicsMode shadows=GraphicsMode::Clear, reflections=GraphicsMode::Clear, scenery=GraphicsMode::Clear;
    int ao=2, bloom=2; // off, reduced, full
    bool volume=true;
    FxaaQuality fxaa=FxaaQuality::Medium;
    bool operator==(const GraphicsDetail&) const = default;
};

struct GraphicsSettings {
    GraphicsMode mode=GraphicsMode::Auto;
    int scale=100;
    int fps=0;
    GraphicsDetail custom{};
    bool show_fps=false, developer=false, air_motes=true;
    bool sky_lighting=false, surface_response=false;
    bool temporal=false, motion_filter=false, place_dressing=false;
    bool transfer_lighting=false;
    bool operator==(const GraphicsSettings&) const = default;

    void load(double tier,double percent,double limit) {
        mode=tier>=0 && tier<graphics_names.size() && tier==std::floor(tier)?GraphicsMode(int(tier)):GraphicsMode::Auto;
        scale=percent>=50 && percent<=100?int(std::lround(percent/5))*5:100;
        fps=std::find(frame_limits.begin(),frame_limits.end(),limit)!=frame_limits.end()?int(limit):0;
    }
};

} // namespace forzero
