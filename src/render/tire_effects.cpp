#include "render/tire_effects.hpp"
#include "render/ride_transform.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

namespace {

constexpr int kMaxSpawnPerWheel = 5;
constexpr double kDryMinSpeed = 3.2;
constexpr double kSprayMinSpeed = 4.0;
constexpr double kRateAtSpeed = 12.0;
constexpr double kMaxBurstRate = 72.0;
constexpr double kMarkMinSpeed = 4.0;
constexpr double kMarkSlip = 0.18;
constexpr double kMarkDeceleration = 3.2;
constexpr double kMarkBrake = 0.62;
constexpr double kMarkSpacing = 0.23;
constexpr double kMarkJoinLimit = 1.30;
constexpr double kMarkLift = 0.013;
constexpr double kMarkHalfWidth = 0.035;
constexpr double kMaxStep = 0.05;

} // namespace

float TireEffectsState::rand_hash(float seed) {
    const float v = std::sin(seed * 12.9898f) * 43758.5453f;
    return v - std::floor(v);
}

void TireEffectsState::reset() {
    particles_.fill({});
    active_particles_.clear();
    marks_.assign(kMarkLimit, {});
    particle_write_ = 0;
    particle_count_ = 0;
    sequence_ = 0;
    mark_write_ = 0;
    mark_count_ = 0;
    clock_ = 0.0;
    last_alive_ = -1e9;
    last_mark_clock_ = -1e9;
    fractions_[0] = fractions_[1] = 0.0;
    has_prev_[0] = has_prev_[1] = false;
    prev_puddle_ = false;
    splash_pulse_ = 0.0;
}

void TireEffectsState::step(double dt, const Rider& rider, WorldQuery& world, bool is_rain, bool reduced_motion) {
    if (marks_.size() != kMarkLimit) marks_.assign(kMarkLimit, {});
    const double step_dt = clamp(dt, 0.0, kMaxStep);
    clock_ += step_dt;
    if (clock_ >= last_alive_) {
        particle_write_ = 0;
        particle_count_ = 0;
    }

    if (reduced_motion) {
        particle_count_ = particle_write_ = sequence_ = 0;
        fractions_[0] = fractions_[1] = 0.0;
        last_alive_ = -1e9;
    }
    const bool in_puddle = rider.in_puddle;
    if (in_puddle && !prev_puddle_) splash_pulse_ = 0.15;
    else splash_pulse_ = std::max(0.0, splash_pulse_ - step_dt);
    prev_puddle_ = in_puddle;
    const bool puddle_splash = in_puddle && splash_pulse_ > 0.0;

    // Tire effect rates (exact port of FORZERO-6 tire-effects.js:19-35)
    const double speed = std::abs(rider.speed);
    const bool loose = rider.surface_kind == "gravel" ||
                       (rider.surface_kind == "grass" && !world.sidewalk_at(rider.position.x,rider.position.z));
    const bool wet = is_rain || in_puddle;
    const double slip = rider.slip;
    const double decel = rider.brake_deceleration;
    const double brake = rider.brake;
    const bool hard_brake = (brake >= kMarkBrake && decel >= kMarkDeceleration);
    const bool airborne = (rider.has_terrain_contact && !rider.terrain_contact.front && !rider.terrain_contact.rear);

    double particle_rate = 0.0;
    double mark_strength = 0.0;
    if (!rider.hazard.has_value() && !airborne) {
        const double start = wet ? kSprayMinSpeed : kDryMinSpeed;
        const double rate = (wet || loose) ? std::max(0.0, speed - start) * kRateAtSpeed : 0.0;
        particle_rate = std::min(kMaxBurstRate, rate * ((loose && !wet) ? (0.60 + slip * 0.60) : 0.78));
        if (speed >= kMarkMinSpeed && (slip >= kMarkSlip || hard_brake)) {
            mark_strength = clamp(std::max(slip * 0.50, decel * 0.063), 0.20, 0.48);
        }
    }

    // Advance existing particles first
    if (step_dt > 0.0 && particle_count_ > 0) {
        const float fdt = static_cast<float>(step_dt);
        for (int i = 0; i < particle_count_; ++i) {
            auto& p = particles_[static_cast<std::size_t>(i)];
            const float kind = p.style[0];
            p.pos[3] += fdt;
            if (p.pos[3] < p.vel[3]) {
                const float dust = (kind < 1.5f) ? 1.0f : 0.0f;
                const float mist = (kind >= 1.5f && kind < 2.5f) ? 1.0f : 0.0f;
                const float drag_base = 1.7f + (3.1f - 1.7f) * dust;
                const float drag = drag_base + (3.1f - drag_base) * mist;
                const float grav_base = -8.2f + (0.22f - (-8.2f)) * dust;
                const float gravity = grav_base + (-1.4f - grav_base) * mist;
                const float damp = std::max(0.0f, 1.0f - drag * fdt);
                p.vel[0] *= damp;
                p.vel[2] *= damp;
                p.vel[1] += gravity * fdt;
                p.pos[0] += p.vel[0] * fdt;
                p.pos[1] += p.vel[1] * fdt;
                p.pos[2] += p.vel[2] * fdt;
                if (p.pos[1] < p.style[1]) {
                    p.pos[1] = p.style[1];
                    p.vel[1] = std::max(0.0f, -p.vel[1] * 0.22f);
                    p.vel[0] *= 0.68f;
                    p.vel[2] *= 0.68f;
                }
            }
        }
    }

    const double spawn_rate = reduced_motion ? 0.0 : particle_rate * (puddle_splash ? 1.65 : 1.0);
    if (step_dt > 0.0 && (spawn_rate > 0.0 || mark_strength > 0.0)) {
        const bool is_trail = (rider.vehicle == VehicleId::Trail);
        const double wheel_x[2] = {is_trail ? -0.68 : -0.62, is_trail ? 0.751 : 0.65};
        const double heading = rider.heading + (rider.speed < 0.0 ? kPi : 0.0);
        const float hx = static_cast<float>(std::cos(heading));
        const float hz = static_cast<float>(std::sin(heading));
        const float sx = hz;
        const float sz = -hx;
        const Mat4 root = ride_transform(rider, is_trail);
        bool emitted = false;

        for (int w = 0; w < 2; ++w) {
            const bool grounded = !rider.has_terrain_contact || ((w == 1) ? rider.terrain_contact.front : rider.terrain_contact.rear);
            if (!grounded) {
                fractions_[w] = 0.0;
                has_prev_[w] = false;
                continue;
            }
            fractions_[w] += spawn_rate * step_dt;
            const int emit = std::min(kMaxSpawnPerWheel, static_cast<int>(std::floor(fractions_[w])));
            fractions_[w] -= emit;
            if (mark_strength <= 0.0) has_prev_[w] = false;
            if (mark_strength <= 0.0 && emit == 0) continue;

            const auto [wx, wy, wz] = mat4_transform_point(root, {wheel_x[w], 0., 0.});
            const double ground = world.ride_elevation(wx, wz);
            const auto deck = world.flyover_at(wx, wz);
            const bool on_deck = deck.has_value() && *deck >= ground &&
                                 std::abs(wy - *deck) < std::abs(wy - ground);
            const std::string surf = world.surface_kind_at(wx, wz, false, on_deck);
            const double surface_y = on_deck ? *deck : (ground + (surf == "grass" ? 0.0 : kRoadY));
            const Vec3 pt{wx, surface_y + kMarkLift, wz};
            const bool is_gravel = (surf == "gravel");

            if (emit > 0) {
                const float seq_f = static_cast<float>(sequence_);
                for (int e = 0; e < emit; ++e) {
                    const int slot = particle_write_;
                    const float seed = static_cast<float>(slot) + seq_f * 131.0f;
                    const bool is_splash = puddle_splash;
                    const bool is_wet = wet || is_splash;
                    const bool is_grit = (!is_wet && is_gravel && rand_hash(seed) < 0.31f);
                    const float p_seed = rand_hash(seed + 7.0f);
                    const bool is_mist = is_wet && p_seed < 0.70f;
                    const bool is_drop = is_wet && !is_mist;

                    const float life = is_mist ? (0.28f + rand_hash(seed + 1.0f) * 0.22f)
                        : is_drop ? (0.22f + rand_hash(seed + 1.0f) * 0.18f)
                        : is_grit ? (0.24f + rand_hash(seed + 1.0f) * 0.20f)
                        : (0.48f + rand_hash(seed + 1.0f) * 0.42f);
                    const float back = (is_mist ? 0.25f : 0.15f)
                        + rand_hash(seed + 2.0f) * std::min(is_mist ? 4.2f : 3.5f, static_cast<float>(speed) * (is_mist ? 0.30f : 0.25f));
                    const float lateral = (rand_hash(seed + 3.0f) - 0.5f)
                        * (is_mist ? 1.15f : is_drop ? (is_splash ? 2.40f : 1.50f) : 1.65f);
                    const float lat_off = (rand_hash(seed + 4.0f) - 0.5f) * 0.09f;
                    const float up = is_mist ? (0.18f + rand_hash(seed + 5.0f) * 0.26f + (is_splash ? 0.12f : 0.0f))
                        : is_drop ? (is_splash ? (0.65f + rand_hash(seed + 5.0f) * 0.55f) : (0.28f + rand_hash(seed + 5.0f) * 0.34f))
                        : is_grit ? (1.05f + rand_hash(seed + 5.0f) * 1.75f)
                        : (0.39f + rand_hash(seed + 5.0f) * 0.66f);
                    const float radius = is_mist ? (0.056f + rand_hash(seed + 6.0f) * 0.042f)
                        : is_drop ? (0.009f + rand_hash(seed + 6.0f) * 0.009f)
                        : is_grit ? (0.010f + rand_hash(seed + 6.0f) * 0.020f)
                        : (0.061f + rand_hash(seed + 6.0f) * 0.071f);

                    auto& gp = particles_[static_cast<std::size_t>(slot)];
                    gp.pos[0] = static_cast<float>(pt.x) + sx * lat_off;
                    gp.pos[1] = static_cast<float>(pt.y) + (is_mist ? 0.04f : 0.025f);
                    gp.pos[2] = static_cast<float>(pt.z) + sz * lat_off;
                    gp.pos[3] = 0.0f;
                    gp.vel[0] = -hx * back + sx * lateral;
                    gp.vel[1] = up;
                    gp.vel[2] = -hz * back + sz * lateral;
                    gp.vel[3] = life;
                    gp.style[0] = is_mist ? 2.0f : is_drop ? 4.0f : is_grit ? 3.0f : 1.0f;
                    gp.style[1] = static_cast<float>(pt.y);
                    gp.style[2] = radius;
                    gp.style[3] = p_seed;

                    particle_write_ = (particle_write_ + 1) % kParticleLimit;
                    if (particle_count_ < kParticleLimit) {
                        particle_count_ = std::max(particle_count_, particle_write_ == 0 ? kParticleLimit : particle_write_);
                    }
                    last_alive_ = clock_ + 0.9;
                }
                emitted = true;
            }

            if (mark_strength > 0.0) {
                if (has_prev_[w]) {
                    const double d = std::hypot(pt.x - prev_point_[w].x, pt.z - prev_point_[w].z);
                    if (d < kMarkSpacing) continue;
                    if (d <= kMarkJoinLimit && std::abs(pt.y - prev_point_[w].y) < 0.45) {
                        const float half_w = static_cast<float>(kMarkHalfWidth * (is_trail ? 1.24 : 1.0));
                        auto& mk = marks_[static_cast<std::size_t>(mark_write_)];
                        mk.start[0] = static_cast<float>(prev_point_[w].x);
                        mk.start[1] = static_cast<float>(prev_point_[w].y);
                        mk.start[2] = static_cast<float>(prev_point_[w].z);
                        mk.start[3] = static_cast<float>(clock_);
                        mk.end[0] = static_cast<float>(pt.x);
                        mk.end[1] = static_cast<float>(pt.y);
                        mk.end[2] = static_cast<float>(pt.z);
                        mk.end[3] = static_cast<float>(mark_strength);
                        mk.style[0] = half_w;
                        mk.style[1] = wet ? 1.0f : 0.0f;
                        mk.style[2] = 0.0f;
                        mk.style[3] = 0.0f;
                        mark_write_ = (mark_write_ + 1) % kMarkLimit;
                        mark_count_ = std::min(kMarkLimit, mark_count_ + 1);
                        last_mark_clock_ = clock_;
                    }
                }
                prev_point_[w] = pt;
                has_prev_[w] = true;
            }
        }
        // The original transform-feedback draw consumes both wheel queues
        // together and advances its random sequence once per nonempty batch.
        if (emitted) sequence_ = (sequence_ + 1) % 4096;
    } else if (step_dt > 0.0) {
        fractions_[0] = fractions_[1] = 0.0;
        has_prev_[0] = has_prev_[1] = false;
        prev_puddle_ = false;
        splash_pulse_ = 0.0;
    }

    active_particles_.clear();
    if (!reduced_motion && clock_ < last_alive_) {
        for (int i = 0; i < particle_count_; ++i) {
            const auto& p = particles_[static_cast<std::size_t>(i)];
            if (p.vel[3] > 0.0f && p.pos[3] < p.vel[3]) {
                active_particles_.push_back(p);
            }
        }
    }
}

} // namespace forzero
