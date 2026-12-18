#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <vector>

namespace forzero {

class AudioEngine {
public:
    AudioEngine() = default;
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool init(bool enabled, const std::string& wav_dir = "assets/audio");
    void shutdown();

    void set_muted(bool muted) { muted_ = muted; }
    bool is_muted() const { return muted_; }
    bool active() const { return stream_ != nullptr; }

    void play_countdown(bool is_go);
    void play_gate(bool ahead_of_pb);
    void play_finish(bool is_new_pb);

    void update(double dt_sec, double speed_mps, bool paved, bool is_rain, double brake, bool sprinting);

private:
    struct SoundClip {
        std::vector<float> samples; // Mono F32 @ 48000 Hz
    };

    struct ActiveVoice {
        const SoundClip* clip = nullptr;
        std::size_t cursor = 0;
        float gain = 1.0f;
    };

    SDL_AudioStream* stream_ = nullptr;
    bool audio_inited_ = false;
    bool muted_ = false;

    SoundClip clip_countdown_;
    SoundClip clip_go_;
    SoundClip clip_gate_good_;
    SoundClip clip_gate_slow_;
    SoundClip clip_finish_;
    SoundClip clip_pb_;

    std::vector<ActiveVoice> voices_;
    std::vector<float> mix_buf_;
    double wind_phase_ = 0.0;
    double hub_phase_ = 0.0;
    std::uint32_t rng_ = 0x12345678u;

    SoundClip load_or_fallback(const std::string& path, const SoundClip& fallback);
    static SoundClip make_tone(double freq_hz, double end_freq_hz, double duration_sec, double volume);
    static SoundClip make_chord(const std::vector<double>& freqs_hz, double duration_sec, double volume);
    void push_voice(const SoundClip& clip, float gain);
    float next_noise();
};

} // namespace forzero
