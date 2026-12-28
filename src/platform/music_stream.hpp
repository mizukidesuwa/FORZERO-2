#pragma once

#include "engine/stereo_mix.hpp"
#include <filesystem>
#include <memory>
#include <span>

namespace forzero::audio {

struct MusicInfo {
    double seconds=0;
    float trim=1;
};
// Import check runs on the existing document worker. Never raises file gain.
MusicInfo inspect_mp3(const std::filesystem::path& path);

// One lazy decoder, bounded stereo queue. All commands and reads are from the
// owning thread. The worker never holds a game reference or opens an output.
class MusicStream {
public:
    MusicStream();
    ~MusicStream();
    MusicStream(const MusicStream&)=delete;
    MusicStream& operator=(const MusicStream&)=delete;
    void play(const std::filesystem::path& path,double start=0,float gain=1,bool loop=false);
    void pause(bool value);
    void stop();
    void close();
    double position() const;
    bool ended() const;
    bool failed() const;
    bool playing() const;
    void read(std::span<Stereo> frames);
    // Only scripted captures and tests wait for decode. Real-time reads never wait for I/O.
    void offline(bool value) { offline_=value; }
private:
    struct State;
    std::unique_ptr<State> state_;
    bool offline_=false;
};

} // namespace forzero::audio
