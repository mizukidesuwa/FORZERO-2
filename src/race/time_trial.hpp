#pragma once

#include "core/math.hpp"
#include "race/speed_challenge.hpp"
#include "sim/bike_build.hpp"
#include "sim/rider.hpp"
#include "world/map_world_query.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace forzero {

// Transient guidance only. The timing rules and saved splits are unchanged.
enum class GateMiss { None, Reversed, Outside, NeedUpper, NeedLower };

struct RouteGate {
    Vec3 pos;
    Vec3 forward;
    Vec3 side;
    double half_width = 5.5;
    double rise = 0.0;
    // Terrain deltas at the left and right timing boundaries. Recomputed on load.
    double left_dy = 0.0, right_dy = 0.0;
    void sample_cross_slope(MapWorldQuery& world);
};

struct CustomRoute {
    std::string id;
    std::string name;
    std::string campus;
    std::string map_revision;
    Vec3 start_pos;
    double start_heading = 0.0;
    std::vector<RouteGate> gates;
    // A network course has a run-up. Legacy routes spawn on the first line.
    bool starts_before_gate = false;
    // Optional network metadata. Manual and older routes remain valid without it.
    std::vector<std::string> waypoints;
    std::vector<Vec3> preview;
    double length_m = 0;
    std::string route_code;
    std::vector<std::string> gate_names;
    // Only the forward single-lap course is saved in the route library.
    int laps = 1;
    bool reversed = false;
    bool official = false;
    bool package_deck = false;
    std::vector<double> package_distances, package_gates;
    int current_lap(int next_gate) const {
        const int stride = laps > 0 ? (int(gates.size())-1)/laps : 0;
        return next_gate > 0 && stride > 0 ? std::min(laps,1+(next_gate-1)/stride) : 1;
    }
    int first_timed_gate() const { return starts_before_gate ? 0 : 1; }
    int timed_gate_count() const { return gates.empty() ? 0 : static_cast<int>(gates.size()) - first_timed_gate(); }
};

struct GhostMotion {
    double lean=0, pitch=0, stand=0, tuck=0, pedal=0, front=0, rear=0, foot=0;
};

GhostMotion ghost_motion(const Rider& rider);
GhostMotion mix_motion(const GhostMotion& l,const GhostMotion& r,double f);

struct GhostSample {
    double t_ms = 0.0;
    double x = 0.0;
    double y_rel = 0.0;
    double z = 0.0;
    double heading = 0.0;
    double speed = 0.0;
    double travel = 0.0;
    double steering = 0.0;
    GhostMotion motion{};
};

struct GhostPose {
    Vec3 position;
    double heading = 0.0;
    double speed = 0.0;
    double travel = 0.0;
    double steering = 0.0;
    VehicleId vehicle = VehicleId::Bike;
    GhostMotion motion{};
};

// FORZERO-6 race/workshop-advice.js and data/race.js. Measure actual
// ridden time including the complete final physics step, independent of FPS.
struct BuildAdvice {
    int slot;
    std::string part;
    int percent;
    BikeParts parts;
    DrivingTuning tuning;
};
struct RideFeedback {
    double gravel=0, climb=0;
    void step(const Vec3& prev,const Rider& rider,double ms) {
        if (rider.surface_kind=="gravel") gravel+=ms;
        const double dx=rider.position.x-prev.x, dz=rider.position.z-prev.z, d2=dx*dx+dz*dz;
        const double rise=rider.previous_rise;
        if (!rider.hazard && rise>0 && d2>.001*.001 && rise*rise>=.04*.04*d2) climb+=ms;
    }
    std::optional<BuildAdvice> advice(VehicleId vehicle,const BikeParts& parts,double ms,
                                      const DrivingTuning& tuning={}) const;
};

struct RunRecord {
    static constexpr std::size_t max_samples = 8200;
    std::string route_id;
    std::string campus;
    std::string budget_class;
    std::string weather;
    VehicleId vehicle = VehicleId::Bike;
    BikeParts parts;
    double time_ms = 0.0;
    std::vector<double> splits_ms;
    std::vector<GhostSample> samples;
    // Legacy saves omit this. Keep their times without replaying the poses.
    std::string map_revision;
    DrivingTuning tuning{};
    bool can_replay(const CustomRoute& route, VehicleId active) const;
};

bool valid_split_times(const std::vector<double>& splits, double duration);

enum class TrialPhase {
    FreeRide,
    Workshop,
    Countdown,
    Racing,
    Finished,
    ResultPractice,  // Local only. The completed run remains read-only.
};

struct TrialStepEvent {
    bool countdown_tick = false;
    bool go_signal = false;
    bool gate_crossed = false;
    bool finished = false;
    bool new_pb = false;
    bool pb_save_failed = false;
    int gate_index = -1;
    std::optional<double> split_delta_ms;
};

std::optional<double> crosses_gate(
    const RouteGate& gate,
    const Vec3& prev_pos,
    const Vec3& next_pos,
    double margin = 0.35);

// Quantize once at recording time. Sampling cadence and compaction belong
// to the session, and the vehicle is stored once per RunRecord.
GhostSample make_ghost_sample(double t_ms, const GhostPose& pose, MapWorldQuery& world);

std::optional<GhostPose> sample_ghost_at(
    const RunRecord& record,
    double t_ms,
    MapWorldQuery& world);

RouteGate make_gate_from_pose(const Vec3& pos, double heading, double half_width = 5.5);
CustomRoute make_starter_route(MapWorldQuery& world);

bool save_route_json(const CustomRoute& route, const std::string& path);
std::optional<CustomRoute> load_route_json(const std::string& path);
bool save_record_json(const RunRecord& rec, const std::string& path);
std::optional<RunRecord> load_record_json(const std::string& path);

struct RouteLibraryEntry {
    CustomRoute route;
    bool builtin = false;
    std::optional<double> pb_ms;
    std::string pb_build_summary;
    std::optional<BikeParts> best_parts;
    std::optional<DrivingTuning> best_tuning{};
    bool pb_ranked = false; // A legacy time can still be shown without awarding a current medal.
};

class TimeTrialSession {
public:
    void set_save_root(const std::string& root) { save_root_ = root; }
    void set_traffic_density(int density) { traffic_density_=std::clamp(density,0,3); }
    int traffic_density() const { return traffic_density_; }
    std::uint32_t traffic_nonce() const { return traffic_nonce_; }
    void set_tuning(const DrivingTuning& t) { active_tuning_=t; }
    void set_vehicle(VehicleId v) { active_vehicle_ = v; }
    VehicleId active_vehicle() const { return active_vehicle_; }
    const std::string& save_root() const { return save_root_; }

    TrialPhase phase() const { return phase_; }
    bool can_practice_result() const {
        return phase_==TrialPhase::Finished && !team_ && !isolated_ && last_record_.has_value();
    }
    void practice_result() {
        if(can_practice_result()) phase_=TrialPhase::ResultPractice;
    }
    bool return_to_result() {
        if(phase_!=TrialPhase::ResultPractice) return false;
        phase_=TrialPhase::Finished;
        return true;
    }
    const CustomRoute& active_route() const { return route_; }
    std::uint64_t attempt_serial() const { return attempt_serial_; }
    const std::vector<RouteGate>& workshop_gates() const { return workshop_gates_; }
    const std::optional<RunRecord>& pb_record() const { return pb_record_; }
    const RunRecord* best_ghost(const MapWorldQuery& world) const;
    const std::optional<RunRecord>& last_record() const { return last_record_; }

    int next_gate() const { return next_gate_; }
    void start_speed_challenge(std::uint64_t round = 0);
    const SpeedResult* speed_result() const { return speed_ ? &speed_->result : nullptr; }
    int countdown_ticks() const { return countdown_ticks_; }
    double elapsed_ms() const { return elapsed_ms_; }
    double last_finish_ms() const { return last_finish_ms_; }
    GateMiss gate_miss() const {
        return phase_==TrialPhase::Racing && elapsed_ms_<miss_until_ms_ ? missed_ : GateMiss::None;
    }
    std::optional<BuildAdvice> advice(VehicleId vehicle,const BikeParts& parts,const DrivingTuning& tuning) const {
        // The player can revisit the result after changing the bike or shifting.
        return phase_==TrialPhase::Finished && last_record_ && !isolated_ && vehicle==last_record_->vehicle
            ? feedback_.advice(vehicle,parts,last_record_->time_ms,tuning) : std::nullopt;
    }
    bool last_was_new_pb() const { return last_new_pb_; }
    bool last_pb_save_failed() const { return last_pb_save_failed_; }
    std::optional<double> last_split_delta_ms() const { return last_split_delta_ms_; }
    std::optional<double> last_finish_delta_ms() const { return last_finish_delta_ms_; }
    BudgetClass active_budget() const { return active_budget_; }
    const std::string& active_weather() const { return active_weather_; }
    const DrivingTuning& active_tuning() const { return active_tuning_; }
    const BikeParts& active_parts() const { return active_parts_; }

    void enter_free_ride();
    void enter_workshop(const std::string& campus, const std::string& map_revision);
    bool drop_gate(const Vec3& pos, double heading, MapWorldQuery& world, double min_spacing_m = 10.0);
    bool undo_gate();
    std::optional<CustomRoute> save_workshop(MapWorldQuery& world);
    bool finish_workshop_and_race(
        MapWorldQuery& world,
        BudgetClass budget_cls,
        const std::string& weather,
        const BikeParts& parts,
        int countdown_ticks = 180);

    void start_route(
        const CustomRoute& route,
        BudgetClass budget_cls,
        const std::string& weather,
        const BikeParts& parts,
        int countdown_ticks = 180, bool team = false, bool isolated = false);
    bool isolated() const { return isolated_; }
    bool team() const { return team_; }
    void retry(
        BudgetClass budget_cls,
        const std::string& weather,
        const BikeParts& parts,
        int countdown_ticks = 180);

    // Called after movement, before scoring the swept segment.
    bool return_to_road(Rider&, MapWorldQuery&,const SimParams&);
    bool return_to_track(Rider&, MapWorldQuery&,const SimParams&);
    bool recover_hazard(Rider&, MapWorldQuery&, const SimParams&, bool timed=true);
    TrialStepEvent step(const Vec3& prev_pos, const Rider& rider, MapWorldQuery& world, double step_ms, bool chase=false);
    std::optional<GhostPose> current_ghost(MapWorldQuery& world) const;
    std::optional<double> ghost_gap_meters(const Rider& rider, MapWorldQuery& world) const;

    void refresh_best(RouteLibraryEntry& entry, BudgetClass budget, const std::string& weather) const;
    bool delete_custom_route(const std::string& campus, const std::string& route_id);

    std::string record_path_for(const CustomRoute& route, BudgetClass budget_cls, const std::string& weather) const;
    std::string record_path_for(const CustomRoute& route, BudgetClass budget_cls, const std::string& weather, VehicleId vehicle) const;
    std::string route_path_for(const CustomRoute& route) const;

private:
    bool recover_pose(Rider&, MapWorldQuery&, const SimParams&, bool racing);
    std::optional<SpeedChallenge> speed_;
    std::uint64_t attempt_serial_ = 0;
    int traffic_density_=0;
    std::uint32_t traffic_nonce_=0;
    std::string save_root_ = "saves";
    TrialPhase phase_ = TrialPhase::FreeRide;

    CustomRoute route_;
    std::vector<RouteGate> workshop_gates_;
    std::string ws_campus_;
    std::string ws_revision_;
    Vec3 ws_start_pos_;
    double ws_start_heading_ = 0.0;

    VehicleId active_vehicle_ = VehicleId::Bike;
    BudgetClass active_budget_ = BudgetClass::Open;
    bool team_ = false, isolated_ = false;
    std::string active_weather_ = "day";
    BikeParts active_parts_;
    DrivingTuning active_tuning_;

    int countdown_ticks_ = 0;
    int last_countdown_sec_ = -1;
    double elapsed_ms_ = 0.0;
    double next_sample_ms_ = 0.0;
    double sample_interval_ms_ = 0.0;
    int next_gate_ = 1;
    std::vector<double> splits_ms_;
    std::vector<GhostSample> samples_;

    std::optional<RunRecord> pb_record_;
    bool pb_replayable_ = false;
    std::optional<RunRecord> last_record_;
    double last_finish_ms_ = 0.0;
    RideFeedback feedback_;
    bool last_new_pb_ = false;
    bool last_pb_save_failed_ = false;
    GateMiss missed_=GateMiss::None;
    double miss_until_ms_=0;
    std::optional<double> last_split_delta_ms_;
    std::optional<double> last_finish_delta_ms_;

    void begin_attempt(int countdown_ticks);
    void set_best(std::optional<RunRecord> record);
    void record_sample(double t_ms, const Rider& rider, MapWorldQuery& world);
};

} // namespace forzero
