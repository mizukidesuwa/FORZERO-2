#pragma once

#include <memory>
#include <vector>

namespace forzero {

struct RideAudioTargets;
std::vector<float> campus_click(bool message);

class RideSynth {
public:
    RideSynth();
    ~RideSynth();

    // Overwrites mono F32 at 48 kHz. Inactive rides fade out, reset discards the tail.
    void render(float* samples, int count, const RideAudioTargets& targets, bool active);
    void reset();

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace forzero
