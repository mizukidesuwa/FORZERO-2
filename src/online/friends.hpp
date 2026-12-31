#pragma once
#include "online/friends_port.hpp"
#include "race/career.hpp"
#include "race/rivals.hpp"
#include <memory>

namespace forzero {

class MapLibrary;
struct LocalMap;

struct FriendsLaunch {
    BudgetLaunch setup;
    int countdown_ticks;
    std::optional<RideMode> mode;
};

// The game thread owns the room. Pump update even while menus have focus.
// Only a user-selected host or join action opens a socket.
class FriendsRoom {
public:
    static constexpr int kCapacity = 4;
    static constexpr int kChaseRounds = 3;
    static constexpr int kDistrictRounds = 2;
    static constexpr int kChaseDurationMs = 120000;
    static constexpr int kDistrictDurationMs = 85000;

    FriendsRoom();
    FriendsRoom(std::shared_ptr<FriendsTransport> transport, std::shared_ptr<FriendsClock> clock);
    ~FriendsRoom();
    JourneyPage page(const BudgetContext& ctx) const;
    bool back();
    bool can_pick_route() const;
    std::string selected_route() const;
    void select(const std::string& id, const BudgetContext& ctx, std::string clipboard = {});
    std::string invite() const;
    using Maps=std::vector<std::pair<std::string,std::string>>;
    void show_maps(Maps maps);
    // Library outlives the room. A visitor never installs a received package.
    void bind_maps(const MapLibrary& library);
    std::shared_ptr<const LocalMap> pending_map() const;
    std::string begin_map_load();
    bool loading_map() const;
    bool accept_map(const MapWorldQuery& world) const;
    void map_loaded(const BudgetContext& ctx);
    // Drop the socket only. The local race and seat survive a brief network outage.
    void reconnect();
    bool reconnecting() const;
    struct ChaseResult {
        int round=0,hunter=-1,me=-1;
        std::array<int,4> results{};
        std::string caption;
    };
    ChaseResult chase_result() const;
    void update(const BudgetContext& ctx, const Rider& rider, const TimeTrialSession& trial);
    std::optional<FriendsLaunch> take_launch();
    bool active() const;
    bool needs_update() const;
    bool racing() const;
    // Nonzero only while the host's opt-in speed round is active.
    std::uint64_t speed_round() const;
    std::optional<SpeedResult> take_speed_result();
    void set_skin(SkinPtr skin);
    int seat() const;
    int cap() const; // -1 if the room has no active spending limit.
    bool allows_entertainment() const;
    bool collision() const;
    bool chasing() const;
    bool district() const;
    bool locked() const;
    const std::vector<Vec3>& radar() const;
    void send_contact(int seat,double dvx,double dvz);
    std::vector<std::pair<int,Vec3>> take_contacts();
    bool changed();
    Vec3 traffic_spawn() const;
    // While cruising, the room owns the traffic clock and fleet. Returns
    // false when the caller should resume normal local/race traffic.
    bool sync_traffic(TrafficSystem&,Rider&,double& seconds);
    void observe_traffic(TrafficSystem&) const;
    struct Equipment { BikeParts parts; DrivingTuning tuning; };
    std::optional<Equipment> rival() const;
    std::optional<BikeParts> rival_parts() const;
    RideSky environment() const;
    void retire();
    void leave();
    const std::vector<RivalPose>& poses() const;
    const std::vector<RivalPose>& replay_poses() const;
    std::string hud() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace forzero
