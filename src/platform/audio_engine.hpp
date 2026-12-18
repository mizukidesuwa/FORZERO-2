#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace forzero {

class AudioEngine {
public:
    static constexpr int kSlotFreehub = 0;
    static constexpr int kSlotGate = 1;
    static constexpr int kSlotPb = 2;
    static constexpr int kSlotGo = 3;
    static constexpr int kSlotCountdown = 4;
    static constexpr int kSlotFinish = 5;
    static constexpr int kSlotCount = 6;

    AudioEngine() = default;
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool init(bool enabled, const std::string& wav_dir = "assets/audio");
    void shutdown();

    void set_muted(bool muted) { muted_ = muted; }
    bool is_muted() const { return muted_; }
    void set_volume(float vol01);
    float volume() const { return master_volume_; }
    void set_use_custom_wavs(bool use_custom) { use_custom_wavs_ = use_custom; }
    bool use_custom_wavs() const { return use_custom_wavs_; }
    bool active() const { return stream_ != nullptr; }

    // Scans wav_dir (or last configured dir if empty) for custom WAV overrides.
    // Works even when no audio playback device is open (useful for automated checks).
    int reload_custom_wavs(const std::string& wav_dir = "");
    int custom_wav_count() const;
    bool has_custom_wav(int slot) const;
    static const char* preview_slot_label(int slot);
    void preview_sound(int slot);

    void play_countdown(bool is_go);
    void play_gate(bool ahead_of_pb);
    void play_finish(bool is_new_pb);

    void update(
        double dt_sec,
        double speed_mps,
        bool paved,
        bool is_rain,
        double brake,
        bool sprinting,
        bool coasting = false,
        bool is_trail = false,
        double rpm = 1300.0,
        int gear = 0,
        bool skill_active = false,
        double slip = 0.0,
        double throttle = 0.0);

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
    float master_volume_ = 0.85f;
    bool use_custom_wavs_ = true;
    std::string wav_dir_ = "assets/audio";

    std::array<SoundClip, kSlotCount> default_clips_;
    std::array<SoundClip, kSlotCount> custom_clips_;
    std::array<bool, kSlotCount> has_custom_{};
    SoundClip default_gate_slow_;

    std::vector<ActiveVoice> voices_;
    std::vector<float> mix_buf_;
    double wind_phase_ = 0.0;
    double hub_phase_ = 0.0;
    double freehub_accum_ = 0.0;
    std::uint32_t rng_ = 0x12345678u;

    void ensure_default_clips();
    const SoundClip& clip_for(int slot) const;
    bool load_wav_file(const std::string& path, SoundClip& out);
    static SoundClip make_tone(double freq_hz, double end_freq_hz, double duration_sec, double volume);
    static SoundClip make_chord(const std::vector<double>& freqs_hz, double duration_sec, double volume);
    static SoundClip make_freehub_click();
    void push_voice(const SoundClip& clip, float gain);
    float next_noise();
};

} // namespace forzero
