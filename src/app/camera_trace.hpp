#pragma once
#include "render/camera.hpp"
#include "platform/audio_engine.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace forzero {

// A development capture only. The reference viewer replays this pose stream
// through its own camera. Trajectories are not read back into the simulation.
class CameraTrace {
    std::ofstream output_,audio_;
public:
    void open(const std::string& directory,bool sound=false) {
        if(directory.empty()) throw std::runtime_error("--trace-camera requires --capture-dir");
        std::filesystem::create_directories(directory);
        output_.open(std::filesystem::path(directory)/"motion.jsonl",std::ios::binary);
        if(!output_) throw std::runtime_error("Cannot open motion trace");
        output_<<std::setprecision(17)<<std::boolalpha;
        if(sound) {
            audio_.open(std::filesystem::path(directory)/"ride.f32",std::ios::binary);
            if(!audio_) throw std::runtime_error("Cannot open ride audio");
        }
    }
    // Scripted capture advances two 120 Hz steps per image. Mix exactly
    // 1/60 s of the game's own audio, independent of GPU readback stalls.
    void mix(AudioEngine& engine,const Rider& rider) {
        std::array<float,48000/60> samples;
        engine.mix(samples,rider,true);
        if(!audio_.write(reinterpret_cast<const char*>(samples.data()),sizeof(samples)))
            throw std::runtime_error("Writing ride audio failed");
    }
    void record(int tick,const Rider& r,const CameraFrame& cam) {
        if(!output_.is_open()) return;
        const auto& t=r.terrain_contact;
        auto xyz=[&](Vec3 v) {
            output_<<'['<<v.x<<','<<v.y<<','<<v.z<<']';
        };
        output_<<"{\"tick\":"<<tick<<",\"eye\":";
        xyz(cam.eye);
        output_<<",\"back\":";
        xyz(cam.back);
        output_<<",\"position\":";
        xyz(r.position);
        output_<<",\"speed\":"<<r.speed<<",\"heading\":"<<r.heading
            <<",\"lateralSpeed\":"<<r.lateral_speed<<",\"yawRate\":"<<r.yaw_rate
            <<",\"steering\":"<<r.steering<<",\"slideAngle\":"<<r.slide_angle
            <<",\"gripLoad\":"<<r.grip_load<<",\"puddleDepth\":"<<r.puddle_depth
            <<",\"lean\":"<<r.lean<<",\"travel\":"<<r.travel<<",\"pedalPhase\":"<<r.pedal_phase
            <<",\"paved\":"<<r.paved<<",\"surfaceKind\":"<<std::quoted(r.surface_kind)
            <<",\"terrainContact\":{\"pitch\":"<<t.pitch<<",\"groundedSupport\":"<<t.grounded_support
            <<",\"front\":"<<t.front<<",\"rear\":"<<t.rear<<",\"overDeck\":"<<t.over_deck
            <<",\"offset\":"<<t.offset<<",\"verticalSpeed\":"<<t.vertical_speed
            <<",\"frontGap\":"<<t.front_gap<<",\"rearGap\":"<<t.rear_gap
            <<",\"awaitingLanding\":"<<t.awaiting_landing<<",\"landing\":"<<t.landing<<"}}\n";
        if(!output_) throw std::runtime_error("Writing motion trace failed");
    }
};
} // namespace forzero
