#pragma once

#include <array>

namespace forzero {

// Preserve the order of the original six local WAV slots.
enum SoundSlot { Freehub, Gate, PersonalBest, Go, Countdown, Finish, Bell, Rejoin, Splash, Ping, Catch, Hazard, SoundCount };
enum class SoundSource { Original, Pack, Player, Unreadable };
struct SoundInfo {
    const char* name;
    const char* key;
    const char* file;
};
inline constexpr std::array<SoundInfo, SoundCount> sound_slots{{
    {"花鼓", "freehub", "freehub.wav"},
    {"过门", "checkpoint", "gate.wav"},
    {"最佳成绩", "best", "pb.wav"},
    {"发车", "go", "go.wav"},
    {"倒计时", "countdown", "countdown.wav"},
    {"完赛", "finish", "finish.wav"},
    {"车铃", "bell", "bell.wav"},
    {"返回赛道", "rejoin", "rejoin.wav"},
    {"溅水", "splash", "splash.wav"},
    {"提示", "ping", "ping.wav"},
    {"追上对手", "catch", "catch.wav"},
    {"警告", "hazard", "hazard.wav"},
}};

} // namespace forzero
