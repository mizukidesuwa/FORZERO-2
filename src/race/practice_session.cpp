#include "race/practice_session.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {
const std::string& PracticeSetup::key(const std::string& map,VehicleId vehicle,SkyMode sky,RideMode mode,
                                      const BikeParts& parts,const DrivingTuning& tuning) {
    if(vehicle==VehicleId::Bike && tuning_.assembly && tuning.assembly)
        tuning_.assembly->engaged=tuning.assembly->engaged;
    if(map_!=map || vehicle_!=vehicle || sky_!=sky || mode_!=mode || parts_!=parts || tuning_!=tuning || key_.empty()) {
        map_=map;
        vehicle_=vehicle;
        sky_=sky;
        mode_=mode;
        parts_=parts;
        tuning_=tuning;
        key_=map+"|"+vehicle_id_name(vehicle)+"|"+std::to_string(++revision_);
    }
    return key_;
}

bool RecordedTick::restore_cog(DrivingTuning& tuning) const {
    if (!engaged || !tuning.assembly || tuning.assembly->vehicle!=VehicleId::Bike ||
        tuning.assembly->engaged==engaged) return false;
    const auto drive=resolve_assembly(*tuning.assembly);
    if (drive.cogs.size()<2 || !std::binary_search(drive.cogs.begin(),drive.cogs.end(),engaged)) return false;
    tuning.assembly->engaged=engaged;
    return true;
}

DrivingTuning RecordedTick::takeover_tuning(const RunRecord& run, const BikeParts& installed,
                                           DrivingTuning tuning) const {
    if (!engaged || run.vehicle != VehicleId::Bike || run.parts != installed ||
        !run.tuning.assembly || !tuning.assembly || tuning.assembly->vehicle != VehicleId::Bike ||
        tuning.assembly->engaged == engaged) return tuning;

    // A shift between entry and finish is not a change of equipment. Compare
    // every other setting, including the exact sprockets fitted in the garage.
    auto& kit = *tuning.assembly;
    const int installed_cog = kit.engaged;
    kit.engaged = run.tuning.assembly->engaged;
    const bool unchanged = tuning == run.tuning;
    kit.engaged = installed_cog;
    if (unchanged) restore_cog(tuning);
    return tuning;
}

namespace {

constexpr double kGhostIntervalMs = 80.0;

void replay_step(const RecordedTick& rt, Rider& rider, MapWorldQuery& world, const WeatherParams& weather,
                 RideMode ride_mode, const SimParams& params, const TrafficSystem* traffic) {
    rt.restore_gear(rider);
    rider.traffic.replaying = true;
    move_cyclist(rider, rt.input, params.clock.physics_step, false, rt.clock_sec, rt.now_ms, rt.sky ? rt.sky->road(params) : weather, ride_mode,
                 true, world, params, traffic, rt.traffic_sec + params.clock.physics_step);
    rider.traffic.replaying = false;
}

} // namespace

void PracticeSession::clear_history() {
    borrowed_history_ = false;
    ticks_.clear();
    snaps_.clear();
    last_snap_tick_ = -1000000;
    timed_wind_.reset();
}

void PracticeSession::exit_practice() {
    if (borrowed_history_) {
        anchored_ticks_.swap(ticks_);
        anchored_snaps_.swap(snaps_);
        borrowed_history_ = false;
    }
    anchored_ticks_.clear();
    anchored_snaps_.clear();
    phase_ = PracticePhase::Off;
    is_section_drill_ = false;
    practice_gates_.clear();
    practice_ghost_rec_.reset();
    elapsed_ms_ = 0.0;
}

double PracticeSession::lead_in_remaining_sec() const {
    if (phase_ != PracticePhase::LeadInReplay || replay_cursor_ >= takeover_idx_) return 0.0;
    return static_cast<double>(takeover_idx_ - replay_cursor_) * (step_ms_ * 0.001);
}

double PracticeSession::entry_section_sec() const {
    if (!is_section_drill_ || exit_idx_ <= takeover_idx_) return 0.0;
    return static_cast<double>(exit_idx_ - takeover_idx_) * (step_ms_ * 0.001);
}

int PracticeSession::takeover_sim_tick() const {
    if (takeover_idx_ >= anchored_ticks_.size()) return -1;
    return anchored_ticks_[takeover_idx_].sim_tick;
}

const RecordedTick* PracticeSession::recorded_tick_at_cursor() const {
    if (replay_cursor_ >= anchored_ticks_.size()) return nullptr;
    return &anchored_ticks_[replay_cursor_];
}

const RecordedTick* PracticeSession::recorded_tick_by_sim_tick(int sim_tick) const {
    for (auto it = anchored_ticks_.rbegin(); it != anchored_ticks_.rend(); ++it) {
        if (it->sim_tick == sim_tick) return &(*it);
    }
    return nullptr;
}

const RecordedTick* PracticeSession::anchored_takeover_tick() const {
    if (takeover_idx_ >= anchored_ticks_.size()) return nullptr;
    return &anchored_ticks_[takeover_idx_];
}

double PracticeSession::traffic_time(double live) const {
    if (phase_ == PracticePhase::LeadInReplay) {
        if (auto* tick = recorded_tick_at_cursor()) return tick->traffic_sec;
    } else if (phase_ != PracticePhase::Off) {
        if (auto* tick = anchored_takeover_tick()) return tick->traffic_sec + elapsed_ms_*.001;
    }
    return live;
}

std::optional<SkySample> PracticeSession::timed_sky() const {
    if (phase_ == PracticePhase::LeadInReplay) {
        if (const auto* tick = recorded_tick_at_cursor()) return tick->sky;
        return {};
    }
    if (phase_ != PracticePhase::Active && phase_ != PracticePhase::SectionFinished) return {};
    if (takeover_idx_ >= anchored_ticks_.size()) return {};
    const auto steps = static_cast<std::size_t>(std::llround(elapsed_ms_ / step_ms_));
    const auto remaining = anchored_ticks_.size() - 1 - takeover_idx_;
    if (steps <= remaining) return anchored_ticks_[takeover_idx_ + steps].sky;

    // Timed runs freeze sun and rain at the start. Only the gust clock keeps
    // moving if the rider takes longer than the entire original recording.
    auto sky = anchored_ticks_.back().sky;
    if (sky && timed_wind_ && timed_wind_->wind.gusts && timed_wind_->wind.speed) {
        const double past_end_ms = elapsed_ms_ - remaining * step_ms_;
        const double seconds = (timed_wind_->elapsed_ms + past_end_ms) / 1000.;
        sky->wind = timed_wind_->wind.sample(seconds, RideWind::seed_phase("0"));
    }
    return sky;
}

void PracticeSession::record_pre_step(
    int sim_tick,
    double clock_sec,
    double now_ms,
    const Rider& rider_before_step,
    const DriveInput& input,
    const std::string& context_key, std::optional<SkySample> sky, std::optional<double> traffic_sec,
    int engaged, bool timed) {
    if (context_key != context_key_) {
        clear_history();
        context_key_ = context_key;
    }
    if (!ticks_.empty() && sim_tick <= ticks_.back().sim_tick) {
        clear_history();
    }

    if (ticks_.empty() || (sim_tick - last_snap_tick_) >= kSnapshotIntervalTicks) {
        snaps_.push_back({sim_tick, clock_sec, now_ms, rider_before_step, {}});
        last_snap_tick_ = sim_tick;
    }

    RecordedTick rt;
    rt.sim_tick = sim_tick;
    rt.clock_sec = clock_sec;
    rt.traffic_sec = traffic_sec.value_or(clock_sec);
    rt.now_ms = now_ms;
    rt.input = input;
    rt.sky = sky;
    rt.pos = rider_before_step.position;
    rt.heading = rider_before_step.heading;
    rt.speed = rider_before_step.speed;
    rt.travel = rider_before_step.travel;
    rt.steering = rider_before_step.steering;
    rt.lean = rider_before_step.lean;
    rt.drive_ratio = rider_before_step.bike.drive_ratio;
    rt.force = rider_before_step.bike.force;
    rt.high_force = rider_before_step.bike.high_force;
    rt.engaged = engaged;
    rt.gear = rider_before_step.gear;
    rt.shift = rider_before_step.shift;
    ticks_.push_back(rt);
    timed_wind_.reset();

    trim_history(timed && (!traffic_ || traffic_->has_full_race_history()) ? kMaxTimedHistoryTicks : kMaxHistoryTicks);
}

void PracticeSession::finish_timed_history() {
    if (traffic_ && !traffic_->has_full_race_history()) trim_history(kMaxHistoryTicks);
}

void PracticeSession::trim_history(std::size_t limit) {
    while (ticks_.size() > limit) {
        // Keep up to one partial snapshot interval for exact reconstruction.
        if (snaps_.size() >= 2 && snaps_[1].sim_tick <= ticks_[1].sim_tick)
            snaps_.pop_front();
        else
            snaps_.front().prefix.push_back(ticks_.front());
        ticks_.pop_front();
    }
}

bool PracticeSession::reconstruct_at_index(
    std::size_t target_idx,
    Rider& out_rider,
    MapWorldQuery& world,
    const WeatherParams& weather,
    RideMode ride_mode,
    const SimParams& params) const {
    if (anchored_ticks_.empty() || anchored_snaps_.empty() || target_idx >= anchored_ticks_.size()) {
        return false;
    }
    const auto& target = anchored_ticks_[target_idx];
    const RiderSnapshot* chosen = nullptr;
    for (const auto& sn : anchored_snaps_) {
        if (sn.sim_tick <= target.sim_tick) chosen = &sn;
        else break;
    }
    if (!chosen) return false;

    out_rider = chosen->rider;
    auto replay = [&](const RecordedTick& rt) {
        replay_step(rt, out_rider, world, weather, ride_mode, params, traffic_);
    };
    for (const auto& rt : chosen->prefix) replay(rt);
    auto first = target_idx;
    while (first && anchored_ticks_[first-1].sim_tick >= chosen->sim_tick) --first;
    for (auto i=first; i<target_idx; ++i) replay(anchored_ticks_[i]);
    target.restore_gear(out_rider);
    return true;
}

void PracticeSession::rebuild_practice_ghost_and_meta(MapWorldQuery& world, const SimParams& params) {
    step_ms_ = params.clock.step_ms;
    practice_gates_.clear();
    practice_ghost_rec_.reset();
    if (!is_section_drill_ || exit_idx_ >= anchored_ticks_.size() || takeover_idx_ >= exit_idx_) {
        return;
    }

    const auto& exit_rt = anchored_ticks_[exit_idx_];
    practice_gates_.push_back(make_gate_from_pose(exit_rt.pos, exit_rt.heading, 6.0));

    stats_.orig_section_ms = static_cast<double>(exit_idx_ - takeover_idx_) * step_ms_;
    stats_.orig_exit_kmh=exit_rt.speed*3.6;
    stats_.orig_min_kmh=stats_.orig_exit_kmh;
    for(auto i=takeover_idx_;i<exit_idx_;++i)
        stats_.orig_min_kmh=std::min(stats_.orig_min_kmh,anchored_ticks_[i].speed*3.6);
    stats_.section_ms = 0.0;
    stats_.new_best = false;

    RunRecord rec;
    rec.route_id = "practice-section";
    rec.campus = world.campus();
    rec.vehicle = anchored_snaps_.empty() ? VehicleId::Bike : anchored_snaps_.front().rider.vehicle;
    rec.time_ms = stats_.orig_section_ms;
    double next_sample_ms = 0.0;
    for (std::size_t i = takeover_idx_; i <= exit_idx_; ++i) {
        const double t_ms = static_cast<double>(i - takeover_idx_) * step_ms_;
        if (i == takeover_idx_ || i == exit_idx_ || t_ms >= next_sample_ms) {
            const auto& rt = anchored_ticks_[i];
            rec.samples.push_back(make_ghost_sample(t_ms, {
                rt.pos, rt.heading, rt.speed, rt.travel, rt.steering, rec.vehicle}, world));
            if (t_ms >= next_sample_ms) next_sample_ms += kGhostIntervalMs;
        }
    }
    if (rec.samples.size() >= 2) {
        practice_ghost_rec_ = std::move(rec);
    }
}

bool PracticeSession::start_quick_rewind(
    double rewind_sec,
    double lead_in_sec,
    Rider& rider,
    MapWorldQuery& world,
    const WeatherParams& weather,
    RideMode ride_mode,
    const SimParams& params) {
    step_ms_ = params.clock.step_ms;
    const std::size_t min_ticks = static_cast<std::size_t>(std::max(1LL, std::llround(1.0 / params.clock.physics_step)));
    if (ticks_.size() < min_ticks || snaps_.empty()) return false;

    anchored_ticks_.assign(ticks_.begin(), ticks_.end());
    anchored_snaps_.assign(snaps_.begin(), snaps_.end());
    is_section_drill_ = false;
    practice_gates_.clear();
    practice_ghost_rec_.reset();
    stats_ = PracticeSectionStats{};

    const std::size_t n = anchored_ticks_.size();
    const std::size_t lead_want = static_cast<std::size_t>(std::max(0LL, std::llround(lead_in_sec / params.clock.physics_step)));
    const std::size_t rewind_want = static_cast<std::size_t>(std::max(1LL, std::llround(rewind_sec / params.clock.physics_step)));

    const std::size_t max_takeover = n - 1;
    std::size_t desired_takeover = (n > rewind_want + 1) ? (n - 1 - rewind_want) : 0;
    const std::size_t min_takeover = std::min(lead_want, max_takeover);
    takeover_idx_ = std::clamp(desired_takeover, min_takeover, max_takeover);
    lead_in_ticks_ = std::min(lead_want, takeover_idx_);
    exit_idx_ = n - 1;
    replay_cursor_ = takeover_idx_ - lead_in_ticks_;

    if (!reconstruct_at_index(replay_cursor_, rider, world, weather, ride_mode, params)) {
        exit_practice();
        return false;
    }
    stats_.entry_speed_kmh = anchored_ticks_[takeover_idx_].speed * 3.6;
    elapsed_ms_ = 0.0;
    phase_ = (replay_cursor_ < takeover_idx_) ? PracticePhase::LeadInReplay : PracticePhase::Off;
    return true;
}

bool PracticeSession::anchor_section_from_history(
    double lookback_sec,
    double lead_in_sec,
    Rider& rider,
    MapWorldQuery& world,
    const WeatherParams& weather,
    RideMode ride_mode,
    const SimParams& params) {
    step_ms_ = params.clock.step_ms;
    const std::size_t lead_want = static_cast<std::size_t>(std::max(0LL, std::llround(lead_in_sec / params.clock.physics_step)));
    const std::size_t min_section = 120; // >= 1.0s
    if (ticks_.size() < lead_want + min_section + 2 || snaps_.empty()) return false;

    anchored_ticks_.assign(ticks_.begin(), ticks_.end());
    anchored_snaps_.assign(snaps_.begin(), snaps_.end());
    is_section_drill_ = true;
    exit_idx_ = anchored_ticks_.size() - 1;
    lead_in_ticks_ = lead_want;

    const std::size_t lookback_want = static_cast<std::size_t>(std::max(1LL, std::llround(lookback_sec / params.clock.physics_step)));
    const std::size_t max_takeover = exit_idx_ - min_section;
    std::size_t desired_takeover = (exit_idx_ > lookback_want) ? (exit_idx_ - lookback_want) : lead_in_ticks_;
    takeover_idx_ = std::clamp(desired_takeover, lead_in_ticks_, max_takeover);

    stats_ = PracticeSectionStats{};
    rebuild_practice_ghost_and_meta(world, params);
    return restart_section(rider, world, weather, ride_mode, params);
}

bool PracticeSession::select_section(size_t first,size_t last,Rider& rider,MapWorldQuery& world,
        const WeatherParams& weather,RideMode mode,const SimParams& params) {
    if(first<approach_ticks || last>=source_size() || first+min_section_ticks>last) return false;
    if(!is_section_drill_) {
        if(snaps_.empty()) return false;
        if (timed_wind_) {
            anchored_ticks_.clear();
            anchored_snaps_.clear();
            anchored_ticks_.swap(ticks_);
            anchored_snaps_.swap(snaps_);
            borrowed_history_=true;
        } else {
            anchored_ticks_.assign(ticks_.begin(),ticks_.end());
            anchored_snaps_.assign(snaps_.begin(),snaps_.end());
        }
    }
    if(!is_section_drill_ || first!=takeover_idx_ || last!=exit_idx_) {
        is_section_drill_=true;
        takeover_idx_=first;
        exit_idx_=last;
        lead_in_ticks_=approach_ticks;
        stats_={};
        rebuild_practice_ghost_and_meta(world,params);
    }
    return restart_section(rider,world,weather,mode,params);
}

bool PracticeSession::shift_entry_seconds(
    double delta_sec,
    Rider& rider,
    MapWorldQuery& world,
    const WeatherParams& weather,
    RideMode ride_mode,
    const SimParams& params) {
    if (!is_section_drill_ || anchored_ticks_.empty() || exit_idx_ <= lead_in_ticks_ + 120) {
        return false;
    }
    const long long delta_ticks = std::llround(delta_sec / params.clock.physics_step);
    const long long min_idx = static_cast<long long>(lead_in_ticks_);
    const long long max_idx = static_cast<long long>(exit_idx_ - 120);
    const long long next_idx = std::clamp(static_cast<long long>(takeover_idx_) + delta_ticks, min_idx, max_idx);
    if (static_cast<std::size_t>(next_idx) == takeover_idx_) return false;

    takeover_idx_ = static_cast<std::size_t>(next_idx);
    stats_.best_ms.reset();
    stats_.attempt_count = 0;
    rebuild_practice_ghost_and_meta(world, params);
    return restart_section(rider, world, weather, ride_mode, params);
}

bool PracticeSession::restart_section(
    Rider& rider,
    MapWorldQuery& world,
    const WeatherParams& weather,
    RideMode ride_mode,
    const SimParams& params) {
    if (!is_section_drill_ || anchored_ticks_.empty() || takeover_idx_ < lead_in_ticks_) {
        return false;
    }
    step_ms_ = params.clock.step_ms;
    replay_cursor_ = takeover_idx_ - lead_in_ticks_;
    if (!reconstruct_at_index(replay_cursor_, rider, world, weather, ride_mode, params)) {
        return false;
    }
    stats_.entry_speed_kmh = anchored_ticks_[takeover_idx_].speed * 3.6;
    stats_.min_apex_kmh = stats_.entry_speed_kmh;
    stats_.exit_speed_kmh = 0.0;
    stats_.section_ms = 0.0;
    stats_.new_best = false;
    elapsed_ms_ = 0.0;
    phase_ = (replay_cursor_ < takeover_idx_) ? PracticePhase::LeadInReplay : PracticePhase::Active;
    return true;
}

PracticeStepResult PracticeSession::step_lead_in(
    Rider& rider,
    MapWorldQuery& world,
    const WeatherParams& weather,
    RideMode ride_mode,
    const SimParams& params) {
    PracticeStepResult res;
    if (phase_ != PracticePhase::LeadInReplay) return res;
    if (replay_cursor_ < takeover_idx_ && replay_cursor_ < anchored_ticks_.size()) {
        replay_step(anchored_ticks_[replay_cursor_], rider, world, weather, ride_mode, params, traffic_);
        ++replay_cursor_;
        anchored_ticks_[replay_cursor_].restore_gear(rider);
    }
    if (replay_cursor_ >= takeover_idx_) {
        res.lead_in_finished = true;
        if (!is_section_drill_) {
            // Discard the abandoned future. Keeping those ticks produced a
            // discontinuity in the next rewind and in section traffic clocks.
            while (ticks_.size()>takeover_idx_) ticks_.pop_back();
            while (!snaps_.empty() && snaps_.back().sim_tick >= takeover_sim_tick()) snaps_.pop_back();
            last_snap_tick_ = -1000000;
            phase_ = PracticePhase::Off;
            practice_gates_.clear();
            practice_ghost_rec_.reset();
        } else {
            stats_.entry_speed_kmh = rider.speed * 3.6;
            stats_.min_apex_kmh = stats_.entry_speed_kmh;
            elapsed_ms_ = 0.0;
            phase_ = PracticePhase::Active;
        }
    }
    return res;
}

PracticeStepResult PracticeSession::step_active(
    const Vec3& prev_pos,
    const Rider& rider,
    double step_ms) {
    PracticeStepResult res;
    if (phase_ != PracticePhase::Active || !is_section_drill_ || practice_gates_.empty()) {
        return res;
    }
    const double prev_ms = elapsed_ms_;
    elapsed_ms_ += step_ms;
    stats_.min_apex_kmh = std::min(stats_.min_apex_kmh, rider.speed * 3.6);

    const auto cross = crosses_gate(practice_gates_.front(), prev_pos, rider.position, 0.5);
    if (cross.has_value()) {
        const double finish_ms = prev_ms + step_ms * (*cross);
        elapsed_ms_ = finish_ms;
        stats_.section_ms = finish_ms;
        stats_.exit_speed_kmh = rider.speed * 3.6;
        ++stats_.attempt_count;
        if (!stats_.best_ms.has_value() || finish_ms < *stats_.best_ms) {
            stats_.best_ms = finish_ms;
            stats_.new_best = true;
            res.new_best = true;
        } else {
            stats_.new_best = false;
        }
        phase_ = PracticePhase::SectionFinished;
        res.section_finished = true;
    }
    return res;
}

std::optional<GhostPose> PracticeSession::practice_ghost(MapWorldQuery& world) const {
    if (phase_ != PracticePhase::Active || !is_section_drill_ || !practice_ghost_rec_.has_value()) {
        return std::nullopt;
    }
    return sample_ghost_at(*practice_ghost_rec_, elapsed_ms_, world);
}

std::optional<double> PracticeSession::practice_ghost_gap_m(const Rider& rider, MapWorldQuery& world) const {
    const auto g = practice_ghost(world);
    if (!g.has_value()) return std::nullopt;
    return rider.travel - g->travel;
}

} // namespace forzero
