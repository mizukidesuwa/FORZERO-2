#pragma once

#include "core/sound_slots.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace forzero {

// Master gain and mute stay independent of the presets and the previous profile keys.
enum class AudioBus { Music, Vehicle, Others, Wind, Ambient, Race, Interface, Count };
inline constexpr int bus_count = int(AudioBus::Count);
inline constexpr std::array<const char*, bus_count> bus_keys{
    "music","vehicle","others","wind","ambient","race","interface"};
inline constexpr std::array<const char*, bus_count> bus_labels{
    "音乐","自身车辆","其他车辆","骑行风声","环境","赛事与提示","界面"};

struct AudioPreset {
    const char* name;
    std::array<int, bus_count> gains;
};
inline constexpr std::array<AudioPreset,5> audio_presets{{
    {"均衡",     {20,100, 80,100, 80,100,100}},
    {"沉浸骑行", { 0,100, 95, 95,100, 65, 45}},
    {"音乐优先", {55, 70, 45, 45, 50, 65, 45}},
    {"安静舒适", {10, 50, 30, 30, 45, 45, 30}},
    {"竞技",     { 0,100,100, 55, 30,100, 55}},
}};

inline constexpr int scope_count=3;
inline constexpr std::array<const char*,scope_count> scope_keys{"all","bike","trail"};
inline constexpr std::array<const char*,scope_count> scope_names{"全局","自行车","摩托车"};
enum class SlotMode { Auto, Original, Silent };
inline constexpr std::array<const char*,3> slot_labels{"自动","只用原版","静音"};
struct SlotSetting {
    SlotMode mode = SlotMode::Auto;
    int volume = -1; // -1 inherits global trim when no vehicle-specific recording is present.
    bool operator==(const SlotSetting&) const = default;
};
using SoundSources=std::array<std::array<SoundSource, SoundCount>, scope_count>;
struct AudioSettings {
    std::array<int, bus_count> gains = audio_presets.front().gains;
    std::array<std::array<SlotSetting,SoundCount>,scope_count> slots{};
    bool map_music=true, map_ambient=true;
    int preset() const {
        for(int i=0;i<int(audio_presets.size());++i)
            if(gains==audio_presets[i].gains) return i;
        return -1;
    }
    float level(AudioBus channel) const {
        return std::clamp(gains[int(channel)],0,100)*.01f;
    }
    bool operator==(const AudioSettings&) const = default;
};

constexpr AudioBus sound_bus(int slot) {
    switch(slot) {
    case Freehub: case Bell: case Splash: return AudioBus::Vehicle;
    case Ping: return AudioBus::Interface;
    default: return AudioBus::Race;
    }
}

} // namespace forzero
