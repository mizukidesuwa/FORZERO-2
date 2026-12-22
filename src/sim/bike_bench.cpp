#include "sim/bike_bench.hpp"

#include "sim/bike_assembly.hpp"
#include "sim/rider.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace forzero {
namespace {

// An infinite plane rising along +X. Both axles sample the same profile as
// the grade query, including while the rear wheel is behind the start line.
class BenchRoad final : public WorldQuery {
public:
    explicit BenchRoad(double slope) : slope_(slope) {}

    const std::string& campus() const override { return name_; }
    const std::string& map_revision() const override { return revision_; }
    Vec3 course_ground(const CourseParams&, const Vec3&) override { return {0, kRoadY, 0}; }
    std::string course_surface_kind(const CourseParams&, const Vec3&) override { return "paved"; }
    std::optional<double> flyover_at(double, double) override { return std::nullopt; }
    double ride_elevation(double x, double) override { return slope_ * x; }
    std::string surface_kind_at(double, double, bool, bool) override { return "paved"; }
    std::optional<std::string> detail_at(double, double, const std::string&, bool) override { return std::nullopt; }
    double rider_grade(const Vec3&, double heading) override { return slope_ * std::cos(heading); }
    std::optional<double> terrain_mesh_height(double x, double z) override { return ride_elevation(x, z); }
    bool in_bounds(double, double) override { return true; }
    bool water_hazard_at(double, double, std::optional<double>) override { return false; }
    bool cliff_hazard_at(double, double, double, std::optional<double>) override { return false; }
    bool safe_to_ride(double, double, bool, bool) override { return true; }

private:
    const double slope_;
    const std::string name_ = "bike-bench";
    const std::string revision_ = "1";
};

struct Trial {
    const SimParams& params;
    const WeatherParams& weather;
    BenchRoad road;
    Rider rider;
    DriveInput input;

    Trial(const SimParams& p, VehicleId vehicle,const BikeTuning& bike, const WeatherParams& w, double slope)
        : params(p), weather(w), road(slope), rider(make_vehicle_rider(vehicle,bike,p,road)) {
        rider.heading = 0;
    }

    bool step(int tick) {
        if (input.gas && rider.bike.trail.manual_start && rider.speed>trail_gear_speed(rider.bike,rider.gear,params))
            shift_trail(rider,1,params);
        input.tick = tick;
        input.t_ms = tick * params.clock.step_ms;
        const double dt = params.clock.physics_step;
        move_cyclist(rider, input, dt, false, tick * dt, input.t_ms, weather, RideMode::Advanced, true, road, params);
        return std::isfinite(rider.speed) && std::isfinite(rider.travel) && !rider.hazard && rider.crash_time == 0;
    }
};

} // namespace

BikeBenchResult run_vehicle_bench(const SimParams& params, VehicleId vehicle,const BikeParts& parts, const DrivingTuning& tuning) {
    BikeBenchResult result;
    if (tuning.assembly && !resolve_assembly(*tuning.assembly).rideable) return result;
    const double dt = params.clock.physics_step;
    if (!(dt > 0 && dt <= 5) || 30 / dt > std::numeric_limits<int>::max() || !params.weathers.contains("day"))
        return result;
    const int sustained_ticks = static_cast<int>(std::lround(30 / dt));
    const int sample_ticks = static_cast<int>(std::lround(5 / dt));
    const int short_ticks = static_cast<int>(std::lround(10 / dt));
    const auto bike = build_tuned_vehicle(vehicle, parts, tuning, params.cornering.landing_stability_cap);
    const auto& day = params.weather_for("day");

    auto sustained = [&](double slope) {
        Trial trial(params,vehicle,bike,day,slope);
        trial.input.gas = true;
        double sum = 0;
        for (int tick = 0; tick < sustained_ticks; ++tick) {
            if (!trial.step(tick)) return -1.0;
            const double kmh = trial.rider.speed * 3.6;
            if (slope == 0 && result.accel_0_20_s < 0 && kmh >= 20)
                result.accel_0_20_s = (tick + 1) * dt;
            if (tick >= sustained_ticks - sample_ticks) sum += kmh;
        }
        return sum / sample_ticks;
    };
    if (bike.drive_enabled) {
        result.flat_kmh = sustained(0);
        result.climb_8_kmh = sustained(0.08);
    }

    auto stopping_distance = [&](const WeatherParams& weather) {
        Trial trial(params,vehicle,bike,weather,0);
        trial.rider.speed = 30.0 / 3.6;
        trial.input.brake = trial.input.digital_brake = true;
        trial.input.brake_press = 1;
        for (int tick = 0; tick < short_ticks; ++tick) {
            if (!trial.step(tick)) break;
            // apply_braking snaps to zero at the v8 forward stop threshold.
            if (trial.rider.speed == 0) return trial.rider.travel;
        }
        return -1.0;
    };
    if (bike.has_brakes()) {
        result.brake_30_m = stopping_distance(day);
        const auto rain = params.weathers.find("rain");
        if (rain != params.weathers.end() && rain->second.rain)
            result.wet_brake_30_m = stopping_distance(rain->second);
    }

    if (!bike.sprint_enabled) return result;
    Trial sprint(params,vehicle,bike,day,0);
    sprint.input.gas = sprint.input.sprint = true;
    double peak = 0;
    for (int tick = 0; tick < short_ticks; ++tick) {
        if (!sprint.step(tick)) return result;
        peak = std::max(peak, sprint.rider.speed);
    }
    result.sprint_peak_kmh = peak * 3.6;
    return result;
}

} // namespace forzero
