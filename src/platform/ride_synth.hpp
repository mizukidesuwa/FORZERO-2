#pragma once

#include <cstddef>
#include <memory>
#include <vector>

namespace forzero {

struct RideAudioTargets;
inline constexpr std::size_t kFreehubTakes = 8;
std::vector<float> freehub_tick(std::size_t take = 0);
std::vector<float> splash_sound();
std::vector<float> bicycle_bell();
std::vector<float> campus_click(bool message);

class RideSynth {
public:
    RideSynth();
    ~RideSynth();

    // Overwrites mono F32 at 48 kHz. Inactive rides fade out, reset discards the tail.
    void render(float* samples, int count, const RideAudioTargets& targets, bool active,
                float* separate_wind = nullptr);
    void reset();

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace forzero
