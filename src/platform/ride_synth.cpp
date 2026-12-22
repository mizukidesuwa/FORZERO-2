#include "platform/ride_synth.hpp"

#include "platform/ride_audio_targets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace forzero {
namespace {

constexpr int kRate = 48000;
constexpr double kRideGain = 0.55;
constexpr double kLandingAttack = 0.008;
constexpr double kLandingRelease = 0.024;
const double kLowpassQ = std::pow(10.0, 1.0 / 20.0);

// One immutable loop shared by all four noise paths, as in FORZERO-6
// src/ui/audio.js ensureRideAudioEngine and src/core/math.js randomSource.
struct Tables {
    std::array<float, 2 * kRate> noise;
    static constexpr int kPeriod = 4096;
    std::array<double, kPeriod + 1> sine;

    Tables() {
        std::uint32_t seed = 118583;
        double last = 0;
        for (float& sample : noise) {
            seed = seed * 1664525u + 1013904223u;
            const double white = seed / 2147483648.0 - 1;
            last = (last + 0.04 * white) / 1.04;
            sample = static_cast<float>(white * 0.55 + last * 1.4);
        }
        for (int i = 0; i < kPeriod; ++i) {
            sine[i] = std::sin(2 * std::numbers::pi * i / kPeriod);
        }
        sine[kPeriod] = sine[0];
    }

    // Phase in [0, 1). Also used for audio-rate filter coefficient updates.
    double sin_cycle(double phase) const {
        const double index = phase * kPeriod;
        const int i = static_cast<int>(index);
        return sine[i] + (sine[i + 1] - sine[i]) * (index - i);
    }
};

const Tables& tables() {
    static const auto data = std::make_unique<const Tables>();
    return *data;
}

// Web Audio setTargetAtTime, retaining the last target across render calls.
struct Param {
    double value;
    double target = value;
    double step = 0;

    void set(double goal, double seconds) {
        target = goal;
        step = -std::expm1(-1.0 / (kRate * seconds));
    }

    double next() {
        const double current = value;
        const double delta = target - value;
        value = std::abs(delta) < 1e-12 ? target : value + delta * step;
        return current;
    }
};

// Web Audio bandpass has unity peak gain and linear Q. Lowpass uses Q in dB
// (default 1 dB). Keep input and output history when the frequency changes.
struct Biquad {
    Param frequency;
    double band_q = 0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;

    double process(double x, const Tables& lut) {
        const double f = std::clamp(frequency.next() / kRate, 0.0, 0.5);
        const double half_sine = lut.sin_cycle(f * 0.5);
        const double cos_w = 1 - 2 * half_sine * half_sine;
        const double alpha = lut.sin_cycle(f) / (2 * (band_q ? band_q : kLowpassQ));
        const double numerator = band_q ? alpha * (x - x2)
                                        : 0.5 * (1 - cos_w) * (x + 2 * x1 + x2);
        const double y = f == 0 ? 0 : (numerator + 2 * cos_w * y1 - (1 - alpha) * y2) / (1 + alpha);
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

struct Oscillator {
    Param frequency;
    double phase = 0;

    double next_phase() {
        const double current = phase;
        phase += std::clamp(frequency.next() / kRate, 0.0, 0.5);
        if (phase >= 1) phase -= 1;
        return current;
    }

    double triangle() {
        const double p = next_phase();
        return 4 * (p < 0.25 ? p : p < 0.75 ? 0.5 - p : p - 1);
    }

    double sawtooth() {
        // Web Audio's ramp crosses zero at phase 0. Smooth the discontinuity
        // at half a cycle with a two-sample polynomial step (polyBLEP).
        const double step = frequency.value / kRate;
        const double p = next_phase() - 0.5;
        const double ramp = p < 0 ? 2 * p + 1 : 2 * p - 1;
        if (std::abs(p) >= step) return ramp;
        const double offset = 1 - std::abs(p) / step;
        return ramp + (p < 0 ? -1 : 1) * offset * offset;
    }
};

} // namespace

// Match campusClick in FORZERO-6 src/ui/audio.js, including the shared noise source.
std::vector<float> campus_click(bool message) {
    Biquad filter{{message?310.:1480.}, message?3.:.75};
    const auto& source=tables();
    std::vector<float> samples(kRate*3/10);
    for (std::size_t i=0;i<samples.size();++i) {
        const double t=std::min(1.,i/(kRate*(message?.28:.075)));
        samples[i]=float(filter.process(source.noise[i],source)*.23*std::pow(.0001/.23,t));
    }
    return samples;
}

struct RideSynth::State {
    std::size_t cursor = 0;
    Biquad wind{{420}, 0.9}, surface{{320}}, slip{{350}, 1.4}, landing{{480}, 0.7}, motor_filter{{350}};
    Oscillator grain{{440}}, thump{{104}}, motor{{440}};
    bool saw = false;
    Param master{kRideGain}, wind_gain{0}, surface_gain{0}, grain_depth{0}, slip_gain{0};
    Param thump_gain{0}, landing_gain{0}, motor_gain{0};

    // FORZERO-6 src/ui/audio.js updateRideAudio. Frequency automation continues
    // while paused. A bicycle has no motor and a trail bike has no twin voice.
    void update(const RideAudioTargets& t, bool active) {
        master.set(active ? kRideGain : 0, 0.05);
        if (!active) {
            wind_gain.set(0, 0.05);
            surface_gain.set(0, 0.05);
            grain_depth.set(0, 0.05);
            slip_gain.set(0, 0.05);
            thump_gain.set(0, 0.025);
            landing_gain.set(0, 0.025);
            motor_gain.set(0, 0.025);
            return;
        }

        wind.frequency.set(t.wind_frequency, 0.08);
        wind_gain.set(t.wind_gain, 0.08);
        surface.frequency.set(t.surface_frequency, 0.025);
        surface_gain.set(t.surface_gain, t.surface_gain ? 0.025 : 0.055);
        grain.frequency.set(t.grain_rate, 0.025);
        grain_depth.set(t.grain_depth, t.surface_gain ? 0.025 : 0.055);
        slip.frequency.set(t.slip_frequency, 0.055);
        slip_gain.set(t.slip_gain, 0.055);
        thump.frequency.set(t.thump_frequency, kLandingAttack);
        thump_gain.set(t.thump, t.thump > thump_gain.value ? kLandingAttack : kLandingRelease);
        landing_gain.set(t.landing_noise, t.landing_noise > landing_gain.value ? kLandingAttack : kLandingRelease);
        motor_gain.set(t.motor_gain, 0.05);
        if (t.motor_frequency > 0) {
            saw = true;
            motor.frequency.set(t.motor_frequency, 0.04);
            motor_filter.frequency.set(320 + t.motor_frequency * 2.25, 0.04);
        }
    }
};

RideSynth::RideSynth() : state_(std::make_unique<State>()) {
    (void)tables(); // Allocate and fill the loop before the first audio buffer.
}

RideSynth::~RideSynth() = default;

void RideSynth::reset() {
    *state_ = State{};
}

void RideSynth::render(float* samples, int count, const RideAudioTargets& targets, bool active) {
    if (count <= 0) return;
    auto& s = *state_;
    const auto& lut = tables();
    s.update(targets, active);
    for (int i = 0; i < count; ++i) {
        const double noise = lut.noise[s.cursor++];
        if (s.cursor == lut.noise.size()) s.cursor = 0;
        const double surface = s.surface_gain.next() + s.grain.triangle() * s.grain_depth.next();
        const double motor = s.saw ? s.motor.sawtooth() : lut.sin_cycle(s.motor.next_phase());
        double sample = s.wind.process(noise, lut) * s.wind_gain.next();
        sample += s.surface.process(noise, lut) * surface;
        sample += s.slip.process(noise, lut) * s.slip_gain.next();
        sample += lut.sin_cycle(s.thump.next_phase()) * s.thump_gain.next();
        sample += s.landing.process(noise, lut) * s.landing_gain.next();
        sample += s.motor_filter.process(motor, lut) * s.motor_gain.next();
        samples[i] = static_cast<float>(sample * s.master.next());
    }
}

} // namespace forzero
