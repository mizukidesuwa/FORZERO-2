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
    std::ofstream output_,audio_,stereo_,scene_;
public:
    void open(const std::string& directory,bool sound=false) {
        if(directory.empty()) throw std::runtime_error("--trace-camera requires --capture-dir");
        std::filesystem::create_directories(directory);
        output_.open(std::filesystem::path(directory)/"motion.jsonl",std::ios::binary);
        if(!output_) throw std::runtime_error("Cannot open motion trace");
        output_<<std::setprecision(17)<<std::boolalpha;
        if(sound) {
            audio_.open(std::filesystem::path(directory)/"ride.f32",std::ios::binary);
            stereo_.open(std::filesystem::path(directory)/"stereo.f32",std::ios::binary);
            scene_.open(std::filesystem::path(directory)/"sound.csv");
            if(!audio_ || !stereo_ || !scene_) throw std::runtime_error("Cannot open ride audio");
            scene_<<"trees,city,shore,rain,wet,night,cover,wind,others,nearest,pan,gear,braking,impacts\n";
        }
    }
    // Scripted capture advances two 120 Hz steps per image. Mix exactly
    // 1/60 s of the game's own audio, independent of GPU readback stalls.
    void mix(AudioEngine& engine,const Rider& rider,const WorldSound& world) {
        scene_<<world.trees<<','<<world.city<<','<<world.shore<<','<<world.rain<<','<<world.wet<<','
              <<world.night<<','<<world.cover<<','<<world.wind<<','<<world.count<<','
              <<world.near.front().distance<<','<<world.near.front().lateral<<','<<rider.gear<<','
              <<rider.brake<<','<<rider.traffic.impacts<<'\n';
        std::array<float,48000/60> samples;
        std::array<audio::Stereo,48000/60> stereo;
        engine.mix_stereo(stereo,rider,true);
        for(std::size_t i=0;i<samples.size();++i) samples[i]=(stereo[i].left+stereo[i].right)*.5f;
        if(!stereo_.write(reinterpret_cast<const char*>(stereo.data()),sizeof(stereo)) ||
           !audio_.write(reinterpret_cast<const char*>(samples.data()),sizeof(samples)))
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
