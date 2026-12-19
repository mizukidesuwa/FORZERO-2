#pragma once

#include "core/math.hpp"
#include "sim/bike_build.hpp"
#include "sim/bike_style.hpp"
#include "sim/params.hpp"

#include <array>
#include <vector>
#include <string>
#include <string_view>
#include <unordered_map>

namespace forzero {

struct SavedPose {
    Vec3 position{0.0, 0.0, 0.0};
    double heading = 0.0;
};

struct GarageLoadout {
    std::string name;
    BikeParts parts;
    std::string paint_id = "classic";
    BikeStyle look{};
    DrivingTuning tuning{};
    bool operator==(const GarageLoadout&) const = default;
};

using GarageSlots = std::vector<GarageLoadout>;
struct GarageLibrary {
    GarageSlots bike, trail;
    GarageSlots& slots(VehicleId v) { return v == VehicleId::Bike ? bike : trail; }
    const GarageSlots& slots(VehicleId v) const { return v == VehicleId::Bike ? bike : trail; }
    bool operator==(const GarageLibrary&) const = default;
};
const GarageLibrary& default_loadouts();
std::string clean_loadout_name(std::string_view text);

struct PlayerProfile {
    std::string last_map = "tai-tam-tuk";
    std::string last_route;
    bool reverse = false;
    int laps = 1;
    bool is_rain = false;
    RideMode ride_mode = RideMode::Standard;
    VehicleId vehicle = VehicleId::Bike;
    BikeParts parts;
    BikeParts trail_parts;
    BudgetClass budget_class = BudgetClass::Open;
    std::string paint_id = "classic";
    BikeStyle look{};
    GarageLibrary loadouts = default_loadouts();
    DrivingTuning tuning, trail_tuning;
    bool ghost_enabled = true;
    int traffic = 1;
    bool traffic_hints = true;
    int team_size = 3, team_difficulty = 0;
    std::unordered_map<std::string, int> team_wins;
    bool touch_joystick = false, touch_swapped = false;
    bool audio_muted = false;
    float audio_volume = 1.f;
    bool audio_use_custom = true;
    std::unordered_map<std::string, SavedPose> map_poses;
};

bool save_player_profile(const PlayerProfile& profile, const std::string& path);
bool load_player_profile(const std::string& path, PlayerProfile& out);

} // namespace forzero
