#pragma once

#include "app/client_checks.hpp"
#include "app/graphics_options.hpp"
#include "app/music_player.hpp"
#include "app/ride_environment.hpp"
#include "race/player_profile.hpp"

namespace forzero {

class EnduranceRide;
struct TrafficRaceCheck;
struct PerformanceCheck;

// Resolve platform defaults, requested overrides and check isolation before
// the client opens a profile, loads a map or creates the SDL window.
struct ClientLaunch {
    bool parse(int argc,char** argv,EnduranceRide&,TrafficRaceCheck&,PerformanceCheck&);

    std::string map_id;
    std::string preview_dir;
    std::string mesh_path;
    std::string world_path;
    std::string shader_dir;
    std::string script_inputs_path;
    std::optional<SharedLoadout> script_loadout;
    std::optional<BudgetClass> script_budget;
    std::optional<RideMode> script_mode;
    struct ScriptStart { double x, z, heading; };
    std::optional<ScriptStart> script_start;
    std::string capture_dir;
    std::string save_dir;
    std::string weather_name = "day";
    std::string preset_name = "dam";
    std::string vehicle_name = "bike";
    std::string external_model_path;
    std::string camera_name = "third";
    ExternalPlacement ext_place;
    std::vector<int> capture_ticks;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    bool start_fullscreen = true;
#else
    bool start_fullscreen = false;
#endif
    CheckRequest verification;
    bool headless=false;
    bool show_version=false, simulate_cutout=false;
    bool try_bedford=false, try_lab=false, try_assembly=false, try_arcade=false;
    std::optional<std::uint32_t> check_seed;
    int check_density=-1;
    bool check_legacy=false;
    bool trace_camera=false, trace_puddles=false, capture_sound=false, capture_hud=false;
    bool isolate_script_input=false,script_midpoints=false;
    std::optional<MusicPlayer::Scene> capture_music;
    bool capture_traffic=false;
    bool prefer_low_power = false;
    bool shadow_cache = true;
    bool enable_audio = true;
    bool cli_weather_set = false;
    EnvironmentOptions sky_options;
    GraphicsOptions graphics_options;
    bool cli_preset_set = false;
    bool cli_vehicle_set = false;
    int init_w = 1280;
    int init_h = 720;
    int exit_after_ticks = -1;
    int exit_after_frames = -1;
    int warmup_frames = 20;
    int ride_frames = 90, map_loops = 1;

    bool perf_maps=false,perf_traffic=false,work_play=false,fixed_test=false;
    bool verify_ride_ui=false,isolate_check_input=false,interactive_profile=false;
    bool requested_vsync=true;
    PresentModeChoice present_mode=PresentModeChoice::Vsync;
    GpuProfileMode profile_mode=GpuProfileMode::Off;

private:
    void prepare_paths(const std::string& default_saves,bool endurance);
};

} // namespace forzero
