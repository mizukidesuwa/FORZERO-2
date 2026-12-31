#pragma once

#include "core/math.hpp"
#include "race/time_trial.hpp"
#include "sim/input.hpp"
#include "sim/params.hpp"
#include "sim/ride_sky.hpp"
#include "sim/rider.hpp"
#include "world/map_world_query.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace forzero {

enum class PracticePhase {
    Off,
    LeadInReplay,
    Active,
    SectionFinished,
};

// Compare fitted hardware directly. A cog shift is sampled in RecordedTick,
// while changing a motorcycle's starting gear or suspension begins a new run.
class PracticeSetup {
public:
    const std::string& key(const std::string& map,VehicleId vehicle,SkyMode sky,RideMode mode,
                           const BikeParts& parts,const DrivingTuning& tuning);
private:
    VehicleId vehicle_=VehicleId::Bike;
    SkyMode sky_=SkyMode::Clear;
    RideMode mode_=RideMode::Standard;
    BikeParts parts_;
    DrivingTuning tuning_;
    std::string map_,key_;
    std::uint64_t revision_=0;
};

struct RecordedTick {
    int sim_tick = 0;
    double clock_sec = 0.0;
    double traffic_sec = 0.0;
    double now_ms = 0.0;
    DriveInput input;
    std::optional<SkySample> sky;
    Vec3 pos;
    double heading = 0.0;
    double speed = 0.0;
    double travel = 0.0;
    double steering = 0.0;
    double lean = 0.0;
    // Gear changes happen before input sampling, including on the takeover tick.
    double drive_ratio = 0.0;
    double force = 0.0;
    double high_force = 0.0;

    int engaged = 0; // Bicycle sprocket teeth, independent of the trail gearbox.
    int gear = 0;
    double shift = 0;
    bool restore_cog(DrivingTuning& tuning) const;
    DrivingTuning takeover_tuning(const RunRecord& run, const BikeParts& installed, DrivingTuning tuning) const;
    void restore_gear(Rider& rider) const {
        auto& bike=rider.bike;
        if(bike.trail.manual_start) {
            rider.gear=gear;
            rider.shift=shift;
        }
        bike.drive_ratio = drive_ratio;
        bike.force = force;
        bike.high_force = high_force;
    }
};

struct RiderSnapshot {
    int sim_tick = 0;
    double clock_sec = 0.0;
    double now_ms = 0.0;
    Rider rider;
    // Only the oldest snapshot needs inputs preceding the rolling window.
    std::vector<RecordedTick> prefix;
};

struct PracticeSectionStats {
    double section_ms = 0.0;
    double orig_section_ms = 0.0;
    double orig_min_kmh=0, orig_exit_kmh=0;
    std::optional<double> best_ms;
    double entry_speed_kmh = 0.0;
    double min_apex_kmh = 0.0;
    double exit_speed_kmh = 0.0;
    int attempt_count = 0;
    bool new_best = false;
};

struct PracticeStepResult {
    bool lead_in_finished = false;
    bool section_finished = false;
    bool new_best = false;
};

class PracticeSession {
public:
    void set_traffic(const TrafficSystem* traffic) { traffic_ = traffic; }
    static constexpr std::size_t kMaxHistoryTicks = 3600; // 30s @ 120 Hz
    static constexpr std::size_t kMaxTimedHistoryTicks = 180 * 120;
    static constexpr int kSnapshotIntervalTicks = 30;     // 0.25s @ 120 Hz

    PracticePhase phase() const { return phase_; }
    bool is_section_drill() const { return is_section_drill_; }
    const PracticeSectionStats& stats() const { return stats_; }
    double elapsed_ms() const { return elapsed_ms_; }
    double lead_in_remaining_sec() const;
    double entry_section_sec() const;
    const std::vector<RouteGate>& practice_gates() const { return practice_gates_; }
    const std::string& context_key() const { return context_key_; }
    bool has_ride_segment() const {
        if(ticks_.size()<220) return false;
        const auto& end=ticks_.back();
        const auto& start=ticks_[ticks_.size()>721?ticks_.size()-721:96];
        return std::abs(end.travel-start.travel)>1.;
    }
    std::size_t history_ticks() const { return borrowed_history_ ? anchored_ticks_.size() : ticks_.size(); }
    // Selection uses immutable recorded indices. Scrubbing never advances simulation.
    size_t source_size() const { return is_section_drill_?anchored_ticks_.size():ticks_.size(); }
    const RecordedTick& source(size_t i) const { return is_section_drill_?anchored_ticks_.at(i):ticks_.at(i); }
    size_t section_start() const { return takeover_idx_; }
    size_t section_end() const { return exit_idx_; }
    static constexpr size_t min_section_ticks=120;
    static constexpr size_t approach_ticks=96;
    bool select_section(size_t first,size_t last,Rider&,MapWorldQuery&,const WeatherParams&,RideMode,const SimParams&);
    int takeover_sim_tick() const;
    const RecordedTick* recorded_tick_at_cursor() const;
    const RecordedTick* recorded_tick_by_sim_tick(int sim_tick) const;
    const RecordedTick* anchored_takeover_tick() const;

    void clear_history();
    void exit_practice();

    void record_pre_step(
        int sim_tick,
        double clock_sec,
        double now_ms,
        const Rider& rider_before_step,
        const DriveInput& input,
        const std::string& context_key, std::optional<SkySample> sky = {},
        std::optional<double> traffic_sec = {}, int engaged = 0, bool timed = false);
    // Check after the last physics step too: a final contact can evict
    // earlier traffic data after we recorded the pre-step rider.
    void finish_timed_history();

    double traffic_time(double live) const;
    // Supply the pre-step trial clock after recording a timed tick. Penalties
    // advance this clock without advancing traffic or the physics tick count.
    void set_timed_wind(RideWind wind, double elapsed_ms) { timed_wind_ = TimedWind{wind, elapsed_ms}; }
    std::optional<SkySample> timed_sky() const;

    bool start_quick_rewind(
        double rewind_sec,
        double lead_in_sec,
        Rider& rider,
        MapWorldQuery& world,
        const WeatherParams& weather,
        RideMode ride_mode,
        const SimParams& params);

    bool anchor_section_from_history(
        double lookback_sec,
        double lead_in_sec,
        Rider& rider,
        MapWorldQuery& world,
        const WeatherParams& weather,
        RideMode ride_mode,
        const SimParams& params);

    bool shift_entry_seconds(
        double delta_sec,
        Rider& rider,
        MapWorldQuery& world,
        const WeatherParams& weather,
        RideMode ride_mode,
        const SimParams& params);

    bool restart_section(
        Rider& rider,
        MapWorldQuery& world,
        const WeatherParams& weather,
        RideMode ride_mode,
        const SimParams& params);

    PracticeStepResult step_lead_in(
        Rider& rider,
        MapWorldQuery& world,
        const WeatherParams& weather,
        RideMode ride_mode,
        const SimParams& params);

    PracticeStepResult step_active(
        const Vec3& prev_pos,
        const Rider& rider,
        double step_ms);

    std::optional<GhostPose> practice_ghost(MapWorldQuery& world) const;
    std::optional<double> practice_ghost_gap_m(const Rider& rider, MapWorldQuery& world) const;

private:
    const TrafficSystem* traffic_ = nullptr;
    PracticePhase phase_ = PracticePhase::Off;
    bool is_section_drill_ = false;
    std::string context_key_;

    // Live rolling history (FreeRide / Official Racing)
    std::deque<RecordedTick> ticks_;
    std::deque<RiderSnapshot> snaps_;
    int last_snap_tick_ = -1000000;
    struct TimedWind {
        RideWind wind;
        double elapsed_ms;
    };
    std::optional<TimedWind> timed_wind_;

    void trim_history(std::size_t limit);
    // A result drill owns the paused recording until it returns to the
    // result. Rewinds still need their own copy to discard the old future.
    bool borrowed_history_ = false;
    std::deque<RecordedTick> anchored_ticks_;
    std::deque<RiderSnapshot> anchored_snaps_;
    std::size_t exit_idx_ = 0;
    std::size_t takeover_idx_ = 0;
    std::size_t lead_in_ticks_ = 96;
    std::size_t replay_cursor_ = 0;
    double step_ms_ = 1000.0 / 120.0;

    std::vector<RouteGate> practice_gates_;
    std::optional<RunRecord> practice_ghost_rec_;
    PracticeSectionStats stats_;
    double elapsed_ms_ = 0.0;

    bool reconstruct_at_index(
        std::size_t target_idx,
        Rider& out_rider,
        MapWorldQuery& world,
        const WeatherParams& weather,
        RideMode ride_mode,
        const SimParams& params) const;
    void rebuild_practice_ghost_and_meta(MapWorldQuery& world, const SimParams& params);
};

} // namespace forzero
