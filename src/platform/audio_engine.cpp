#include "platform/audio_engine.hpp"
#include "platform/ride_audio_targets.hpp"
#include "platform/ride_tones.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <chrono>

namespace fs = std::filesystem;

namespace forzero {

namespace {

constexpr int kSampleRate = 48000;
} // namespace

AudioEngine::~AudioEngine() {
    shutdown();
}

void AudioEngine::ensure_default_clips() {
    if (!default_clips_[0].samples.empty()) return;
    for (int i = 0; i < kSlotCount; ++i)
        default_clips_[i].samples = ride_tone(sound_slots[i].key);
}

bool AudioEngine::load_wav_file(const fs::path& path, SoundClip& out) {
    std::error_code ec;
    if(!fs::is_regular_file(fs::symlink_status(path,ec)) || fs::file_size(path,ec)>16*1024*1024) return false;
    const auto location=fs::absolute(path,ec).u8string();
    if(ec) return false;
    SDL_AudioSpec src_spec{};
    Uint8* wav_buf = nullptr;
    Uint32 wav_len = 0;
    if (!SDL_LoadWAV(reinterpret_cast<const char*>(location.c_str()), &src_spec, &wav_buf, &wav_len))
        return false;
    const auto frame_bytes=SDL_AUDIO_FRAMESIZE(src_spec);
    if(src_spec.channels<1 || src_spec.channels>8 || src_spec.freq<4000 || src_spec.freq>384000 ||
       frame_bytes<=0 || !wav_len || wav_len%frame_bytes ||
       wav_len>std::uint64_t(frame_bytes)*src_spec.freq*30) {
        SDL_free(wav_buf);
        return false;
    }
    SDL_AudioSpec dst_spec{SDL_AUDIO_F32, 1, kSampleRate};
    Uint8* dst_buf = nullptr;
    int dst_len = 0;
    const bool ok = SDL_ConvertAudioSamples(&src_spec, wav_buf, static_cast<int>(wav_len), &dst_spec, &dst_buf, &dst_len);
    SDL_free(wav_buf);
    if (!ok || !dst_buf || dst_len <= 0) {
        if (dst_buf) SDL_free(dst_buf);
        return false;
    }
    const std::size_t count = static_cast<std::size_t>(dst_len) / sizeof(float);
    out.samples.resize(count);
    std::memcpy(out.samples.data(), dst_buf, count * sizeof(float));
    SDL_free(dst_buf);
    for(auto& sample:out.samples) {
        if(!std::isfinite(sample)) {out.samples.clear();return false;}
        sample=std::clamp(sample,-1.f,1.f);
    }
    return true;
}

void AudioEngine::install_wav(int slot,const fs::path& source,const fs::path& player_audio) {
    SoundClip decoded;
    if(slot<0 || slot>=kSlotCount || player_audio.empty() || !load_wav_file(source,decoded))
        throw std::runtime_error("请选择 30 秒以内的 WAV 音效");
    fs::create_directories(player_audio);
    if(!fs::is_directory(fs::symlink_status(player_audio))) throw std::runtime_error("音效目录不可用");
    const auto target=player_audio/sound_slots[slot].file;
    auto temp=target;
    temp+="."+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".tmp";
    fs::copy_file(source,temp,fs::copy_options::none);
    std::error_code ec;
    fs::rename(temp,target,ec);
    if(ec) {
        fs::remove(temp,ec);
        throw std::runtime_error("音效未更改，请检查存储空间");
    }
}

int AudioEngine::reload_custom_wavs(const std::string& wav_dir) {
    ensure_default_clips();
    if (!wav_dir.empty()) wav_dir_ = wav_dir;
    voices_.clear();
    const fs::path base(wav_dir_);
    int loaded = 0;
    for (int s = 0; s < kSlotCount; ++s) {
        custom_clips_[s].samples.clear();
        has_custom_[s] = false;
        // The first generation named this slot checkpoint. Keep existing gate.wav packs working.
        auto load=[&](const fs::path& dir) {
            return !dir.empty() && (load_wav_file(dir / sound_slots[s].file, custom_clips_[s]) ||
                (s==kSlotGate && load_wav_file(dir / "checkpoint.wav",custom_clips_[s])));
        };
        if(load(player_audio_) || load(base)) {
            has_custom_[s] = true;
            ++loaded;
        }
    }
    return loaded;
}

int AudioEngine::custom_wav_count() const {
    int count = 0;
    for (bool b : has_custom_) {
        if (b) ++count;
    }
    return count;
}

bool AudioEngine::has_custom_wav(int slot) const {
    if (slot < 0 || slot >= kSlotCount) return false;
    return has_custom_[slot];
}

const char* AudioEngine::preview_slot_label(int slot) {
    return sound_slots[std::clamp(slot, 0, kSlotCount - 1)].name;
}

const AudioEngine::SoundClip& AudioEngine::clip_for(int slot) const {
    const int s = std::clamp(slot, 0, kSlotCount - 1);
    if (use_custom_wavs_ && has_custom_[s] && !custom_clips_[s].samples.empty()) {
        return custom_clips_[s];
    }
    return default_clips_[s];
}

void AudioEngine::silence() {
    voices_.clear();
    freehub_phase_ = 0.;
    synth_.reset();
    if (stream_) SDL_ClearAudioStream(stream_);
}

void AudioEngine::set_muted(bool muted) {
    if (muted && !muted_) silence();
    muted_ = muted;
}

void AudioEngine::set_volume(float vol01) {
    if (vol01 <= 0 && master_volume_ > 0) silence();
    master_volume_ = std::clamp(vol01, 0.0f, 1.0f);
}

bool AudioEngine::init(bool enabled, const std::string& wav_dir,const fs::path& player_audio) {
    player_audio_=player_audio;
    wav_dir_ = wav_dir;
    ensure_default_clips();
    reload_custom_wavs(wav_dir);
    if (!enabled) return false;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        return false;
    }
    audio_inited_ = true;

    SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kSampleRate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!stream_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_inited_ = false;
        return false;
    }
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void AudioEngine::shutdown() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
    if (audio_inited_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_inited_ = false;
    }
    voices_.clear();
}

void AudioEngine::push_voice(const SoundClip& clip, std::size_t delay, bool riding) {
    if (muted_ || master_volume_ <= 0 || clip.samples.empty()) return;
    voices_.push_back({&clip, 0, delay, riding});
}

void AudioEngine::preview_sound(int slot) {
    ensure_default_clips();
    if (slot == SoundSlot::PersonalBest && !(use_custom_wavs_ && has_custom_[slot]))
        slot = SoundSlot::Finish;
    push_voice(clip_for(slot));
}

void AudioEngine::play(SoundSlot slot) {
    preview_sound(slot);
}

void AudioEngine::play_campus(bool message) {
    static const SoundClip clips[]={{campus_click(false)},{campus_click(true)}};
    push_voice(clips[message]);
}

void AudioEngine::play_countdown(bool is_go) {
    play(is_go ? SoundSlot::Go : SoundSlot::Countdown);
}

void AudioEngine::play_gate() {
    play(SoundSlot::Gate);
}

void AudioEngine::play_finish(bool is_new_pb) {
    play(is_new_pb ? SoundSlot::PersonalBest : SoundSlot::Finish);
}

void AudioEngine::mix(std::span<float> output, const Rider& rider, bool active) {
    if (muted_ || master_volume_ <= 0) {
        std::fill(output.begin(), output.end(), 0.f);
        return;
    }
    const auto targets = ride_audio_targets(rider);
    synth_.render(output.data(), static_cast<int>(output.size()), targets, active);
    if (active && targets.freewheel_rate > 0) {
        // Count samples consumed, independent of the display frame rate or SDL queue fill.
        const double advance = targets.freewheel_rate / kSampleRate;
        for (std::size_t i = 0; i < output.size(); ++i) {
            freehub_phase_ += advance;
            if (freehub_phase_ >= 1.) {
                freehub_phase_ -= 1.;
                push_voice(clip_for(kSlotFreehub), i, true);
            }
        }
    } else {
        freehub_phase_ = 0.;
    }
    for (auto& voice : voices_) {
        if (voice.riding && !active) continue;
        const auto& samples = voice.clip->samples;
        const auto skip = std::min(voice.delay, output.size());
        voice.delay -= skip;
        const auto take = std::min(samples.size() - voice.cursor, output.size() - skip);
        for (std::size_t i = 0; i < take; ++i) output[skip + i] += samples[voice.cursor + i];
        voice.cursor += take;
    }
    std::erase_if(voices_, [active](const ActiveVoice& v) {
        return (v.riding && !active) || v.cursor == v.clip->samples.size();
    });
    for (auto& sample : output) sample = std::clamp(sample * master_volume_, -1.f, 1.f);
}

void AudioEngine::update(const Rider& rider, bool active) {
    if (!stream_ || muted_ || master_volume_ <= 0) {
        voices_.clear();
        return;
    }
    const int queued = SDL_GetAudioStreamQueued(stream_);
    if (queued < 0) return;
    const int count = kSampleRate / 20 - queued / static_cast<int>(sizeof(float));
    if (count < 128) return;
    mix_buf_.resize(count);
    mix(mix_buf_, rider, active);
    SDL_PutAudioStreamData(stream_, mix_buf_.data(), count * static_cast<int>(sizeof(float)));
}

} // namespace forzero
