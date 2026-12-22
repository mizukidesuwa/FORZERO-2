#pragma once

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
        {"bell",     1760,   0, 220, Wave::sine,     .09},
        {"bell",     2637,   0, 180, Wave::sine,     .06},
        {"rejoin",    440,   0,  70, Wave::sine,     .08},
        {"rejoin",    330,  65,  90, Wave::sine,     .08},
        {"ping",     1180,   0,  60, Wave::sine,     .075},
        {"ping",     1480,  55, 110, Wave::sine,     .06},
        {"catch",     587,   0,  80, Wave::triangle, .11},
        {"catch",     880,  70,  90, Wave::triangle, .11},
        {"catch",    1175, 140, 190, Wave::triangle, .12},
        {"hazard",    220,   0,  90, Wave::sawtooth, .045},
        {"hazard",    185,  80, 120, Wave::triangle, .05},
        {"splash",    410,   0,  47, Wave::triangle, .035},
        {"splash",    230,  22,  85, Wave::sine,     .047},
        {"splash",    530,  38,  38, Wave::triangle, .021},
        {"freehub",  2450,   0,  16, Wave::triangle, .022},
    };

    std::vector<float> pcm;
    const bool freehub = name == "freehub";
    // The ratchet goes through the ride master. All other tones bypass it.
    const double master = freehub ? .55 : 1.0;
    const int attack = (freehub ? 2 : 12) * samples_per_ms;
    constexpr double floor_gain = .0001;
    for (const auto& note : notes) {
        if (note.key != name) continue;
        const int start = ((freehub ? 4 : 5) + note.delay_ms) * samples_per_ms;
        const int duration = note.duration_ms * samples_per_ms;
        const int stop = duration + (freehub ? 4 : 20) * samples_per_ms;
        if (pcm.size() < static_cast<std::size_t>(start + stop)) pcm.resize(start + stop);

        double phase = 0.0;
        for (int i = 0; i < stop; ++i) {
            const double hz = freehub
                ? note.hz * std::pow(1400.0 / note.hz, std::min(1.0, i / (14.0 * samples_per_ms)))
                : note.hz;
            double gain = floor_gain;
            if (i < attack) {
                gain = std::lerp(floor_gain, note.peak, static_cast<double>(i) / attack);
            } else if (i < duration) {
                const double t = static_cast<double>(i - attack) / (duration - attack);
                gain = note.peak * std::pow(floor_gain / note.peak, t);
            }
            pcm[start + i] += static_cast<float>(oscillator(note.wave, phase, hz) * gain * master);
            phase += 2.0 * std::numbers::pi * hz / rate;
        }
    }
    return pcm;
}

} // namespace forzero
