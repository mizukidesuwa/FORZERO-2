#pragma once

#include "race/official_courses.hpp"
#include "race/workshop_network.hpp"
#include "world/roadside.hpp"
#include "world/map_features.hpp"

#include <map>
#include <set>

namespace forzero {

struct ActivityProgress {
    int attempts = 0, wins = 0;
    std::map<std::string, double> best_ms;
    int best_streak = 0, total_deliveries = 0;
    std::map<std::string, std::set<std::string>> discovered;
    bool load(const std::string& path);
    bool save(const std::string& path) const;
    bool operator==(const ActivityProgress&) const = default;
};

// One active profile for the entire riding session. A failed initial read
// must not authorize replacing that profile if the file becomes readable later.
class ActivitySaveSession {
public:
    bool open(const std::string& path, ActivityProgress& progress);
    void changed() { if (!path_.empty()) dirty_ = true; }
    bool flush(const ActivityProgress& progress);
    const std::string& path() const { return path_; }
    bool protected_file() const { return protected_; }
    bool pending() const { return dirty_; }

private:
    std::string path_;
    bool protected_ = false, dirty_ = false;
};

enum class ActivityPhase { Idle, HeadStart, Chasing, Caught, Escaped, Delivering, Delivered, Timeout };
struct ActivityEvent {
    bool countdown_tick = false, go = false, delivered = false, finished = false, save = false;
    double penalty_sec = 0;
    const RoadsideLandmark* stop = nullptr;
};
struct ChasePing {
    Vec3 position;
    double heading = 0, age_ms = 0;
    std::string_view landmark;
};
// Elapsed pursuit time, including rejoin penalties. Retained only until
// the settled attempt is dismissed. Never infer sightings from replay poses.
struct ChaseReview {
    enum class Reason { Distance, Obstructed, Height, Rejoin };
    struct Break { double at_ms, held_ms; Reason reason; };
    std::optional<double> sight_ms;
    std::string_view landmark;
    std::optional<Break> last_break;
};
struct CourierGuide {
    std::vector<Vec3> line;
    double distance = 0, heading = 0, turn = 0, turn_distance = 0;
    bool turn_now = false;
};

// Eligibility and arrival use the same horizontal and vertical limits.
bool at_courier_stop(Vec3 position, const RoadsideLandmark& site);

class ActivitySession {
public:
    // Start after placing the rider at route.start_pos for chase, or in place for courier.
    // The optional workshop graph belongs to the current map. Pass it on every step.
    bool start_chase(MapWorldQuery& world, const OfficialCourse& course, VehicleId vehicle,
                     bool strong, std::uint32_t seed, const std::string& environment,
                     const ActivityProgress& progress, const WorkshopNetwork* network,
                     const RunRecord* pb = nullptr, bool unranked = false);
    bool start_chase(MapWorldQuery& world, const CustomRoute& workshop, VehicleId vehicle,
                     bool strong, std::uint32_t seed, const std::string& environment,
                     const ActivityProgress& progress, const WorkshopNetwork* network,
                     const RunRecord* pb = nullptr, bool unranked = false);
    bool start_courier(MapWorldQuery& world, const Rider& rider, const ActivityProgress& progress,
                       const WorkshopNetwork* network, std::string_view target_id = {},
                       std::string_view event_seed = {});
    // A story cannot substitute a different destination. Starting inside the
    // requested stop requires leaving it before the first valid arrival.
    bool start_story_courier(MapWorldQuery& world, const Rider& rider, const ActivityProgress& progress,
                             const WorkshopNetwork* network, std::string_view target_id);
    bool must_leave_stop() const { return must_leave_stop_; }
    ActivityEvent step(double dt_sec, const Rider& rider, MapWorldQuery& world,
                       ActivityProgress& progress, const WorkshopNetwork* network);
    bool rejoin(Rider& rider, MapWorldQuery& world);
    void stop() { *this = ActivitySession{}; }
    ActivityPhase phase() const { return phase_; }
    bool active() const { return phase_ != ActivityPhase::Idle; }
    bool running() const { return countdown() || phase_ == ActivityPhase::Chasing || phase_ == ActivityPhase::Delivering; }
    bool countdown() const { return phase_ == ActivityPhase::HeadStart; }
    bool chase() const { return phase_ >= ActivityPhase::HeadStart && phase_ <= ActivityPhase::Escaped; }
    bool strong() const { return strong_; }
    bool unranked() const { return unranked_; }
    double elapsed_ms() const { return elapsed_ms_; }
    double countdown_ms() const { return countdown_ms_; }
    double lock_ms() const { return lock_ms_; }
    double distance() const { return distance_; }
    bool new_best() const { return new_best_; }
    double best_ms() const { return best_ms_; }
    std::optional<GhostPose> visible_runner() const;
    // For the settled replay only. Live pursuit still uses visible_runner().
    const auto& replay_runner() const { return runner_; }
    std::optional<ChasePing> ping() const;
    const ChaseReview* chase_review() const {
        return phase_==ActivityPhase::Caught || phase_==ActivityPhase::Escaped ? &review_ : nullptr;
    }
    const RoadsideLandmark* target() const { return target_; }
    const auto& orders() const { return orders_; }
    bool fixed_target() const { return fixed_; }
    bool can_prioritize() const { return running() && !chase() && !fixed_ && orders_.size()>1; }
    const RoadsideLandmark* priority() const { return priority_; }
    // Select the same order again to resume automatic guidance.
    bool prioritize(std::size_t index, const Rider&, MapWorldQuery&, const WorkshopNetwork*);
    int deliveries() const { return deliveries_; }
    double remaining_sec() const { return remaining_; }
    const CourierGuide& guide() const { return guide_; }
    // Idle sessions may guide a free rider to an arbitrary point without
    // starting a timed delivery or changing the player's discovery progress.
    // If supplied, approach is the verified road exit for the final off-road leg.
    // Only outdoor stops can use another clear road within the stop radius.
    void guide_to(const Rider& rider, MapWorldQuery& world, const WorkshopNetwork* network, Vec3 goal,
                  std::optional<Vec3> approach = {}, double stop_radius = 0);

private:
    ActivityPhase phase_ = ActivityPhase::Idle;
    std::string campus_, revision_, key_;
    VehicleId vehicle_ = VehicleId::Bike;
    std::uint32_t rng_ = 1;
    double random();
    double elapsed_ms_ = 0;
    bool network_ = false, strong_ = false, unranked_ = false, loop_ = false;
    bool visible_ = false, new_best_ = false;
    double countdown_ms_ = 0, lock_ms_ = 0, distance_ = INFINITY, best_ms_ = 0;
    double pace_ = 1, runner_ms_ = 0, limit_ms_ = 0, speed_ = 0, edge_dist_ = 0, travel_ = 0;
    std::size_t edge_ = 0;
    std::vector<std::size_t> recent_;
    std::vector<std::size_t> navigation_edges_;
    MapFeatures features_;
    void bind_network(const WorkshopNetwork*, MapFeatures);
    std::optional<RunRecord> reference_;
    std::optional<GhostPose> runner_;
    std::optional<ChasePing> ping_;
    ChaseReview review_;
    void break_lock(ChaseReview::Reason reason);
    bool pick_edge(const WorkshopNetwork&, std::size_t node, Vec3 hunter);
    void advance(double ms, Vec3 hunter, MapWorldQuery& world, const WorkshopNetwork*);
    ActivityEvent step_chase(double ms, Vec3 hunter, MapWorldQuery&, ActivityProgress&, const WorkshopNetwork*);

    std::vector<const RoadsideLandmark*> orders_;
    const RoadsideLandmark* target_ = nullptr;
    const RoadsideLandmark* priority_ = nullptr;
    const RoadsideLandmark* nearest_order(Vec3) const;
    bool fixed_ = false, must_leave_stop_ = false;
    int deliveries_ = 0, collisions_ = 0;
    double remaining_ = 0, cooldown_ = 0;
    CourierGuide guide_;
    std::optional<Vec3> last_plan_, goal_, approach_;
    double stop_radius_ = 0;
    struct Snap { std::size_t edge; double at; };
    std::optional<Snap> destination_;
    bool begin_courier(MapWorldQuery&, const Rider&, const ActivityProgress&, const WorkshopNetwork*,
                       std::string_view target_id, std::string_view event_seed, bool story);
    void replenish(Vec3 pos, const ActivityProgress&);
    double allowance(const Rider&) const;
    void navigate(const Rider&, MapWorldQuery&, const WorkshopNetwork*);
    void update_guide(const Rider&, MapWorldQuery&, const WorkshopNetwork*, Vec3 goal);
    ActivityEvent step_courier(double dt, const Rider&, MapWorldQuery&, ActivityProgress&, const WorkshopNetwork*);
    friend struct ActivityProbe;
};

} // namespace forzero
