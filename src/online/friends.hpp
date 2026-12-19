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
    void update(const BudgetContext& ctx, const Rider& rider, const TimeTrialSession& trial);
    std::optional<FriendsLaunch> take_launch();
    bool active() const;
    bool racing() const;
    bool changed();
    Vec3 traffic_spawn() const;
    std::optional<BikeParts> rival_parts() const;
    void retire();
    void leave();
    const std::vector<RivalPose>& poses() const;
    std::string hud() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace forzero
