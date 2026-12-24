#pragma once

#include "render/tire_effects.hpp"
#include "sim/params.hpp"
#include "sim/ride_sky.hpp"
#include "sim/rider.hpp"
#include "world/map_world_query.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <stdexcept>
#include <string>

namespace forzero {

// Opt-in diagnostic trace enabled only with --trace-puddles.
// Default runs never open a file or execute per-tick I/O.
class PuddleTrace {
    std::ofstream output_;

public:
    void open(const std::string& directory) {
        if (directory.empty()) throw std::runtime_error("--trace-puddles requires --capture-dir");
        std::filesystem::create_directories(directory);
        output_.open(std::filesystem::path(directory) / "puddle_trace.jsonl", std::ios::binary);
        if (!output_) throw std::runtime_error("Cannot open puddle trace");
        output_ << std::setprecision(17) << std::boolalpha;
    }

    bool is_open() const { return output_.is_open(); }

    void record(
        int tick,
        const SimParams& params,
        const RideSky& ride_sky,
        const SkySample& sky_frame,
        const WeatherParams& weather,
        const Rider& rider,
        const MapWorldQuery& world,
        bool pre_had_puddle,
        double pre_speed,
        const TireEffectsState& tire_effects) {
        if (!output_.is_open()) return;

        const auto& puddles = world.puddles();
        int inside_puddle = -1;
        int nearest_puddle = -1;
        double nearest_dist = 0.0;
        double nearest_radius = 0.0;
        double nearest_ratio = std::numeric_limits<double>::infinity();

        for (std::size_t i = 0; i < puddles.size(); ++i) {
            const auto& p = puddles[i];
            const double dx = rider.position.x - p.x;
            const double dz = rider.position.z - p.z;
            const double d2 = dx * dx + dz * dz;
            if (inside_puddle < 0 && d2 <= p.r2) {
                inside_puddle = static_cast<int>(i);
            }
            const double r = std::sqrt(std::max(0.0, p.r2));
            if (r > 0.0) {
                const double dist = std::sqrt(d2);
                const double ratio = dist / r;
                if (ratio < nearest_ratio) {
                    nearest_ratio = ratio;
                    nearest_dist = dist;
                    nearest_radius = r;
                    nearest_puddle = static_cast<int>(i);
                }
            }
        }

        const bool splash_event = !pre_had_puddle && rider.in_puddle &&
                                  pre_speed > params.surface_physics.puddle_splash_min_speed;

        std::size_t spray_count = 0;
        const auto& active = tire_effects.active_particles();
        for (const auto& pt : active) {
            const float kind = pt.style[0];
            // kind: 1=dust, 2=mist, 3=grit, 4=drop
            if ((kind >= 1.5f && kind < 2.5f) || kind >= 3.5f) {
                ++spray_count;
            }
        }

        const auto& t = rider.terrain_contact;
        const double sim_sec = static_cast<double>(tick) * params.clock.physics_step;
        output_ << "{\"tick\":" << tick
                << ",\"simSec\":" << sim_sec
                << ",\"skyMode\":" << std::quoted(sky_names[static_cast<int>(ride_sky.mode)])
                << ",\"skyPhase\":" << ride_sky.phase
                << ",\"rain\":" << sky_frame.rain
                << ",\"wetness\":" << sky_frame.wet
                << ",\"weatherRain\":" << weather.rain
                << ",\"weatherWetness\":" << weather.wetness
                << ",\"pos\":[" << rider.position.x << ',' << rider.position.y << ',' << rider.position.z << ']'
                << ",\"speed\":" << rider.speed
                << ",\"heading\":" << rider.heading
                << ",\"grounded\":" << t.grounded_support
                << ",\"overDeck\":" << t.over_deck
                << ",\"paved\":" << rider.paved
                << ",\"surfaceKind\":" << std::quoted(rider.surface_kind)
                << ",\"inPuddle\":" << rider.in_puddle
                << ",\"puddleDepth\":" << rider.puddle_depth
                << ",\"insidePuddle\":" << inside_puddle
                << ",\"nearestPuddle\":" << nearest_puddle;
        if (nearest_puddle >= 0) {
            output_ << ",\"nearestDist\":" << nearest_dist
                    << ",\"nearestRadius\":" << nearest_radius
                    << ",\"nearestRatio\":" << nearest_ratio;
        } else {
            output_ << ",\"nearestDist\":null,\"nearestRadius\":null,\"nearestRatio\":null";
        }
        output_ << ",\"splashEvent\":" << splash_event
                << ",\"sprayCount\":" << spray_count
                << ",\"particleCount\":" << active.size()
                << "}\n";
        if (!output_) throw std::runtime_error("Writing puddle trace failed");
    }
};

} // namespace forzero
