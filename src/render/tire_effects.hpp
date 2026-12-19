#pragma once

#include "core/math.hpp"
#include "sim/rider.hpp"
#include "sim/world_query.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace forzero {

// Pure C++ port of FORZERO-6 tire-effects.js, tire-particles.js, tire-tracks.js, and wake-lines.js.
// Zero SDL3 dependency.

struct TireParticleGpu {
    float pos[4];   // xyz, age
    float vel[4];   // xyz, life
    float style[4]; // kind (1=dust, 2=mist, 3=grit, 4=drop), groundY, radius, seed
};

struct TireTrackGpu {
    float start[4]; // xyz, clock
    float end[4];   // xyz, strength
    float style[4]; // halfWidth, wet, 0, 0
};

struct WakePair {
    Vec3 rear{0.0, 0.0, 0.0};
    Vec3 front{0.0, 0.0, 0.0};
    bool active = false;
};

class TireEffectsState {
public:
    static constexpr int kParticleLimit = 128;
    static constexpr int kMarkLimit = 320;
    static constexpr double kMarkLifetime = 7.0;

    void reset();
    void step(double dt, const Rider& rider, WorldQuery& world, bool is_rain, bool reduced_motion = false);

    double clock() const { return clock_; }
    const std::vector<TireParticleGpu>& active_particles() const { return active_particles_; }
    const std::vector<TireTrackGpu>& marks() const { return marks_; }
    int mark_count() const { return mark_count_; }
    bool has_marks() const { return mark_count_ > 0 && (clock_ - last_mark_clock_) < kMarkLifetime; }

private:
    static float rand_hash(float seed);

    std::array<TireParticleGpu, kParticleLimit> particles_{};
    std::vector<TireParticleGpu> active_particles_;
    std::vector<TireTrackGpu> marks_;
    int particle_write_ = 0;
    int particle_count_ = 0;
    int sequence_ = 0;
    int mark_write_ = 0;
    int mark_count_ = 0;
    double clock_ = 0.0;
    double last_alive_ = -1e9;
    double last_mark_clock_ = -1e9;
    double fractions_[2] = {0.0, 0.0};
    bool has_prev_[2] = {false, false};
    Vec3 prev_point_[2]{};
    bool prev_puddle_ = false;
    double splash_pulse_ = 0.0;
};

} // namespace forzero
