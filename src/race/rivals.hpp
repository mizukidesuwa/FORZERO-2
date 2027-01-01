#pragma once

#include "race/time_trial.hpp"
#include "race/skin.hpp"

#include <functional>
#include <span>

namespace forzero {

struct RivalPose : GhostPose {
    std::string name, paint, skill;
    double progress = 0, finished_ms = 0, contact_shake = 0;
    Vec3 side, drift;
    SkinPtr skin{};
    int seat=-1;
    double pose_age_ms=0;
    // Presentation only. Never serialized or used for a contact decision.
    std::uint64_t display_track=0;
};

struct RivalDraft {
    int leader = -1;
    double side = 0, charge = 0, burst = 0;
    Vec3 rear;
};

DraftEffect step_draft(RivalDraft& state, const GhostPose& rider, std::span<const RivalPose> peers,
                       double dt, bool eligible, int self = -1);
// One instance per online round. Identities survive pose reordering and dropout.
struct PeerRide {
    RivalDraft draft;
    int leader_seat=-1;
    std::array<double,4> until{};
    std::span<const RivalPose> poses;
    bool collision=false, chasing=false;
    std::function<void(int,double,double)> send;
    DraftEffect player_draft(Rider&,double dt,bool eligible);
    bool impulse(Rider&,int seat,Vec3 dv,double now_ms);
    void resolve(Rider&,double& x,double& z,double now_ms,const std::function<bool(double,double)>& may_ride);
};
std::optional<RunRecord> rival_benchmark(const CustomRoute& route, VehicleId vehicle);
std::optional<double> workshop_gold_ms(const CustomRoute&, MapWorldQuery&, VehicleId);

std::optional<RunRecord> package_benchmark(const CustomRoute&, MapWorldQuery&, VehicleId);

// Base time before each rival's launch, driving style and traffic effects.
struct RivalPace {
    double ms=0;
    bool from_personal=false;
    bool operator==(const RivalPace&) const = default;
};
RivalPace rival_pace(double gold_ms,int difficulty,double best_ms);

class RivalRace {
public:
    // Difficulty 0 standard, 1 strong, 2 elite, 3 personal. Zero opponents clears the race.
    bool start(const CustomRoute& route, MapWorldQuery& world, VehicleId vehicle, int count,
               int difficulty, double best_ms = 0, bool rain = false);
    void step(const Rider& rider, MapWorldQuery& world, double dt, int next_gate,
              const TrafficSystem* traffic = nullptr, bool collision = true);
    void clear() { *this = {}; }
    const std::vector<RivalPose>& poses() const { return poses_; }
    int rank(const Rider& rider, int next_gate, bool finished, double elapsed_ms) const;
    const RivalDraft& draft() const { return draft_; }
    RivalPace pace_basis() const { return basis_; }
    // Local result only. A change between samples is not an exact overtake time.
    void record_gate(int gate,const Rider& rider,bool finished,double elapsed_ms);
    const auto& gate_ranks() const { return gate_ranks_; }

    DraftEffect player_draft(Rider& rider, double dt, bool eligible);
    void resolve(Rider& rider, double& x, double& z, double time_ms,
                 const std::function<bool(double, double)>& may_ride);

private:
    friend std::optional<RunRecord> package_benchmark(const CustomRoute&, MapWorldQuery&, VehicleId);
    friend std::optional<double> workshop_gold_ms(const CustomRoute&, MapWorldQuery&, VehicleId);
    struct Actor {
        std::vector<GhostSample> samples;
        std::vector<std::pair<double, double>> bursts;
        RivalDraft draft;
        double lead = 0, grid_lane = 0, clock = 0, lane = 0, apex = 0;
        double shove = 0, lateral = 0, loss = 0, shake = 0, cooldown = 0, player_cooldown = 0;
        bool ahead = false, corner = false;
        double boost = 1, boost_until = 0, skill_ready = 0;
        double avoid_until = 0, avoid_shift = 0, avoid_rate = 1;
    };
    struct Frame { Vec3 p, f, side; };
    Frame frame(double distance) const;
    double progress(const Rider&, int next_gate, double rise) const;
    bool build_benchmark(MapWorldQuery&, VehicleId, RunRecord&, double& gold, std::vector<bool>& climb, bool pace_only = false);
    void update_pose(int i, MapWorldQuery& world, double dt);
    void apply_hit(int i, Vec3 impulse, double loss, double strength);

    std::vector<Vec3> path_;
    std::vector<double> distances_, gates_;
    struct Marker { Vec3 position; double distance, rise; };
    std::vector<Marker> markers_;
    double anchor_ = 0, player_rise_ = 0;
    int player_gate_ = 0;
    struct Room { double turn, left, right; };
    std::vector<Room> room_;
    RouteGate start_;
    std::vector<RivalPose> poses_;
    std::vector<Actor> actors_;
    RivalDraft draft_;
    double elapsed_ms_ = 0, seconds_ = 0, width_ = 0, max_lane_ = 0;
    std::vector<int> gate_ranks_;
    RivalPace basis_;
    int difficulty_ = 0;
    bool deck_ = false, rain_ = false;
};

} // namespace forzero
