#include "platform/audio_engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

namespace forzero {

namespace {

constexpr int kSampleRate = 48000;
constexpr double kTwoPi = 6.28318530717958647692;

const char* slot_filename(int slot) {
    switch (slot) {
        case AudioEngine::kSlotFreehub:   return "freehub.wav";
        case AudioEngine::kSlotGate:      return "gate.wav";
        case AudioEngine::kSlotPb:        return "pb.wav";
        case AudioEngine::kSlotGo:        return "go.wav";
        case AudioEngine::kSlotCountdown: return "countdown.wav";
        case AudioEngine::kSlotFinish:    return "finish.wav";
        default: return "";
    }
}

} // namespace

AudioEngine::~AudioEngine() {
    shutdown();
}

float AudioEngine::next_noise() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float>(static_cast<double>(rng_ & 0xFFFFu) / 32768.0 - 1.0);
}

AudioEngine::SoundClip AudioEngine::make_tone(double freq_hz, double end_freq_hz, double duration_sec, double volume) {
    const std::size_t n = static_cast<std::size_t>(std::max(1.0, duration_sec * kSampleRate));
    SoundClip clip;
    clip.samples.resize(n);
    double phase = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(n);
        const double f = freq_hz + (end_freq_hz - freq_hz) * t;
        phase += kTwoPi * f / kSampleRate;
        const double env = std::min(1.0, t * 28.0) * std::pow(1.0 - t, 1.6);
        clip.samples[i] = static_cast<float>(std::sin(phase) * env * volume);
    }
    return clip;
}

AudioEngine::SoundClip AudioEngine::make_chord(const std::vector<double>& freqs_hz, double duration_sec, double volume) {
    const std::size_t n = static_cast<std::size_t>(std::max(1.0, duration_sec * kSampleRate));
    SoundClip clip;
    clip.samples.assign(n, 0.0f);
    if (freqs_hz.empty()) return clip;
    const double per_note = volume / static_cast<double>(freqs_hz.size());
    for (std::size_t fi = 0; fi < freqs_hz.size(); ++fi) {
        const double delay = static_cast<double>(fi) * 0.055;
        double phase = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double sec = static_cast<double>(i) / kSampleRate - delay;
            if (sec < 0.0) continue;
            const double rem = std::max(0.0, duration_sec - delay);
            const double t = std::clamp(sec / std::max(0.01, rem), 0.0, 1.0);
            phase += kTwoPi * freqs_hz[fi] / kSampleRate;
            const double env = std::min(1.0, t * 22.0) * std::pow(1.0 - t, 1.5);
            clip.samples[i] += static_cast<float>(std::sin(phase) * env * per_note);
        }
    }
    return clip;
}

AudioEngine::SoundClip AudioEngine::make_freehub_click() {
    // Crisp ~12ms metallic pawl click
    const std::size_t n = static_cast<std::size_t>(0.012 * kSampleRate);
    SoundClip clip;
    clip.samples.resize(n);
    std::uint32_t local_rng = 0x51A7F3C1u;
    double p1 = 0.0;
    double p2 = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(n);
        const double env = std::exp(-t * 9.5);
        p1 += kTwoPi * 3600.0 / kSampleRate;
        p2 += kTwoPi * 5450.0 / kSampleRate;
        local_rng ^= local_rng << 13;
        local_rng ^= local_rng >> 17;
        local_rng ^= local_rng << 5;
        const double noise = static_cast<double>(local_rng & 0xFFFFu) / 32768.0 - 1.0;
        clip.samples[i] = static_cast<float>((std::sin(p1) * 0.50 + std::sin(p2) * 0.30 + noise * 0.25) * env * 0.22);
    }
    return clip;
}

void AudioEngine::ensure_default_clips() {
    if (!default_clips_[kSlotFreehub].samples.empty()) return;
    default_clips_[kSlotFreehub]   = make_freehub_click();
    default_clips_[kSlotGate]      = make_tone(740.0, 1046.0, 0.18, 0.22);
    default_clips_[kSlotPb]        = make_chord({523.25, 659.25, 783.99, 1046.5}, 0.72, 0.34);
    default_clips_[kSlotGo]        = make_tone(880.0, 990.0, 0.28, 0.28);
    default_clips_[kSlotCountdown] = make_tone(520.0, 515.0, 0.14, 0.22);
    default_clips_[kSlotFinish]    = make_chord({523.25, 659.25, 783.99}, 0.55, 0.30);
    default_gate_slow_             = make_tone(440.0, 340.0, 0.20, 0.20);
}

bool AudioEngine::load_wav_file(const std::string& path, SoundClip& out) {
    if (!fs::exists(path)) return false;
    SDL_AudioSpec src_spec{};
    Uint8* wav_buf = nullptr;
    Uint32 wav_len = 0;
    if (!SDL_LoadWAV(path.c_str(), &src_spec, &wav_buf, &wav_len)) {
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
    return true;
}

int AudioEngine::reload_custom_wavs(const std::string& wav_dir) {
    ensure_default_clips();
    if (!wav_dir.empty()) wav_dir_ = wav_dir;
    const fs::path base(wav_dir_);
    int loaded = 0;
    for (int s = 0; s < kSlotCount; ++s) {
        custom_clips_[s].samples.clear();
        has_custom_[s] = false;
        const char* fn = slot_filename(s);
        if (fn && fn[0] != '\0' && load_wav_file((base / fn).string(), custom_clips_[s])) {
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
    switch (slot) {
        case kSlotFreehub: return "FREEHUB";
        case kSlotGate:    return "GATE";
        case kSlotPb:      return "PB";
        case kSlotGo:      return "GO";
        default:           return "FREEHUB";
    }
}

const AudioEngine::SoundClip& AudioEngine::clip_for(int slot) const {
    const int s = std::clamp(slot, 0, kSlotCount - 1);
    if (use_custom_wavs_ && has_custom_[s] && !custom_clips_[s].samples.empty()) {
        return custom_clips_[s];
    }
    return default_clips_[s];
}

void AudioEngine::set_volume(float vol01) {
    master_volume_ = std::clamp(vol01, 0.0f, 1.0f);
}

bool AudioEngine::init(bool enabled, const std::string& wav_dir) {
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

void AudioEngine::push_voice(const SoundClip& clip, float gain) {
    if (!stream_ || muted_ || master_volume_ <= 1e-4f || clip.samples.empty()) return;
    voices_.push_back({&clip, 0, gain});
}

void AudioEngine::preview_sound(int slot) {
    ensure_default_clips();
    const int s = std::clamp(slot, 0, 3);
    push_voice(clip_for(s), 1.0f);
}

void AudioEngine::play_countdown(bool is_go) {
    ensure_default_clips();
    push_voice(clip_for(is_go ? kSlotGo : kSlotCountdown), 1.0f);
}

void AudioEngine::play_gate(bool ahead_of_pb) {
    ensure_default_clips();
    if (ahead_of_pb) push_voice(clip_for(kSlotGate), 1.0f);
    else push_voice(default_gate_slow_, 1.0f);
}

void AudioEngine::play_finish(bool is_new_pb) {
    ensure_default_clips();
    push_voice(clip_for(is_new_pb ? kSlotPb : kSlotFinish), 1.0f);
}

void AudioEngine::update(
    double dt_sec,
    double speed_mps,
    bool paved,
    bool is_rain,
    double brake,
    bool sprinting,
    bool coasting,
    bool is_trail,
    double rpm,
    int gear,
    bool skill_active,
    double slip,
    double throttle) {
    (void)gear;
    if (!stream_) return;
    if (muted_ || master_volume_ <= 1e-4f) {
        voices_.clear();
        return;
    }
    const int queued_bytes = SDL_GetAudioStreamQueued(stream_);
    constexpr int kTargetQueuedBytes = (kSampleRate / 12) * static_cast<int>(sizeof(float)); // ~83ms buffer
    if (queued_bytes >= kTargetQueuedBytes) return;

    // Trigger procedural or custom freehub ratchet clicks when coasting on bicycle only
    if (!is_trail && coasting && std::abs(speed_mps) > 1.5) {
        const double click_hz = std::clamp(14.0 + std::abs(speed_mps) * 4.5, 16.0, 75.0);
        freehub_accum_ += std::max(dt_sec, 0.0) * click_hz;
        int fired = 0;
        while (freehub_accum_ >= 1.0 && fired < 2) {
            freehub_accum_ -= 1.0;
            push_voice(clip_for(kSlotFreehub), 0.36f);
            ++fired;
        }
        if (freehub_accum_ > 1.0) freehub_accum_ = 0.0;
    } else {
        freehub_accum_ = 0.0;
    }

    const int want_samples = std::clamp(
        static_cast<int>(std::ceil(std::max(dt_sec, 0.016) * kSampleRate)),
        512,
        4096);
    mix_buf_.assign(static_cast<std::size_t>(want_samples), 0.0f);

    const double sp01 = std::clamp(std::abs(speed_mps) / 16.0, 0.0, 1.4);
    const double wind_amp = 0.018 * sp01 * sp01 + (is_rain ? 0.012 : 0.0);
    const double roll_amp = (paved ? 0.012 : 0.024) * sp01;
    // Match FORZERO-6 motorAudio.trail (sawtooth: base=33, speedPitch=4.2, skillPitch=18, slipPitch=32, gain=0.049)
    const double rpm01 = std::clamp((rpm - 1300.0) / 8200.0, 0.0, 1.2);
    const double hub_freq = is_trail
        ? (33.0 + std::abs(speed_mps) * 4.2 + rpm01 * 24.0 + (skill_active ? 18.0 : 0.0) + std::clamp(slip, 0.0, 1.0) * 32.0)
        : (42.0 + sp01 * 90.0 + (sprinting ? 18.0 : 0.0));
    const double engine_gain = is_trail ? (0.049 * (0.55 + 0.45 * std::clamp(throttle, 0.0, 1.0) + (skill_active ? 0.18 : 0.0))) : 0.0;
    const double brake_amp = std::clamp(brake, 0.0, 1.0) * std::min(1.0, sp01 * 2.0) * 0.016;

    static double engine_lp = 0.0;
    for (int i = 0; i < want_samples; ++i) {
        const float n = next_noise();
        wind_phase_ = wind_phase_ * 0.90 + static_cast<double>(n) * 0.10;
        hub_phase_ += kTwoPi * hub_freq / kSampleRate;
        if (hub_phase_ > kTwoPi) hub_phase_ -= kTwoPi;

        double sample = wind_phase_ * wind_amp;
        sample += static_cast<double>(n) * roll_amp * 0.35;
        if (is_trail) {
            const double saw = (hub_phase_ / kTwoPi) * 2.0 - 1.0;
            engine_lp = engine_lp * 0.84 + saw * 0.16; // warm low-pass thumper tone
            sample += engine_lp * engine_gain + std::sin(hub_phase_) * brake_amp * 0.4;
        } else {
            sample += std::sin(hub_phase_) * (0.008 * sp01 + brake_amp * 0.6);
        }
        mix_buf_[static_cast<std::size_t>(i)] = static_cast<float>(sample);
    }

    for (std::size_t vi = 0; vi < voices_.size();) {
        auto& v = voices_[vi];
        if (!v.clip || v.cursor >= v.clip->samples.size()) {
            voices_.erase(voices_.begin() + static_cast<std::ptrdiff_t>(vi));
            continue;
        }
        const std::size_t avail = v.clip->samples.size() - v.cursor;
        const std::size_t take = std::min<std::size_t>(avail, static_cast<std::size_t>(want_samples));
        for (std::size_t i = 0; i < take; ++i) {
            mix_buf_[i] += v.clip->samples[v.cursor + i] * v.gain;
        }
        v.cursor += take;
        if (v.cursor >= v.clip->samples.size()) {
            voices_.erase(voices_.begin() + static_cast<std::ptrdiff_t>(vi));
        } else {
            ++vi;
        }
    }

    for (float& s : mix_buf_) s = std::clamp(s * master_volume_, -0.95f, 0.95f);
    SDL_PutAudioStreamData(stream_, mix_buf_.data(), static_cast<int>(mix_buf_.size() * sizeof(float)));
}

} // namespace forzero
