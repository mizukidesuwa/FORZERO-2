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

AudioEngine::SoundClip AudioEngine::load_or_fallback(const std::string& path, const SoundClip& fallback) {
    if (!fs::exists(path)) return fallback;
    SDL_AudioSpec src_spec{};
    Uint8* wav_buf = nullptr;
    Uint32 wav_len = 0;
    if (!SDL_LoadWAV(path.c_str(), &src_spec, &wav_buf, &wav_len)) {
        return fallback;
    }
    SDL_AudioSpec dst_spec{SDL_AUDIO_F32, 1, kSampleRate};
    Uint8* dst_buf = nullptr;
    int dst_len = 0;
    const bool ok = SDL_ConvertAudioSamples(&src_spec, wav_buf, static_cast<int>(wav_len), &dst_spec, &dst_buf, &dst_len);
    SDL_free(wav_buf);
    if (!ok || !dst_buf || dst_len <= 0) {
        if (dst_buf) SDL_free(dst_buf);
        return fallback;
    }
    SoundClip clip;
    const std::size_t count = static_cast<std::size_t>(dst_len) / sizeof(float);
    clip.samples.resize(count);
    std::memcpy(clip.samples.data(), dst_buf, count * sizeof(float));
    SDL_free(dst_buf);
    return clip;
}

bool AudioEngine::init(bool enabled, const std::string& wav_dir) {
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

    const fs::path base(wav_dir);
    clip_countdown_ = load_or_fallback((base / "countdown.wav").string(), make_tone(520.0, 515.0, 0.14, 0.22));
    clip_go_        = load_or_fallback((base / "go.wav").string(),        make_tone(880.0, 990.0, 0.28, 0.28));
    clip_gate_good_ = load_or_fallback((base / "gate.wav").string(),      make_tone(740.0, 1046.0, 0.18, 0.22));
    clip_gate_slow_ = make_tone(440.0, 340.0, 0.20, 0.20);
    clip_finish_    = load_or_fallback((base / "finish.wav").string(),    make_chord({523.25, 659.25, 783.99}, 0.55, 0.30));
    clip_pb_        = load_or_fallback((base / "pb.wav").string(),        make_chord({523.25, 659.25, 783.99, 1046.5}, 0.72, 0.34));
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
    if (!stream_ || muted_ || clip.samples.empty()) return;
    voices_.push_back({&clip, 0, gain});
}

void AudioEngine::play_countdown(bool is_go) {
    push_voice(is_go ? clip_go_ : clip_countdown_, 1.0f);
}

void AudioEngine::play_gate(bool ahead_of_pb) {
    push_voice(ahead_of_pb ? clip_gate_good_ : clip_gate_slow_, 1.0f);
}

void AudioEngine::play_finish(bool is_new_pb) {
    push_voice(is_new_pb ? clip_pb_ : clip_finish_, 1.0f);
}

void AudioEngine::update(double dt_sec, double speed_mps, bool paved, bool is_rain, double brake, bool sprinting) {
    if (!stream_) return;
    if (muted_) {
        voices_.clear();
        return;
    }
    const int queued_bytes = SDL_GetAudioStreamQueued(stream_);
    constexpr int kTargetQueuedBytes = (kSampleRate / 12) * static_cast<int>(sizeof(float)); // ~83ms buffer
    if (queued_bytes >= kTargetQueuedBytes) return;

    const int want_samples = std::clamp(
        static_cast<int>(std::ceil(std::max(dt_sec, 0.016) * kSampleRate)),
        512,
        4096);
    mix_buf_.assign(static_cast<std::size_t>(want_samples), 0.0f);

    const double sp01 = std::clamp(std::abs(speed_mps) / 16.0, 0.0, 1.4);
    const double wind_amp = 0.018 * sp01 * sp01 + (is_rain ? 0.012 : 0.0);
    const double roll_amp = (paved ? 0.012 : 0.024) * sp01;
    const double hub_freq = 42.0 + sp01 * 90.0 + (sprinting ? 18.0 : 0.0);
    const double brake_amp = std::clamp(brake, 0.0, 1.0) * std::min(1.0, sp01 * 2.0) * 0.016;

    for (int i = 0; i < want_samples; ++i) {
        const float n = next_noise();
        wind_phase_ = wind_phase_ * 0.90 + static_cast<double>(n) * 0.10;
        hub_phase_ += kTwoPi * hub_freq / kSampleRate;
        if (hub_phase_ > kTwoPi) hub_phase_ -= kTwoPi;

        double sample = wind_phase_ * wind_amp;
        sample += static_cast<double>(n) * roll_amp * 0.35;
        sample += std::sin(hub_phase_) * (0.008 * sp01 + brake_amp * 0.6);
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

    for (float& s : mix_buf_) s = std::clamp(s, -0.95f, 0.95f);
    SDL_PutAudioStreamData(stream_, mix_buf_.data(), static_cast<int>(mix_buf_.size() * sizeof(float)));
}

} // namespace forzero
