#include "platform/ride_synth.hpp"

#include "platform/ride_audio_targets.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <span>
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

};

#include "ride_bank.inc"

// Loops are crossfaded offline. Keep fractional positions across SDL blocks.
struct Loop {
    double position = 0;
    double next(std::span<const std::uint16_t> pcm, double rate) {
        const auto i = static_cast<std::size_t>(position);
        const auto j = i + 1 == pcm.size() ? 0 : i + 1;
        const double a = std::bit_cast<std::int16_t>(pcm[i]);
        const double b = std::bit_cast<std::int16_t>(pcm[j]);
        const double value = a + (b - a) * (position - i);
        position += rate / 3;
        if (position >= pcm.size()) position -= pcm.size();
        return value / 32768;
    }
};

} // namespace

std::vector<float> freehub_tick() {
    Loop wheel;
    std::vector<float> tick(1152);
    double soft = 0;
    for (std::size_t i = 0; i < tick.size(); ++i) {
        soft += .34 * (wheel.next(wheel_pcm, .84) - soft);
        const double t = double(i) / tick.size();
        tick[i] = float(.046 * soft * std::min(1., t * 14) * (1-t) * (1-t));
    }
    return tick;
}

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
    Biquad wind{{420}, .68}, slip{{350}, 1.1}, landing{{480}, .7};
    Oscillator thump{{104}};
    Loop road, stones, grass, chain, idle, cruise, pull;
    Param rolling{1}, asphalt{0}, grit{0}, turf{0}, cadence{1}, drive{0};
    Param revs{0}, load{0}, engine{0};
    Param master{kRideGain}, wind_gain{0}, slip_gain{0};
    Param thump_gain{0}, landing_gain{0};
    double grass_low = 0;

    void update(const RideAudioTargets& t, bool active) {
        master.set(active ? kRideGain : 0, .05);
        rolling.set(t.rolling_rate, .06);
        asphalt.set(active ? t.road_gain : 0, .034);
        grit.set(active ? t.gravel_gain : 0, .034);
        turf.set(active ? t.grass_gain : 0, .034);
        cadence.set(t.chain_rate, .07);
        drive.set(active ? t.chain_gain : 0, .045);
        engine.set(active && t.running ? 1 : 0, .045);
        revs.set(t.revs, .055);
        load.set(t.load, .035);
        wind.frequency.set(t.wind_frequency * .73, .1);
        wind_gain.set(active ? t.wind_gain * .29 : 0, .09);
        slip.frequency.set(t.slip_frequency * .87, .055);
        slip_gain.set(active ? t.slip_gain * .49 : 0, .055);
        thump.frequency.set(t.thump_frequency, kLandingAttack);
        thump_gain.set(active ? t.thump * .58 : 0, t.thump > thump_gain.value ? kLandingAttack : kLandingRelease);
        landing_gain.set(active ? t.landing_noise * .72 : 0, t.landing_noise > landing_gain.value ? kLandingAttack : kLandingRelease);
    }

    double ride() {
        const double speed = rolling.next();
        const double chain_speed = cadence.next();
        const double a = asphalt.next(), g = grit.next(), h = turf.next(), c = drive.next();
        double sample = 0;
        if (a) sample += a * road.next(road_pcm, speed);
        if (g) sample += g * stones.next(stones_pcm, speed);
        if (h) {
            grass_low += .12 * (grass.next(stones_pcm, .66 * speed) - grass_low);
            sample += h * grass_low;
        }
        if (c) sample += c * chain.next(wheel_pcm, chain_speed);
        const double r = revs.next(), power = load.next(), gain = engine.next();
        if (gain) {
            const double moving = std::min(1., r * 4);
            const double slow = idle.next(idle_pcm, .8 + r * .83);
            const double steady = cruise.next(cruise_pcm, .64 + .88 * r);
            const double loaded = pull.next(pull_pcm, .57 + .83 * r);
            sample += gain * ((1 - moving) * slow * .026 +
                              moving * (steady * (.041 - .016 * power) + loaded * .044 * power));
        }
        return sample;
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
        double sample = s.ride();
        sample += s.wind.process(noise, lut) * s.wind_gain.next();
        sample += s.slip.process(noise, lut) * s.slip_gain.next();
        sample += lut.sin_cycle(s.thump.next_phase()) * s.thump_gain.next();
        sample += s.landing.process(noise, lut) * s.landing_gain.next();
        samples[i] = static_cast<float>(sample * s.master.next());
    }
}

} // namespace forzero
