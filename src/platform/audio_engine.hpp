#pragma once

#include "core/audio_settings.hpp"
#include "engine/stereo_mix.hpp"
#include "platform/ride_synth.hpp"
#include "platform/world_sound.hpp"
#include "platform/music_stream.hpp"
#include <SDL3/SDL.h>
#include <span>
#include <filesystem>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace forzero {

// Preserve the offline mix. Only live iOS playback uses the extra headroom:
// 2x before the stereo limiter and 2x after its 0.42 ceiling.
inline audio::Stereo ios_playback(audio::OutputStage& stage, audio::Stereo front, audio::Stereo backing,
                                  float master, bool priority) {
    return stage.render(front,backing,master*2.f,priority)*2.f;
}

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
                            const std::filesystem::path& player_audio, bool replace = false);
    static void retire_wav(int slot, const std::filesystem::path& player_audio);
    // One ZIP per scope. -1 imports every slot present, leaving absent slots alone.
    using PackSlots = std::array<bool,SoundCount>;
    static PackSlots install_pack(const std::filesystem::path& source,const std::filesystem::path& folder,int slot=-1);
    static void export_pack(const std::filesystem::path& folder,const std::filesystem::path& destination);
    static std::filesystem::path scope_path(const std::filesystem::path& base, int scope);
    const auto& sources(int scope=0) const { return sources_[std::clamp(scope,0,scope_count-1)]; }
    const auto& all_sources() const { return sources_; }
    const AudioSettings& settings() const { return settings_; }
    void apply_settings(const AudioSettings& settings);
    void select_vehicle(bool motorcycle) { vehicle_scope_=motorcycle?2:1; }
    void shutdown();

    void set_muted(bool muted);
    bool is_muted() const { return muted_; }
    void set_volume(float vol01);
    float volume() const { return master_volume_; }
    void set_use_custom_wavs(bool use_custom);
    bool use_custom_wavs() const { return use_custom_wavs_; }
    bool active() const { return stream_ != nullptr; }
    bool playing() const { return stream_ && !SDL_AudioStreamDevicePaused(stream_); }
    bool sent_signal() const { return sent_signal_; }

    // Scans wav_dir (or last configured dir if empty) for custom WAV overrides.
    // Works even when no audio playback device is open (useful for automated checks).
    int reload_custom_wavs(const std::string& wav_dir = "");
    int custom_wav_count(int scope=0) const;
    bool has_custom_wav(int slot) const;
    static const char* preview_slot_label(int slot);
    bool preview_sound(int slot, int scope=0);
    SlotSetting effective_slot(int slot,int scope) const;

    void play_countdown(bool is_go);
    void play_gate();
    void play_finish(bool is_new_pb);
    void play(SoundSlot slot);
    void play_campus(bool message);

    audio::MusicStream& music() { return music_; }
    void set_map_ambient(std::string_view id,const std::filesystem::path& assets,bool offline=false);
    void set_world(const WorldSound& snapshot) { world_=snapshot; }
    void update(const Rider& rider, bool active);
    void mix(std::span<float> output, const Rider& rider, bool active);
    void mix_stereo(std::span<audio::Stereo> output, const Rider& rider, bool active);

private:
    static std::filesystem::path wav_target(const std::filesystem::path& folder,int slot);
    static std::filesystem::path keep_previous(const std::filesystem::path& target);
    struct SoundClip {
        std::vector<float> samples; // Mono F32 @ 48000 Hz
    };

    struct ActiveVoice {
        const SoundClip* clip = nullptr;
        std::size_t cursor = 0;
        std::size_t delay = 0;
        int slot = -1;
        AudioBus bus = AudioBus::Interface;
        float gain = 1;
        bool riding = false;
        bool priority = false;
    };

    SDL_AudioStream* stream_ = nullptr;
    bool sent_signal_=false;
    bool audio_inited_ = false;
    bool muted_ = false;
    float master_volume_ = 1.f;
    bool use_custom_wavs_ = true;
    std::string wav_dir_ = "assets/audio";
    std::filesystem::path player_audio_;

    std::array<SoundClip, kSlotCount> default_clips_;
    std::array<std::array<SoundClip,kSlotCount>,scope_count> custom_clips_;
    SoundSources sources_{};
    AudioSettings settings_;
    int vehicle_scope_ = 1;
    audio::OutputStage output_stage_;
    audio::Ramp master_gain_;
    std::array<audio::Ramp,bus_count> bus_gains_{};
    bool start_mix_ = true;
    std::vector<ActiveVoice> voices_;
    std::vector<audio::Stereo> mix_buf_;
    RideSynth synth_;
    audio::MusicStream music_;
    audio::MusicStream ambient_;
    std::filesystem::path ambient_path_;
    WorldSound world_;
    WorldSynth surroundings_;
    // Take zero doubles as the sound settings preview.
    std::array<SoundClip, kFreehubTakes - 1> freehub_alternates_;
    std::size_t freehub_take_ = 0;
    double freehub_phase_ = 0.;

    void ensure_default_clips();
    void trigger(int slot, int scope, bool preview=false, std::size_t take=0, std::size_t delay=0);
    static bool load_wav_file(const std::filesystem::path& path, SoundClip& out);
    void push_voice(const SoundClip& clip, int slot, AudioBus bus, float gain,
                    std::size_t delay, bool riding, bool priority);
    void silence();
};

} // namespace forzero
