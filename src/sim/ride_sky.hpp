#pragma once

#include "sim/wind.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace forzero {

// One physical timeline per ride. Weather advances even if the sun is fixed.
// A snapshot is sufficient to reproduce lighting without consulting the wall clock.
enum class SkyMode { Clear, Cloudy, Overcast, Mist, Showers, Rain, Changing };
inline constexpr std::array sky_names{"clear","cloudy","overcast","mist","showers","rain","changing"};
inline constexpr std::array day_lengths{0, 6, 24, 48, 96};

inline std::string sky_label(SkyMode mode) {
    constexpr std::array names{"晴天","多云","阴天","薄雾","小雨","大雨","动态晴雨"};
    return names[int(mode)];
}

struct SkySample {
    static constexpr float shower_intensity = .38f;
    double minute = 720;
    float cloud = 0, mist = 0, rain = 0, wet = 0;

    WindSample wind{};
    bool heavy=false;
    // Mean wind for cloud advection. A gust affects instantaneous motion,
    // but must not multiply elapsed ride time when positioning a cloud.
    WindSample cloud_wind{};

    WeatherParams road(const SimParams& params) const {
        // A reflective road need not have a deep water film. The rain front
        // can intensify over wet pavement and leave a thin film as it passes.
        const double storm=heavy ? 1. : std::clamp((rain-shower_intensity)/(1.-shower_intensity),0.,1.);
        const auto& showers=params.weather_for("rain");
        const auto& downpour=storm>0 ? params.weather_for("heavy") : showers;
        WeatherParams result;
        result.wind=wind;
        result.rain=wet>=.32f;
        result.wetness=wet*std::lerp(.34,.62,storm);
        result.grip_scale=std::lerp(1.,std::lerp(showers.grip_scale,downpour.grip_scale,storm),result.wetness);
        result.brake_scale=std::lerp(1.,std::lerp(showers.brake_scale,downpour.brake_scale,storm),result.wetness);
        return result;
    }

    // Reuse far shadows and bounce lighting between small changes in sun or cloud cover.
    int light_key() const {
        return ((int(minute / 3) * 17 + int(cloud * 16)) * 9 + int(mist * 8)) * 9 + int(rain * 8);
    }
};

struct RideSky {
    double minute = 720;
    double phase = 0;
    int day_minutes = 0;
    SkyMode mode = SkyMode::Clear;
    RideWind wind{};
    double wind_clock=0;
    static constexpr int period=360;
    bool operator==(const RideSky&) const = default;

    void set(double time, double cycle, double preset, double front) {
        minute = time >= 0 && time < 1440 ? time : 720;
        day_minutes = 0;
        for (int value : day_lengths) if (cycle == value) day_minutes = value;
        mode = preset >= 0 && preset < sky_names.size() && preset == std::floor(preset)
            ? SkyMode(int(preset)) : SkyMode::Clear;
        phase = front >= 0 && front < period ? front : 0;
    }

    void advance(double seconds) {
        if (day_minutes) minute = std::fmod(minute + seconds * 24. / day_minutes, 1440.);
        if (mode == SkyMode::Changing) phase = std::fmod(phase + seconds, double(period));
        if (wind.gusts && wind.speed) wind_clock = std::fmod(wind_clock+seconds,200.*kPi);
    }

    SkySample sample() const {
        auto s=climate();
        s.wind=wind.sample(wind_clock,RideWind::seed_phase("0"));
        if (wind.gusts && wind.speed) {
            auto mean=wind;
            mean.gusts=false;
            s.cloud_wind=mean.sample(0,0);
        } else s.cloud_wind=s.wind;
        return s;
    }

    // Freeze at a reproducible second before countdown. Repeated runs have
    // the same starting sky even when the player's free-ride clock flows.
    RideSky at_start() const {
        auto s=*this;
        s.minute=std::floor(minute);
        s.phase=std::floor(phase);
        s.wind_clock=0;
        s.day_minutes=0;
        return s;
    }

    std::string record_key() const {
        std::string key=mode==SkyMode::Clear?"day":mode==SkyMode::Showers?"rain":
                        mode==SkyMode::Rain?"heavy":sky_names[int(mode)];
        if(mode==SkyMode::Changing) key+=std::to_string(int(phase));
        if(int(minute)!=720) key+="-t"+std::to_string(int(minute));
        if(wind.speed) key+="-w"+std::to_string(wind.speed)+"d"+std::to_string(wind.direction)+(wind.gusts?"g":"s");
        return key;
    }

    SkySample climate() const {
        switch (mode) {
        case SkyMode::Cloudy: return {minute, .42f};
        case SkyMode::Overcast: return {minute, .90f};
        case SkyMode::Mist: return {minute, .54f, 1};
        case SkyMode::Showers: return {minute, .77f, 0, SkySample::shower_intensity, 1};
        case SkyMode::Rain: return {minute, 1, 0, 1, 1, {}, true};
        case SkyMode::Changing: {
            // The physical rain front follows 6.x src/data/weather.js climateAt.
            // Independent solar time allows changing weather even at midnight.
            struct Front { double time; float rain, wet, cloud; };
            static constexpr Front fronts[]={{0,0,0,0},{12,0,0,.23f},{30,.18f,.035f,.77f},
                {47,1,.84f,1},{62,.8f,1,1},{77,0,.96f,.86f},{99,0,.65f,.47f},
                {135,0,0,.21f},{180,0,0,0},{period,0,0,0}};
            int i=1;
            while(phase>fronts[i].time) ++i;
            const auto& a=fronts[i-1];
            const auto& b=fronts[i];
            const float t=float((phase-a.time)/(b.time-a.time));
            const float v=t*t*(3-2*t);
            return {minute,std::lerp(a.cloud,b.cloud,v),0,std::lerp(a.rain,b.rain,v),
                    std::lerp(a.wet,b.wet,v)};
        }
        default: return {minute};
        }
    }

    std::string time_label() const {
        char text[8];
        std::snprintf(text, sizeof(text), "%02d:%02d", int(minute)/60, int(minute)%60);
        return text;
    }
};

inline RideSky standard_sky(bool rain) {
    RideSky sky;
    if(rain) sky.mode=SkyMode::Showers;
    return sky;
}
} // namespace forzero
