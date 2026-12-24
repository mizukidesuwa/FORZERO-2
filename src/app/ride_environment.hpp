#pragma once

#include "render/hud_overlay.hpp"
#include "sim/ride_sky.hpp"
#include <charconv>
#include <stdexcept>
#include <string_view>

namespace forzero {

struct EnvironmentOptions {
    int minute=-1, cycle=-1, mode=-1, speed=-1, direction=-1;
    bool gusts=false;
    bool parse(std::string_view arg) {
        auto number=[](std::string_view text, int upper) {
            int v{};
            auto end=text.data()+text.size();
            const auto result=std::from_chars(text.data(),end,v);
            if(result.ec!=std::errc{} || result.ptr!=end || v<0 || v>=upper)
                throw std::runtime_error("Invalid time option");
            return v;
        };
        if(arg.starts_with("--time=")) {
            auto t=arg.substr(7);
            if(t.size()!=5 || t[2]!=':') throw std::runtime_error("Use --time=HH:MM");
            minute=60*number(t.substr(0,2),24)+number(t.substr(3),60);
        } else if(arg.starts_with("--day-minutes=")) {
            cycle=number(arg.substr(14),97);
            if(std::find(day_lengths.begin(),day_lengths.end(),cycle)==day_lengths.end())
                throw std::runtime_error("Use --day-minutes=0, 6, 24, 48 or 96");
        } else if(arg.starts_with("--wind=")) {
            auto value=arg.substr(7);
            auto comma=value.find(',');
            if(comma==std::string_view::npos) throw std::runtime_error("Use --wind=metres-per-second,direction");
            speed=number(value.substr(0,comma),16);
            direction=number(value.substr(comma+1),8);
        } else if(arg=="--gusts") {
            gusts=true;
        } else if(arg.starts_with("--sky=")) {
            auto it=std::find(sky_names.begin(),sky_names.end(),arg.substr(6));
            if(it==sky_names.end()) throw std::runtime_error("Unknown sky preset");
            mode=int(it-sky_names.begin());
        } else return false;
        return true;
    }
    void apply(RideSky& sky, bool override_weather, std::string_view weather) const {
        if(override_weather) {
            sky={};
            sky.minute=weather=="sunset"?1080:weather=="night"?1320:720;
            if(weather=="rain") sky.mode=SkyMode::Showers;
        }
        if(speed>=0) sky.wind.load(speed,direction,gusts);
        if(minute>=0) sky.minute=minute;
        if(cycle>=0) sky.day_minutes=cycle;
        if(mode>=0) { sky.mode=SkyMode(mode); sky.phase=0; }
    }
};

inline void adjust_environment(RideSky& sky, UiAction action, int step) {
    if(action==UiAction::Weather) {
        sky.mode=SkyMode((int(sky.mode)+step+int(sky_names.size()))%int(sky_names.size()));
        sky.phase=0;
    } else if(action==UiAction::WindSpeed) {
        sky.wind.speed=(sky.wind.speed+step+16)%16;
    } else if(action==UiAction::WindDirection) {
        sky.wind.direction=(sky.wind.direction+step+8)%8;
    } else if(action==UiAction::Gusts) {
        sky.wind.gusts=!sky.wind.gusts;
        sky.wind_clock=0;
    } else if(action==UiAction::DayLength) {
        auto it=std::find(day_lengths.begin(),day_lengths.end(),sky.day_minutes);
        const int n=int(day_lengths.size());
        sky.day_minutes=day_lengths[(int(it-day_lengths.begin())+step+n)%n];
    } else if(action==UiAction::Hour) {
        sky.minute=(int(sky.minute)+1440+step*60)%1440;
    } else if(action==UiAction::Minute) {
        sky.minute=(int(sky.minute)+1440+step)%1440;
    } else if(action==UiAction::QuickRain) {
        sky.mode=sky.sample().wet>=.32f?SkyMode::Clear:SkyMode::Rain;
        sky.phase=0;
    }
}

inline void describe_environment(HudState& hud,const RideSky& sky) {
    hud.env.clock_label=sky.time_label();
    hud.env.clock_minute=int(sky.minute);
    hud.env.cycle_label=sky.day_minutes?std::to_string(sky.day_minutes)+" 分钟":"固定";
    hud.env.weather_label=sky_label(sky.mode);
    hud.env.wind_speed=sky.wind.speed ? std::to_string(sky.wind.speed)+" m/s":"无风";
    hud.env.wind_direction=sky.wind.label();
    hud.env.gusts=sky.wind.gusts;
}

inline RideSky standard_sky(bool rain) {
    RideSky sky;
    if(rain) sky.mode=SkyMode::Showers;
    return sky;
}
} // namespace forzero
