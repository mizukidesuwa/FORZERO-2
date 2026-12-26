#pragma once

#include "engine/stereo_mix.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <span>

namespace forzero {

// A snapshot, no references to maps or live actors. Zero inputs give a silent world.
struct WorldSound {
    enum class Type { Bicycle, Motorcycle, Car, Bus };
    struct Source {
        std::uint64_t id=0;
        Type type=Type::Car;
        float distance=0, lateral=0, velocity=0, approach=0, presence=0;
    };
    static constexpr int capacity=6;
    std::array<Source,capacity> near{};
    int count=0;
    void add(Source source) {
        if(!(source.distance>=0 && source.distance<55 && source.presence>0)) return;
        int at=count;
        while(at && near[at-1].distance>source.distance) {
            if(at<capacity) near[at]=near[at-1];
            --at;
        }
        if(at<capacity) {
            near[at]=source;
            if(count<capacity) ++count;
        }
    }
    float trees=0, city=0, shore=0, shore_pan=0, rain=0, wet=0, night=0, wind=0;
    float cover=0, air_pan=0, self_wind=1;
    audio::Stereo self=audio::centre;
};

struct SoundLayers {
    audio::Stereo environment, others;
    audio::Stereo self=audio::centre;
    audio::Stereo wind=audio::centre;
    float reflection=0;
};

class WorldSynth {
public:
    WorldSynth();
    ~WorldSynth();
    void reset();
    void update(const WorldSound& scene);
    SoundLayers next(float rolling);
private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace forzero
