#pragma once

#include "core/graphics_settings.hpp"
#include "core/audio_settings.hpp"
#include "core/math.hpp"
#include "core/touch_layout.hpp"
#include "sim/bike_build.hpp"
#include "sim/bike_style.hpp"
#include "sim/params.hpp"
#include "sim/ride_sky.hpp"

#include <array>
#include <optional>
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
// Transfers only a single named build. No player state, permissions or prices.
std::string share_loadout(VehicleId vehicle,const GarageLoadout& loadout);
struct SharedLoadout {
    VehicleId vehicle;
    GarageLoadout build;
};
std::optional<SharedLoadout> read_shared_loadout(std::string_view text);

struct PlayerProfile {
    std::string last_map = "tai-tam-tuk";
    std::string last_route;
    bool reverse = false;
    int laps = 1;
    bool is_rain = false;
    RideSky sky;
    RideMode ride_mode = RideMode::Standard;
    VehicleId vehicle = VehicleId::Bike;
    BikeParts parts;
    BikeParts trail_parts;
    BudgetClass budget_class = BudgetClass::Open;
    std::string paint_id = "classic";
    BikeStyle look{},trail_look{};
    std::string trail_paint_id="classic";
    auto& look_for(VehicleId v) { return v==VehicleId::Trail?trail_look:look; }
    auto& paint_for(VehicleId v) { return v==VehicleId::Trail?trail_paint_id:paint_id; }
    GarageLibrary loadouts = default_loadouts();
    std::optional<GarageLoadout> bike_draft, trail_draft;
    auto& draft_for(VehicleId v) { return v==VehicleId::Bike?bike_draft:trail_draft; }
    DrivingTuning tuning, trail_tuning;
    bool ghost_enabled = true;
    int traffic = 1;
    bool traffic_hints = true;
    bool ride_notices = true;
    std::string last_ui_version;
    int team_size = 3, team_difficulty = 0;
    std::unordered_map<std::string, int> team_wins;
    std::string ride_bindings;
    bool touch_joystick = false, touch_swapped = false;
    RideSizes sizes{};
    GraphicsSettings graphics;
    bool audio_muted = false;
    float audio_volume = 1.f;
    bool audio_use_custom = true;
    AudioSettings audio_mix;
    std::unordered_map<std::string, SavedPose> map_poses;
};

// Keep the original file protected for the entire ride if it couldn't be read.
// An empty path disables disk access for scripted runs.
class ProfileFile {
public:
    ProfileFile(std::string path, PlayerProfile& initial);
    bool loaded() const { return loaded_; }
    bool writable() const { return !path_.empty(); }
    bool save(const PlayerProfile& profile) const;
private:
    std::string path_;
    bool loaded_ = false;
};

enum class ProfileFormat { AllowLegacy, CurrentOnly };
bool load_player_profile(const std::string& path, PlayerProfile& out,
                         ProfileFormat format = ProfileFormat::AllowLegacy);
bool save_player_profile(const PlayerProfile& profile, const std::string& path);

} // namespace forzero
