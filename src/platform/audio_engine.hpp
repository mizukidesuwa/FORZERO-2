#pragma once

#include "core/sound_slots.hpp"
#include "platform/ride_synth.hpp"
#include <SDL3/SDL.h>
#include <span>
#include <filesystem>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace forzero {

struct Rider;
class AudioEngine {
public:
    static constexpr int kSlotFreehub = SoundSlot::Freehub;
    static constexpr int kSlotGate = SoundSlot::Gate;
    static constexpr int kSlotCount = SoundCount;

    AudioEngine() = default;
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool init(bool enabled, const std::string& wav_dir = "assets/audio",
              const std::filesystem::path& player_audio = {});
    // Accept only decodable, bounded audio. A failed import preserves the old clip.
    static void install_wav(int slot,const std::filesystem::path& source,
                            const std::filesystem::path& player_audio);
    void shutdown();

    void set_muted(bool muted);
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
    void play_gate();
    void play_finish(bool is_new_pb);
    void play(SoundSlot slot);
    void play_campus(bool message);

    void update(const Rider& rider, bool active);
    void mix(std::span<float> output, const Rider& rider, bool active);

private:
    struct SoundClip {
        std::vector<float> samples; // Mono F32 @ 48000 Hz
    };

    struct ActiveVoice {
        const SoundClip* clip = nullptr;
        std::size_t cursor = 0;
        std::size_t delay = 0;
        bool riding = false;
    };

    SDL_AudioStream* stream_ = nullptr;
    bool audio_inited_ = false;
    bool muted_ = false;
    float master_volume_ = 1.f;
    bool use_custom_wavs_ = true;
    std::string wav_dir_ = "assets/audio";
    std::filesystem::path player_audio_;

    std::array<SoundClip, kSlotCount> default_clips_;
    std::array<SoundClip, kSlotCount> custom_clips_;
    std::array<bool, kSlotCount> has_custom_{};
    std::vector<ActiveVoice> voices_;
    std::vector<float> mix_buf_;
    RideSynth synth_;
    double freehub_phase_ = 0.;

    void ensure_default_clips();
    const SoundClip& clip_for(int slot) const;
    static bool load_wav_file(const std::filesystem::path& path, SoundClip& out);
    void push_voice(const SoundClip& clip, std::size_t delay = 0, bool riding = false);
    void silence();
};

} // namespace forzero
