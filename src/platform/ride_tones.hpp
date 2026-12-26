#pragma once

#include "platform/ride_synth.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>
#include <vector>

namespace forzero {

namespace ride_tone_detail {

enum class Wave { sine, triangle, sawtooth };
constexpr int rate = 48000;
constexpr int samples_per_ms = rate / 1000;

// Web Audio oscillators start at a rising zero crossing. Sum only harmonics
// below Nyquist, using sin((n+1)x) = 2 cos(x) sin(nx) - sin((n-1)x).
inline double oscillator(Wave wave, double phase, double hz) {
    constexpr double pi = std::numbers::pi;
    double current = std::sin(phase);
    if (wave == Wave::sine) return current;
    const double twice_cos = 2.0 * std::cos(phase);
    double previous = 0.0;
    double sum = 0.0;
    for (int n = 1; n * hz < rate / 2; ++n) {
        if (wave == Wave::sawtooth) {
            sum += (n % 2 ? current : -current) / n;
        } else if (n % 2) {
            sum += (n % 4 == 1 ? current : -current) / (n * n);
        }
        const double next = twice_cos * current - previous;
        previous = current;
        current = next;
    }
    return sum * (wave == Wave::sawtooth ? 2.0 / pi : 8.0 / (pi * pi));
}

} // namespace ride_tone_detail

// Mono F32 at 48 kHz, before player volume. Timings in milliseconds from
// FORZERO-6 src/ui/audio.js (BUILTIN_TONES, playBuiltInTone, playFreehubTick).
inline std::vector<float> ride_tone(std::string_view name) {
    if (name == "freehub") return freehub_tick();
    if (name == "splash") return splash_sound();
    if (name == "bell") return bicycle_bell();
    using namespace ride_tone_detail;
    struct Note {
        std::string_view key;
        double hz;
        int delay_ms;
        int duration_ms;
        Wave wave;
        double peak;
    };
    static constexpr Note notes[] = {
        {"countdown", 520,   0,  75, Wave::sine,     .09},
        {"go",        880,   0, 200, Wave::triangle, .12},
        {"checkpoint",660,   0,  85, Wave::triangle, .11},
        {"checkpoint",990,  75, 140, Wave::triangle, .12},
        {"finish",    523,   0,  90, Wave::triangle, .10},
        {"finish",    659,  85,  90, Wave::triangle, .10},
        {"finish",    784, 170,  90, Wave::triangle, .11},
        {"finish",   1047, 255, 220, Wave::triangle, .12},
        {"best",      659,   0, 132, Wave::sine,     .10},
        {"best",      988,  78, 148, Wave::triangle, .09},
        {"best",     1318, 155, 200, Wave::sine,     .08},
        {"best",     1175, 272, 203, Wave::sine,     .065},
        {"best",     1568, 272, 188, Wave::sine,     .045},
        {"rejoin",    440,   0,  70, Wave::sine,     .08},
        {"rejoin",    330,  65,  90, Wave::sine,     .08},
        {"ping",     1180,   0,  60, Wave::sine,     .075},
        {"ping",     1480,  55, 110, Wave::sine,     .06},
        {"catch",     587,   0,  80, Wave::triangle, .11},
        {"catch",     880,  70,  90, Wave::triangle, .11},
        {"catch",    1175, 140, 190, Wave::triangle, .12},
        {"hazard",    220,   0,  90, Wave::sawtooth, .045},
        {"hazard",    185,  80, 120, Wave::triangle, .05},
    };

    std::vector<float> pcm;
    const int attack = 12 * samples_per_ms;
    constexpr double floor_gain = .0001;
    for (const auto& note : notes) {
        if (note.key != name) continue;
        const int start = (5 + note.delay_ms) * samples_per_ms;
        const int duration = note.duration_ms * samples_per_ms;
        const int stop = duration + 20 * samples_per_ms;
        if (pcm.size() < static_cast<std::size_t>(start + stop)) pcm.resize(start + stop);

        double phase = 0.0;
        for (int i = 0; i < stop; ++i) {
            const double hz = note.hz;
            double gain = floor_gain;
            if (i < attack) {
                gain = std::lerp(floor_gain, note.peak, static_cast<double>(i) / attack);
            } else if (i < duration) {
                const double t = static_cast<double>(i - attack) / (duration - attack);
                gain = note.peak * std::pow(floor_gain / note.peak, t);
            }
            pcm[start + i] += static_cast<float>(oscillator(note.wave, phase, hz) * gain);
            phase += 2.0 * std::numbers::pi * hz / rate;
        }
    }
    // Lower frequent UI transients most. Never increase an imported clip.
    const float trim=name=="ping" ? .30f : name=="hazard" ? .60f : .47f;
    for(float& sample:pcm) sample*=trim;
    return pcm;
}

} // namespace forzero
