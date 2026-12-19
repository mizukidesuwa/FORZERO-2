#pragma once

#include "core/math.hpp"
#include "sim/bike_build.hpp"
#include "sim/params.hpp"

#include <string>
#include <unordered_map>

namespace forzero {

struct SavedPose {
    Vec3 position{0.0, 0.0, 0.0};
    double heading = 0.0;
};

struct PlayerProfile {
    std::string last_map = "tai-tam-tuk";
    bool is_rain = false;
    RideMode ride_mode = RideMode::Standard;
    VehicleId vehicle = VehicleId::Bike;
    BikeParts parts;
    BikeParts trail_parts;
    BudgetClass budget_class = BudgetClass::Open;
    std::string paint_id = "classic";
    DrivingTuning tuning;
    bool ghost_enabled = true;
    bool touch_joystick = false, touch_swapped = false;
    bool audio_muted = false;
    float audio_volume = 0.85f;
    bool audio_use_custom = true;
    std::unordered_map<std::string, SavedPose> map_poses;
};

bool save_player_profile(const PlayerProfile& profile, const std::string& path);
bool load_player_profile(const std::string& path, PlayerProfile& out);

} // namespace forzero
