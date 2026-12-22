#pragma once
#include "race/career.hpp"
#include "race/rivals.hpp"
#include <memory>

namespace forzero {

struct FriendsLaunch {
    BudgetLaunch setup;
    int countdown_ticks;
    std::optional<RideMode> mode;
};

// The game thread owns the room. Pump update even while menus have focus.
// Only a user-selected host or join action opens a socket.
class FriendsRoom {
public:
    FriendsRoom();
    ~FriendsRoom();
    JourneyPage page(const BudgetContext& ctx) const;
    void select(const std::string& id, const BudgetContext& ctx, std::string clipboard = {});
    std::string invite() const;
    using Maps=std::vector<std::pair<std::string,std::string>>;
    void show_maps(Maps maps);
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
    void set_skin(SkinPtr skin);
    int seat() const;
    int cap() const; // -1 if the room has no active spending limit.
    bool collision() const;
    bool chasing() const;
    bool district() const;
    bool locked() const;
    const std::vector<Vec3>& radar() const;
    void send_contact(int seat,double dvx,double dvz);
    std::vector<std::pair<int,Vec3>> take_contacts();
    bool changed();
    Vec3 traffic_spawn() const;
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
