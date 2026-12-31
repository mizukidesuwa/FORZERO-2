#include "app/client_checks.hpp"
#include "core/path_utf8.hpp"
#include "world/map_library.hpp"
#include "app/verify_ride_ui.hpp"
#include "render/ride_pose.hpp"
#include "render/place_dressing.hpp"
#include "app/verify_controller.hpp"
#include "app/ride_environment.hpp"
#include "race/route_exchange.hpp"
#include "race/route_store.hpp"
#include "app/camera_trace.hpp"
#include "app/audio_scene.hpp"
#include "app/music_player.hpp"
#include "platform/external_audio.hpp"
#include "app/puddle_trace.hpp"
#include "app/graphics_options.hpp"
#include "app/ride_report.hpp"
#include "app/verify_environment.hpp"
#include "app/verify_traffic_stop.hpp"
#include "app/verify_light.hpp"
#include "app/verify_traffic_race.hpp"
#include "app/verify_storage.hpp"
#include "app/map_shelf.hpp"
#include "app/work_collection.hpp"
#include "app/verify_library.hpp"
#include "app/scene_input.hpp"
#include "app/verify_scene.hpp"
#include "app/endurance.hpp"
#include "app/verify_workshop.hpp"
#include "app/verify_courses.hpp"
#include "app/verify_first_ride.hpp"
#include "app/verify_events.hpp"
#include "app/ride_events.hpp"
#include "app/journey.hpp"
#include "app/verify_budget.hpp"
#include "race/ride_journal.hpp"
#include "app/honors.hpp"
#include "app/verify_friends.hpp"
#include "app/verify_skin.hpp"
#include "app/verify_style.hpp"
#include "app/bench_queue.hpp"
#include "app/verify_bike_lab.hpp"
#include "app/verify_assembly.hpp"
#include "app/verify_trail_assembly.hpp"
#include "app/trail_mesh.hpp"
#include "app/verify_playback.hpp"
#include "app/playback_input.hpp"
#include "app/verify_phone.hpp"
#include "app/verify_performance.hpp"
#include "app/map_switch.hpp"
#include "app/verify_pin.hpp"
#include "app/verify_story.hpp"
#include "render/street_markers.hpp"
#include "world/city_map_input.hpp"
#include "app/race_prep.hpp"
#include "app/garage.hpp"
#include "app/route_editor_input.hpp"
#include "render/trail_pose.hpp"
#include "app/ride_navigation.hpp"
#include "app/section_editor.hpp"
#include "app/ride_bindings.hpp"
#include "core/json.hpp"
#include "core/math.hpp"
#include "platform/audio_engine.hpp"
#include "platform/client_paths.hpp"
#include "platform/content_repair.hpp"
#include "platform/client_lifecycle.hpp"
#include "platform/input_actions.hpp"
#include "platform/ride_viewport.hpp"
#include "platform/memory_stats.hpp"
#include "race/player_profile.hpp"
#include "race/practice_session.hpp"
#include "race/time_trial.hpp"
#include "render/camera.hpp"
#include "render/gltf_loader.hpp"
#include "render/gpu_renderer.hpp"
#include "render/hud_overlay.hpp"
#include "render/mesh_pack.hpp"
#include "sim/bike_build.hpp"
#include "app/script_inputs.hpp"
#include "sim/params.hpp"
#include "sim/rider.hpp"
#include "world/map_manager.hpp"
#include "world/map_world_query.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <sstream>
#include <utility>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace forzero;

namespace {

bool parse_external_pos(const std::string& spec, ExternalPlacement& out) {
    std::stringstream ss(spec);
    std::string tok;
    std::vector<double> vals;
    while (std::getline(ss, tok, ',')) {
        vals.push_back(std::stod(tok));
    }
    if (vals.size() < 2) return false;
    out.x = vals[0];
    out.z = vals[1];
    if (vals.size() >= 3) out.yaw = vals[2];
    if (vals.size() >= 4) out.scale = vals[3];
    out.custom_pos = true;
    return true;
}

std::vector<int> parse_int_list(const std::string& spec) {
    std::vector<int> out;
    std::stringstream ss(spec);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        if (!tok.empty()) out.push_back(std::stoi(tok));
    }
    return out;
}

} // namespace

#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
int run_client(int argc, char** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        ClientPaths paths;
        std::string map_id;
        std::string preview_dir;
        std::string mesh_path;
        std::string world_path;
        std::string shader_dir = paths.shaders;
        std::string script_inputs_path;
        std::optional<SharedLoadout> script_loadout;
        std::optional<BudgetClass> script_budget;
        std::optional<RideMode> script_mode;
        struct ScriptStart { double x, z, heading; };
        std::optional<ScriptStart> script_start;
        std::string capture_dir;
        std::string save_dir = paths.saves;
        std::string weather_name = "day";
        std::string preset_name = "dam";
        std::string vehicle_name = "bike";
        std::string external_model_path;
        std::string present_mode_str = "vsync";
        std::string profile_gpu_str = "off";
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
#if defined(SDL_PLATFORM_WINDOWS) || defined(SDL_PLATFORM_MACOS)
        bool visible=false;
#endif
        bool show_version=false, simulate_cutout=false;
        bool try_bedford=false, try_lab=false, try_assembly=false, try_arcade=false;
        int recovered_tick=-1;
        RideUiCheck ui_check;
        RideUiCheck* active_check=&ui_check;
        WorkshopCheck workshop_check;
        CourseCheck course_check;
        FirstRideCheck first_check;
        ReturnRideCheck return_check;
        EventCheck event_check;
        BudgetCheck budget_check;
        FriendsCheck friends_check;
        PlaybackCheck playback_check;
        SkinCheck skin_check;
        StyleCheck style_check;
        AssemblyCheck assembly_check;
        TrailAssemblyCheck trail_assembly_check;
        StorageCheck storage_check;
        LibraryCheck library_check;
        EnvironmentCheck environment_check;
        StoppedTrafficCheck stopped;
        LightCheck light_check;
        TrafficRaceCheck traffic_race;
        std::optional<std::uint32_t> check_seed;
        int check_density=-1;
        bool check_legacy=false;
        EnduranceRide endurance;
        CameraTrace trace;
        PuddleTrace puddle_trace;
        bool trace_camera=false, trace_puddles=false, capture_sound=false, capture_hud=false;
        bool isolate_script_input=false,script_midpoints=false;
        std::optional<MusicPlayer::Scene> capture_music;
        bool capture_traffic=false;
        BikeLabCheck lab_check;
        PhoneCheck phone_check;
        PerformanceCheck perf;
        PinCheck pin_check;
        BuildingCheck building_check;
        StoryCheck story_check;
        bool prefer_low_power = false;
        bool shadow_cache = true;
        bool enable_audio = true;
        bool cli_weather_set = false;
        EnvironmentOptions sky_options;
        GraphicsOptions graphics_options;
#ifdef SDL_PLATFORM_IOS
        constexpr bool generation_caution=true;
#else
        constexpr bool generation_caution=false;
#endif
        bool cli_preset_set = false;
        bool cli_vehicle_set = false;
        int init_w = 1280;
        int init_h = 720;
        int exit_after_ticks = -1;
        int exit_after_frames = -1;
        int warmup_frames = 20;
        int ride_frames = 90, map_loops = 1;

        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (verification.parse(arg) || sky_options.parse(arg) || graphics_options.parse(arg)) continue;
            if (arg.rfind("--map=", 0) == 0) {
                map_id = arg.substr(6);
                if (map_id.empty()) throw std::runtime_error("Missing map id");
            }
            else if (arg.rfind("--preview-map=",0)==0) {
                preview_dir=arg.substr(14);
                if (preview_dir.empty()) throw std::runtime_error("Missing preview map directory");
            }
            else if (arg=="--mesh=" || arg=="--world=" || arg=="--script-inputs=")
                throw std::runtime_error("Missing input path for "+arg);
            else if (arg.rfind("--mesh=", 0) == 0) mesh_path = arg.substr(7);
            else if (arg.rfind("--world=", 0) == 0) world_path = arg.substr(8);
            else if (arg.rfind("--shader-dir=", 0) == 0) shader_dir = arg.substr(13);
            else if (arg.rfind("--script-inputs=", 0) == 0) script_inputs_path = arg.substr(16);
            else if (arg.starts_with("--script-loadout=")) {
                script_loadout = read_shared_loadout(arg.substr(17));
                if (!script_loadout) throw std::runtime_error("Invalid shared loadout JSON");
            }
            else if (arg.starts_with("--script-budget=")) {
                const auto name = arg.substr(16);
                script_budget = parse_budget_class(name);
                if (budget_class_name(*script_budget) != name)
                    throw std::runtime_error("--script-budget expects 400, 700, open or party");
            }
            else if (arg.starts_with("--script-mode=")) {
                const auto name = arg.substr(14);
                script_mode = parse_ride_mode(name);
                if (ride_mode_name(*script_mode) != name)
                    throw std::runtime_error("--script-mode expects standard, advanced or pro");
            }
            else if (arg.starts_with("--script-start=")) {
                std::istringstream stream(arg.substr(15));
                ScriptStart start{};
                char a, b;
                if (!(stream >> start.x >> a >> start.z >> b >> start.heading) || a != ',' || b != ',' ||
                    !stream.eof() || !std::isfinite(start.x) || !std::isfinite(start.z) || !std::isfinite(start.heading))
                    throw std::runtime_error("--script-start expects x,z,heading in radians");
                script_start = start;
            }
            else if (arg.rfind("--capture-dir=", 0) == 0) capture_dir = arg.substr(14);
            else if (arg.rfind("--save-dir=", 0) == 0) save_dir = arg.substr(11);
            else if (arg.rfind("--capture-ticks=", 0) == 0) capture_ticks = parse_int_list(arg.substr(16));
            else if (arg.rfind("--weather=", 0) == 0) { weather_name = arg.substr(10); cli_weather_set = true; }
            else if (arg.rfind("--preset=", 0) == 0) { preset_name = arg.substr(9); cli_preset_set = true; }
            else if (arg.rfind("--vehicle=", 0) == 0) { vehicle_name = arg.substr(10); cli_vehicle_set = true; }
            else if (arg.rfind("--present-mode=", 0) == 0) present_mode_str = arg.substr(15);
            else if (arg.rfind("--profile-gpu=", 0) == 0) profile_gpu_str = arg.substr(14);
            else if (arg.rfind("--camera=", 0) == 0) camera_name = arg.substr(9);
            else if (arg.rfind("--warmup-frames=", 0) == 0) warmup_frames = std::max(0, std::stoi(arg.substr(16)));
            else if (arg.rfind("--map-loops=", 0)==0) map_loops=std::clamp(std::stoi(arg.substr(12)),1,100);
            else if (arg.rfind("--ride-frames=", 0) == 0) ride_frames = std::max(20, std::stoi(arg.substr(14)));
            else if (arg.rfind("--external-model=", 0) == 0) external_model_path = arg.substr(17);
            else if (arg.rfind("--external-pos=", 0) == 0) {
                if (!parse_external_pos(arg.substr(15), ext_place)) {
                    throw std::runtime_error("Invalid --external-pos=x,z[,yaw[,scale]]");
                }
            }
            else if (arg.rfind("--width=", 0) == 0) init_w = std::max(320, std::stoi(arg.substr(8)));
            else if (arg.rfind("--height=", 0) == 0) init_h = std::max(240, std::stoi(arg.substr(9)));
            else if (arg.starts_with("--endurance-seconds=")) endurance.configure(std::stoi(arg.substr(20)));
            else if (arg == "--fullscreen") start_fullscreen = true;
#if defined(SDL_PLATFORM_WINDOWS) || defined(SDL_PLATFORM_MACOS)
            else if (arg == "--headless") headless=true;
            else if (arg == "--visible") visible=true;
#endif
            else if (arg == "--simulate-cutout") simulate_cutout=true;
            else if (arg == "--try-arcade") try_arcade=true;
            else if (arg == "--try-bedford") try_bedford=true;
            else if (arg == "--try-assembly") try_assembly=try_lab=true;
            else if (arg == "--try-bike-lab") try_lab=true;
            else if (arg == "--version") show_version=true;
            else if (arg == "--trace-camera") trace_camera=true;
            else if (arg == "--script-midpoints") script_midpoints=true;
            else if (arg == "--isolate-script-input") isolate_script_input=true;
            else if (arg == "--trace-puddles") trace_puddles=true;
            else if (arg == "--capture-ride") capture_sound=trace_camera=true;
            else if (arg == "--capture-traffic") capture_traffic=true;
            else if (arg == "--capture-music=ride") capture_music=MusicPlayer::Scene::Ride;
            else if (arg == "--capture-music=menu") capture_music=MusicPlayer::Scene::Menu;
            else if (arg == "--capture-music=race") capture_music=MusicPlayer::Scene::Race;
            else if (arg == "--capture-hud") capture_hud=true;
            else if (arg == "--perf-frames") perf.trace=true;
            else if (arg.starts_with("--traffic-seed=")) check_seed=std::stoul(arg.substr(15));
            else if (arg.starts_with("--traffic-density=")) check_density=std::stoi(arg.substr(18));
            else if (arg == "--traffic-legacy") check_legacy=true;
            else if (arg.starts_with("--traffic-course=")) traffic_race.course_id=arg.substr(17);
            else if (arg.starts_with("--traffic-offset=")) traffic_race.offset=std::stod(arg.substr(17));
            else if (arg == "--traffic-wobble") traffic_race.wobble=true;
            else if (arg == "--traffic-cut-left") traffic_race.cut_left=true;
            else if (arg == "--traffic-lift") traffic_race.lift=true;
            else if (arg == "--traffic-measure") traffic_race.measure=true;
            else if (arg == "--traffic-right") traffic_race.right_lane=true;
            else if (arg == "--traffic-left") traffic_race.left_lane=true;
            else if (arg == "--traffic-draw") traffic_race.draw=true;
            else if (arg == "--traffic-delay") traffic_race.delay=true;
            else if (arg == "--traffic-brake") traffic_race.brake_early=true;
            else if (arg == "--low-power") prefer_low_power = true;
            else if (arg == "--no-audio") enable_audio = false;
            else if (arg == "--shadow-cache=on") shadow_cache = true;
            else if (arg == "--shadow-cache=off") shadow_cache = false;
            else if (arg.rfind("--exit-after-ticks=", 0) == 0) exit_after_ticks = std::stoi(arg.substr(19));
            else if (arg.rfind("--exit-after-frames=", 0) == 0) exit_after_frames = std::stoi(arg.substr(20));
            else {
                std::cerr << "Unknown argument: " << arg << "\n";
                return 2;
            }
        }

        verification.validate(show_version,endurance.enabled(),!script_inputs_path.empty());
        if ((script_mode || script_start || isolate_script_input || script_loadout || script_budget) && script_inputs_path.empty())
            throw std::runtime_error("Script settings require --script-inputs");
        if (script_budget && !script_loadout) throw std::runtime_error("--script-budget requires --script-loadout");
        if (show_version) {
            std::cout << "FORZERO 2 " FZ_VERSION " (build " << FZ_BUILD << ")\n";
            return 0;
        }
        using Check=ClientCheck;
        const auto task=verification.task();
        if (script_midpoints && (!headless || task!=Check::None || script_inputs_path.empty() ||
                                 !trace_camera || capture_sound || endurance.enabled()))
            throw std::runtime_error("--script-midpoints requires a headless --script-inputs --trace-camera ride");
        const bool perf_ride=task==Check::PerfRide, perf_maps=task==Check::PerfMaps;
        // A scripted benchmark uses an isolated profile. Allow the normal
        // free-ride presets for both timing and deterministic camera captures.
        const bool perf_traffic=task==Check::None && perf.trace && !script_inputs_path.empty() &&
            check_density>=0 && check_density<=3 && !capture_sound && !endurance.enabled();
        if (task==Check::TrafficRace) {
            if (map_id.empty()) map_id="whut";
            if (traffic_race.course_id.empty()) traffic_race.course_id="morning";
            traffic_race.course="official-"+map_id+"-"+traffic_race.course_id+"-forward-1";
            if (check_density==-1) check_density=2;
            if (check_density<0 || check_density>3) throw std::runtime_error("Expected traffic density 0..3");
            if (traffic_race.draw && (check_seed || check_legacy || !check_density))
                throw std::runtime_error("--traffic-draw requires enabled dynamic traffic without --traffic-seed");
            if (int(traffic_race.right_lane)+int(traffic_race.left_lane)+int(traffic_race.offset.has_value())>1 ||
                !(std::abs(traffic_race.offset.value_or(0))<=6))
                throw std::runtime_error("Choose only one traffic line");
        } else if (check_seed || check_legacy || (check_density!=-1 && !perf_traffic) || traffic_race.draw ||
                   traffic_race.right_lane || traffic_race.left_lane || traffic_race.brake_early || traffic_race.delay ||
                   traffic_race.wobble || traffic_race.cut_left || traffic_race.lift || traffic_race.measure || traffic_race.offset ||
                   !traffic_race.course_id.empty())
            throw std::runtime_error("Traffic overrides require --verify-traffic-race, except density 0..3 for scripted --perf-frames");
        const bool work_play=task==Check::Light &&
            (verification.source()=="barrier-play" || verification.source()=="ballast-play");
#if defined(SDL_PLATFORM_WINDOWS) || defined(SDL_PLATFORM_MACOS)
        // Hide automated runs at creation. An interactive ride must always be reachable.
        const bool automated=(task!=Check::None && !work_play) || endurance.enabled() ||
                             exit_after_ticks>0 || exit_after_frames>0;
        if (headless && (visible || start_fullscreen))
            throw std::runtime_error("--headless conflicts with --visible or --fullscreen");
        if (headless && !automated)
            throw std::runtime_error("--headless requires verification, endurance or a positive exit limit");
        headless=automated && !visible && !start_fullscreen;
        if (headless && task==Check::Library && verification.source().empty())
            throw std::runtime_error("--verify-map-dialog requires --visible");
#endif
        const bool fixed_test=perf_ride || perf_maps || task==Check::TrafficRace || (task==Check::Light && !work_play) ||
            (perf.trace && (task==Check::Style || task==Check::Ride));
        if (perf_ride || perf_maps) {
            map_id=perf_ride?"whut":"bloomsbury";
            perf.trace=true;
        }
        if(perf.trace) perf.frames.reserve(2048);
        const bool verify_ride_ui=verification.drives_ui() && !work_play;
        bool desktop_input_seen=false;
        const bool verify_friends=task==Check::Host || task==Check::Guest;
        const bool verify_street=task==Check::Street;
        // A street check advances by simulation ticks. An OS pause or menu event
        // can otherwise freeze that clock while the window keeps rendering.
        const bool isolate_check_input=headless || verify_ride_ui || verify_street || isolate_script_input;
        const bool verify_controller=task==Check::Controller;
        friends_check.host=task==Check::Host;
        course_check.designed=task==Check::Designed;
        event_check.team=task==Check::Team;
        event_check.explore=task==Check::Explore;
        event_check.pursuit=task==Check::Chase;
        event_check.bus=task==Check::Bus;
        event_check.delivery=task==Check::Delivery;
        event_check.delivery_road=task==Check::DeliveryRoad;
        workshop_check.reopen=task==Check::Reopen;
        if ((task==Check::Workshop || workshop_check.reopen) && map_id.empty()) map_id="bloomsbury";
        if (task==Check::TrafficStop) {
            if (!map_id.empty() && map_id!="whut") throw std::runtime_error("Traffic stop requires --map=whut");
            map_id="whut";
        }
        if (task==Check::BikeLab || task==Check::TrailLab || task==Check::TrailAssembly || (task==Check::Hazard && !cli_vehicle_set)) {
            vehicle_name=task==Check::BikeLab?"bike":"trail";
            cli_vehicle_set=true;
        }
        if(endurance.enabled()) {
            enable_audio=false;
            fs::path root=save_dir;
            if (save_dir==paths.saves) {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
                root=fs::path(paths.saves).parent_path()/"checks"/"endurance";
#else
                root=fs::path("build/scratch/endurance");
#endif
            }
            fs::create_directories(root);
            const auto name="soak-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
            auto directory=root/name;
            for (std::size_t i=1; !fs::create_directory(directory); ++i)
                directory=root/(name+"-"+std::to_string(i));
            save_dir=directory.string();
        }
        if (verify_street) {
            if (map_id!="whut" && map_id!="shunde2") throw std::runtime_error("Choose whut or shunde2 for street verification");
            exit_after_ticks=745;
            capture_ticks={480,672,735};
            if (capture_dir.empty()) capture_dir="build/street-"+map_id;
            fs::create_directories(capture_dir);
        }
        save_dir=verification.scratch(save_dir);
        if ((verify_ride_ui || verification.standalone()) && !capture_dir.empty()) fs::create_directories(capture_dir);
        auto catalog = build_map_catalog();
        if (!preview_dir.empty()) {
            if (!map_id.empty() || !mesh_path.empty() || !world_path.empty())
                throw std::runtime_error("--preview-map cannot override an official map");
            // Always isolate the preview from the active profile, even when
            // the caller supplies --save-dir or the user changes vehicles.
            save_dir=(fs::path("build/map-preview/sessions")/std::to_string(std::chrono::system_clock::now().time_since_epoch().count())).string();
        }
        const bool interactive_profile = verification.uses_profile() && !endurance.enabled() &&
            script_inputs_path.empty() && exit_after_frames < 0 && exit_after_ticks < 0;
        ProfileArchive profiles(interactive_profile?fs::path(save_dir):fs::path{});
        if(interactive_profile) save_dir=profiles.active().string();
        const std::string profile_path = (fs::path(save_dir) / "profile.json").string();
        PlayerProfile profile;
        const ProfileFile profile_file(interactive_profile ? profile_path : "", profile);
        if (task==Check::TrafficRace) profile.traffic=check_density;
        if (verify_friends) {
            std::ifstream scenario(fs::path(capture_dir)/"scenario.txt");
            std::string name;
            if (scenario>>name && name=="cruise") profile.traffic=friends_check.host?3:0;
        }
        const bool had_profile = profile_file.loaded();
        RideBindings bindings;
        bindings.load(profile.ride_bindings);
        const bool protected_profile = interactive_profile && !profile_file.writable();
        graphics_options.apply(profile.graphics);
        AutoGraphics graphics(profile.graphics);
        MapLibrary library(save_dir);
        bool local_enabled=interactive_profile && preview_dir.empty();
        bool library_error=false;
        if(local_enabled) {
            try {
                library.load(true);
                if(task==Check::Host && fs::exists(fs::path(capture_dir)/"room-map.json"))
                    library.install(library.prepare(fs::path(capture_dir)/"room-map.json"));
                library.publish(catalog);
            } catch(const std::exception& e) {
                library_error=true;
                local_enabled=false;
                std::cerr<<"[MAP] Cannot load local maps: "<<e.what()<<"\n";
            }
        }
        // A JSON preview uses the same offline importer as a local install,
        // without publishing to the profile or reusing an ID-keyed bake.
        LocalEntry preview_source;
        if (!preview_dir.empty()) {
            const fs::path source=path_from_utf8(preview_dir);
            if (fs::is_regular_file(source)) preview_source=library.prepare(source);
        }
        auto start_map = preview_source ? preview_source->desc :
            !preview_dir.empty() ? preview_map(preview_dir) : select_start_map(catalog, map_id, had_profile ? profile.last_map : "",
                                                mesh_path, world_path);

        if (preview_source) start_map.id.clear(); // Same single-map identity as a directory preview.

        PresentModeChoice present_mode = PresentModeChoice::Vsync;
        if (present_mode_str == "immediate") present_mode = PresentModeChoice::Immediate;
        else if (present_mode_str == "mailbox") present_mode = PresentModeChoice::Mailbox;
        if (headless) present_mode=PresentModeChoice::Offscreen;

        GpuProfileMode profile_mode = GpuProfileMode::Off;
        if (profile_gpu_str == "frame") profile_mode = GpuProfileMode::SingleFence;
        else if (profile_gpu_str == "stages") profile_mode = GpuProfileMode::PerStage;
        else if (profile_gpu_str == "stages-ao") profile_mode = GpuProfileMode::SplitAO;

        const SimParams params = load_sim_params("assets/physics/ride.json");
        std::unique_ptr<LoadedMapBundle> initial;
        try {
            initial=load_start_bundle(start_map,params.flyover_clearance);
        } catch(const std::exception& e) {
            if(!map_id.empty() || !start_map.preview || !preview_dir.empty() ||
               !mesh_path.empty() || !world_path.empty()) throw;
            std::cerr<<"[MAP] Cannot return to saved map: "<<e.what()<<"\n";
            initial=load_start_bundle(catalog.front(),params.flyover_clearance);
            library_error=true;
        }
        start_map={};
        if (!preview_dir.empty()) {
            catalog={initial->desc};
            map_id=initial->desc.id;
            std::cout<<"[PREVIEW] "<<map_id<<"@"<<initial->world->map_revision()<<" "<<initial->desc.title<<"\n";
        }
        auto world = std::move(initial->world);

        if (task==Check::Collision) {
            const std::string glb = external_model_path.empty() ? kDefaultExternalGlb : external_model_path;
            return run_external_collision_verify(params, *world, glb, ext_place);
        }

        if (shader_dir.empty()) {
            const fs::path exe_dir = fs::path(argv[0]).parent_path();
            if (fs::exists(exe_dir / "shaders")) shader_dir = (exe_dir / "shaders").string();
            else shader_dir = "build/shaders";
        }

        MeshPack meshes = std::move(initial->mesh);
        GarageModels garage_models;
        garage_models.assemble(VehicleId::Bike, meshes);
        StylePack style_pack;
        TrailStylePack trail_style;
        bool trail_styled=false;
        bool styles_ready=fs::exists("assets/garage/classic.fzms");
        std::copy_n(meshes.front,3,style_pack.model.front);
        std::copy_n(meshes.rear,3,style_pack.model.rear);
        std::copy_n(meshes.pivot,3,style_pack.model.pivot);

        std::vector<DriveInput> scripted_inputs;
        if (!script_inputs_path.empty()) {
            scripted_inputs = load_script_inputs(script_inputs_path,params.clock.step_ms);
        }

#ifdef SDL_PLATFORM_ANDROID
        SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON,"1");
#endif
        if(verify_controller) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
        // Keep device-queue checks and offline audio capture, without speaker output.
        if (headless && !SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER,"dummy",SDL_HINT_OVERRIDE))
            throw std::runtime_error("Cannot isolate test audio");
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        }

        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
        if(capture_music && !capture_sound) throw std::runtime_error("--capture-music requires --capture-ride");
        if(capture_traffic && !capture_sound) throw std::runtime_error("--capture-traffic requires --capture-ride");
        if (trace_camera) {
            if(scripted_inputs.empty()) throw std::runtime_error("--trace-camera requires --script-inputs");
            profile.traffic=capture_traffic?3:0;
            trace.open(capture_dir,capture_sound);
        }
        if (perf_traffic) profile.traffic=check_density;
        if (trace_puddles) {
            puddle_trace.open(capture_dir);
        }
        if (start_fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
        if (headless) flags |= SDL_WINDOW_HIDDEN;

        SDL_Window* window = SDL_CreateWindow("FORZERO 2   " FZ_VERSION, init_w, init_h, flags);
        if (!window) {
            SDL_Quit();
            throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
        }

        if (headless) {
            if (!(SDL_GetWindowFlags(window)&SDL_WINDOW_HIDDEN))
                throw std::runtime_error("Failed to create hidden test window");
            std::cout<<"[HEADLESS] hidden SDL window, offscreen GPU, isolated input and audio\n";
        }
        GpuRenderer renderer;
        // Preview sessions have disposable saves. Share only their derived lighting data.
        if (!preview_dir.empty()) renderer.set_transfer_storage("build/map-preview");
        else if (local_enabled) renderer.set_transfer_storage(save_dir);
        renderer.init(window, shader_dir, meshes, prefer_low_power, present_mode, shadow_cache,
                      &initial->signs, &initial->props, &initial->light);
        auto initial_desc=std::move(initial->desc);
        initial.reset();
        renderer.configure(graphics.choice());
        // After upload only the original bike meshes are needed by skin previews.
        // Match the lifetime of the transient world data used on later map loads.
        std::erase_if(meshes.submeshes,[](const auto& mesh){return !mesh.name.starts_with("bike_");});
        std::vector<std::uint8_t>{}.swap(meshes.cover_pixels);
        std::vector<Vec3>{}.swap(meshes.lamp_sites);
        const bool traffic_pack=fs::is_regular_file("assets/traffic/vehicles.fzms");
        StreetMarkers markers;
        std::size_t barrier_base=0,place_base=0,car_base=std::size_t(-1);
        PlaceDressing dressing;
        if (traffic_pack) {
            auto models=load_mesh_pack("assets/traffic/vehicles.fzms",nullptr,false);
            if (fs::exists("assets/traffic/markers.json"))
                markers.load("assets/traffic/markers.json",models.submeshes.size());
            barrier_base=append_barrier_meshes(models);
            place_base=append_place_meshes(models);
            car_base=append_car_meshes(models);
            renderer.load_traffic_pack(models);
        }
        MeshPack trail_pack;
        if (fs::exists("assets/vehicles/trail.fzmesh")) {
            try {
                trail_pack = load_mesh_pack("assets/vehicles/trail.fzmesh", nullptr, false);
                renderer.load_vehicle_pack(VehicleId::Trail, trail_pack);
                garage_models.assemble(VehicleId::Trail, trail_pack);
            } catch (const std::exception& e) {
                std::cerr << "[WARN] Failed to load trail.fzmesh: " << e.what() << "\n";
            }
        }

        if(verification.standalone()) {
            CheckSession session{catalog,params,renderer,window,world,weather_name=="rain",
                                 capture_dir,save_dir,init_w,init_h,ride_frames,map_loops};
            const auto rc=session.run(task);
            if(task==Check::ThreeMaps && !rc) {
                session.check_device_uploads();
                renderer.shutdown();
                auto restored=load_map_bundle(*find_map_desc(catalog,world->campus()),params.flyover_clearance);
                renderer.init(window,shader_dir,restored->mesh,prefer_low_power,present_mode,shadow_cache,
                              &restored->signs,&restored->props,&restored->light);
                renderer.configure(graphics.choice());
                session.check_device_uploads();
                std::cout<<"[PASS] Device recreation rebuilt HUD and gate buffers exactly once\n";
            }
            renderer.shutdown();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return rc;
        }

        CameraView active_camera_view = CameraView::Third;
        if (camera_name == "first") active_camera_view = CameraView::First;
        else if (camera_name == "second") active_camera_view = CameraView::Second;
        else if (camera_name == "side") active_camera_view = CameraView::Side;

        const double fence_overhead_ms = (profile_mode != GpuProfileMode::Off) ? renderer.calibrate_fence_overhead_ms() : 0.0;

        AudioEngine audio;
        AudioScene listener;
        const auto player_audio=interactive_profile?fs::path(save_dir)/"audio":fs::path{};
        audio.apply_settings(profile.audio_mix);
        audio.set_muted(profile.audio_muted);
        audio.set_volume(profile.audio_volume);
        audio.set_use_custom_wavs(profile.audio_use_custom);
        const bool sound_device=enable_audio && scripted_inputs.empty();
        const bool watch_audio=sound_device && !verify_ride_ui;
        bool outside_audio=watch_audio && forzero::audio::outside_audio(true);
        audio.init(sound_device,"assets/audio",player_audio);
        audio.music().offline(capture_music.has_value());
        MusicPlayer music(audio.music(),"assets/music",interactive_profile?(fs::path(save_dir)/"music"):fs::path{},
                          protected_profile);

        ControllerCheck controller;
        InputActions actions(verify_controller ? controller.attach() : 0);
        if (isolate_check_input && !verify_controller) actions.disconnect();
        actions.configure_touch(profile.touch_joystick, profile.touch_swapped);
        actions.resize_controls(profile.sizes);
        RideCamera camera;
        VehicleId active_vehicle = (had_profile && !cli_vehicle_set) ? profile.vehicle : parse_vehicle_id(vehicle_name);
        RiderFeedback rider_feedback;
        if (active_vehicle == VehicleId::Trail && !renderer.has_vehicle_pack(VehicleId::Trail)) {
            if (cli_vehicle_set) throw std::runtime_error("Trail unavailable. Run node tools/export-vehicles.mjs");
            std::cerr << "[WARN] Trail unavailable. Run node tools/export-vehicles.mjs\n";
            active_vehicle = VehicleId::Bike;
        }
        BikeParts bike_parts = had_profile ? profile.parts : BikeParts{};
        BikeParts trail_parts = had_profile ? profile.trail_parts : BikeParts{};
        auto active_parts_ref = [&]() -> BikeParts& {
            return (active_vehicle == VehicleId::Trail) ? trail_parts : bike_parts;
        };
        BudgetClass budget_class = had_profile ? profile.budget_class : BudgetClass::Open;
        DrivingTuning driving_tuning=active_vehicle==VehicleId::Bike?profile.tuning:profile.trail_tuning;
        BenchQueue bench;
        std::string test_loadout_clipboard,test_route_clipboard;
        auto active_cost=[&](BudgetClass budget) {
            return build_cost(active_vehicle,active_parts_ref(),budget,driving_tuning);
        };
        if (script_loadout) {
            if (script_loadout->vehicle != active_vehicle) throw std::runtime_error("Script loadout vehicle mismatch");
            const auto& kit = script_loadout->build;
            active_parts_ref() = kit.parts;
            driving_tuning = kit.tuning;
            profile.paint_for(active_vehicle) = kit.paint_id;
            profile.look_for(active_vehicle) = kit.look;
            budget_class = script_budget.value_or(BudgetClass::Open);
            const auto cost = active_cost(budget_class);
            if (!cost.valid) throw std::runtime_error("Script loadout rejected by budget");
            std::cout << "[SCRIPT] budget=" << budget_class_name(budget_class) << " price=" << cost.total_price
                      << " loadout=" << share_loadout(active_vehicle, kit) << '\n';
        }
        auto compatible_budget = [&] {
            if (!active_cost(budget_class).valid)
                budget_class = active_cost(BudgetClass::Open).valid
                    ? BudgetClass::Open : BudgetClass::Party;
        };
        compatible_budget();
        BudgetClass applied_budget = budget_class;
        struct PersonalBuild {
            VehicleId vehicle;
            BikeParts bike,trail;
            DrivingTuning tuning;
            BudgetClass budget,applied;
            std::string paint;
        };
        std::optional<PersonalBuild> personal;
        GarageState garage_state;
        auto award_scan=std::async(std::launch::async,[save_dir,interactive_profile]{
            PaintAwards awards;
            if(interactive_profile) awards.refresh(save_dir);
            return awards;
        });
        garage_state.models = &garage_models;
        garage_state.params = &params;
        garage_state.library = &profile.loadouts;
        RacePrep prep;
        prep.set_map(*world);
        if(endurance.enabled()) {
            profile.traffic=0;
            endurance.begin(prep.courses,active_vehicle);
        }
        if (had_profile && profile.last_map==destination(*world)) {
            prep.selected_id=profile.last_route;
            prep.reverse=profile.reverse;
            prep.laps=profile.laps;
        }
        std::string paint_id = profile.paint_for(active_vehicle);
        bool ghost_enabled = had_profile ? profile.ghost_enabled : true;
        bool garage_open = false;
        int garage_tab = 0;
        int garage_slot = 0;
        int tuning_row = 0;
        int tuning_preset_idx = 0;
        int audio_row = 0;
        int audio_preview_slot = 0, audio_scope = 0;
        int sound_return_tab = -1;
        SoundPrompt sound_prompt = SoundPrompt::None;
        bool sound_confirm = false;
        bool routes_open = false;
        int route_cursor = 0;
        std::vector<RouteLibraryEntry> route_entries;
        bool maps_open = false, maps_from_city=false;
        bool travel_pending=false;
        std::vector<HudMapItem> travel_items;
        int map_cursor = 0;
        RideNavigation nav;
        struct MenuOrigin {
            int row,subrow;
            SettingsPage group;
            bool root, routes, settings;
            std::vector<RideNavigation::Location> parents;
        };
        bool drawing_from_workshop=false;
        bool personal_routes=false;
        Uint64 discard_gates_until=0;
        std::optional<MenuOrigin> scene_origin;
        std::optional<MenuOrigin> journey_origin;
        struct PhoneAppOrigin {
            Journey::ReturnPoint view;
            SettingsPage group;
            std::optional<MenuOrigin> parent;
        };
        std::optional<PhoneAppOrigin> phone_app;
        std::optional<Journey::ReturnPoint> route_origin;
        int previous_route = 0;
        int touch_count=0;
        SDL_free(SDL_GetTouchDevices(&touch_count));
        nav.touch_ui=touch_count>0 || (verify_ride_ui && simulate_cutout);
        bool hud_visible = true;
        bool first_ride=!had_profile && !protected_profile && !endurance.enabled() && (interactive_profile || verify_ride_ui);
        bool show_version_link=false,history_reused=false;
        std::string toast_text;
        bool activity_toast = false;
        bool ride_only_toast = false;
        enum class Notice { Feedback, Ride, Discovery, Message };
        Notice notice=Notice::Feedback;
        double cue_hold=0;
        double toast_timer = 0.0;
        double discovery_cooldown = 0.0;

        audio.select_vehicle(active_vehicle==VehicleId::Trail);

        auto show_toast = [&](const std::string& msg, double sec = 2.0, bool ride_only=false) {
            toast_text = msg;
            toast_timer = sec;
            ride_only_toast = ride_only;
            activity_toast = false;
            notice=Notice::Feedback;
        };

        Rider rider;
        // The workshop and its six-view export share the active assembly.
        auto skin_vehicle = [&](bool trail) -> const MeshPack* {
            if (trail) return trail_styled ? &trail_style.model : &trail_pack;
            return styles_ready && !style_pack.key.empty() && rider.vehicle==VehicleId::Bike
                ? &style_pack.model : &meshes;
        };
        spawn_rider_on_map(rider, camera, params, *world, preset_name, active_parts_ref(), driving_tuning, active_vehicle);
        if (script_start) {
            const auto [x,z,heading] = *script_start;
            if (!world->in_bounds(x,z)) throw std::runtime_error("--script-start outside map");
            relocate_rider(rider, {x,world->ride_elevation(x,z)+kRoadY,z}, heading, params);
            rider.speed = 0;
        }
        if (perf_ride) {
            const auto* avenue=find_official_course(prep.courses,"avenue",false,1);
            if(!avenue) throw std::runtime_error("Missing WHUT avenue course");
            place_rider_at_route_start(rider,camera,params,*world,avenue->route,active_parts_ref(),driving_tuning,active_vehicle);
        }
        if (had_profile && !cli_preset_set) {
            if (auto it = profile.map_poses.find(destination(*world)); it != profile.map_poses.end()) {
                const SavedPose& sp = it->second;
                if (world->safe_to_ride(sp.position.x, sp.position.z, false, true)) {
                    const double sy = world->ride_elevation(sp.position.x, sp.position.z) + kRoadY;
                    relocate_rider(rider, {sp.position.x, sy, sp.position.z}, sp.heading, params);
                    rider.speed = 0.0;
                    camera.reset();
                }
            }
        }
        RideMode ride_mode = script_mode.value_or(had_profile ? profile.ride_mode : RideMode::Standard);
        auto& ride_sky=profile.sky;
        sky_options.apply(ride_sky,cli_weather_set,weather_name);
        bool is_rain = ride_sky.sample().wet>=.32f;
        bool is_fullscreen = start_fullscreen;
        TireEffectsState tire_effects;
        bool paused = false;
        bool running = true;

        RouteStore route_store(save_dir);
        TimeTrialSession time_trial;
        RoadArrowCache arrow_cache;
        std::vector<HudVertex> hud_verts;
        time_trial.set_save_root(save_dir);
        time_trial.set_vehicle(active_vehicle);
        if (task==Check::Route) {
            auto route = RouteStore::load_route_file(verification.source());
            if (!route || route->campus != world->campus() || route->map_revision != world->map_revision())
                throw std::runtime_error("Route doesn't match the active map and revision");
            route->id = "workshop-test";
            if (!route_store.save_route(*route))
                throw std::runtime_error("Cannot stage verification route");
            ui_check.expected_route = route->id;
        }
        auto traffic=ride_traffic(initial_desc,*world,traffic_pack);
        auto map_music=initial_desc.music;
        audio.set_map_ambient(initial_desc.ambient,"assets/music",capture_sound);
        initial_desc={};
        RideEvents events;
        Journey journey;
        if(local_enabled) journey.friends.bind_maps(library);
        LocalEntry visiting,staging;
        std::string return_map;
        auto sky_locked = [&] {
            return journey.phone.active() || journey.friends.active() || journey.prior.has_value() || journey.story.running();
        };
        auto trial_environment_key=[&]() -> std::string {
            return sky_locked() ? (is_rain?"rain":"day") : ride_sky.record_key();
        };
        auto build_advice=[&]() {
            return time_trial.advice(active_vehicle,active_parts_ref(),driving_tuning);
        };
        auto& pb=journey.playback;
        PeerRide online;
        online.send=[&](int seat,double x,double z){ journey.friends.send_contact(seat,x,z); };
        if (interactive_profile) {
            journey.skins.load(save_dir);
            pb.bind(save_dir,*world);
        }
        if (interactive_profile && !journey.load(save_dir)) show_toast("剧情存档无法读取，原文件已保留");
        if(perf_ride) prepare_phone_fixture(journey.phone,save_dir,rider);
        events.bus.reset(*world);
        if (interactive_profile &&
            !events.progress_file.open((fs::path(save_dir)/"activities.json").string(), events.progress)) {
            show_toast("活动档案无法读取，本次保留原档", 6);
            activity_toast = true;
        }
        RideJournal journal;
        Honors honors;
        // Keep one short-lived optional notice. A fresh direct response
        // always wins and anything hidden for its full lifetime expires.
        auto ride_notice=[&](const std::string& message,Notice kind=Notice::Ride) {
            if(kind==Notice::Discovery ? !journal.notices : !profile.ride_notices) return;
            if(!toast_text.empty() && notice==Notice::Feedback) return;
            show_toast(message,2,true);
            notice=kind;
        };
        double badge_remaining=0;
        const bool track_journal=interactive_profile && !protected_profile && !endurance.enabled();
        if(track_journal && !journal.open(save_dir)) show_toast("骑行记录无法读取，已保护原文件",6);
        auto sync_honors=[&](bool history) {
            if(!track_journal || journal.protected_file() || events.progress_file.protected_file()) return;
            const bool team_win=std::any_of(profile.team_wins.begin(),profile.team_wins.end(),
                                            [](const auto& entry){return entry.second>0;});
            journal.sync(events.progress,prep.exploration,team_win,history);
        };
        auto journal_map=[&] {
            if(!track_journal) return;
            journal.visit(exploration_identity(world->campus(),world->map_revision()),
                          world->preview()?world->preview_name():short_map_label(world->campus()),
                          bool(installed_map(world->campus(),world->map_revision())));
            sync_honors(true);
        };
        journal_map();
        auto save_journal=[&] {
            if(track_journal && !journal.protected_file() && !journal.flush())
                show_toast("骑行记录与荣誉未能保存，请检查存储空间",5);
        };
        // During a timed ride batch discoveries until a stop, a normal activity
        // save or a lifecycle checkpoint. Don't do file I/O on each split.
        auto flush_activity = [&] {
            if (std::exchange(events.discoveries_pending,false)) events.progress_file.changed();
            const bool changed=events.progress_file.pending();
            if (!events.progress_file.flush(events.progress)) return false;
            if (changed) sync_honors(false);
            return true;
        };
        auto save_activity = [&] {
            events.progress_file.changed();
            if (!flush_activity()) {
                std::cerr << "[ACTIVITY] Activity progress not saved\n";
                show_toast("活动进度未保存，原档已保留", 4);
                activity_toast = true;
            }
            save_journal();
        };
        if (try_bedford || event_check.team || event_check.pursuit || event_check.explore ||
            task==Check::Budget || task==Check::Host || task==Check::Playback) {
            if (world->campus()!="bloomsbury") throw std::runtime_error("Use --map=bloomsbury for --verify-team");
            prep.load_editor(*world,rider.position);
            auto route=prep.editor->network.build({WorkshopCheck::from,WorkshopCheck::to})
                .make_trial(*world,"team-bedford",WorkshopCheck::name);
            prep.select(route);
            if (!route_store.save_route(route, false)) throw std::runtime_error("Cannot stage Bedford route");
        }
        if (event_check.explore || event_check.delivery_road) {
            const auto& sections=prep.exploration.sections();
            const auto s=std::find_if(sections.begin(),sections.end(),[](const auto& section) {
                return section.features.curvature<.0001 && section.features.length<35;
            });
            if (s==sections.end()) throw std::runtime_error("Missing exploration approach");
            event_check.entrance=int(s-sections.begin());
            const auto& g=s->gates.front();
            const Vec3 start{g.pos.x-3*g.forward.x,g.pos.y,g.pos.z-3*g.forward.z};
            relocate_rider(rider,start,std::atan2(g.forward.z,g.forward.x),params);
            camera.reset();
        }
        if (task==Check::Building) {
            building_check.prepare(*world,rider,params);
            camera.reset();
        }
        if (task==Check::Story || task==Check::StoryEconomy) {
            if (world->campus()!="whut") throw std::runtime_error("Use --map=whut for --verify-story");
            fs::create_directories(fs::path(save_dir)/"stories");
            story_check.economy=task==Check::StoryEconomy;
            fs::copy_file(story_check.economy?"tools/story/economy.json":"tools/story/example.json",
                          fs::path(save_dir)/"stories"/"example.json");
            for (auto& p:roadside_landmarks("whut",world->map_revision())) if (p.id=="canteen") {
                relocate_rider(rider,{p.x,world->ride_elevation(p.x,p.z)+kRoadY,p.z},0,params);
                camera.reset();
                break;
            }
        }
        if (task==Check::Phone || task==Check::Arcade || try_arcade) {
            phone_check.arcade=task==Check::Arcade;
            bool placed=false;
            if (world->campus()!="whut") throw std::runtime_error("Use --map=whut for the phone and arcade demo");
            for (auto& v:map_venues(world->campus())) {
                Vec3 p{v.x,world->ride_elevation(v.x,v.z)+kRoadY,v.z};
                if (v.arcade==(phone_check.arcade || try_arcade) && !v.items.empty() && events.bus.nearby(p)<0 && nearby_venue("whut",p,0)==&v) {
                    relocate_rider(rider,p,0,params);
                    camera.reset();
                    placed=true;
                    break;
                }
            }
            if (!placed) throw std::runtime_error("Unable to stage the venue entrance");
        }
        if (task==Check::Hazard) {
            // A real approach to the reservoir and a downhill exit from the mountain road.
            const bool lake=world->campus()=="tai-tam-tuk";
            if (!lake && world->campus()!="shunde") throw std::runtime_error("Use tai-tam-tuk or shunde");
            const double x=lake?-8.:331.0364583333333,z=lake?-38.:100.57349537037038;
            relocate_rider(rider,{x,kRoadY+world->ride_elevation(x,z),z},lake?2.4:3.926990816987241,params);
            rider.speed=18;
            camera.reset();
        }
        if (event_check.bus) {
            if (events.bus.stops().empty()) throw std::runtime_error("Use a campus with a bus stop");
            relocate_rider(rider,events.bus.stops().front().position,0,params);
            camera.reset();
        } else if (event_check.delivery) {
            const auto sites=roadside_landmarks(world->campus(),world->map_revision());
            if (sites.empty()) throw std::runtime_error("Missing delivery stop");
            const auto& p=sites.front();
            const auto [start,heading]=EventCheck::approach(*world,p);
            relocate_rider(rider,start,heading,params);
            camera.reset();
        }
        int traffic_frames=0;
        if (verify_street) {
            // Match the seeded shuttle test and observe it with the actual rider camera.
            double x=-95.,z=76.,heading=1.57;
            if (map_id=="whut") {
                traffic.reset("sparse",{},false,0,"course",3,1234,3);
                auto it=std::find_if(traffic.actors().begin(),traffic.actors().end(),[](const auto& a){
                    return a.kind=="shuttle" && a.role==TrafficActor::None;
                });
                if (it==traffic.actors().end()) throw std::runtime_error("No campus shuttle");
                auto p=traffic_position(*it,5.6).value();
                double fx=p.forward.x*it->direction,fz=p.forward.z*it->direction;
                x=p.point.x-14*fx-2.8*fz;
                z=p.point.z-14*fz+2.8*fx;
                heading=std::atan2(fz,fx);
            }
            relocate_rider(rider,{x,world->ride_elevation(x,z)+kRoadY,z},heading,params);
            camera.reset();
        }
        PracticeSession practice;
        PracticeSetup practice_setup;
        SectionEditor trim;
        int result_focus=0;
        std::optional<Rider> before_practice;
        std::optional<TrafficSystem> before_section_traffic;
        std::optional<GarageLoadout> before_kit;
        std::optional<GarageLoadout> section_preview;
        // Gear changes in a result drill are local to that attempt. An
        // explicit installation in the garage still changes the real build.
        std::optional<DrivingTuning> drill_tuning;
        practice.set_traffic(&traffic);
        constexpr const char* traffic_modes[]{"off","sparse","standard","rush","auto"};
        int traffic_ticks=0;
        double free_traffic_offset=0, before_practice_traffic=0;
        auto seed_traffic=[&](bool racing,double free_clock) {
            const auto& r=time_trial.active_route();
            const auto* c=prep.official(r);
            const auto suffix=std::string(r.reversed?"reverse:":"forward:")+std::to_string(r.laps)+
                              (is_rain?":rain:none":":day:none");
            // Keep the preview, retries, ghosts and leaderboard on the same resolved density.
            const bool fixed=racing && journey.budget.active();
            const bool repeatable=capture_traffic || verify_street || fixed_test || perf_traffic ||
                (perf.trace && !scripted_inputs.empty() && !trace_camera);
            traffic_ticks=0;
            free_traffic_offset=0;
            // Isolated challenges and peers still share the original traffic:1 contract.
            if (racing && time_trial.traffic_density() && !time_trial.isolated() && !fixed &&
                !journey.online_race && !check_legacy) {
                auto nonce = check_seed.value_or(verify_ride_ui && !traffic_race.draw ? 1234u : time_trial.traffic_nonce());
                traffic.reset_race(time_trial.traffic_density(),rider.position,rider.heading,
                                   c?c->base_id:r.id,suffix,nonce);
                std::cout<<"[Race traffic] course="<<(c?c->base_id:r.id)<<" seed="<<nonce
                         <<" density="<<traffic.density()<<" fleet="<<traffic.actors().size()<<'\n';
            } else traffic.reset(traffic_modes[racing ? time_trial.traffic_density() : profile.traffic],
                          journey.online_race ? journey.friends.traffic_spawn() : rider.position,racing,rider.heading,
                          fixed?journey.budget.course_id():(c?c->base_id:r.id),journey.online_race ? 5. : 3.,
                          repeatable ? std::optional<std::uint32_t>(1234) : std::nullopt,
                          fixed ? 0 : racing && repeatable ? 3 : -1,fixed ? journey.budget.traffic_suffix() : suffix,free_clock,
                          racing ? std::nullopt : std::optional<double>(journey.friends.active() ? journey.friends.environment().minute :
                              journey.phone.active() ? journey.phone.exact_minute() : sky_locked() ? standard_sky(is_rain).minute : ride_sky.minute),!journey.friends.active());
            if (!racing) time_trial.set_traffic_density(traffic.density());
            rider.traffic={};
            practice.clear_history();
            const auto* best=racing?time_trial.best_ghost(*world):nullptr;
            trim.reset_course(best,racing && c?&c->targets(active_vehicle).splits_ms:nullptr);
        };
        seed_traffic(false,0);
        if (perf_traffic)
            std::cout<<"[PERF-TRAFFIC] density="<<traffic.density()<<" fleet="<<traffic.actors().size()<<'\n';
        MapAsyncLoader map_loader;

        // Opening the home card should focus the race illustrated on it. Keep the
        // shortcut and saved custom routes in their usual library order.
        auto home_route_index = [&]() {
            int chosen=std::clamp(route_cursor,0,int(route_entries.size())-1);
            for(const auto& item:route_entries)
                if(!item.builtin || item.route.id==prep.selected_id) return chosen;
            for(int i=0;i<int(route_entries.size());++i)
                if(route_entries[i].route.official &&
                   route_entries[i].route.gates.size()>route_entries[chosen].route.gates.size()) chosen=i;
            return chosen;
        };
        auto standings_key=[&] {
            return std::tuple{trial_environment_key(),budget_class,active_vehicle,time_trial.traffic_density()};
        };
        auto listed_standings=standings_key();
        auto refresh_route_list = [&](bool from_home=false) {
            listed_standings=standings_key();
            const auto& environment=std::get<0>(listed_standings);
            route_entries = route_store.list_routes(*world, budget_class, environment,
                                                    active_vehicle, time_trial.traffic_density());
            prep.append_courses(route_entries,*world,route_store,budget_class,environment,
                                active_vehicle,time_trial.traffic_density());
            if((routes_open || prep.from_routes) && personal_routes)
                std::erase_if(route_entries,[](const auto& e){return e.builtin;});
            for (size_t i = 0; i < route_entries.size(); ++i)
                if (route_entries[i].route.id == prep.selected_id) route_cursor = int(i);
            if (route_entries.empty()) route_cursor = 0;
            else if(from_home) route_cursor=home_route_index();
            else route_cursor = std::clamp(route_cursor, 0, static_cast<int>(route_entries.size()) - 1);
            garage_state.best_tuning = route_entries.empty()?std::nullopt:route_entries[route_cursor].best_tuning;
            garage_state.best = route_entries.empty() ? std::nullopt : route_entries[route_cursor].best_parts;
        };

        ClientLifecycle lifecycle(profile_file);
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        lifecycle.watch_background();
#endif
        fs::path exchange;
        if(verify_ride_ui) {
            exchange=fs::path(save_dir)/"exchange";
            fs::create_directories(exchange);
            if(task==Check::Scenery) fs::copy_file("assets/external/dam-roadblock.glb",exchange/"FORZERO-model.glb");
            if(task==Check::Storage) {
                write_test_wav_pcm16((exchange/"FORZERO-sound.wav").string(),615.,.1);
                fs::copy_file("assets/music/coastline.mp3",exchange/"FORZERO-music.mp3");
            }
        }
        const bool map_dialog=task==Check::Library && verification.source().empty();
        if(map_dialog) exchange.clear();
        DocumentTransfer files(window,fs::path(save_dir)/".transfer",exchange);
        Storage storage(profiles,files);
        MapShelf shelf(library,files);
        WorkShelf works;
        bool refresh_works=false;
        if(library_error) show_toast(local_enabled?"上次地图加载失败，可在本机地图重试":
            "地图库读取失败，已保留原件，请从备份恢复",8);
        auto refresh_maps=[&] {
            library.publish(catalog,installed_map(world->campus(),world->map_revision()),staging);
            map_cursor=std::clamp(map_cursor,0,int(catalog.size())-1);
            nav.invalidate();
        };
        constexpr auto protected_notice="骑行档案只读，原件已保留。可在设置中新建或恢复";
        if(protected_profile) show_toast(protected_notice,8);
        auto persist_profile = [&](bool save=true) {
            if (!interactive_profile || journey.prior) return false;
            if (protected_profile) {
                if(save) show_toast(protected_notice,6);
                return false;
            }
            if(!visiting) {
                profile.last_map = destination(*world);
                // Autosaves during a map preview (including suspension or a
                // garage visit) must not commit a course the player only saw.
                profile.last_route = events.from_map ? events.from_map->route : prep.selected_id;
                profile.reverse = events.from_map ? events.from_map->reverse : prep.reverse;
                profile.laps = events.from_map ? events.from_map->laps : prep.laps;
            }
            profile.is_rain = ride_sky.sample().wet>=.32f;
            profile.ride_mode = ride_mode;
            if (!personal) {
                profile.vehicle = active_vehicle;
                profile.parts = bike_parts;
                profile.trail_parts = trail_parts;
                profile.budget_class = applied_budget;
                profile.paint_for(active_vehicle) = paint_id;
                (active_vehicle==VehicleId::Bike?profile.tuning:profile.trail_tuning)=driving_tuning;
            }
            profile.ghost_enabled = ghost_enabled;
            profile.touch_joystick = actions.joystick();
            profile.touch_swapped = actions.swapped();
            profile.audio_muted = audio.is_muted();
            profile.audio_volume = audio.volume();
            profile.audio_use_custom = audio.use_custom_wavs();
            profile.audio_mix=audio.settings();
            const auto& saved_rider=before_practice?*before_practice:rider;
            if (!visiting && !journey.phone.active() && !events.bus.active() && time_trial.phase() == TrialPhase::FreeRide &&
                world->safe_to_ride(saved_rider.position.x, saved_rider.position.z, false, true)) {
                profile.map_poses[destination(*world)] = {saved_rider.position, saved_rider.heading};
            }
            if(lifecycle.checkpoint(profile,save)) return true;
            show_toast("无法保存本机配置");
            return false;
        };

        const auto tun_presets = tuning_presets();
        // Garage changes take effect at takeover. The replay must retain
        // the original grip, transmission and brakes until the very last tick.
        auto keep_lead_vehicle=[&] {
            return practice.is_section_drill() && practice.phase()==PracticePhase::LeadInReplay;
        };
        auto apply_parts_if_valid = [&](const BikeParts& next_parts) {
            const auto bud = build_cost(active_vehicle,next_parts,budget_class,driving_tuning);
            if (bud.valid) {
                section_preview.reset();
                drill_tuning.reset();
                if (!journey.prior && !garage_state.keep_saved_draft) profile.draft_for(active_vehicle).reset();
                active_parts_ref() = next_parts;
                applied_budget = budget_class;
                if(!keep_lead_vehicle())
                    rider.bike = build_tuned_vehicle(active_vehicle, active_parts_ref(), driving_tuning, params.cornering.landing_stability_cap);
                if(!keep_lead_vehicle() && active_vehicle==VehicleId::Trail && rider.speed==0) {
                    rider.gear=std::max(0,rider.bike.trail.manual_start-1);
                    rider.shift=0;
                }
            } else {
                show_toast(bud.illegal ? "当前组别不能用这款零件" : "已超出预算 " + std::to_string(bud.over) + " 元");
                return false;
            }
            persist_profile();
            return true;
        };
        auto apply_tuning = [&](const DrivingTuning& next_tun) {
            garage_state.record_installed({"",active_parts_ref(),paint_id,profile.look_for(active_vehicle),driving_tuning});
            const auto mounted=driving_tuning.assembly;
            section_preview.reset();
            drill_tuning.reset();
            driving_tuning = next_tun;
            driving_tuning.assembly=mounted;
            if(mounted) canonicalize_build(active_vehicle,active_parts_ref(),driving_tuning);
            else driving_tuning.rear_tyre=active_vehicle==VehicleId::Bike?profile.tuning.rear_tyre:std::string{};
            if(!keep_lead_vehicle())
                rider.bike = build_tuned_vehicle(active_vehicle, active_parts_ref(), driving_tuning, params.cornering.landing_stability_cap);
            persist_profile();
        };
        auto switch_vehicle = [&](VehicleId next_v) {
            if (personal) { show_toast("请在作品车库里换车"); return; }
            if (time_trial.phase()==TrialPhase::ResultPractice) {
                show_toast("可以调整配装，换车请先结束本局练习");
                return;
            }
            if (next_v == active_vehicle) return;
            if (next_v == VehicleId::Trail && !renderer.has_vehicle_pack(VehicleId::Trail)) {
                show_toast("摩托车模型缺失或版本过旧，请更新车辆资源");
                return;
            }
            if (garage_open && !journey.prior) garage_state.save_draft(profile,active_vehicle,active_parts_ref(),driving_tuning);
            garage_state.rival.reset();
            active_vehicle = next_v;
            audio.select_vehicle(active_vehicle==VehicleId::Trail);
            paint_id=profile.paint_for(active_vehicle);
            driving_tuning=active_vehicle==VehicleId::Bike?profile.tuning:profile.trail_tuning;
            garage_state.selected=0;
            garage_state.clear_history();
            compatible_budget();
            applied_budget = budget_class;
            garage_state.reset();
            if (garage_open && !journey.prior) garage_state.resume_draft(profile,active_vehicle);
            time_trial.enter_free_ride();
            time_trial.set_vehicle(active_vehicle);
            practice.exit_practice();
            before_practice.reset(); before_kit.reset(); before_section_traffic.reset();
            section_preview.reset();
            practice.clear_history();
            const Vec3 pos = rider.position;
            const double hdg = rider.heading;
            auto work=std::move(rider.traffic.work);
            auto objects=std::move(rider.traffic.objects);
            const auto generation=rider.traffic.generation;
            rider = make_vehicle_rider(active_vehicle, build_tuned_vehicle(active_vehicle, active_parts_ref(), driving_tuning,
                params.cornering.landing_stability_cap), *world);
            rider.traffic.work=std::move(work);
            rider.traffic.objects=std::move(objects);
            rider.traffic.generation=generation;
            relocate_rider(rider, pos, hdg, params);
            rider.speed = 0.0;
            garage_slot = 0;
            camera.reset();
            if (routes_open || garage_open) refresh_route_list();
            persist_profile();
            show_toast(std::string("切换车辆  ") + vehicle_display_name(active_vehicle));
        };

        // The workshop owns its parts. Use the normal tuned rider and physics
        // without depositing either vehicle's temporary kit in the profile.
        auto equip_story=[&] {
            const auto kit=journey.story.equipment();
            if (!kit && !personal) return;
            if (kit) {
                if (personal && active_vehicle==kit->vehicle && active_parts_ref()==kit->parts) return;
                if (kit->vehicle==VehicleId::Trail && !renderer.has_vehicle_pack(VehicleId::Trail)) {
                    show_toast("摩托车模型不可用，请更新车辆资源");
                    return;
                }
                if (!personal) {
                    persist_profile();
                    personal.emplace(active_vehicle,bike_parts,trail_parts,driving_tuning,budget_class,applied_budget,paint_id);
                }
                active_vehicle=kit->vehicle;
                active_parts_ref()=kit->parts;
                driving_tuning={};
                budget_class=BudgetClass::Open;
                compatible_budget();
                applied_budget=budget_class;
                paint_id=profile.paint_for(active_vehicle);
            } else {
                active_vehicle=personal->vehicle;
                bike_parts=personal->bike;
                trail_parts=personal->trail;
                driving_tuning=personal->tuning;
                budget_class=personal->budget;
                applied_budget=personal->applied;
                paint_id=personal->paint;
                personal.reset();
            }
            audio.select_vehicle(active_vehicle==VehicleId::Trail);
            time_trial.set_vehicle(active_vehicle);
            time_trial.set_tuning(driving_tuning);
            auto replacement=make_vehicle_rider(active_vehicle,build_tuned_vehicle(active_vehicle,
                active_parts_ref(),driving_tuning,params.cornering.landing_stability_cap),*world);
            relocate_rider(replacement,rider.position,rider.heading,params);
            replacement.traffic=std::move(rider.traffic);
            rider=std::move(replacement);
            practice.clear_history();
            camera.reset();
        };
        SceneCheck scene_check;
        SceneStudio studio;
        const ExternalInstance studio_origin{};
        auto bind_studio=[&] {
            if(visiting || !interactive_profile || !external_model_path.empty()) return;
            auto notice=studio.bind(save_dir,*world,renderer);
            studio.use_clipboard=!verify_ride_ui;
            if(!notice.empty()) show_toast(notice);
        };
        bind_studio();
        std::optional<ExternalModel> ext_model;
        ExternalInstance ext_inst{};
        ext_inst.visible = false;

        auto place_external_model = [&](const std::string& glb_path, double x, double z, double yaw, double scale) {
            ext_model = load_glb_model(glb_path, scale);
            renderer.set_external_model(*ext_model);
            const double y = world->ride_elevation(x, z);
            ext_inst.position = {x, y, z};
            ext_inst.yaw = yaw;
            ext_inst.visible = true;
            world->clear_dynamic_obstacles();
            world->add_obstacle_footprint(x, z, ext_model->width(), ext_model->depth(), -yaw, y + ext_model->height());
        };

        if (!external_model_path.empty()) {
            const double hdg = rider.heading;
            const double ex = ext_place.custom_pos ? ext_place.x : (rider.position.x + std::cos(hdg) * 11.5);
            const double ez = ext_place.custom_pos ? ext_place.z : (rider.position.z + std::sin(hdg) * 11.5);
            const double eyaw = ext_place.custom_pos ? ext_place.yaw : (kPi * 0.5 - hdg);
            place_external_model(external_model_path, ex, ez, eyaw, ext_place.scale);
        }

        auto request_map_switch = [&](const std::string& dst_id) {
            if (destination(*world) == dst_id) return;
            if (map_loader.state() == AsyncLoadState::Loading && map_loader.target_id() == dst_id) return;
            const MapDescriptor* desc = find_map_desc(catalog, dst_id);
            if(auto next=journey.friends.pending_map(); next && next->temporary && next->desc.id==dst_id) {
                // Make the course available to the preparation worker only. No travel row.
                staging=next;
                refresh_maps();
                desc=&staging->desc;
            }
            if (!desc || !desc->available()) {
                std::cerr << "[MAP] Missing package files for " << dst_id << "\n";
                show_toast("地图文件不完整，已留在当前地图");
                return;
            }
            // Travel and the HUD read the real loader state. A timed text
            // message would outlive a fast load and obscure the arrival.
            toast_text.clear();
            auto next=std::make_unique<RideMapSwitch>(renderer,traffic_pack,perf_maps);
            next->previous=prep.workshops;
            map_loader.start(*desc,params.flyover_clearance,std::move(next));
        };

        int sim_ticks = 0;
        if (task==Check::Light) {
            if (work_play) {
                sim_ticks=work_start(traffic,*world,rider,params,"barrier-rewind",
                                     verification.source()=="ballast-play"?WorkType::Ballast:WorkType::Panel);
                rider.speed=0;
            } else light_check.setup(traffic,*world,rider,params,sim_ticks,verification.source());
            camera.reset();
        }
        if (task==Check::TrafficStop) {
            stopped.setup(traffic,*world,rider,params,sim_ticks);
            camera.reset();
        }
        bool traffic_racing=false, reset_traffic=false, shared_traffic=false;
        double parked_time=0;
        Rider parked;
        const auto free_traffic_time=[&](int tick) {
            return practice.traffic_time(tick*params.clock.physics_step+free_traffic_offset);
        };
        const auto race_traffic_time=[&] {
            if (time_trial.phase()==TrialPhase::ResultPractice) return practice.traffic_time(0);
            // A time penalty changes the result, never fast-forwards nearby vehicles.
            if (traffic.dynamic() && time_trial.phase()!=TrialPhase::Countdown)
                return traffic_ticks*params.clock.physics_step;
            return time_trial.phase()==TrialPhase::Countdown ? -time_trial.countdown_ticks()*params.clock.physics_step
                                                           : time_trial.elapsed_ms()*.001;
        };
        double accumulator = 0.0;
        RidePose ride_pose;
        RideReport ride_report;
        double fps_timer = 0.0;
        int fps_frames = 0;
        double current_fps = 0.0;
        const auto gpu_label=renderer.device_name()+"  "+renderer.driver_name();
        int resident_mib=0,main_draws=0,main_triangles=0;
        int valid_frames = 0;
        int skipped_frames = 0;

        // Keep full-run mean and max. Bound the exit-only percentile window
        // so long rides do not retain one more double per presented frame.
        constexpr std::size_t wall_window = 32768;
        std::vector<double> wall_intervals_ms;
        std::uint64_t wall_count = 0;
        double wall_total = 0, wall_max = 0;
        FrameGpuStats gpu_sum{};
        int gpu_samples = 0;
        std::uint64_t shadow_draws_sum = 0, main_draws_sum = 0;
        std::uint64_t shadow_tris_sum = 0, main_tris_sum = 0;

        std::vector<bool> custom_captured(capture_ticks.size(), false);
        bool captured_start = false;
        bool captured_apex = false;
        bool captured_end = false;

        const auto app_start = std::chrono::steady_clock::now();
        auto prev_time = app_start;
        auto prev_valid_frame_time = app_start;
        auto measure_start_time = app_start;
        bool measure_started = false;

        const bool paced=endurance.enabled() || (interactive_profile && !verify_ride_ui);
        // Offscreen frames have no vsync. Bound real-time checks without
        // enabling adaptive graphics or throttling fixed-tick measurements.
        const bool pace_checks=headless && !paced && !fixed_test && !perf.trace &&
                               scripted_inputs.empty() && present_mode_str=="vsync";
        FramePacer pacer;
        auto update_display=[&] {
            pacer.refresh(window,(pace_checks || endurance.enabled()) && !profile.graphics.fps?60:profile.graphics.fps);
        };
        update_display();
        auto next_checkpoint=app_start;
        while (running) {
            if(paced || pace_checks) pacer.wait();
            const auto now = std::chrono::steady_clock::now();
            if (lifecycle.mobile() && now>=next_checkpoint && interactive_profile) {
                persist_profile(false);
                next_checkpoint=now+std::chrono::seconds(1);
            }
            if(journal.due()) save_journal();
            if (lifecycle.pause() && interactive_profile) {
                music.save();
                actions.release_all();
                nav.invalidate();
                if(!journey.online_race) paused=true;
                if(journey.phone.active()) journey.save();
                flush_activity();
                save_journal();
                prev_time=now;
            }
            if(lifecycle.trim()) {
                renderer.trim_transfer_jobs();
                if(!trim.open && practice.phase()==PracticePhase::Off) practice.clear_history();
            }
            if(lifecycle.failed()) show_toast("后台保存失败，请检查设备存储");
            const Uint64 frame_ns = SDL_GetTicksNS();
            const double frame_interval=std::chrono::duration<double>(now-prev_time).count();
            ride_report.tick(frame_interval);
            const double frame_dt=fixed_test ? 1./60 : std::min(.05,frame_interval);
            prev_time = now;
            const double elapsed_ms = std::chrono::duration<double, std::milli>(now - app_start).count();
            if (toast_timer > 0.0) {
                toast_timer -= frame_dt;
                if (toast_timer <= 0.0) toast_text.clear();
            }

            const AsyncLoadState lstate = map_loader.advance();
            if (lstate == AsyncLoadState::Ready) {
                auto bundle = map_loader.take_ready();
                if (bundle) {
                    if(perf_maps) perf.ready(*bundle);
                    bool committed = false;
                    try {
                        if (!bundle->world) throw std::runtime_error("Missing loaded world");
                        if (!bundle->preparation) throw std::runtime_error("Missing prepared map");
                        auto& next = dynamic_cast<RideMapSwitch&>(*bundle->preparation);
                        if (!journey.friends.accept_map(*bundle->world)) throw std::runtime_error("Room map revision mismatch");
                        next.install(*bundle);
                        committed = true;
                        if (!visiting && !before_practice && !journey.phone.active() && !events.bus.active() &&
                            time_trial.phase() == TrialPhase::FreeRide &&
                            world->safe_to_ride(rider.position.x, rider.position.z, false, true)) {
                            profile.map_poses[destination(*world)] = {rider.position, rider.heading};
                        }
                        map_loader.retire_sources(*bundle);
                        const double upload_ms = next.upload_ms;
                        if (perf_maps) {
                            perf.gpu = next.stats;
                            perf.assets_ms = next.assets_ms;
                        }
                        const bool suspended_phone = journey.phone.active();
                        if (suspended_phone) {
                            journey.phone.suspend();
                            if (journey.original_weather) is_rain = *journey.original_weather;
                            journey.original_weather.reset();
                        }
                        journey.show(Journey::Closed);
                        journey.returning = false;
                        if (prep.editing && prep.editor) prep.editor->cancel_pointer();
                        if (garage_state.naming) {
                            garage_state.naming = false;
                            garage_state.name.clear();
                        }
                        if(staging && !visiting) {
                            return_map=destination(*world);
                            if(!find_map_desc(catalog,return_map)) return_map=catalog.front().id;
                        }
                        if(events.discoveries_pending) save_activity();
                        visiting=std::exchange(staging,{});
                        if(!visiting) return_map.clear();
                        world = std::move(bundle->world);
                        map_music=bundle->desc.music;
                        audio.set_map_ambient(bundle->desc.ambient,"assets/music",capture_sound);
                        dressing={};
                        if (perf_maps) perf.swapped(upload_ms);
                        next.prep.take_drafts(prep);
                        prep = std::move(next.prep);
                        journal_map();
                        traffic = std::move(next.traffic);
                        events.leave();
                        events.bus = std::move(next.bus);
                        events.site = 0;
                        events.city = {};
                        if(travel_pending) {
                            maps_open=maps_from_city=travel_pending=false;
                            nav.close();
                            actions.release_all();
                        }
                        if(local_enabled) refresh_maps();
                        events.navigation.stop();
                        traffic_racing = false;
                        reset_traffic = false;
                        route_cursor = 0;
                        route_entries.clear();
                        tire_effects.reset();
                        ext_inst.visible = false;
                        time_trial.enter_free_ride();
                        practice.exit_practice();
                        trim.open = false; before_practice.reset(); before_kit.reset(); before_section_traffic.reset();
                        section_preview.reset();
                        practice.clear_history();
                        spawn_rider_on_map(rider, camera, params, *world, "", active_parts_ref(), driving_tuning, active_vehicle);
                        if (interactive_profile && !visiting) {
                            if (auto it = profile.map_poses.find(destination(*world)); it != profile.map_poses.end()) {
                                const SavedPose& sp = it->second;
                                if (world->safe_to_ride(sp.position.x, sp.position.z, false, true)) {
                                    const double sy = world->ride_elevation(sp.position.x, sp.position.z) + kRoadY;
                                    relocate_rider(rider, {sp.position.x, sy, sp.position.z}, sp.heading, params);
                                    rider.speed = 0.0;
                                    camera.reset();
                                }
                            }
                        }
                        seed_traffic(false, sim_ticks * params.clock.physics_step);
                        nav.invalidate();

                        try {
                            if (suspended_phone) journey.save();
                            if (interactive_profile) pb.bind(visiting?"":save_dir, *world);
                            bind_studio();
                            if (interactive_profile) {
                                const double save_start = perf_maps ? perf.elapsed() : 0.;
                                persist_profile();
                                if (perf_maps) perf.profile_ms = perf.elapsed() - save_start;
                            }
                            if (routes_open || garage_open) refresh_route_list();
                        } catch (const std::exception& e) {
                            if (perf_maps) throw;
                            std::cerr << "[MAP] Post-switch setup warning on " << world->campus() << ": " << e.what() << "\n";
                        }
                        // Landmark and label views of the old ride have now gone
                        // out of scope. A story import can still borrow them.
                        if(local_enabled && !files.busy()) library.release_inactive(destination(*world));
                        const ProcessMemoryStats mem = query_process_memory();
                        std::cout << "[MAP] Switched to " << world->campus()
                                  << " | read=" << std::fixed << std::setprecision(1) << bundle->read_ms << "ms"
                                  << " decode=" << bundle->decode_ms << "ms"
                                  << " upload=" << upload_ms << "ms"
                                  << " ws=" << mem.working_set_mb << "MiB"
                                  << " gpuStatic=" << (static_cast<double>(renderer.gpu_static_mesh_bytes()) / 1048576.0) << "MiB\n";
                        ride_notice("已到达" + (world->preview()?world->preview_name():short_map_label(world->campus())));
                    } catch (const std::exception& e) {
                        if (perf_maps) throw;
                        std::cerr << "[MAP] " << (committed ? "Commit failed after GPU swap on " : "GPU swap failed, keeping ")
                                  << world->campus() << ": " << e.what() << "\n";
                        show_toast("切换地图失败");
                    }
                }
            } else if (lstate == AsyncLoadState::Failed) {
                travel_pending=false;
                if(perf_maps) throw std::runtime_error(map_loader.error());
                const std::string err = map_loader.error();
                const std::string tid = map_loader.target_id();
                map_loader.cancel();
                std::cerr << "[MAP] Load failed for " << tid << ", keeping " << world->campus() << ": " << err << "\n";
                show_toast("地图加载失败");
            }

            int win_w = init_w, win_h = init_h;
            SDL_GetWindowSize(window, &win_w, &win_h);
            const RideViewport viewport(window,win_w,win_h,verify_ride_ui && simulate_cutout);
            if(verify_ride_ui) RideUiCheck::viewport=viewport;
            win_w=viewport.width();
            win_h=viewport.height();

            // Shared UI helpers used by both keyboard and SDL_Gamepad
            auto close_garage = [&]() {
                if (!garage_open) return;
                sound_prompt=SoundPrompt::None;
                if(sound_return_tab>=0) {
                    garage_tab=std::exchange(sound_return_tab,-1);
                    garage_open=false;
                    toast_text.clear();
                    return;
                }
                if (applied_budget != budget_class) {
                    budget_class = applied_budget;
                    show_toast("当前配装不符合新预算，已保留原组别");
                } else toast_text.clear();
                if (!journey.prior && garage_state.save_draft(profile,active_vehicle,active_parts_ref(),driving_tuning)) persist_profile();
                garage_state.reset();
                garage_state.rival.reset();
                garage_open = false;
                routes_open = prep.from_routes;
                prep.from_routes = false;
                if (routes_open) refresh_route_list();
            };
            auto ui_toggle_garage = [&]() {
                if (garage_open) { close_garage(); return; }
                toast_text.clear();
                if (routes_open && !route_entries.empty()) prep.select(route_entries[route_cursor].route);
                prep.from_routes = routes_open;
                if (routes_open || time_trial.phase() == TrialPhase::Finished) garage_tab = 0;
                garage_open = true;
                if (!journey.prior) garage_state.resume_draft(profile,active_vehicle);
                if(award_scan.valid()) garage_state.awards=award_scan.get();
                garage_state.awards.refresh(save_dir);
                if(auto opponent=journey.friends.rival()) {
                    garage_state.rival=opponent->parts;
                    garage_state.rival_tuning=opponent->tuning;
                }
                routes_open = maps_open = false;
                refresh_route_list();
                actions.release_all();
            };
            auto read_clipboard=[] {
                char* text=SDL_GetClipboardText();
                std::string result=text ? text : "";
                SDL_free(text);
                return result;
            };
            auto garage_command = [&](int code) {
                if(code==GarageState::copy_setup || code==GarageState::paste_setup) {
                    if(!garage_state.in_library || garage_state.naming) return;
                    if(code==GarageState::copy_setup) {
                        const auto data=share_loadout(active_vehicle,garage_state.selection(active_vehicle));
                        if(verify_ride_ui) test_loadout_clipboard=data;
                        show_toast(verify_ride_ui || SDL_SetClipboardText(data.c_str())?"配装已复制，可发给好友":"无法复制配装");
                    } else {
                        const auto result=garage_state.collect(verify_ride_ui?test_loadout_clipboard:read_clipboard(),
                                                               active_vehicle,profile);
                        if(!result.toast.empty()) show_toast(result.toast);
                        if(result.save) persist_profile();
                        nav.invalidate();
                    }
                    return;
                }
                const auto result = garage_state.command(code, active_vehicle, garage_slot, active_parts_ref(),
                                                         budget_class, paint_id, profile,
                                                         journey.friends.active()?journey.friends.cap():-1);
                if (!result.toast.empty()) show_toast(result.toast);
                if (result.install) {
                    const auto previous=driving_tuning;
                    if (result.tuning) driving_tuning=*result.tuning;
                    if (!apply_parts_if_valid(*result.install)) driving_tuning=previous;
                }
                else {
                    const bool changed=!journey.prior && garage_state.save_draft(profile,active_vehicle,active_parts_ref(),driving_tuning);
                    if (changed || result.save) persist_profile();
                }
                nav.invalidate();
            };
            auto cancel_map_preview=[&] {
                if(!events.from_map) return;
                auto& old=*events.from_map;
                prep.selected_id=std::move(old.route);
                prep.reverse=old.reverse;
                prep.laps=old.laps;
                route_cursor=old.cursor;
                events.tab=old.tab;
                events.site=old.site;
                events.from_map.reset();
                refresh_route_list();
                events.map_open=true;
            };
            auto ui_toggle_routes = [&](bool personal=false) {
                toast_text.clear();
                if (garage_open) {
                    prep.from_routes = false;
                    close_garage();
                }
                routes_open = !routes_open;
                if(!routes_open && events.from_map && events.from_map->kind==RideLinks::Trial)
                    cancel_map_preview();
                personal_routes=personal && routes_open;
                if (routes_open) {
                    garage_open = false;
                    maps_open = false;
                    actions.release_all();
                    refresh_route_list(nav.root && !nav.settings);
                }
            };
            auto ui_toggle_maps = [&]() {
                close_garage();
                maps_open = !maps_open;
                if (maps_open) {
                    toast_text.clear();
                    travel_items.clear();
                    garage_open = false;
                    routes_open = false;
                    actions.release_all();
                    for (std::size_t i = 0; i < catalog.size(); ++i) {
                        const auto& map=catalog[i];
                        const bool active=map.id==destination(*world);
                        if(active) map_cursor=int(i);
                        auto& item=travel_items.emplace_back();
                        item.id=map.id;
                        item.key_num=int(i+1);
                        item.active=active;
                        item.label=map.preview?map.title:short_map_label(map.id);
                        item.installed=active || map.available();
                        auto key=exploration_identity(map);
                        if(auto it=journal.maps.find(key);it!=journal.maps.end() && it->second.total) {
                            const auto& m=it->second;
                            item.progress="已发现 "+std::to_string(m.found)+" 段，共 "+std::to_string(m.total)+
                                " 段    "+exploration_percent(m.found,m.total);
                        }
                        if(map.preview) {
                            const auto at=map.id.find('@');
                            if(at==std::string::npos) continue;
                            auto local=indexed_map(map.id.substr(0,at),map.id.substr(at+1));
                            auto preview=local?local_preview(local):nullptr;
                            if(!preview) continue;
                            const auto& line=preview->preview;
                            for(size_t j=0;j<line.size();j+=1+line.size()/360) item.course.push_back(line[j]);
                            if(!line.empty()) item.course.push_back(line.back());
                        }
                    }
                }
            };
            auto start_pack = [&](const CustomRoute& route) {
                const auto pb=route_store.load_best(route,budget_class,trial_environment_key(),active_vehicle,time_trial.traffic_density());
                RivalRace group;
                if (!group.start(route,*world,active_vehicle,profile.team_size,profile.team_difficulty,
                                 pb ? pb->time_ms : 0,is_rain)) {
                    show_toast("这条路线没有可用的车队赛配速");
                    return false;
                }
                events.pack=std::move(group);
                events.pack_difficulty=profile.team_difficulty;
                return true;
            };
            auto ui_start_selected_route = [&](bool team=false) {
                if (route_entries.empty()) return;
                const auto bud = active_cost(budget_class);
                if (!bud.valid) { show_toast(bud.illegal ? "请更换违规零件后再发车" : "已超出预算 " + std::to_string(bud.over) + " 元"); return; }
                const auto sel = route_entries[static_cast<std::size_t>(route_cursor)].route;
                time_trial.set_vehicle(active_vehicle);
                if (team && !start_pack(sel)) return;
                events.from_map.reset();
                prep.select(sel);
                persist_profile();
                if (!team) events.pack.clear();
                time_trial.set_tuning(driving_tuning);
                time_trial.start_route(sel, budget_class, trial_environment_key(), active_parts_ref(), 360,team);
                reset_traffic=true;
                place_rider_at_route_start(rider, camera, params, *world, sel, active_parts_ref(), driving_tuning, active_vehicle);
                routes_open = false;
                show_toast(time_trial.traffic_density() ? "新一局车流，重试保留本局" : "准备发车");
            };
            auto ui_delete_selected_route = [&]() {
                if (route_entries.empty()) return;
                const auto& sel = route_entries[static_cast<std::size_t>(route_cursor)];
                if (!sel.route.package_distances.empty()) show_toast("请在地图编辑器中修改固定赛线");
                else if (sel.builtin) show_toast("内置路线无法删除");
                else if (route_store.delete_route(world->campus(), sel.route.id)) {
                    show_toast("已删除  " + sel.route.name);
                    prep.selected_id.clear();
                    refresh_route_list();
                } else show_toast("无法删除这条路线");
            };
            auto ui_garage_nav = [&](int dy) {
                if (garage_tab == 0) {
                    if (garage_state.in_library) { garage_command(dy < 0 ? GarageState::prev : GarageState::next); return; }
                    if(garage_state.pending>=0) garage_state.reset();
                    const int nrows = 7;
                    garage_slot = (garage_slot + dy + nrows) % nrows;
                    if (garage_slot>=1 && garage_slot<=5)
                        garage_command(GarageState::part+garage_slot-1);
                }
                else if (garage_tab == 1) tuning_row = (tuning_row + dy + 5) % 5;
                else {
                    constexpr int rows=SoundRows;
                    audio_row=(audio_row+dy+rows)%rows;
                    nav.invalidate();
                }
            };
            auto ui_garage_adjust = [&](int dir) {
                if (garage_tab == 0) {
                    if (garage_state.in_library || (garage_slot >= 1 && garage_slot <= 5)) {
                        garage_command(dir < 0 ? GarageState::prev : GarageState::next);
                    } else if (garage_slot == 0) {
                        switch_vehicle(active_vehicle == VehicleId::Bike ? VehicleId::Trail : VehicleId::Bike);
                    } else if (garage_slot == 6) {
                        garage_state.reset();
                        do { paint_id = cycle_bike_paint(paint_id, dir); } while (!garage_state.awards.allowed(paint_id));
                        show_toast("涂装  " + vehicle_paint(active_vehicle,paint_id).name);
                        persist_profile();
                    }
                } else if (garage_tab == 1) {
                    if (tuning_row == 0) {
                        const int np = static_cast<int>(tun_presets.size());
                        const auto current=detect_tuning_preset_label(driving_tuning);
                        for(int i=0;i<np;++i)
                            if(tun_presets[i].name==current) tuning_preset_idx=i;
                        tuning_preset_idx = (tuning_preset_idx + dir + np) % np;
                        auto preset=tun_presets[static_cast<std::size_t>(tuning_preset_idx)].tuning;
                        preset.drive_ratio=driving_tuning.drive_ratio;
                        preset.front_brake_share=driving_tuning.front_brake_share;
                        apply_tuning(preset);
                        show_toast("调校  " + tun_presets[static_cast<std::size_t>(tuning_preset_idx)].name);
                    } else {
                        DrivingTuning next = driving_tuning;
                        const int idx = tuning_row - 1;
                        next.param(idx) = std::round(clamp(next.param(idx) + dir * 0.25, -1.0, 1.0) * 100.0) / 100.0;
                        apply_tuning(next);
                    }
                } else {
                    if (audio_row == 0) {
                        audio.set_volume(audio.volume() + dir * 0.1f);
                        persist_profile();
                    } else if (audio_row == 1) {
                        audio.set_muted(!audio.is_muted());
                        show_toast(audio.is_muted() ? "已静音" : "声音已开启");
                        persist_profile();
                    } else if (audio_row == 2) {
                        audio.set_use_custom_wavs(!audio.use_custom_wavs());
                        show_toast(audio.use_custom_wavs() ? "优先使用自定义音效" : "已停用自定义音效，文件保留");
                        persist_profile();
                    } else if (audio_row == 3) {
                        audio_preview_slot = (audio_preview_slot + dir + SoundCount) % SoundCount;
                    } else if(audio_row==7) {
                        audio_scope=(audio_scope+dir+scope_count)%scope_count;
                    } else if(audio_row==MapMusic || audio_row==MapAmbient) {
                        auto mix=audio.settings();
                        auto& value=audio_row==MapMusic?mix.map_music:mix.map_ambient;
                        value=!value;
                        audio.apply_settings(mix);
                        persist_profile();
                    } else if(audio_row>=8 && audio_row<PackAll) {
                        auto mix=audio.settings();
                        auto& entry=mix.slots[audio_scope][audio_preview_slot];
                        if(audio_row==8) entry.mode=SlotMode((int(entry.mode)+dir+3)%3);
                        else if(audio_row==9) {
                            const int v=entry.volume;
                            entry.volume=v<0 ? (dir<0?90:100) : v==100 && dir>0 ? -1 : std::clamp(v+10*dir,0,100);
                        } else if(audio_row==10) {
                            const int count=int(audio_presets.size()), index=mix.preset();
                            mix.gains=audio_presets[index<0 ? (dir<0?count-1:0) : (index+dir+count)%count].gains;
                        } else {
                            auto& gain=mix.gains[audio_row-11];
                            gain=std::clamp(gain+5*dir,0,100);
                        }
                        audio.apply_settings(mix);
                        persist_profile();
                    }
                }
            };
            auto ask_sound = [&](SoundPrompt prompt) {
                sound_prompt=prompt;
                sound_confirm=false;
                toast_text.clear();
                nav.invalidate();
            };
            auto import_sound = [&](bool replace) {
                const int slot=audio_preview_slot,scope=audio_scope;
                const auto folder=AudioEngine::scope_path(player_audio,scope);
                files.open(DocumentTransfer::Type::Sound,
                    [folder,slot,replace](const auto& path){AudioEngine::install_wav(slot,path,folder,replace);},
                    [&,slot,scope](const auto&) {
                        audio.reload_custom_wavs();
                        audio.set_use_custom_wavs(true);
                        auto settings=audio.settings();
                        settings.slots[scope][slot].mode=SlotMode::Auto;
                        audio.apply_settings(settings);
                        audio.preview_sound(slot,scope);
                        persist_profile();
                    },std::string("已更新")+AudioEngine::preview_slot_label(slot)+"音效，优先使用自定义音效");
            };
            auto import_pack = [&](bool single) {
                const int slot=single?audio_preview_slot:-1, scope=audio_scope;
                const auto folder=AudioEngine::scope_path(player_audio,scope);
                auto applied=std::make_shared<AudioEngine::PackSlots>();
                files.open(DocumentTransfer::Type::SoundPack,
                    [folder,slot,applied](const auto& path){*applied=AudioEngine::install_pack(path,folder,slot);},
                    [&,scope,applied](const auto&) {
                        audio.reload_custom_wavs();
                        audio.set_use_custom_wavs(true);
                        auto settings=audio.settings();
                        for(int i=0;i<SoundCount;++i)
                            if((*applied)[i]) settings.slots[scope][i].mode=SlotMode::Auto;
                        audio.apply_settings(settings);
                        persist_profile();
                    },std::string("音效包已应用到")+scope_names[scope]+(single?"  "+std::string(sound_slots[slot].name):""));
            };
            auto ui_garage_action = [&]() {
                if (garage_tab == 0 && (garage_state.in_library || garage_state.preview_slot >= 0 || garage_state.assembly ||
                                        garage_state.pending >= 0 || garage_state.draft)) garage_command(GarageState::confirm);
                if (garage_tab != 2) return;
                if(audio_row==PackAll || audio_row==PackOne || audio_row==PackExport) {
                    const auto folder=AudioEngine::scope_path(player_audio,audio_scope);
                    if(folder.empty()) show_toast("当前档案无法使用音效包");
                    else if(audio_row==PackExport) {
                        files.save(DocumentTransfer::Type::SoundPack,
                            [folder](const auto& path){AudioEngine::export_pack(folder,path);},"已导出个人音效包");
                    } else ask_sound(audio_row==PackAll?SoundPrompt::Pack:SoundPrompt::PackSlot);
                } else if (audio_row==1 || audio_row==2 || audio_row==7 || audio_row==8 || audio_row==10 ||
                           audio_row==MapMusic || audio_row==MapAmbient) ui_garage_adjust(1);
                else if (audio_row == 3) {
                    if(!audio.active()) show_toast("音频输出不可用，可以管理文件");
                    else if(audio.is_muted() || !audio.volume()) show_toast("请先关闭静音并调高音量");
                    else {
                        if(audio.preview_sound(audio_preview_slot,audio_scope))
                            show_toast(std::string("正在试听") + AudioEngine::preview_slot_label(audio_preview_slot) + "音效");
                        else show_toast("当前音效或所属分类已静音");
                    }
                } else if (audio_row == 4) {
                    audio.reload_custom_wavs();
                    const int n=audio.custom_wav_count(audio_scope);
                    show_toast("已载入音效  " + std::to_string(n));
                } else if(audio_row==5 || audio_row==6) {
                    const auto source=audio.sources(audio_scope)[audio_preview_slot];
                    const bool stored=source==SoundSource::Player || source==SoundSource::Unreadable;
                    if(player_audio.empty()) show_toast("当前档案无法写入音效");
                    else if(stored) ask_sound(audio_row==5?SoundPrompt::Replace:SoundPrompt::Remove);
                    else if(audio_row==5) import_sound(false);
                    else show_toast("此项没有可移除的个人副本");
                }
            };
            auto ui_garage_reset_defaults = [&]() {
                if (garage_tab == 1) {
                    tuning_preset_idx = 0;
                    apply_tuning(DrivingTuning{});
                    show_toast("调校已重置");
                } else if (garage_tab == 2) {
                    ask_sound(SoundPrompt::Reset);
                }
            };
            auto ui_enter_race_or_finish_ws = [&]() {
                const auto bud = active_cost(budget_class);
                if (!bud.valid) { show_toast(bud.illegal ? "请更换违规零件后再发车" : "已超出预算 " + std::to_string(bud.over) + " 元"); return; }
                time_trial.set_vehicle(active_vehicle);
                if (time_trial.phase() == TrialPhase::Workshop) {
                    if (time_trial.workshop_gates().size()<2) {
                        show_toast("至少放置两道检查门");
                        return;
                    }
                    time_trial.set_tuning(driving_tuning);
                    if (time_trial.finish_workshop_and_race(*world, budget_class, trial_environment_key(), active_parts_ref(), 360)) {
                        prep.select(time_trial.active_route());
                        place_rider_at_route_start(rider, camera, params, *world, time_trial.active_route(), active_parts_ref(), driving_tuning, active_vehicle);
                        show_toast("自定路线挑战");
                    } else {
                        show_toast("无法写入路线，检查门已保留");
                    }
                } else {
                    auto starter = make_starter_route(*world);
                    if (starter.gates.empty()) {
                        if (prep.courses.empty()) {
                            show_toast("这张地图没有起步路线，可在工坊自定路线");
                            return;
                        }
                        starter = prep.courses.front().route;
                    }
                    prep.guide_starter(starter);
                    prep.select(starter);
                    time_trial.set_tuning(driving_tuning);
                    time_trial.start_route(starter, budget_class, trial_environment_key(), active_parts_ref(), 360);
                    place_rider_at_route_start(rider, camera, params, *world, starter, active_parts_ref(), driving_tuning, active_vehicle);
                    show_toast(time_trial.traffic_density() ? "新一局车流，重试保留本局" : "准备发车");
                }
            };
            auto local_timed_ride=[&] {
                return !time_trial.team() && !time_trial.isolated() && !visiting && !journey.prior &&
                    !journey.friends.active() && !journey.online_race && !journey.story.running() &&
                    !journey.budget.active() && !events.busy();
            };
            auto can_practice_result=[&] {
                return time_trial.can_practice_result() && local_timed_ride() &&
                       time_trial.last_record()->vehicle==active_vehicle && trim.has_result_section(practice);
            };
            // Reuse recorded traffic motion, but never feed a practice contact
            // back into the result replay or the next attempt at this section.
            auto reset_section_traffic=[&] {
                if (time_trial.phase()==TrialPhase::ResultPractice && before_section_traffic) {
                    traffic=*before_section_traffic;
                    traffic.fork_contacts();
                }
            };
            auto ui_retry_or_respawn = [&]() {
                if (practice.phase() != PracticePhase::Off && practice.is_section_drill()) {
                    reset_section_traffic();
                    const WeatherParams& wp = ride_sky.sample().road(params);
                    if (practice.restart_section(rider, *world, wp, ride_mode, params)) {
                        camera.reset();
                        show_toast("重新练习");
                    }
                } else if (time_trial.phase() == TrialPhase::Countdown ||
                    time_trial.phase() == TrialPhase::Racing ||
                    time_trial.phase() == TrialPhase::Finished) {
                    const auto bud = active_cost(budget_class);
                    if (!bud.valid) show_toast(bud.illegal ? "请更换违规零件后再发车" : "已超出预算 " + std::to_string(bud.over) + " 元");
                    else {
                        time_trial.set_vehicle(active_vehicle);
                        if (time_trial.team() && !start_pack(time_trial.active_route())) return;
                        reset_traffic=true;
                        time_trial.set_tuning(driving_tuning);
                        time_trial.retry(budget_class, time_trial.active_weather(), active_parts_ref(), 360);
                        place_rider_at_route_start(rider, camera, params, *world, time_trial.active_route(), active_parts_ref(), driving_tuning, active_vehicle);
                        show_toast(traffic.dynamic() ? "重新开始，保留本局车流" : "重新开始");
                    }
                } else {
                    if(time_trial.return_to_road(rider,*world,params)) {
                        prep.exploration.reset();
                        camera.reset(); tire_effects.reset(); ride_pose.reset();
                        audio.play(SoundSlot::Rejoin);
                        show_toast("已回到附近路面");
                    } else show_toast("没有找到附近的安全路面");
                }
            };
            auto ui_quick_rewind = [&]() {
                prep.exploration.reset();
                const WeatherParams& wp = ride_sky.sample().road(params);
                time_trial.enter_free_ride();
                if (practice.start_quick_rewind(3.0, 0.8, rider, *world, wp, ride_mode, params)) {
                    section_preview.reset();
                    actions.release_all();
                    camera.reset();
                    show_toast("倒回 3 秒");
                } else {
                    show_toast("骑行至少 1 秒后可倒回");
                }
            };
            using A = UiAction;
            auto riding_tuning=[&]() -> const DrivingTuning& {
                return time_trial.phase()==TrialPhase::ResultPractice && drill_tuning && !garage_open &&
                       !section_preview && practice.phase()!=PracticePhase::LeadInReplay ? *drill_tuning : driving_tuning;
            };
            auto drawer = [&] { return trim.open || studio.editing() || pb.active() || journey.open() || garage_open || routes_open || maps_open || events.overlay(); };
            auto modal = [&] { return nav.root || drawer() || nav.pending_confirmation!=A::None; };
            auto can_shift = [&] {
                if(modal() || practice.phase()==PracticePhase::LeadInReplay) return false;
                if(active_vehicle==VehicleId::Trail) return rider.bike.trail.manual_start!=0;
                return !section_preview && riding_tuning().assembly.has_value();
            };
            auto free_ride = [&] {
                return !events.busy() && time_trial.phase() == TrialPhase::FreeRide && practice.phase() == PracticePhase::Off;
            };
            auto local_discovery=[&] {
                return !personal && !visiting && !journey.friends.active() && !journey.online_race &&
                       !journey.story.running() && !journey.budget.active();
            };
            auto guide_road=[&](std::size_t next) {
                auto& city=events.city;
                const auto* target=events.road.target(city,prep.exploration);
                if(target && local_discovery() && events.road.update(city,*target,rider.position,next)) return;
                events.navigation.guide_to(rider,*world,events.network(prep),*city.destination);
            };
            auto update_ride_links=[&] {
                if(!events.map_open || !free_ride() || !local_discovery() || journey.prior ||
                   journey.phone.active() || journey.returning) {
                    if(events.links.selection!=-1) events.links={};
                    return;
                }
                events.links.update(*world,events.city,events.survey,prep.exploration,events.progress,prep.courses,rider.position);
            };
            auto chapter_lock=[&](A target)->std::string_view {
                if(target==A::Controls || target==A::Graphics || target==A::Sounds || target==A::Guide) return {};
                if(!free_ride()) return "返回自由骑行后可前往";
                if(target==A::Environment) return {};
                if(journey.prior) return "请先结束当前挑战";
                if(target==A::Garage || target==A::Honors) return {};
                if(journey.friends.active() || visiting) return "请先离开好友房间";
                if(journey.story.running() || journey.phone.active()) return "请先结束当前剧情或日程";
                return {};
            };
            auto remember_ride=[&](const Rider& original) {
                if(before_practice) return;
                before_practice_traffic=sim_ticks*params.clock.physics_step+free_traffic_offset;
                before_practice=original;
                before_section_traffic=traffic;
                traffic.fork_contacts();
                before_kit=GarageLoadout{"",active_parts_ref(),paint_id,profile.look_for(active_vehicle),driving_tuning};
            };
            auto dismiss = [&](bool keep_preview=false) {
                trim.open=false;
                close_garage();
                if(!keep_preview) cancel_map_preview();
                events.panel=events.map_open=false;
                prep.editing = prep.renaming = prep.deleting = false;
                maps_from_city=false;
                maps_open = garage_open = routes_open = false;
                nav.close();
                actions.release_all();
            };
            auto nav_state = [&] {
                HudState state;
                nav.decorate(state);
                shelf.decorate(state,local_enabled);
                state.menu.works=&works.view;
                bindings.decorate(state);
                state.env.weather_locked=sky_locked();
                state.ride.vehicle=active_vehicle;
                state.journey.online_race=journey.online_race;
                state.race.phase = time_trial.phase();
                state.practice.phase = practice.phase();
                state.practice.from_result=can_practice_result() || time_trial.phase()==TrialPhase::ResultPractice;
                state.events.team = time_trial.team();
                state.practice.is_section = practice.is_section_drill();
                if (events.session.active()) state.events.active=&events.session;
                if (events.bus.active()) state.events.bus=&events.bus;
                return state;
            };
            auto set_row = [&](int n) {
                if (garage_tab == 0)
                    garage_slot = n;
                else if (garage_tab == 1)
                    tuning_row = n;
                else
                    audio_row = n;
            };
            auto passenger_pose = [&] {
                if (auto pose=events.bus.take_pose()) {
                    prep.exploration.reset();
                    relocate_rider(rider,pose->position,pose->heading,params);
                    rider.speed=0;
                    if (!events.bus.active()) {
                        practice.clear_history();
                        actions.release_all();
                        camera.reset();
                        audio.play(SoundSlot::Ping);
                        persist_profile();
                    }
                }
            };
            auto start_event = [&] {
                if(events.tab!=2 && route_entries.empty()) {
                    show_toast("当前地图没有可用路线，请先在工坊创建路线");
                    return false;
                }
                if (events.tab==3) {
                    if (!route_entries.at(route_cursor).route.starts_before_gate) {
                        show_toast("请选择带起跑门的固定或工坊路线"); return false;
                    }
                    ui_start_selected_route();
                    if (time_trial.phase()!=TrialPhase::Countdown) return false;
                    time_trial.start_speed_challenge();
                    show_toast("首门后保持至少 "+std::to_string(speed_target(active_vehicle))+" km/h");
                    return true;
                }
                if (events.tab==0) {
                    const auto before=time_trial.phase();
                    ui_start_selected_route(true);
                    return before!=TrialPhase::Countdown && time_trial.phase()==TrialPhase::Countdown;
                }
                try {
                    ActivitySession next;
                    if (prep.available) prep.load_editor(*world,rider.position);
                    const auto* graph=events.network(prep);
                    if (events.tab==1) {
                        const auto& selected=route_entries.at(route_cursor).route;
                        const auto* course=prep.official(selected);
                        const auto bud=active_cost(budget_class);
                        if (!bud.valid) { show_toast("请先调整配装以符合预算"); return false; }
                        const auto pb=route_store.load_best(selected,budget_class,trial_environment_key(),active_vehicle,time_trial.traffic_density());
                        const auto env=trial_environment_key()+":"+std::to_string(time_trial.traffic_density());
                        auto launch=[&](const auto& source) {
                            return next.start_chase(*world,source,active_vehicle,events.strong,
                                std::uint32_t(sim_ticks*params.clock.step_ms)+1u,env,events.progress,graph,
                                pb?&*pb:nullptr,bud.illegal);
                        };
                        if (!(course ? launch(*course) : launch(selected))) {
                            show_toast("这条路线缺少追捕轨迹，请换一条路线");
                            return false;
                        }
                        prep.select(selected);
                        place_rider_at_route_start(rider,camera,params,*world,selected,active_parts_ref(),driving_tuning,active_vehicle);
                        reset_traffic=true;
                        audio.play_countdown(false);
                    } else {
                        const auto sites=roadside_landmarks(world->campus(),world->map_revision());
                        auto id=events.site>0 && events.site<=int(sites.size()) ? sites[events.site-1].id : std::string_view{};
                        std::string seed;
                        if (!route_entries.empty()) {
                            auto& route=route_entries.at(route_cursor).route;
                            const auto* course=prep.official(route);
                            seed=course ? course->base_id : route.id;
                        }
                        if (!next.start_courier(*world,rider,events.progress,graph,id,seed)) {
                            show_toast("当前地图没有可用的送达地点");
                            return false;
                        }
                        audio.play(SoundSlot::Ping);
                    }
                    events.pack.clear();
                    prep.exploration.reset();
                    events.discoveries=0;
                    events.session=std::move(next);
                    events.from_map.reset();
                    time_trial.enter_free_ride();
                    practice.clear_history();
                    persist_profile();
                    return true;
                } catch(const std::exception& e) {
                    std::cerr<<"[ACTIVITY] "<<e.what()<<'\n';
                    show_toast("无法载入活动数据");
                    return false;
                }
            };
            const bool was_online=journey.online_race;
            auto budget_context = [&] {
                const CustomRoute* selected = route_cursor>=0 && route_cursor<int(route_entries.size())
                    ? &route_entries[route_cursor].route : nullptr;
                return BudgetContext{*world,prep.courses,selected,active_vehicle,active_parts_ref(),is_rain,time_trial.traffic_density(),driving_tuning,ride_sky};
            };
            auto current_setup = [&] {
                return Journey::Setup{active_vehicle,active_parts_ref(),budget_class,is_rain,time_trial.traffic_density(),driving_tuning};
            };
            auto journey_screen = [&](Journey::Screen screen) {
                if(journey.screen==Journey::Music && screen!=Journey::Music) while(music.back()) {}
                if (screen==Journey::PlaybackMenu) journey.manual_available=free_ride() && !journey.story.running();
                journey.show(screen);
                if(screen==Journey::Music) music.page(journey.view);
                journey.refresh(budget_context(),rider);
                actions.release_all();
                nav.close();
                toast_text.clear();
            };
            auto store_day = [&] {
                if (!journey.save()) show_toast("无法保存剧情，原有进度已保留");
            };
            auto choose_route = [&](Journey::Screen screen,int focus) {
                route_origin=Journey::ReturnPoint{screen,focus,journey.view.sheet,journey.view.key_focus,journey.view.scroll};
                previous_route=route_cursor;
                journey_screen(Journey::Closed);
                ui_toggle_routes();
                if(screen==Journey::Room) {
                    const auto selected=journey.friends.selected_route();
                    for(int i=0;i<int(route_entries.size());++i)
                        if(route_variant_code(route_entries[i].route)==selected) { route_cursor=i; break; }
                }
                nav.invalidate();
            };
            auto finish_route_choice = [&](bool use) {
                if(!route_origin) return;
                if(use) {
                    const auto* selected=budget_context().selected;
                    if(!selected || selected->route_code.empty() || selected->gates.size()<2) {
                        show_toast("请选择有路线码的赛道"); return;
                    }
                    if(route_origin->screen==Journey::Room) {
                        if(!journey.friends.can_pick_route()) {show_toast("房间暂时不能更换路线");return;}
                        journey.friends.select("route",budget_context());
                        if(journey.friends.selected_route()!=route_variant_code(*selected)) {
                            show_toast("无法同步这条路线，请另选赛道"); return;
                        }
                    }
                    prep.select(*selected);
                    persist_profile();
                } else {
                    route_cursor=previous_route;
                    refresh_route_list();
                }
                routes_open=false;
                journey.restore_view(*route_origin,budget_context(),rider);
                route_origin.reset();
                actions.release_all();
                toast_text.clear();
                nav.invalidate();
            };
            std::function<void(const JourneyIntent&)> apply_journey = [&](const JourneyIntent& intent) {
                if (intent.dismiss_ui) dismiss();
                if (intent.invalidate_nav) nav.invalidate();
                if (intent.set_ride_mode) ride_mode=*intent.set_ride_mode;
                if (intent.set_rain) is_rain=*intent.set_rain;
                if (intent.leave_activity) events.leave();
                if (intent.cancel_map_load) map_loader.cancel();
                if (intent.restore_setup) {
                    const auto& saved=*intent.restore_setup;
                    active_vehicle=saved.vehicle;
                    audio.select_vehicle(active_vehicle==VehicleId::Trail);
                    active_parts_ref()=saved.parts;
                    driving_tuning=saved.tuning;
                    budget_class=saved.budget;
                    is_rain=saved.rain;
                    if (intent.enter_free_ride) time_trial.enter_free_ride();
                    time_trial.set_vehicle(active_vehicle);
                    time_trial.set_traffic_density(saved.density);
                    rider.bike=build_tuned_vehicle(active_vehicle,active_parts_ref(),driving_tuning,params.cornering.landing_stability_cap);
                }
                if (intent.start_challenge) {
                    const auto& c=*intent.start_challenge;
                    driving_tuning=c.tuning;
                    time_trial.set_tuning(driving_tuning);
                    active_parts_ref()=c.parts;
                    budget_class=c.budget;
                    is_rain=c.rain;
                    time_trial.set_vehicle(active_vehicle);
                    time_trial.set_traffic_density(c.traffic);
                    time_trial.start_route(c.route,budget_class,c.record_key,active_parts_ref(),c.countdown,false,true);
                    if (auto round=journey.friends.speed_round()) time_trial.start_speed_challenge(round);
                    place_rider_at_route_start(rider,camera,params,*world,c.route,active_parts_ref(),driving_tuning,active_vehicle);
                }
                if (intent.clear_navigation) { events.city.clear_destination(); events.navigation.stop(); }
                if (intent.load_editor && prep.available) prep.load_editor(*world,rider.position);
                if (intent.relocate) {
                    auto p=intent.relocate->pos;
                    if (intent.relocate->snap_elevation) p.y=world->ride_elevation(p.x,p.z)+kRoadY;
                    prep.exploration.reset();
                    relocate_rider(rider,p,intent.relocate->heading,params);
                    if (intent.relocate->resume_bus && journey.phone.resume_bus(events.bus)) passenger_pose();
                    rider.speed=0;
                }
                if (intent.reset_camera) camera.reset();
                if (intent.clear_practice) practice.clear_history();
                if (intent.reset_traffic) reset_traffic=true;
                if (intent.screen_changed) { actions.release_all(); nav.close(); toast_text.clear(); }
                if (intent.unpause) paused=false;
                if (intent.play_ping) audio.play(SoundSlot::Ping);
                for (bool msg : intent.arcade_cues) audio.play_campus(msg);
                if (intent.open_city_map) {
                    events.city.open(*world,rider.position);
                    if (intent.map_focus) {
                        auto& city=events.city;
                        double best=1e10;
                        for (int i=0;i<int(city.labels.size());++i) {
                            auto& label=city.labels[i];
                            const double d=std::hypot(label.x-intent.map_focus->x,label.z-intent.map_focus->z);
                            if (label.radius>0 && label.kind!=CityLabel::Viewpoint &&
                                (!intent.map_story_pin || label.kind==CityLabel::Landmark) && d<best) { best=d; city.selected=i; }
                        }
                        city.center={float(intent.map_focus->x),float(intent.map_focus->z)};
                        if (intent.map_story_pin && best>.01) { city.selected=-1; city.pin=city.center; }
                        city.zoom=3;
                    }
                    events.map_open=true;
                }
                if (!intent.switch_map.empty()) request_map_switch(intent.switch_map);
                if (intent.board_bus && !events.bus.command(BusRide::Action,rider.position))
                    show_toast(events.bus.stops().empty()?"本地图暂无可乘线路":"请先骑到车站附近");
                if (intent.route_focus>=0) choose_route(journey.screen,intent.route_focus);
                if (intent.toggle_garage) {
                    garage_tab=0;
                    ui_toggle_garage();
                    if (intent.garage_rival) { garage_state.rival=intent.garage_rival->parts; garage_state.rival_tuning=intent.garage_rival->tuning; }
                }
                if (intent.toggle_vehicle) {
                    switch_vehicle(active_vehicle==VehicleId::Bike?VehicleId::Trail:VehicleId::Bike);
                    if (intent.reopen_room) journey_screen(Journey::Room);
                }
                if (intent.install_story) storage.story();
                if (intent.file_op.kind==JourneyIntent::FileOp::OpenSkin)
                    files.open(DocumentTransfer::Type::Skin,{},[&](const auto& path){journey.skins.import_file(path);});
                else if (intent.file_op.kind==JourneyIntent::FileOp::SaveSkin || intent.file_op.kind==JourneyIntent::FileOp::SaveSkinText)
                    files.save(intent.file_op.kind==JourneyIntent::FileOp::SaveSkin?DocumentTransfer::Type::Skin:DocumentTransfer::Type::Text,
                        [src=intent.file_op.source](const auto& path){fs::copy_file(src,path);},"已另存文件");
                else if (intent.file_op.kind==JourneyIntent::FileOp::OpenPlayback ||
                         intent.file_op.kind==JourneyIntent::FileOp::OpenLegacyRide) {
                    const auto type=intent.file_op.kind==JourneyIntent::FileOp::OpenPlayback ?
                        DocumentTransfer::Type::Playback : DocumentTransfer::Type::LegacyRide;
                    files.open(type,{},[&](const auto& path){pb.import_file(path,*world);});
                }
                else if (intent.file_op.kind==JourneyIntent::FileOp::SavePlayback)
                    files.save(DocumentTransfer::Type::Playback,[src=intent.file_op.source](const auto& path){fs::copy_file(src,path);},"已导出回放");
                else if (intent.file_op.kind==JourneyIntent::FileOp::OpenChallenge)
                    files.open(DocumentTransfer::Type::Challenge,{},[&,context=budget_context](const auto& path){
                        journey.budget.select("import",context(),path);
                    });
                else if (intent.file_op.kind==JourneyIntent::FileOp::ShareChallenge && journey.budget.exchange()) {
                    const auto& item=*journey.budget.exchange();
                    if(!files.share_challenge(to_json_string(item.data),item.result)) show_toast("无法打开分享面板，请另存文件");
                }
                else if (intent.file_op.kind==JourneyIntent::FileOp::SaveChallenge && journey.budget.exchange()) {
                    const auto& item=*journey.budget.exchange();
                    files.save(item.result?DocumentTransfer::Type::Result:DocumentTransfer::Type::Challenge,
                        [data=to_json_string(item.data)](const auto& path){
                            std::ofstream out(path,std::ios::binary);
                            out<<data<<'\n';
                            out.close();
                            if(!out) throw std::runtime_error("无法保存挑战文件");
                        },"已另存"+item.title);
                }
                if (intent.render_skin_sheet && journey.skins.preview()) {
                    const auto skin=journey.skins.preview();
                    const bool trail=skin->trail && (!skin->bike || rider.vehicle==VehicleId::Trail);
                    const auto file=journey.skins.sheet_path(trail);
                    std::error_code ec;
                    fs::create_directories(file.parent_path(),ec);
                    bool ok=false;
                    if(!ec && !file.empty()) {
                        const auto* vehicle=skin_vehicle(trail);
                        auto image=render_skin_sheet(*skin,trail,vehicle,
                            vehicle==&style_pack.model ? style_pack.grip : kDefaultBikeGrip);
                        if(auto* sheet=SDL_CreateSurfaceFrom(3*skin_tile,2*skin_tile,SDL_PIXELFORMAT_RGBA32,image.data(),12*skin_tile)) {
                            const auto utf8=file.u8string();
                            ok=SDL_SavePNG(sheet,reinterpret_cast<const char*>(utf8.c_str()));
                            SDL_DestroySurface(sheet);
                        }
                    }
                    journey.skins.sheet_result(ok);
                    if(ok) files.save(DocumentTransfer::Type::Sheet,[file](const auto& path){fs::copy_file(file,path);},"已另存文件");
                    journey.refresh(budget_context(),rider);
                }
                if (!intent.navigate_venue_id.empty()) {
                    auto& city=events.city;
                    city.open(*world,rider.position);
                    bool found=false;
                    for (int i=0;i<int(city.labels.size());++i) {
                        if (city.labels[i].kind!=CityLabel::Venue || city.labels[i].id!=intent.navigate_venue_id) continue;
                        city.selected=i; city.command(CityMap::Navigate); events.navigation.stop();
                        if (city.destination) {
                            if (prep.available) prep.load_editor(*world,rider.position);
                            events.navigation.guide_to(rider,*world,events.network(prep),*city.destination);
                            audio.play(SoundSlot::Ping);
                        }
                        journey_screen(Journey::Closed); found=true; break;
                    }
                    if (!found) show_toast("当前地图找不到这个地点");
                }
                if (!intent.start_story_courier.empty()) {
                    if (!events.session.start_story_courier(*world,rider,journey.story_progress,events.network(prep),intent.start_story_courier))
                        apply_journey(journey.settle_story("failed",0.,budget_context(),rider));
                    else journey_screen(Journey::Closed);
                }
                if (!intent.toast.empty()) show_toast(intent.toast);
            };
            auto& story=journey.story;
            auto suspend_day=[&]{ apply_journey(journey.suspend_day()); };
            auto end_challenge=[&]{ apply_journey(journey.end_challenge()); };
            auto handle_venue_close=[&]{ apply_journey(journey.close_shop(budget_context(),rider)); };
            auto phone_action=[&](const std::string& cmd,std::string_view place={}){ apply_journey(journey.handle_phone(cmd,place,budget_context(),rider,is_rain)); };
            auto show_story=[&]{ apply_journey(journey.open_workshop(budget_context(),rider)); };
            auto story_result=[&](const std::string& status,double ms=0.){ apply_journey(journey.settle_story(status,ms,budget_context(),rider)); };
            auto journey_pick=[&](int index){
                FriendsRoom::Maps maps;
                if (journey.screen==Journey::Room) for (const auto& map:catalog)
                    maps.emplace_back(map.id,map.preview?map.title:short_map_label(map.id));
                apply_journey(journey.pick(index,{
                    budget_context(),rider,current_setup(),applied_budget,kRoadY,time_trial.save_root(),
                    [&]{ return verify_friends?friends_check.clipboard:read_clipboard(); },
                    [&](const std::string& text){ if (verify_friends) { friends_check.clipboard=text; return true; } return SDL_SetClipboardText(text.c_str()); },
                    std::move(maps)
                }));
                if (!journey.prior && !story.running()) equip_story();
            };
            apply_journey(journey.update_frame({
                budget_context(),rider,current_setup(),ride_mode,free_ride(),
                lstate==AsyncLoadState::Loading,lstate==AsyncLoadState::Cancelled,
                !headless && (SDL_GetWindowFlags(window)&(SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN))!=0,
                frame_dt,time_trial,events.ended(),events.session.phase()==ActivityPhase::Delivered,events.session.elapsed_ms(),
                [&]{ refresh_route_list(); return budget_context(); }
            }));
            auto& room=journey.friends;
            if (auto result=room.take_speed_result(); result && collect_speed(events.progress,*result,true))
                save_activity();
            if(staging && !room.loading_map()) {
                staging.reset();
                refresh_maps();
            }
            if(visiting && !room.active() && !journey.online_race && !return_map.empty() &&
               map_loader.state()!=AsyncLoadState::Loading) {
                // The guest can still change maps manually if the previous map was removed.
                request_map_switch(std::exchange(return_map,{}));
            }
            const bool chasing=journey.online_race && room.chasing();
            if (was_online!=journey.online_race) {
                online.until={};
                online.draft={};
                online.leader_seat=-1;
                rider.rival_drift={};
                rider.drafting=false;
                rider.draft_charge=rider.draft_burst=0;
            }
            auto unsaved_work=[&] {
                return prep.dirty_draft() || !prep.parked_drafts.empty() || (studio.editing() && studio.dirty()) ||
                    (time_trial.phase()==TrialPhase::Workshop && !time_trial.workshop_gates().empty());
            };
            auto ask_confirmation=[&](A action) {
                nav.pending_confirmation=action;
                nav.confirm_selected=false;
                actions.release_all();
                if(prep.editing) prep.editor->cancel_pointer();
                toast_text.clear();
                nav.invalidate();
            };
            auto music_command=[&](const std::string& id) {
                if(id=="softer" || id=="louder") {
                    auto mix=audio.settings();
                    auto& gain=mix.gains[int(AudioBus::Music)];
                    gain=std::clamp(gain+(id=="softer"?-5:5),0,100);
                    audio.apply_settings(mix);
                    persist_profile();
                } else if(id=="import" && !files.busy() && music.can_import()) {
                    auto track=std::make_shared<MusicPlayer::Track>();
                    files.open(DocumentTransfer::Type::Music,
                        [track](const fs::path& path){*track=MusicPlayer::inspect(path);},
                        [&,track](const fs::path& path){music.add(std::move(*track),path,files.selected_stem());},
                        "已导入音乐，原文件保留");
                } else music.command(id);
                if(journey.screen==Journey::Music) {music.page(journey.view);nav.invalidate();}
            };
            auto activate = [&](A action, int index = 0) {
                if(action==A::GuideVisit) {
                    if(nav.section!=SettingsPage::Guide && nav.section!=SettingsPage::About) return;
                    action=guide_target(nav.section,nav.section_row);
                    const auto reason=chapter_lock(action);
                    if(!reason.empty()) {show_toast(std::string(reason));return;}
                    if(action==A::Garage) garage_tab=0;
                    index=0;
                }
                if(nav.pending_confirmation!=A::None) {
                    if(action!=A::ConfirmChoice && action!=A::Back && action!=A::Menu) return;
                    const auto pending=std::exchange(nav.pending_confirmation,A::None);
                    nav.invalidate();
                    if(action!=A::ConfirmChoice || !index) return;
                    if(pending==A::Quit) { running=false; return; }
                    action=pending;
                    if(action==A::EditorCommand) index=RouteEditor::Reset;
                } else if(action==A::ResetGraphics || action==A::ResetBindings || action==A::ResetSizes ||
                    (action==A::EditorCommand && index==RouteEditor::Reset && prep.editing && prep.has_draft()) ||
                    (action==A::OpenEditor && index==1 && routes_open && route_cursor>=0 &&
                     route_cursor<int(route_entries.size()) && prep.would_replace(route_entries[route_cursor].route)) ||
                    (action==A::Quit && unsaved_work())) {
                    ask_confirmation(action);
                    return;
                }
                if(nav.section==SettingsPage::Bindings && bindings.waiting>=0) {
                    if(action==A::Back || action==A::Menu) {
                        bindings.waiting=-1;
                        toast_text.clear();
                    } else if(action==A::RestoreBinding) {
                        const int row=bindings.waiting;
                        const auto& rows=bindings.pad?bindings.gamepad:bindings.keyboard;
                        const bool cleared=row<int(rows.size()) && rows[row].fallback==RideBindings::kUnbound;
                        if(!bindings.reset(row)) show_toast("默认按键已被其他动作占用");
                        else {
                            profile.ride_bindings=bindings.save();
                            persist_profile();
                            show_toast(cleared?"已清除绑定":"已恢复单项");
                        }
                    }
                    nav.invalidate();
                    return;
                }
                if(action==A::GraphicsDecrease) {
                    const auto options=ride_menu(nav_state());
                    if(nav.section!=SettingsPage::Graphics || index<0 || index>=int(options.size()) ||
                       !nav.adjustable(options[index].action)) return;
                    action=options[index].action;
                    index=-1;
                }
                if(route_origin && routes_open) {
                    if(action==A::Back || action==A::Menu || action==A::Routes) {
                        finish_route_choice(false);
                        return;
                    }
                    if(action!=A::RoutePick && action!=A::Page && action!=A::Direction && action!=A::Laps &&
                       action!=A::Select && action!=A::Fullscreen) return;
                }
                int requested_tab=0;
                std::string visit_map;
                using W=WorkCollection;
                const W::Entry* work=nullptr;
                if(action==A::WorkOpen && nav.section==SettingsPage::Works && !works.view.loading) {
                    work=works.view.at((index?index:nav.focus())-2);
                    if(!work) return;
                    if(!work->problem.empty() && work->type!=W::Sound) {show_toast(work->problem);return;}
                    if(work->type==W::Map) action=A::Library;
                    else if(work->type==W::Story) action=A::StoryStudio;
                    else if(work->type==W::Skin) action=A::Skins;
                    else if(work->type==W::Sound) action=A::Sounds;
                    else if(!work->maps.empty() && work->maps.front()!=destination(*world)) {
                        visit_map=work->maps.front();
                        if(!find_map_desc(catalog,visit_map)) {show_toast("地图已变化，请刷新列表");return;}
                        action=A::Maps;
                    } else action=work->type==W::Route?A::MyRoutes:A::SceneStudio;
                    index=0;
                    refresh_works=true;
                }
                auto return_to_phone=[&] {
                    nav.close();
                    journey.restore_view(phone_app->view,budget_context(),rider);
                    journey_origin=phone_app->parent;
                    phone_app.reset();
                    actions.release_all();
                    toast_text.clear();
                };
                if(action==A::JourneyPick && journey.screen==Journey::Music) {
                    const auto& rows=journey.view.page.rows;
                    if(index>=0 && index<int(rows.size()) && rows[index].enabled) {
                        const auto id=rows[index].id;
                        music_command(id);
                    }
                    return;
                }
                if(action==A::JourneyPick && journey.screen==Journey::Handset && journey.phone.home() &&
                   index>=0 && index<int(journey.view.page.rows.size())) {
                    const auto& row=journey.view.page.rows[index];
                    if(row.id=="music") {journey_screen(Journey::Music);return;}
                    if(row.id=="explore") action=A::Explore;
                    else if(row.id=="honors") action=A::Honors;
                    else if(row.id=="community") action=A::Community;
                    else if(row.id=="ride-log") action=A::RideLog;
                    if(action!=A::JourneyPick) {
                        if(!row.enabled || index>=int(journey.view.sheets.size()) || journey.view.sheet!=journey.view.sheets[index]) return;
                        if(!free_ride() || journey.prior || (action==A::Community && visiting)) {
                            show_toast("返回本机地图自由骑行后可打开");return;
                        }
                        if((story.running() || journey.phone.active()) && (action==A::Community || action==A::Explore)) {
                            show_toast("请先结束剧情任务或在手机里退出剧情");return;
                        }
                        const auto group=action==A::Community?SettingsPage::Community:action==A::Honors?SettingsPage::Honors:
                                         action==A::RideLog?SettingsPage::RideLog:SettingsPage::Root;
                        phone_app=PhoneAppOrigin{{Journey::Handset,index,journey.view.sheet,journey.view.key_focus,journey.view.scroll},
                                                group,journey_origin};
                        journey_screen(Journey::Closed);
                        journey_origin.reset();
                        if(action!=A::Explore) {nav.root=true;nav.reveal=1;}
                    }
                }
                if(action==A::HonorVisit && !honors.badges.empty()) {
                    const auto& badge=honors.badges.at(honors.cursor);
                    requested_tab=badge.tab;
                    action=badge.visit;
                    if(action==A::Maps) {
                        visit_map=badge.target;
                        if(visit_map.empty() || !find_map_desc(catalog,visit_map)) {
                            show_toast("请先安装对应的地图修订"); return;
                        }
                    }
                }
                if(action==A::SpeedChallenge) {
                    action=A::Activities;
                    requested_tab=3;
                }
                auto close_for_action = [&] {
                    dismiss();
                    paused = false;
                };
                auto current_menu=[&] {
                    return MenuOrigin{nav.row,nav.focus(),nav.section,nav.root,routes_open,nav.settings,nav.parents};
                };
                auto reopen_menu=[&](const MenuOrigin& from) {
                    nav.root=from.root;nav.reveal=1;
                    nav.settings=from.settings;
                    nav.parents=from.parents;
                    nav.row=from.row;
                    nav.submenu(from.group);
                    nav.focus()=from.subrow;
                    routes_open=from.routes;
                    if(routes_open) refresh_route_list();
                };
                auto open_from_menu=[&] {
                    const bool preview=events.from_map && (routes_open || (garage_open && prep.from_routes));
                    if((nav.root && !drawer()) || routes_open || preview)
                        journey_origin=current_menu();
                    else journey_origin.reset();
                    if(preview) journey_origin->routes=true;
                    dismiss(preview);
                    paused=false;
                };
                auto restore_origin=[&] {
                    if(journey.open() || garage_open || !journey_origin) return;
                    if(free_ride() && !journey.online_race) {
                        reopen_menu(*journey_origin);
                    }
                    journey_origin.reset();
                };
                if(action!=A::Leave) discard_gates_until=0;
                if (sound_prompt!=SoundPrompt::None) {
                    if(action!=A::SoundDecision && action!=A::Back && action!=A::Menu) return;
                    const auto prompt=std::exchange(sound_prompt,SoundPrompt::None);
                    nav.invalidate();
                    if(action!=A::SoundDecision || !index) return;
                    if(prompt==SoundPrompt::Reset) {
                        audio.apply_settings({});
                        audio.set_use_custom_wavs(false);
                        show_toast("已恢复原版声音，音效文件已保留");
                        persist_profile();
                    } else if(prompt==SoundPrompt::Pack || prompt==SoundPrompt::PackSlot) import_pack(prompt==SoundPrompt::PackSlot);
                    else if(prompt==SoundPrompt::Replace) import_sound(true);
                    else {
                        try {
                            AudioEngine::retire_wav(audio_preview_slot,AudioEngine::scope_path(player_audio,audio_scope));
                            audio.reload_custom_wavs();
                            show_toast("已移除，旧副本保存在相应目录的 removed 文件夹");
                        } catch(const std::exception&) { show_toast("移除失败，请检查文件并重新扫描"); }
                    }
                    return;
                }
                if (pb.active()) {
                    if (action==A::Back) pb.stop();
                    if (action==A::PlaybackCommand) pb.command(static_cast<PlaybackCommand>(index));
                    if (!pb.active()) {
                        journey.seeking=false;
                        actions.release_all();
                        nav.invalidate();
                        camera.reset();
                    }
                    return;
                }
                if (journey.online_race) {
                    if (action==A::Leave) {
                        journey.friends.retire();
                        close_for_action();
                        journey_screen(Journey::Room);
                        return;
                    }
                    if(action==A::CityMapOpen || action==A::Detail) {
                        show_toast("联机比赛中暂不可用");
                        return;
                    }
                    if (action!=A::Friends && action!=A::JourneyPick && action!=A::JourneyTurn &&
                        action!=A::JourneyClose && action!=A::Back && action!=A::Menu && action!=A::Resume &&
                        action!=A::Fullscreen && action!=A::Camera && action!=A::Mute && action!=A::Bell && action!=A::ShiftCog)
                        return;
                }
                if ((journey.friends.active() || visiting) && (action==A::Start ||
                    (action==A::Maps && journey.friends.active()) || action==A::Playback ||
                    action==A::Place || action==A::Activities || action==A::Challenges || action==A::Phone ||
                    action==A::BusCommand || action==A::Story || action==A::Section || action==A::Rewind || action==A::Venue)) {
                    show_toast(journey.friends.active()?"请先退出好友房间":"请先切回本机或内置地图"); return;
                }
                if (story.running() && action==A::Leave && !events.bus.active()) {
                    dismiss();
                    story_result("cancelled");
                    return;
                }
                if (personal && (action==A::Friends || action==A::Garage || action==A::Routes ||
                    action==A::Activities || action==A::EventStart || action==A::Challenges || action==A::Start ||
                    action==A::Rewind || action==A::Section || action==A::Playback)) {
                    show_toast("请先在剧情工坊保存并离开作品");
                    return;
                }
                if (story.running() && (action==A::Routes || action==A::Activities || action==A::Challenges ||
                    action==A::Maps || action==A::Start || action==A::Rewind || action==A::Place || action==A::Section)) {
                    show_toast("请先在手机里结束剧情任务"); return;
                }
                if (journey.prior && (action==A::Start || action==A::Routes || action==A::Garage ||
                    action==A::Maps || action==A::Activities || action==A::Challenges)) {
                    if (time_trial.phase()!=TrialPhase::Finished) return;
                    end_challenge();
                }
                if (journey.phone.active() && (action==A::Start || action==A::Routes || action==A::Activities ||
                    action==A::Challenges || action==A::Place || action==A::Rewind || action==A::Section))
                    suspend_day();
                switch (action) {
                case A::SceneStudio:
                    if(!free_ride() || sky_locked() || !interactive_profile || map_loader.state()==AsyncLoadState::Loading) {
                        show_toast("请在本机自由骑行中打开场景布置");
                        break;
                    }
                    if(!external_model_path.empty()) {show_toast("请用普通启动方式编辑布置");break;}
                    if(ext_inst.visible) {
                        world->clear_dynamic_obstacles();
                        renderer.clear_external_model();
                        ext_inst.visible=false;
                    }
                    scene_origin=nav.root ? std::optional{current_menu()} : std::nullopt;
                    close_for_action();
                    studio.open(*world,rider);
                    break;
                case A::SceneTool:
                    if(!studio.editing()) break;
                    if(index==int(SceneTool::ImportScene) || index==int(SceneTool::ImportModel)) {
                        studio.file_menu=false;
                        files.open(index==int(SceneTool::ImportModel)?DocumentTransfer::Type::Model:DocumentTransfer::Type::Scene,
                            {},[&](const auto& path){studio.drop(path,*world,renderer);});
                        break;
                    }
                    if(index==int(SceneTool::ExportScene)) {
                        studio.file_menu=false;
                        files.save(DocumentTransfer::Type::Scene,
                            [scene=studio.project()](const auto& path){scene.save(path);},"已另存场景，含自定义模型");
                        break;
                    }
                    studio.command(SceneTool(index),*world,rider,renderer,
                        index==int(SceneTool::Paste) && studio.use_clipboard?read_clipboard():std::string{});
                    if(!studio.editing()) {
                        practice.clear_history();
                        camera.reset();
                        actions.release_all();
                        paused=false;
                        if(index==int(SceneTool::Play)) show_toast(studio.project().enabled?"已保存布置，随时返回编辑":"已隐藏布置");
                        else if(scene_origin) reopen_menu(*scene_origin);
                        scene_origin.reset();
                    }
                    nav.invalidate();
                    break;
                case A::Playback:
                    if (map_loader.state()==AsyncLoadState::Loading) break;
                    if (free_ride() || events.ended() || time_trial.phase()==TrialPhase::Finished) {
                        if (index==0 && !free_ride()) {
                            if (!pb.open_result()) { show_toast("本局没有可用的完整回放"); break; }
                            actions.release_all();
                            nav.invalidate();
                            camera.reset();
                        } else {
                            open_from_menu();
                            journey_screen(Journey::PlaybackMenu);
                        }
                    }
                    break;
                case A::Friends:
                    if (map_loader.state()==AsyncLoadState::Loading || story.running() || (!free_ride() && !journey.online_race)) break;
                    if (journey.phone.active()) suspend_day();
                    open_from_menu();
                    if (!journey.online_race) refresh_route_list();
                    journey_screen(Journey::Room);
                    break;
                case A::Skins:
                    if (garage_open || free_ride()) {
                        if (!garage_open) open_from_menu();
                        if(work) journey.skins.select("wear:"+work->key);
                        journey_screen(Journey::Skins);
                    }
                    break;
                case A::StoryStudio:
                    if(!free_ride() || journey.friends.active() || visiting || journey.prior) {
                        show_toast("请先回到本机自由骑行");
                        break;
                    }
                    if(work && story.playing()) {show_toast("请先在剧情工坊保存并离开当前剧情");break;}
                    open_from_menu();
                    if(!story.playing()) story.browse(save_dir);
                    if(work) story.preview_file(work->key);
                    show_story();
                    break;
                case A::Phone:
                case A::Story:
                case A::Challenges:
                case A::Venue:
                    if (!free_ride()) break;
                    if (routes_open && !route_entries.empty()) prep.select(route_entries[route_cursor].route);
                    open_from_menu();
                    if (action==A::Challenges) {
                        refresh_route_list();
                        journey_screen(Journey::Challenge);
                    } else if (action==A::Venue) {
                        if (journey.venues.enter(world->campus(),rider.position,rider.speed))
                            journey_screen(Journey::Shop);
                    } else {
                        journey.phone.open(action==A::Story);
                        journey_screen(Journey::Handset);
                    }
                    break;
                case A::JourneyPick: journey_pick(index); break;
                case A::PhoneNotice:
                    if (journey.screen==Journey::Handset && !journey.view.page.phone.sender.empty())
                        phone_action(journey.phone.select("notification"));
                    break;
                case A::PhoneDesktop:
                    if(journey.screen==Journey::Music) journey_screen(Journey::Handset);
                    else if (journey.screen==Journey::Handset && journey.phone.dialogue()) {
                        phone_action(journey.phone.back());
                        restore_origin();
                    } else if (journey.screen==Journey::Handset || journey.screen==Journey::Places ||
                               journey.screen==Journey::Workshop) {
                        journey.phone.open();
                        journey_screen(Journey::Handset);
                    }
                    break;
                case A::HideOffer:
                    if (journey.screen==Journey::Places && !journey.view.page.phone.offer.item.empty()) {
                        journey.offer_hidden=true;
                        journey.view.scroll={};
                        journey.refresh(budget_context(),rider);
                        nav.invalidate();
                    }
                    break;
                case A::JourneyTurn:
                    if(journey.screen==Journey::Music) music_command(index<0?"earlier":"later");
                    else {journey.view.turn(index); nav.invalidate();}
                    break;
                case A::JourneyClose:
                    if (journey.screen==Journey::Room) room.back();
                    if (journey.screen==Journey::Challenge) journey.budget.back();
                    if (journey.screen==Journey::Shop) handle_venue_close();
                    else if (journey.screen==Journey::Handset && journey.phone.dialogue()) phone_action(journey.phone.back());
                    else journey_screen(Journey::Closed);
                    restore_origin();
                    break;
                case A::Back:
                case A::Menu:
                    if(travel_pending) {
                        map_loader.cancel();
                        travel_pending=false;
                        nav.invalidate();
                        show_toast("已取消加载，留在原图");
                    } else if(garage_open && garage_state.view.open) {
                        if(garage_state.view.pure) garage_state.view.pure=false;
                        else garage_state.view={};
                    } else if(trim.open) {
                        trim.open=false;
                        camera.reset();
                        actions.release_all();
                    } else if (journey.open()) {
                        if (journey.screen==Journey::Handset) phone_action(journey.phone.back());
                        else if (journey.screen==Journey::Music) {
                            if(music.back()) {music.page(journey.view);nav.invalidate();}
                            else journey_screen(Journey::Handset);
                        }
                        else if (journey.screen==Journey::Room && room.back()) journey_screen(Journey::Room);
                        else if (journey.screen==Journey::Challenge && journey.budget.back()) journey_screen(Journey::Challenge);
                        else if (journey.screen==Journey::Shop) handle_venue_close();
                        else if (journey.screen==Journey::Workshop) {
                            if (journey.story.back()) journey_screen(Journey::Workshop);
                            else if(journey_origin && (journey_origin->group==SettingsPage::Create || journey_origin->group==SettingsPage::Works))
                                journey_screen(Journey::Closed);
                            else journey_screen(Journey::Handset);
                        }
                        else journey_screen(journey.screen==Journey::Places?Journey::Handset:Journey::Closed);
                        restore_origin();
                    } else if (events.map_open) {
                        if(events.links.open) {
                            events.links.open=false;
                            nav.invalidate();
                            break;
                        }
                        if(events.city.popup!=CityMap::Popup::None) {
                            events.city.popup=CityMap::Popup::None;
                            nav.invalidate();
                            break;
                        }
                        if(events.city.exploring && events.explore_from_map) {
                            events.survey.close(events.city);
                            nav.invalidate();
                            break;
                        }
                        events.map_open=false;
                        if(phone_app && phone_app->group==SettingsPage::Root) return_to_phone();
                        else if (journey.returning) journey_screen(journey.story_map ? Journey::Workshop : Journey::Handset);
                        journey.returning=false;
                    }
                    else if (events.panel) {
                        events.panel=false;
                        if(events.from_map && events.from_map->kind==RideLinks::Delivery) cancel_map_preview();
                    }
                    else if (events.bus.choosing()) events.bus.command(BusRide::Cancel,rider.position);
                    else if (prep.renaming || prep.deleting)
                        prep.renaming = prep.deleting = false;
                    else if (prep.editing) {
                        prep.editing = false;
                        prep.editor->cancel_pointer();
                        if(drawing_from_workshop) routes_open=false;
                        drawing_from_workshop=false;
                    } else if (garage_open && garage_state.styling) garage_state.styling=false;
                    else if (garage_open && (garage_state.naming || garage_state.in_library))
                        garage_command(GarageState::cancel);
                    else if (garage_open) {
                        close_garage();
                        journey.return_from_garage(budget_context(),rider);
                    }
                    else if (maps_open && maps_from_city) {
                        maps_open=maps_from_city=false;
                        events.map_open=true;
                    } else if(routes_open && events.from_map && events.from_map->kind==RideLinks::Trial) {
                        ui_toggle_routes();
                    } else if (drawer())
                        maps_open = garage_open = routes_open = false;
                    else if(nav.section==SettingsPage::Honors && honors.from_stats) {
                        honors.from_stats=false;
                        nav.submenu(SettingsPage::RideLog);
                    }
                    else if(nav.section==SettingsPage::RideLog && honors.log_page) honors.log_page=0;
                    else if(phone_app && phone_app->group==nav.section) return_to_phone();
                    else if(nav.section==SettingsPage::Library) {
                        shelf.cancel();
                        if(!nav.previous()) nav.submenu(SettingsPage::Storage);
                    } else if (nav.nested()) {
                        if(!nav.previous()) nav.submenu(SettingsPage::Root);
                    }
                    else if (nav.settings)
                        nav.settings = false;
                    else if (nav.root)
                        nav.close();
                    else {
                        if(free_ride()) refresh_route_list();
                        nav.root = true;
                        nav.row = 0;
                        nav.reveal = 0;
                    }
                    nav.invalidate();
                    actions.release_all();
                    break;
                case A::Resume:
                    dismiss();
                    break;
                case A::Unpause:
                    paused = false;
                    break;
                case A::Bindings:
                    bindings.waiting=-1;
                    if(nav.section==SettingsPage::Controls) bindings.pad=nav.controls_tab==1;
                    nav.enter(SettingsPage::Bindings);
                    break;
                case A::Controls:
                    nav.controls_tab=nav.touch_ui?2:nav.pad_ui?1:0;
                    nav.enter(SettingsPage::Controls);
                    break;
                case A::ControlsTab:
                    nav.controls_tab=(index+3)%3;
                    nav.section_row=0;
                    nav.invalidate();
                    break;
                case A::Interface: nav.enter(SettingsPage::Interface); break;
                case A::VersionLink: case A::About:
                    nav.enter(SettingsPage::About);
                    nav.settings=true;
                    break;
                case A::GuideTopic:
                    nav.section_row=(index+guide_chapters)%guide_chapters;
                    break;
                case A::Shortcuts: nav.enter(SettingsPage::Shortcuts); break;
                case A::Device:
                    bindings.pad=!bindings.pad;
                    bindings.waiting=-1;
                    nav.section_row=0;
                    nav.invalidate();
                    break;
                case A::Bind:
                    bindings.waiting=nav.section_row-1;
                    toast_text.clear();
                    nav.invalidate();
                    break;
                case A::ResetBindings:
                    bindings.reset();
                    profile.ride_bindings=bindings.save();
                    persist_profile();
                    show_toast("已恢复默认按键");
                    break;
                case A::Guide:
                    nav.enter(SettingsPage::Guide);
                    break;
                case A::MapFocus:
                    if(maps_open && !travel_pending && index>=0 && index<int(catalog.size())) map_cursor=index;
                    break;
                case A::MapPage:
                    if(maps_open) {
                        const int pages=(int(catalog.size())+7)/8;
                        map_cursor=((map_cursor/8+(index?1:pages-1))%pages)*8;
                    }
                    break;
                case A::Library:
                    if(local_enabled && !sky_locked() && !files.busy()) {
                        shelf.cancel();
                        if(work) shelf.focus(work->key);
                        nav.enter(SettingsPage::Library);
                    } else show_toast("请回到本机自由骑行后管理地图");
                    break;
                case A::MapImport: case A::MapCycle: case A::MapDelete: case A::MapEdit:
                case A::MapNew: case A::MapRide: case A::MapExport:
                    if(!local_enabled || nav.section!=SettingsPage::Library || !free_ride() || sky_locked() ||
                       files.busy() || map_loader.state()==AsyncLoadState::Loading) break;
                    if(protected_profile && (action==A::MapImport || action==A::MapDelete)) {
                        show_toast(protected_notice,6);
                        break;
                    }
                    if(action==A::MapRide) {
                        shelf.cancel();
                        if(!shelf.target().empty()) {
                            request_map_switch(shelf.target());
                            nav.close();
                        }
                    } else try {
                        auto message=shelf.command(action,index,[&] {
                            refresh_maps();
                            // The callback owns the new import until it returns.
                            // Retire older imports even without a trip in between.
                            library.release_inactive(destination(*world));
                        });
                        if(!message.empty()) show_toast(message,4);
                    } catch(const std::exception& e) {show_toast(e.what(),5);}
                    break;
                case A::Storage:
                    if(!free_ride()) show_toast("请先返回自由骑行");
                    else if(sky_locked()) show_toast("结束当前活动后再管理存档");
                    else if(!interactive_profile) show_toast("本次运行未启用存档管理");
                    else nav.enter(SettingsPage::Storage);
                    break;
#ifdef SDL_PLATFORM_ANDROID
                case A::RepairContent:
                    if(nav.section==SettingsPage::Storage && interactive_profile && !files.busy()) {
                        const int repaired=repair_content();
                        show_toast(repaired<0 ? "修复失败，请检查剩余空间后重试" :
                                   repaired ? "已修复官方资源，重启游戏后全部生效" : "官方资源完整，无需修复",5);
                    }
                    break;
#endif
                case A::ProfileCycle: case A::ProfileNew: case A::Backup: case A::Restore: case A::StoryImport:
                    if(nav.section!=SettingsPage::Storage || !free_ride() || sky_locked() ||
                       !interactive_profile || files.busy()) break;
                    try {
                        if(action==A::ProfileCycle) {
                            profiles.cycle(index);
                            show_toast(!profiles.change_pending()?
                                "下次继续使用当前档案":"下次启动使用 "+profiles.next_label());
                        } else if(action==A::ProfileNew) {
                            profiles.create();
                            show_toast("已新建，重启后使用空白档案");
                        } else if(action==A::Backup) {
                            if(protected_profile) show_toast(protected_notice,6);
                            else if(!flush_activity())
                                show_toast("活动档案未能保存，未导出备份",6);
                            else if(!journal.flush()) show_toast("骑行记录无法保存，未导出备份",6);
                            else if(persist_profile() && journey.save()) storage.backup();
                            else show_toast("存档未能写入，未导出备份");
                        } else if(action==A::Restore) storage.restore();
                        else storage.story();
                    } catch(const std::exception&) {show_toast("无法保存档案选择，请检查存储空间");}
                    break;
                case A::Environment:
                    if(free_ride()) nav.enter(SettingsPage::Environment);
                    else show_toast("请先返回自由骑行再调整环境");
                    break;
                case A::Honors: {
                    if(!free_ride()) { show_toast("请先返回自由骑行"); break; }
                    honors.from_stats=nav.section==SettingsPage::RideLog;
                    if(award_scan.valid()) garage_state.awards=award_scan.get();
                    garage_state.awards.refresh(save_dir);
                    const auto& awards=garage_state.awards;
                    if(awards.gold || awards.author) journal.finish(awards.gold>0,awards.author>0,true);
                    if(!journal.earned.contains(RideJournal::rules[RideJournal::Finish].id)) {
                        refresh_route_list();
                        if(std::any_of(route_entries.begin(),route_entries.end(),[](const auto& r){return r.pb_ms && *r.pb_ms>0;}))
                            journal.finish(false,false,true);
                    }
                    save_journal();
                    honors.build(journal,events.progress,catalog);
                    nav.root=true;
                    if(nav.section==SettingsPage::About || nav.section==SettingsPage::Guide)
                        nav.enter(SettingsPage::Honors);
                    else nav.submenu(SettingsPage::Honors);
                    actions.release_all();
                    break;
                }
                case A::HonorSelect:
                    if(index>=0 && index<int(honors.badges.size())) honors.cursor=index;
                    break;
                case A::HonorStep:
                    honors.move(index);
                    nav.invalidate();
                    break;
                case A::HonorNotice:
                    journal.change_notices();
                    badge_remaining=0;
                    if(notice==Notice::Discovery) toast_text.clear();
                    save_journal();
                    break;
                case A::RideLog:
                    if(!free_ride()) { show_toast("请先返回自由骑行"); break; }
                    honors.open_log(journal);
                    nav.root=true;
                    nav.submenu(SettingsPage::RideLog);
                    actions.release_all();
                    break;
                case A::LogPage:
                    honors.log_page=index?std::clamp(honors.log_page+index,0,honors.log_pages()):int(!honors.log_page);
                    nav.invalidate();
                    break;
                case A::Community: case A::RideTools: case A::Create:
                    if(free_ride()) {
                        const auto page=action==A::Create?SettingsPage::Create:action==A::Community?SettingsPage::Community:SettingsPage::RideTools;
                        if(nav.section==SettingsPage::Guide || nav.section==SettingsPage::About) {
                            nav.enter(page);
                            nav.settings=false;
                        } else nav.submenu(page);
                    }
                    break;
                case A::Options:
                    nav.settings = true;
                    nav.settings_row = 0;
                    nav.invalidate();
                    break;
                case A::Quit:
                    running = false;
                    break;
                case A::Sounds:
                    if(!garage_open) {
                        if(work) {audio_preview_slot=work->slot;audio_scope=work->scope;audio_row=3;}
                        sound_return_tab=garage_tab;
                        garage_tab=2;
                        garage_open=true;
                        actions.release_all();
                        toast_text.clear();
                        nav.invalidate();
                    }
                    break;
                case A::SoundPanel:
                    if(garage_open && garage_tab==2) {
                        audio_row=index==2?int(PackAll):index?10:0;
                        nav.invalidate();
                    }
                    break;
                case A::SoundSlotPick:
                    if(garage_open && garage_tab==2 && index>=0 && index<SoundCount) {
                        audio_preview_slot=index;
                        audio_row=audio_row>=PackAll?int(PackOne):3;
                        toast_text.clear();
                    }
                    break;
                case A::Garage:
                    ui_toggle_garage();
                    if (!garage_open) journey.return_from_garage(budget_context(),rider);
                    if (index==1 && garage_open) {
                        if (auto tip=build_advice()) {
                            garage_state.stage_advice(*tip,garage_slot,active_parts_ref(),driving_tuning);
                            if (garage_state.keep_saved_draft) show_toast("原预选已保留，这次修改请确认装车");
                        }
                    }
                    nav.invalidate();
                    break;
                case A::Explore:
                    if(!free_ride() || journey.prior || story.running()) {
                        show_toast("回到自由骑行后可查看探索路线");
                        break;
                    }
                    if(events.map_open && events.city.exploring) {
                        events.survey.close(events.city);
                        events.explore_from_map=false;
                    } else {
                        events.explore_from_map=events.map_open;
                        if(!events.map_open) {
                            journey.returning=false;
                            events.city.open(*world,rider.position);
                            events.map_open=true;
                        }
                        events.survey.open(events.city,prep.exploration,events.progress,rider.position);
                    }
                    actions.release_all();
                    nav.invalidate();
                    break;
                case A::ExploreFilter:
                    events.survey.apply(events.city,prep.exploration,index);
                    nav.invalidate();
                    break;
                case A::ExploreSelect:
                case A::ExploreStep:
                    events.survey.focus(events.city,prep.exploration,action==A::ExploreStep?events.survey.cursor+index:index);
                    nav.invalidate();
                    break;
                case A::ExploreFold:
                    events.city.folded=!events.city.folded;
                    nav.invalidate();
                    break;
                case A::ShowRideLinks:
                    update_ride_links();
                    if(!events.links.count || events.city.popup!=CityMap::Popup::None) break;
                    events.links.open=true;
                    events.links.cursor=0;
                    events.city.fingers.clear();
                    events.city.last_tap_ns=0;
                    nav.invalidate();
                    break;
                case A::PickRideLink: {
                    update_ride_links();
                    auto& links=events.links;
                    if(!links.open || index<0 || index>=links.count) break;
                    const auto& row=links.rows[index];
                    links.open=false;
                    if(row.kind==RideLinks::Road) {
                        auto& survey=events.survey;
                        survey.open(events.city,prep.exploration,events.progress,rider.position);
                        survey.apply(events.city,prep.exploration,ExplorationMap::All,false);
                        auto it=std::find_if(survey.items.begin(),survey.items.end(),
                            [&](const auto& item){return item.index==row.index;});
                        if(it!=survey.items.end()) survey.focus(events.city,prep.exploration,int(it-survey.items.begin()));
                        events.explore_from_map=true;
                    } else {
                        events.map_open=false;
                        events.from_map=RideEvents::MapPreview{row.kind,prep.selected_id,prep.reverse,prep.laps,
                                                              route_cursor,events.tab,events.site};
                        if(row.kind==RideLinks::Delivery) {
                            refresh_route_list();
                            events.panel=true;
                            events.tab=2;
                            events.site=row.index+1;
                        } else {
                            prep.select(prep.courses.at(row.index).route);
                            ui_toggle_routes();
                        }
                    }
                    actions.release_all();
                    nav.invalidate();
                    break;
                }
                case A::ExploreGuide: {
                    const int id=events.survey.choice();
                    if(!events.map_open || !events.city.exploring || !free_ride() ||
                       id<0 || id>=int(prep.exploration.sections().size())) break;
                    const auto& target=prep.exploration.sections()[id];
                    auto& city=events.city;
                    events.road.start(city,id,target,*world);
                    arrow_cache.invalidate();
                    journey.returning=false;
                    events.navigation.stop();
                    if(prep.available) prep.load_editor(*world,rider.position);
                    guide_road(0);
                    close_for_action();
                    audio.play(SoundSlot::Ping);
                    if(!local_discovery()) show_toast("本次不记发现，到入口停稳后结束导航");
                    else if (events.road.path.line.empty())
                        show_toast(events.navigation.guide().line.empty()?"暂无可用路径，直线指向入口":"前往入口，沿箭头方向骑完整段");
                    break;
                }
                case A::CityFilters:
                    events.city.popup=CityMap::Popup::Categories;
                    events.city.popup_cursor=events.city.filter;
                    events.city.fingers.clear();
                    events.city.last_tap_ns=0;
                    nav.invalidate();
                    break;
                case A::CityFilterPick:
                    events.city.set_filter(index);
                    nav.invalidate();
                    break;
                case A::CityMapOpen:
                    if (!events.bus.active()) {
                        journey.returning=false;
                        events.city.open(*world,rider.position);
                        if(index==-1 || nav.root) events.city.command(CityMap::Locate);
                        events.map_open=true;
                        actions.release_all();
                        nav.invalidate();
                    }
                    break;
                case A::CityMapCommand:
                    if (index==CityMap::Navigate) {
                        if (!free_ride() || (!events.city.can_route() && !events.city.destination)) break;
                        events.city.command(index,world.get());
                        if (events.city.unavailable_building>=0) break;
                        journey.returning=false;
                        events.navigation.stop();
                        if (events.city.destination) {
                            if (prep.available) prep.load_editor(*world,rider.position);
                            events.navigation.guide_to(rider,*world,events.network(prep),*events.city.destination,events.city.building_approach);
                            audio.play(SoundSlot::Ping);
                        }
                        close_for_action();
                    } else events.city.command(index);
                    break;
                case A::BusCommand:
                    if (!markers.shuttle) { show_toast("缺少校车模型"); break; }
                    if (free_ride() || events.bus.active()) {
                        if (nav.root && !events.bus.choosing()) { index=BusRide::Action; nav.close(); }
                        const bool boarding=!events.bus.active();
                        if (index==BusRide::Action && events.bus.onboard())
                            journey.phone.skip_bus(events.bus.seconds_left());
                        if (events.bus.command(index,rider.position)) {
                            journey.phone.track_bus(events.bus);
                            if (events.bus.active()) camera.reset();
                            if (boarding && events.bus.active()) {
                                events.city.clear_destination();
                                events.navigation.stop();
                                practice.clear_history();
                                persist_profile();
                                audio.play(SoundSlot::Ping);
                            }
                            passenger_pose();
                            actions.release_all();
                            nav.invalidate();
                        } else show_toast(events.bus.waiting()?"请等车辆进站":events.bus.stops().empty()?"本地图暂无可乘线路":"请先骑到车站附近");
                    }
                    break;
                case A::Activities:
                    if (free_ride() || time_trial.phase()==TrialPhase::Finished) {
                        if (!routes_open) refresh_route_list(prep.selected_id.empty());
                        events.panel=true;
                        events.tab=requested_tab;
                        actions.release_all();
                        nav.invalidate();
                        toast_text.clear();
                    }
                    break;
                case A::EventTab:
                    events.tab=(index+4)%4;
                    nav.invalidate();
                    break;
                case A::EventChoice:
                    events.cycle(route_entries,route_cursor,index,*world);
                    if(events.tab!=2 && !route_entries.empty()) prep.select(route_entries.at(route_cursor).route);
                    nav.invalidate();
                    break;
                case A::EventOption:
                    if (events.tab==1) events.strong=!events.strong;
                    if (events.tab==0) {
                        if (index==0) profile.team_size=profile.team_size%3+1;
                        else profile.team_difficulty=(profile.team_difficulty+1)%4;
                    }
                    nav.invalidate();
                    break;
                case A::EventStart:
                    if (events.panel && events.tab==2 && events.at_selected_stop(*world,rider.position)) {
                        events.choose_next_stop(*world,rider.position);
                        nav.invalidate();
                        break;
                    }
                    if (events.panel && start_event()) close_for_action();
                    break;
                case A::EventRecover:
                    if (events.session.rejoin(rider,*world)) {
                        prep.exploration.reset();
                        close_for_action();
                        camera.reset();
                        audio.play(SoundSlot::Rejoin);
                        show_toast("已回到路上，追捕用时增加 2 秒");
                    }
                    break;
                case A::Works: case A::WorkRefresh:
                    if(action==A::Works) nav.enter(SettingsPage::Works);
                    refresh_works=true;
                    break;
                case A::WorkType: case A::WorkMap: case A::WorkPage: {
                    auto& v=works.view;
                    if(v.loading) break;
                    const int d=index<0?-1:1;
                    if(action==A::WorkPage) v.page=(v.page+d+v.pages())%v.pages();
                    else {
                        const int count=action==A::WorkMap?int(v.maps.size())+1:int(W::Count);
                        int& i=action==A::WorkMap?v.map:v.kind;
                        i=(i+d+count)%count;
                        v.page=0;
                        v.filter();
                    }
                    nav.focus()=action==A::WorkType?0:action==A::WorkMap?1:
                        2+std::min(W::page_size,int(v.visible.size())-v.page*W::page_size);
                    nav.invalidate();
                    break;
                }
                case A::RouteCreation:
                    nav.enter(SettingsPage::RouteCreation);
                    break;
                case A::DrawRoute: case A::MyRoutes:
                    if(!free_ride() || story.running() || journey.prior || room.active() || visiting) {
                        show_toast("请回到本机自由骑行后创作路线");
                        break;
                    }
                    if(action==A::DrawRoute && !prep.available) {
                        show_toast("本图没有绘制路网，可选择实骑设门");
                        break;
                    }
                    ui_toggle_routes(true);
                    if(work) {
                        auto it=std::find_if(route_entries.begin(),route_entries.end(),[&](auto& e){return e.route.id==work->key;});
                        if(it==route_entries.end()) {routes_open=false;show_toast("路线已变化，请刷新作品列表");break;}
                        route_cursor=int(it-route_entries.begin());
                        prep.select(it->route);
                    }
                    drawing_from_workshop=action==A::DrawRoute;
                    if(drawing_from_workshop) {
                        try {prep.open_editor(*world,rider.position,nullptr,win_w,win_h);}
                        catch(const std::exception&) {
                            routes_open=drawing_from_workshop=false;
                            show_toast("路网无法读取，可选择实骑设门");
                        }
                    }
                    nav.invalidate();
                    break;
                case A::Routes:
                    if(room.active() && !routes_open) {
                        if(!room.can_pick_route()) show_toast("当前赛制或房间状态不支持选线，需由房主操作");
                        else { close_for_action(); choose_route(Journey::Room,0); }
                        break;
                    }
                    ui_toggle_routes();
                    nav.invalidate();
                    break;
                case A::Maps:
                    if (!free_ride() && time_trial.phase() != TrialPhase::Finished) {
                        show_toast("请先从菜单退出当前活动");
                        break;
                    }
                    maps_from_city=events.map_open;
                    events.map_open=false;
                    ui_toggle_maps();
                    if(!visit_map.empty())
                        for(int i=0;i<int(catalog.size());++i) if(catalog[i].id==visit_map) map_cursor=i;
                    nav.invalidate();
                    break;
                case A::ReturnToTrack: {
                    const bool racing=time_trial.phase()==TrialPhase::Racing;
                    if(journey.online_race || events.busy() || practice.phase()!=PracticePhase::Off ||
                       (!free_ride() && !racing)) break;
                    if(!(racing?time_trial.return_to_track(rider,*world,params):
                                time_trial.return_to_road(rider,*world,params))) {
                        show_toast("没有找到附近的安全路面");
                        break;
                    }
                    close_for_action();
                    prep.exploration.reset();
                    if(racing) practice.clear_history();
                    camera.reset(); tire_effects.reset(); ride_pose.reset();
                    rider_feedback={};
                    audio.play(SoundSlot::Rejoin);
                    show_toast(!racing?"已回到附近路面":time_trial.speed_result()?
                        "已返回赛道，保速中断  +2 秒":"已返回赛道  +2 秒");
                    break;
                }
                case A::Retry:
                    if (events.bus.active()) break;
                    if (story.task()=="courier") {
                        auto id=story.parameters().at("landmarkId").as_string();
                        events.session.stop();
                        if (!events.session.start_story_courier(*world,rider,journey.story_progress,events.network(prep),id))
                            story_result("failed");
                        else close_for_action();
                        break;
                    }
                    if (events.session.active()) {
                        if (events.session.phase()==ActivityPhase::Delivered && events.session.fixed_target()) {
                            close_for_action();
                            events.choose_next_stop(*world,rider.position);
                            nav.invalidate();
                            break;
                        }
                        if (start_event()) close_for_action();
                        break;
                    }
                    close_for_action();
                    if (journey.prior && !story.running() && !journey.budget.activate_retry()) { end_challenge(); break; }
                    ui_retry_or_respawn();
                    break;
                case A::Spawn:
                    if(events.map_open && free_ride() && !sky_locked()) {
                        if(events.city.popup!=CityMap::Popup::Spawn || index!=1) {
                            events.city.popup=CityMap::Popup::Spawn;
                            events.city.popup_cursor=0;
                            events.city.last_tap_ns=0;
                            events.city.fingers.clear();
                            nav.invalidate();
                            break;
                        }
                        events.city.popup=CityMap::Popup::None;
                        close_for_action();
                        practice.clear_history();
                        prep.exploration.reset();
                        spawn_rider_on_map(rider,camera,params,*world,"",active_parts_ref(),driving_tuning,active_vehicle);
                        reset_traffic=true;
                        show_toast("已回到出生点");
                    }
                    break;
                case A::Leave:
                    if(time_trial.phase()==TrialPhase::Workshop && !time_trial.workshop_gates().empty() &&
                       SDL_GetTicks()>=discard_gates_until) {
                        discard_gates_until=SDL_GetTicks()+5000;
                        show_toast("检查门未保存，5 秒内再次确认放弃，或选择仅保存路线",4);
                        break;
                    }
                    if (events.bus.active()) {
                        events.bus.command(BusRide::Cancel,rider.position);
                        passenger_pose();
                    }
                    if(time_trial.phase()!=TrialPhase::ResultPractice) {
                        end_challenge();
                        events.leave();
                    }
                    prep.exploration.reset();
                    practice.exit_practice();
                    section_preview.reset();
                    drill_tuning.reset();
                    if(before_practice) {
                        free_traffic_offset=before_practice_traffic-sim_ticks*params.clock.physics_step;
                        rider=*before_practice;
                        traffic=std::move(*before_section_traffic);
                        before_section_traffic.reset();
                        before_practice.reset();
                        if(before_kit->parts!=active_parts_ref() || before_kit->tuning!=driving_tuning)
                            rider.bike=build_tuned_vehicle(active_vehicle,active_parts_ref(),driving_tuning,params.cornering.landing_stability_cap);
                        before_kit.reset();
                        camera.reset(); ride_pose.reset(); tire_effects.reset(); rider_feedback = {};
                    } else rider.bike=build_tuned_vehicle(active_vehicle,active_parts_ref(),driving_tuning,params.cornering.landing_stability_cap);
                    if(time_trial.return_to_result()) {
                        dismiss();
                        toast_text.clear();
                        break;
                    }
                    time_trial.enter_free_ride();
                    dismiss();
                    ride_notice("已返回自由骑行");
                    break;
                case A::Detail:
                    nav.detail = (nav.detail + 1) % 3;
                    break;
                case A::Timeline: case A::TimePreset:
                case A::Weather: case A::QuickRain: case A::Hour: case A::Minute: case A::DayLength:
                case A::WindSpeed: case A::WindDirection: case A::Gusts:
                    if (free_ride() && !sky_locked()) {
                        if(action==A::Timeline || action==A::TimePreset) {
                            if(nav.section!=SettingsPage::Environment || index<0 || index>=1440) break;
                            if(int(ride_sky.minute)==index) break;
                            ride_sky.minute=index;
                        } else adjust_environment(ride_sky,action,index<0?-1:1);
                        is_rain=ride_sky.sample().wet>=.32f;
                        practice.clear_history();
                        if(!nav.settings) show_toast(ride_sky.time_label()+"  "+sky_label(ride_sky.mode));
                        persist_profile();
                    }
                    break;
                case A::Bell:
                    if (!paused && !modal()) audio.play(SoundSlot::Bell);
                    break;
                case A::MusicMini: {
                    constexpr const char* key[]={"toggle","next","prev","mini"};
                    if(!modal() && index>=0 && index<4) music_command(key[index]);
                    break;
                }
                case A::Mute:
                    audio.set_muted(!audio.is_muted());
                    persist_profile();
                    break;
                case A::Ghost:
                    ghost_enabled = !ghost_enabled;
                    persist_profile();
                    break;
                case A::Traffic:
                    if (free_ride()) {
                        profile.traffic=(profile.traffic+(index<0?4:1))%5;
                        reset_traffic=true;
                        persist_profile();
                    }
                    break;
                case A::TrafficHints:
                    profile.traffic_hints=!profile.traffic_hints;
                    persist_profile();
                    break;
                case A::RideNotices:
                    profile.ride_notices=!profile.ride_notices;
                    if(notice==Notice::Ride || notice==Notice::Message) toast_text.clear();
                    persist_profile();
                    break;
                case A::PerformanceExport: {
                    if(files.busy()) { show_toast("请等待文件操作完成"); break; }
                    auto csv=ride_report.csv(FZ_VERSION,FZ_BUILD);
                    if(csv.empty()) { show_toast("请先骑行一段再导出"); break; }
                    files.save(DocumentTransfer::Type::Performance,[csv=std::move(csv)](const auto& path) {
                        std::ofstream file(path,std::ios::binary);
                        file.exceptions(std::ios::badbit|std::ios::failbit);
                        file<<csv;
                        file.close();
                    },"已导出性能报告");
                    break;
                }
                case A::Graphics:
                    nav.graphics_tab=0;
                    nav.compare_after=true;
                    nav.enter(SettingsPage::Graphics);
                    break;
                case A::GraphicsTab:
                    nav.graphics_tab=(index+3)%3;
                    nav.section_row=0;
                    nav.invalidate();
                    break;
                case A::GraphicsFocus:
                    nav.section_row=index;
                    break;
                case A::CompareEffect:
                    nav.compare_after=!nav.compare_after;
                    break;
                case A::ShowFps:
                    profile.graphics.show_fps=!profile.graphics.show_fps;
                    persist_profile();
                    break;
                case A::Developer:
                    profile.graphics.developer=!profile.graphics.developer;
                    persist_profile();
                    break;
                case A::AirMotes:
                    toggle_air_motes(profile.graphics,graphics);
                    renderer.configure(graphics.choice());
                    persist_profile();
                    break;
                case A::Fxaa: case A::Shadows: case A::Reflections: case A::Occlusion:
                case A::VolumeLight: case A::Bloom: case A::Scenery:
                case A::SkyLighting: case A::SurfaceResponse:
                case A::MotionFilter: case A::PlaceDressing: case A::Temporal:
                case A::TransferLighting:
                case A::FrameGeneration:
                case A::Fsr: case A::FsrAlgorithm: case A::FsrSharpness:
                case A::Quality: case A::RenderScale: case A::FrameLimit: case A::ResetGraphics:
                    if(action==A::FrameGeneration && !profile.graphics.frame_generation && !renderer.generation_available()) {
                        show_toast("当前版本或设备无法使用帧生成");
                        break;
                    }
                    if(action==A::Fsr && !renderer.fsr_available() && profile.graphics.fsr==FsrMode::Off &&
                       !(profile.graphics.fsr_algorithm==FsrAlgorithm::Fsr31 && renderer.fsr31_available())) {
                        show_toast("所选超分不可用，使用普通缩放");
                        break;
                    }
                    if(action==A::Temporal && !renderer.temporal_available() && !profile.graphics.temporal) {
                        show_toast(renderer.temporal_supported()?"历史画面资源不可用":"设备不支持时域稳定");
                        break;
                    }
                    adjust_graphics(profile.graphics,action,index<0?-1:1,graphics.choice());
                    graphics.configure(profile.graphics);
                    renderer.configure(graphics.choice());
                    update_display();
                    persist_profile();
                    break;
                case A::Sizes:
                    nav.enter(SettingsPage::Sizes);
                    break;
                case A::ButtonSize: case A::StickSize: case A::InstrumentSize: case A::ResetSizes: {
                    auto& size=profile.sizes;
                    const int step=index<0?-5:5;
                    if(action==A::ButtonSize) size.buttons=RideSizes::percent(size.buttons+step);
                    if(action==A::StickSize) size.stick=RideSizes::percent(size.stick+step,300);
                    if(action==A::InstrumentSize) size.hud=RideSizes::percent((size.hud?size.hud:100)+step);
                    if(action==A::ResetSizes) size={};
                    actions.resize_controls(size);
                    persist_profile();
                    break;
                }
                case A::TouchStyle:
                    actions.configure_touch(!actions.joystick(), actions.swapped());
                    persist_profile();
                    break;
                case A::TouchSide:
                    actions.configure_touch(actions.joystick(), !actions.swapped());
                    persist_profile();
                    break;
                case A::SelectMode:
                    if(free_ride() && index>=0 && index<=2 && nav.section==SettingsPage::Controls) {
                        ride_mode=RideMode(index);
                        nav.section_row=nav.controls_tab==2?3:1;
                        persist_profile();
                    }
                    break;
                case A::Mode:
                    if (free_ride()) {
                        ride_mode = ride_mode == RideMode::Standard   ? RideMode::Advanced
                                    : ride_mode == RideMode::Advanced ? RideMode::Pro
                                                                      : RideMode::Standard;
                        persist_profile();
                    }
                    break;
                case A::Fullscreen:
                    if (headless) throw std::runtime_error("Fullscreen requires --visible");
                    if (SDL_SetWindowFullscreen(window, !is_fullscreen))
                        is_fullscreen = !is_fullscreen;
                    break;
                case A::Camera:
                    // A manual cut already resets temporal history. Do not install
                    // a solved preview during continuous motion, races or replays.
                    if (free_ride() && !journey.friends.active() && !visiting && !journey.prior &&
                        !pb.active() && !studio.editing() && !events.bus.onboard())
                        renderer.adopt_transfer_on_camera_cut(rider.speed);
                    active_camera_view = active_camera_view == CameraView::Third    ? CameraView::First
                                         : active_camera_view == CameraView::First  ? CameraView::Second
                                         : active_camera_view == CameraView::Second ? CameraView::Side
                                                                                    : CameraView::Third;
                    camera.reset();
                    break;
                case A::Rewind:
                    if (!free_ride()) break;
                    close_for_action();
                    ui_quick_rewind();
                    break;
                case A::SectionSplit:
                    if(!can_practice_result() || !trim.range(practice,index)) break;
                    [[fallthrough]];
                case A::Section:
                    if(!free_ride() && !practice.is_section_drill() && !can_practice_result()) break;
                    if(map_loader.state()==AsyncLoadState::Loading) {show_toast("地图加载完成后再选段");break;}
                    if(!trim.begin(practice,params.clock.physics_step)) {
                        show_toast("先骑行至少 2 秒，再选择练习路段");
                        break;
                    }
                    if(can_practice_result()) {
                        const auto& run=*time_trial.last_record();
                        const int gate=action==A::SectionSplit?index:trim.suggested(practice,run);
                        if(!trim.choose(practice,time_trial.active_route(),run,gate) && trim.distance(practice)<1.)
                            trim.extend_to_ride(practice);
                    }
                    toast_text.clear();
                    actions.release_all();
                    nav.invalidate();
                    break;
                case A::SectionPlay: trim.toggle(); break;
                case A::SectionTrack: break;
                case A::SectionHandle:
                    trim.end=index!=0;
                    trim.set(trim.end?trim.last:trim.first);
                    break;
                case A::SectionNudge:
                    trim.end=std::abs(index)==2;
                    trim.set((trim.end?trim.last:trim.first)+(index<0?-12:12));
                    break;
                case A::SectionStart: {
                    if(!trim.open)break;
                    if(trim.distance(practice)<1) {show_toast("这段路太短，请扩大范围或继续骑行");break;}
                    const auto wp=ride_sky.sample().road(params);
                    const auto original=rider;
                    reset_section_traffic();
                    if(!practice.select_section(trim.first,trim.last,rider,*world,wp,ride_mode,params)) {
                        show_toast("无法恢复这段骑行，请重新选段");
                        break;
                    }
                    remember_ride(original);
                    time_trial.practice_result();
                    prep.exploration.reset();
                    result_focus=0;
                    close_for_action();
                    camera.reset();
                    toast_text.clear();
                    break;
                }
                case A::SaveRoute:
                    if(time_trial.phase()!=TrialPhase::Workshop) break;
                    if(time_trial.workshop_gates().size()<2) {
                        show_toast("至少设两道相隔 10 米的检查门");
                        break;
                    }
                    if(auto route=time_trial.save_workshop(*world)) {
                        prep.select(*route);
                        close_for_action();
                        persist_profile();
                        show_toast("已保存到我的路线，继续自由骑行");
                    } else show_toast("无法保存路线，已保留检查门");
                    break;
                case A::Place:
                    if (!free_ride() && time_trial.phase() != TrialPhase::Workshop)
                        break;
                    dismiss();
                    if (time_trial.drop_gate(rider.position, rider.heading, *world, 10.0))
                        toast_text.clear();
                    else
                        show_toast("请离上一道门至少 10 米");
                    break;
                case A::Undo:
                    dismiss();
                    if (time_trial.undo_gate())
                        show_toast("已撤销检查门");
                    break;
                case A::Start:
                    if (free_ride() || time_trial.phase() == TrialPhase::Workshop ||
                        time_trial.phase() == TrialPhase::Finished) {
                        close_for_action();
                        ui_enter_race_or_finish_ws();
                    }
                    break;
                case A::Tab:
                    if (garage_state.naming) break;
                    if (index<0 || index>2) break;
                    garage_tab = index;
                    nav.invalidate();
                    break;
                case A::Budget:
                    budget_class = cycle_budget_class(budget_class, index < 0 ? -1 : 1);
                    if (active_cost(budget_class).valid) {
                        applied_budget = budget_class;
                        persist_profile();
                    } else show_toast("请调整配装后再使用这档预算");
                    refresh_route_list();
                    break;
                case A::Style:
                    if(index==GarageState::open_style) toast_text.clear();
                    if (!garage_open) break;
                    if (garage_state.edit_style(index,profile,paint_id,active_vehicle)) {
                        if(!journey.prior) {
                            profile.paint_for(active_vehicle)=paint_id;
                            garage_state.save_draft(profile,active_vehicle,active_parts_ref(),driving_tuning);
                        }
                        persist_profile();
                        show_toast(active_vehicle==VehicleId::Trail?"已保存摩托车外观":"已保存自行车外观");
                    }
                    nav.invalidate();
                    break;
                case A::ShiftCog: {
                    if(!can_shift())break;
                    if(active_vehicle==VehicleId::Trail) {
                        shift_trail(rider,index==1?-1:1,params);
                        break;
                    }
                    auto tuning=riding_tuning();
                    auto& kit=*tuning.assembly;
                    const auto m=resolve_assembly(kit);
                    const auto pos=std::find(m.cogs.begin(),m.cogs.end(),m.cog)-m.cogs.begin();
                    int next=int(pos)+(index==1?1:-1);
                    if(!m.chain || next<0 || next>=int(m.cogs.size()))break;
                    kit.engaged=m.cogs[next];
                    rider.bike=build_tuned_vehicle(active_vehicle,active_parts_ref(),tuning,params.cornering.landing_stability_cap);
                    if(time_trial.phase()==TrialPhase::ResultPractice) drill_tuning=std::move(tuning);
                    else {
                        driving_tuning=std::move(tuning);
                        if(!journey.prior) profile.tuning=driving_tuning;
                    }
                    break;
                }
                case A::GarageView:
                    if(garage_open && garage_tab==0 && !garage_state.naming) {
                        auto& v=garage_state.view;
                        if(index==GarageView::Open) {
                            v={};
                            v.open=true;
                            v.focus=garage_state.in_library || garage_slot==6 ? -1 : std::clamp(garage_slot-1,0,4);
                        } else if(v.open) v.apply(index,garage_state.angle);
                        nav.invalidate();
                    }
                    break;
                case A::GarageCommand:
                    if(index==GarageState::test_section && map_loader.state()==AsyncLoadState::Loading) {
                        show_toast("地图载入后才能试骑");
                        break;
                    }
                    if (index==GarageState::test_section && !garage_state.can_test) {
                        show_toast(std::string(garage_state.test_reason));
                        break;
                    }
                    if (index==GarageState::test_section && garage_open && garage_state.can_test) {
                        auto& g=garage_state;
                        if (g.naming || g.pending==GarageState::save || g.pending==GarageState::restore || g.pending==GarageState::remove) break;
                        const auto parts=g.preview(active_vehicle,active_parts_ref(),std::clamp(garage_slot-1,0,4));
                        const auto tuning=g.candidate_tuning(active_vehicle,driving_tuning);
                        if (!is_rideable(tuning)) {
                            show_toast(active_vehicle==VehicleId::Trail?"请补齐车架、双轮、前叉和后减震":"请先补齐车架和车轮");
                            break;
                        }
                        const auto* style=g.preview_style(active_vehicle);
                        const GarageLoadout preview{"",parts,style?style->paint_id:paint_id,
                                                    style?style->look:profile.look_for(active_vehicle),tuning};
                        const auto& wp=ride_sky.sample().road(params);
                        const auto original=rider;
                        reset_section_traffic();
                        bool ok=g.repeat?practice.restart_section(rider,*world,wp,ride_mode,params)
                                        :practice.anchor_section_from_history(6.,.8,rider,*world,wp,ride_mode,params);
                        if (ok) {
                            remember_ride(original);
                            section_preview=preview;
                            close_for_action();
                            camera.reset();
                            show_toast("临时试骑，不改变已装配件   Tab 继续改车");
                        } else show_toast("先骑一段路再来试车");
                        break;
                    }
                    garage_command(index);
                    break;
                case A::OpenEditor:
                    if (map_loader.state() == AsyncLoadState::Loading) {
                        show_toast("正在切换地图，请稍候");
                        break;
                    }
                    if (routes_open && prep.available) {
                        try {
                            prep.open_editor(*world,rider.position,index==1 ? &route_entries.at(route_cursor).route : nullptr,win_w,win_h);
                            toast_text.clear();
                        } catch (const std::exception& e) {
                            std::cerr << "[Workshop] " << e.what() << '\n';
                            show_toast("无法打开这张地图的路网");
                        }
                    }
                    nav.invalidate();
                    break;
                case A::EditorCommand:
                    if (prep.editing && prep.editor->command(index,win_w,win_h)) {
                        try {
                            prep.save_draft(route_store, *world, route_entries);
                            drawing_from_workshop=false;
                            refresh_route_list();
                            prep.editor->command(RouteEditor::Reset);
                            prep.editor->command(RouteEditor::Overview);
                            show_toast("路线已保存", 1.1);
                            nav.invalidate();
                        } catch (const std::exception& e) {
                            std::cerr << "[Workshop] " << e.what() << '\n';
                            show_toast("保存失败，已保留当前草稿");
                        }
                    }
                    break;
                case A::Direction:
                case A::Laps:
                    if (routes_open && !route_entries.empty()) {
                        auto& entry=route_entries[route_cursor];
                        const auto& r=entry.route;
                        const bool turn=action==A::Direction;
                        if (turn ? !prep.can_reverse(r) : !prep.can_repeat(r)) break;
                        try {
                            entry.route=prep.variant(*world,r,turn ? !r.reversed : r.reversed,turn ? r.laps : r.laps%3+1);
                            if(!route_origin) prep.select(entry.route);
                            route_store.refresh_best(entry,budget_class,trial_environment_key(),active_vehicle,time_trial.traffic_density());
                            garage_state.best=entry.best_parts;
                            garage_state.best_tuning=entry.best_tuning;
                            if(!route_origin) persist_profile();
                        } catch (const std::exception& e) {
                            std::cerr << "[Direction] " << e.what() << '\n';
                            show_toast("无法还原这条路线，已保留当前走线");
                        }
                        nav.invalidate();
                    }
                    break;
                case A::RouteCopy:
                    if(routes_open && !route_entries.empty()) {
                        const auto text=RouteStore::share_route(route_entries[route_cursor]);
                        if(text.empty()) { show_toast("路线过长，无法复制"); break; }
                        if(verify_ride_ui) test_route_clipboard=text;
                        show_toast(verify_ride_ui || SDL_SetClipboardText(text.c_str())?
                            (text.starts_with("R1.")?"已复制 R1 路线码":"已复制路线，好友可在同一地图粘贴"):"无法复制路线");
                    }
                    break;
                case A::RoutePaste:
                    if(routes_open) {
                        const auto result=route_store.collect_route(verify_ride_ui?test_route_clipboard:read_clipboard(),
                            *world,prep.courses,route_entries);
                        if(!result.selected.empty()) {
                            prep.selected_id=result.selected;
                            prep.reverse=result.reverse;
                            prep.laps=result.laps;
                            refresh_route_list();
                            persist_profile();
                            nav.invalidate();
                        }
                        show_toast(result.message);
                    }
                    break;
                case A::RoutePick:
                    if (routes_open && index>=0 && index<int(route_entries.size())) {
                        route_cursor=index;
                        if(!route_origin) prep.select(route_entries[index].route);
                    }
                    break;
                case A::RouteDelete:
                case A::RouteRename:
                    if (!routes_open || route_entries.empty() || route_entries[route_cursor].builtin) break;
                    if (action==A::RouteDelete) {
                        if (index && prep.deleting) ui_delete_selected_route();
                        prep.deleting=!index;
                    } else if (!index) {
                        prep.input.clear();
                        prep.renaming=true;
                    } else if (prep.renaming && !prep.rename(route_store,route_entries[route_cursor].route))
                        show_toast("请填写名称并确认可以保存");
                    nav.invalidate();
                    break;
                case A::ResultPage:
                    prep.split_page=std::clamp(prep.split_page+index,0,std::max(0,(time_trial.active_route().timed_gate_count()-1)/5));
                    break;
                case A::Reset:
                    ui_garage_reset_defaults();
                    break;
                case A::Adjust: {
                    const int previous=audio_row;
                    set_row(std::abs(index) - 1);
                    ui_garage_adjust(index < 0 ? -1 : 1);
                    if(garage_tab==2 && previous>=PackAll && audio_row==7) audio_row=previous;
                    break;
                }
                case A::Page:
                    if (routes_open && !route_entries.empty()) {
                        route_cursor = std::clamp(route_cursor + index, 0, int(route_entries.size()) - 1);
                        if(!route_origin) prep.select(route_entries[route_cursor].route);
                        nav.invalidate();
                    }
                    break;
                case A::Select:
                    if (maps_open && index >= 0 && index < int(catalog.size())) {
                        if(travel_pending) break;
                        journey.returning=false;
                        map_cursor = index;
                        if(catalog[index].id==destination(*world)) {close_for_action(); break;}
                        request_map_switch(catalog[map_cursor].id);
                        travel_pending=map_loader.state()==AsyncLoadState::Loading;
                        if(travel_pending) {
                            actions.release_all();
                            nav.invalidate();
                        }
                    } else if (routes_open && index >= 0 && index < int(route_entries.size())) {
                        route_cursor = index;
                        if (route_origin) { finish_route_choice(true); break; }
                        if (journey.friends.active()) {
                            if(!room.can_pick_route()) {show_toast("当前房间暂时不能更换路线");break;}
                            room.select("route",budget_context());
                            if(room.selected_route()==route_variant_code(route_entries[index].route)) prep.select(route_entries[index].route);
                            close_for_action();
                            journey_screen(Journey::Room);
                            break;
                        }
                        ui_start_selected_route();
                        if (!routes_open)
                            close_for_action();
                    } else if (garage_open) {
                        const int previous=audio_row;
                        set_row(index);
                        if (garage_tab == 2)
                            ui_garage_action();
                        if(garage_tab==2 && previous>=PackAll && audio_row==7) audio_row=previous;
                    }
                    break;
                default:
                    break;
                }
            };
            if (try_lab) {
                ui_toggle_garage();
                if(try_assembly && !garage_state.editing(driving_tuning)) garage_command(GarageState::asm_open);
                try_lab=false;
            }
            const auto transfer=files.poll();
            if(transfer) {
                if(studio.editing()) studio.file_result(*transfer);
                else if(!transfer->empty()) show_toast(*transfer,3);
                if(journey.screen==Journey::Workshop && !story.playing()) {
                    story.browse(save_dir);
                    if (transfer->starts_with("剧情导入失败")) story.error(*transfer);
                }
                if(journey.screen==Journey::Music) music.page(journey.view);
                else if(journey.open()) journey.refresh(budget_context(),rider);
                nav.invalidate();
            }
            if (verify_ride_ui && (files.busy() || transfer)) {
                active_check->capture.clear();
                if (elapsed_ms>90000) throw std::runtime_error("Test document transfer timed out");
            } else if (verify_ride_ui) {
                auto advance=[&](auto& test, auto&&... args) {
                    active_check=&test;
                    test.advance(std::forward<decltype(args)>(args)...);
                };
                switch (task) {
                case Check::PerfRide:
                    advance(perf,nav,journey,win_w,win_h,valid_frames,capture_dir);
                    break;
                case Check::PerfMaps:
                    active_check=&perf;
                    perf.maps(valid_frames,map_loops,renderer,world->campus(),request_map_switch);
                    break;
                case Check::Hazard:
                    ui_check.capture.clear();
                    if (sim_ticks>600 || elapsed_ms>12000) throw std::runtime_error("Hazard recovery timed out");
                    if (recovered_tick>=0 && sim_ticks>=recovered_tick+45) {
                        const auto p=rider.position;
                        if (std::abs(rider.speed)>1 || !world->safe_to_ride(p.x,p.z,true,false))
                            throw std::runtime_error("Unsafe landing after hazard recovery");
                        ui_check.passed=true;
                        std::cout<<"[PASS] Hazard recovery at tick "<<recovered_tick<<" on "<<world->campus()<<'\n';
                    }
                    break;
                case Check::TrafficRace:
                    advance(traffic_race,nav,route_entries,route_cursor,routes_open,time_trial,rider,traffic,*world,
                            capture_dir,elapsed_ms,capture_ticks);
                    break;
                case Check::TrafficStop:
                    advance(stopped,rider,sim_ticks,journey.screen==Journey::Handset,capture_dir,elapsed_ms);
                    break;
                case Check::Light:
                    advance(light_check,rider,sim_ticks,free_traffic_time(sim_ticks),
                            practice.phase()==PracticePhase::LeadInReplay,capture_dir);
                    break;
                case Check::Controller:
                    advance(controller,nav,actions,bindings,practice,trim,rider,sim_ticks,paused,routes_open,first_ride,capture_dir,elapsed_ms);
                    break;
                case Check::Library:
                    advance(library_check,nav,library,*world,time_trial,fs::path(save_dir),win_w,win_h,
                        capture_dir,elapsed_ms,had_profile,map_dialog,traffic,free_traffic_time(sim_ticks),rider);
                    break;
                case Check::Storage:
                    advance(storage_check,nav,files,profiles,journey.view,sim_ticks,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Scenery:
                    advance(scene_check,nav,studio,rider,win_w,win_h,capture_dir,save_dir,sim_ticks,elapsed_ms,prep);
                    break;
                case Check::Environment:
                    advance(environment_check,nav,ride_sky,sim_ticks,win_w,win_h,capture_dir,profile_path,elapsed_ms,
                    rider,active_parts_ref(),driving_tuning,ext_inst.visible,map_loader.state()==AsyncLoadState::Loading,
                    graphics.choice(),renderer,traffic,profile.traffic,show_version_link);
                    break;
                case Check::TrailAssembly:
                    advance(trail_assembly_check,nav,garage_state,profile,profile_path,sim_ticks,win_w,win_h,capture_dir,rider,practice,time_trial,elapsed_ms);
                    break;
                case Check::Assembly:
                    advance(assembly_check,nav,garage_state,profile,budget_class,profile_path,sim_ticks,win_w,win_h,capture_dir,rider,practice,elapsed_ms);
                    break;
                case Check::BikeLab: case Check::TrailLab:
                    advance(lab_check,nav,garage_state,profile,profile_path,sim_ticks,win_w,win_h,capture_dir,rider,practice,elapsed_ms);
                    break;
                case Check::Story: case Check::StoryEconomy:
                    advance(story_check,nav,journey,time_trial,win_w,win_h,capture_dir,elapsed_ms,rider,active_parts_ref(),events);
                    break;
                case Check::Building:
                    advance(building_check,nav,events,rider,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Pin:
                    advance(pin_check,nav,events,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Handset:
                    phone_check.handset(nav,journey,world->campus(),maps_open,win_w,win_h,capture_dir,elapsed_ms);
                    active_check=&phone_check;
                    break;
                case Check::Phone: case Check::Arcade:
                    advance(phone_check,nav,journey,events,rider,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Style:
                    if (!styles_ready || elapsed_ms>30000) throw std::runtime_error("Garage model unavailable or test timed out");
                    advance(style_check,nav,garage_state,profile,profile_path,sim_ticks,win_w,win_h,capture_dir);
                    break;
                case Check::Playback:
                    advance(playback_check,nav,journey,time_trial,practice,traffic,trim.open,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Host: case Check::Guest:
                    advance(friends_check,nav,journey,time_trial,*world,library,paused,sim_ticks,win_w,win_h,capture_dir,elapsed_ms,traffic);
                    break;
                case Check::Skin:
                    advance(skin_check,nav,journey,time_trial,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Budget:
                    advance(budget_check,nav,journey,time_trial,events,profile,garage_open,routes_open,budget_class,
                            win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Explore: case Check::Events: case Check::Chase: case Check::Team: case Check::Bus:
                case Check::Delivery: case Check::DeliveryRoad:
                    advance(event_check,nav,events,time_trial,journey.view.page,rider,sim_ticks,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::FirstRide:
                    advance(first_check,nav,first_ride,active_vehicle,events.map_open,maps_open,garage_open,
                            routes_open,journey.screen==Journey::Room,route_entries,route_cursor,time_trial,rider,traffic_race,events,prep,
                            practice,trim.open,win_w,win_h,
                            capture_dir,elapsed_ms);
                    break;
                case Check::ReturnRide:
                    advance(return_check,nav,first_ride,active_vehicle,events,prep,journal,time_trial,
                            routes_open,route_entries,route_cursor,rider,traffic_race,trim,practice,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Courses: case Check::Designed:
                    advance(course_check,nav,prep,route_entries,route_cursor,routes_open,time_trial,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Workshop: case Check::Reopen:
                    advance(workshop_check,nav,prep,garage_state,route_entries,route_cursor,routes_open,garage_open,
                                       active_parts_ref(),budget_class,time_trial,rider,win_w,win_h,capture_dir,elapsed_ms);
                    break;
                case Check::Ride: case Check::Route:
                    advance(ui_check,nav, actions, practice, trim,
                            route_entries.empty()?std::string{}:route_entries[routes_open?route_cursor:home_route_index()].route.id,
                            events.map_open, maps_open, garage_open, routes_open, paused, sim_ticks, time_trial,
                                 rider, active_camera_view, win_w, win_h, capture_dir, elapsed_ms);
                    if (ui_check.passed) std::cout
                        << "[PASS] Ride UI: pause, focus, map, camera, garage, settings, race, explicit exit, "
                           "touch steering, pedals, mirrored controls and stick\n";
                    break;
                default: throw std::logic_error("No UI check selected");
                }
                if (active_check->passed) break;
            }
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (headless && (ev.type==SDL_EVENT_WINDOW_SHOWN || ev.type==SDL_EVENT_WINDOW_FOCUS_GAINED))
                    throw std::runtime_error("Hidden test window became visible or acquired focus");
                if(ev.type==SDL_EVENT_WINDOW_DISPLAY_CHANGED || ev.type==SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED) update_display();
                if (ev.type == SDL_EVENT_QUIT) {
                    if(!lifecycle.mobile() && !verify_ride_ui && unsaved_work()) ask_confirmation(A::Quit);
                    else running = false;
                    continue;
                }
                if (endurance.enabled()) continue;
                if (ev.type==SDL_EVENT_WINDOW_RESIZED || ev.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
                    ev.type==SDL_EVENT_WINDOW_SAFE_AREA_CHANGED) {
                    actions.release_all();
                    nav.invalidate();
                    continue;
                }
                if(watch_audio && ev.type==SDL_EVENT_WINDOW_FOCUS_GAINED)
                    outside_audio=forzero::audio::outside_audio(false,outside_audio);
                if (ev.type == SDL_EVENT_WINDOW_MINIMIZED || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    music.save();
                    // A real focus switch must not cancel a scripted tap before
                    // its double-tap window expires. Injected events have id 0.
                    if (isolate_check_input && ev.window.windowID!=0) continue;
                    journey.seeking=false;
                    if (prep.editing) prep.editor->cancel_pointer();
                    if (events.map_open) city_map_event(events.city,ev,win_w,win_h);
                    if ((!verify_ride_ui || verify_friends) &&
                        scripted_inputs.empty() && exit_after_frames < 0 &&
                        exit_after_ticks < 0) {
                        if (!modal() && !journey.online_race)
                            paused = true;
                        if(lifecycle.mobile()) {
                            persist_profile();
                            if(journey.phone.active()) journey.save();
                            flush_activity();
                            save_journal();
                        }
                        actions.release_all();
                        nav.invalidate();
                    }
                    continue;
                }
                if (isolate_check_input && controller.external_pad(ev)) continue;
                if (ev.type == SDL_EVENT_GAMEPAD_ADDED || ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
                    actions.handle_event(ev, elapsed_ms, win_w, win_h, params);
                    if(!actions.has_gamepad() && nav.pad_ui) {
                        nav.pad_ui=false;
                        nav.touch_ui=touch_count>0;
                    }
                    continue;
                }
                if(files.busy()) continue;
                // Street captures drive no controls. SDL can deliver keys with
                // windowID 0 during a focus switch, just like a scripted event.
                if (verify_street || (isolate_check_input && RideUiCheck::desktop_input(ev))) {
                    if(!desktop_input_seen && (verify_street ? ev.type==SDL_EVENT_KEY_DOWN : ev.type!=SDL_EVENT_MOUSE_MOTION)) {
                        desktop_input_seen=true;
                        std::cout<<"[VERIFY] Ignored external window input type="<<ev.type<<'\n';
                    }
                    continue;
                }
                viewport.pointer(ev);
                if(ev.type==SDL_EVENT_FINGER_DOWN &&
                    (ev.tfinger.x<0 || ev.tfinger.x>1 || ev.tfinger.y<0 || ev.tfinger.y>1)) continue;
                if(ev.type==SDL_EVENT_MOUSE_BUTTON_DOWN &&
                    (ev.button.x<0 || ev.button.x>=win_w || ev.button.y<0 || ev.button.y>=win_h)) continue;
                nav.observe_input(ev);
                if(nav.pending_confirmation!=A::None) {
                    // The confirmation owns pointer, keys and pad alike, even
                    // if the covered screen is a map editor or a name field.
                    if(nav.pointer(ev,win_w,win_h,true,activate)) continue;
                    if(ev.type==SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                        const auto sc=ev.key.scancode;
                        if(sc==SDL_SCANCODE_ESCAPE || sc==SDL_SCANCODE_AC_BACK || sc==SDL_SCANCODE_TAB) activate(A::Back);
                        else if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) nav.confirm_selected=sc==SDL_SCANCODE_RIGHT;
                        else if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_KP_ENTER || sc==SDL_SCANCODE_SPACE)
                            activate(A::ConfirmChoice,nav.confirm_selected);
                    } else if(ev.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                        switch(ev.gbutton.button) {
                        case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK: case SDL_GAMEPAD_BUTTON_START:
                            activate(A::Back);break;
                        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: nav.confirm_selected=false;break;
                        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: nav.confirm_selected=true;break;
                        case SDL_GAMEPAD_BUTTON_SOUTH: activate(A::ConfirmChoice,nav.confirm_selected);break;
                        default: break;
                        }
                    }
                    continue;
                }
                if(nav.section==SettingsPage::Bindings && bindings.waiting>=0) {
                    const bool keyboard=ev.type==SDL_EVENT_KEY_DOWN && !ev.key.repeat;
                    const bool button=ev.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN;
                    if(keyboard || button) {
                        const int value=button?int(ev.gbutton.button):int(ev.key.scancode);
                        if((keyboard && (value==SDL_SCANCODE_ESCAPE || value==SDL_SCANCODE_AC_BACK)) ||
                           (button && value==SDL_GAMEPAD_BUTTON_EAST)) {
                            activate(A::Back);
                        } else if((keyboard && value==SDL_SCANCODE_BACKSPACE) ||
                                  (button && bindings.pad && value==SDL_GAMEPAD_BUTTON_BACK)) {
                            activate(A::RestoreBinding);
                        } else if(button==bindings.pad && bindings.bind(button,bindings.waiting,value)) {
                            bindings.waiting=-1;
                            nav.invalidate();
                            profile.ride_bindings=bindings.save();persist_profile();show_toast("已保存按键");
                        } else show_toast(bindings.pad?"按键占用，试试肩键、左面键或按右摇杆":"按键占用或已保留，试试数字键或 F5 至 F10");
                        continue;
                    }
                }
                if(!drawer() && !nav.settings && (ev.type==SDL_EVENT_KEY_DOWN || ev.type==SDL_EVENT_KEY_UP)) {
                    const int translated=RideBindings::translate(bindings.keyboard,ev.key.scancode);
                    if(translated<0)continue;
                    if(translated>=RideBindings::music_toggle) {
                        if(ev.type==SDL_EVENT_KEY_DOWN && !ev.key.repeat) activate(A::MusicMini,translated-RideBindings::music_toggle);
                        continue;
                    }
                    ev.key.scancode=SDL_Scancode(translated);
                }
                const bool ride_button=ev.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN && !modal() &&
                    practice.phase()!=PracticePhase::SectionFinished && !events.bus.active();
                if(ride_button) {
                    const int translated=RideBindings::translate(bindings.gamepad,ev.gbutton.button);
                    if(translated<0)continue;
                    if(translated>=RideBindings::music_toggle) {
                        activate(A::MusicMini,translated-RideBindings::music_toggle);
                        continue;
                    }
                    ev.gbutton.button=Uint8(translated);
                }
                if (pb.active() && playback_pointer(journey,nav,ev,win_w,win_h)) continue;
                if (garage_open && garage_state.view.open) {
                    if(ev.type==SDL_EVENT_MOUSE_WHEEL && ev.wheel.y) {
                        activate(A::GarageView,ev.wheel.y>0?GarageView::Larger:GarageView::Smaller);
                        continue;
                    }
                    const bool touch=ev.type==SDL_EVENT_FINGER_DOWN || ev.type==SDL_EVENT_FINGER_MOTION;
                    const bool press=ev.type==SDL_EVENT_FINGER_DOWN || ev.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
                    if(touch || press || ev.type==SDL_EVENT_MOUSE_MOTION) {
                        const auto u=touch?ev.tfinger.x:(press?ev.button.x:ev.motion.x)/std::max(1,win_w);
                        const auto v=touch?ev.tfinger.y:(press?ev.button.y:ev.motion.y)/std::max(1,win_h);
                        const auto hit=press?nav.hit(u,v):nav.down;
                        const bool owned=touch ? nav.finger==ev.tfinger.fingerID : nav.finger==0 && (press?ev.button.which:ev.motion.which)!=SDL_TOUCH_MOUSEID;
                        if(hit.action==A::GarageView && hit.index==GarageView::Drag && (press?nav.down.action==A::None:owned))
                            garage_state.view.drag(u,v,press,garage_state.angle);
                    }
                }
                if(trim.open) {
                    const bool touch=ev.type==SDL_EVENT_FINGER_DOWN || ev.type==SDL_EVENT_FINGER_MOTION;
                    const bool press=ev.type==SDL_EVENT_FINGER_DOWN || ev.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
                    const bool mouse=ev.type==SDL_EVENT_MOUSE_MOTION || ev.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
                    if(touch || mouse) {
                        float u=touch?ev.tfinger.x:(press?ev.button.x:ev.motion.x)/float(std::max(win_w,1));
                        float v=touch?ev.tfinger.y:(press?ev.button.y:ev.motion.y)/float(std::max(win_h,1));
                        const auto hit=press?nav.hit(u,v):nav.down;
                        const bool owned = touch ? nav.finger==ev.tfinger.fingerID : nav.finger==0;
                        if(hit.action==A::SectionTrack && (press ? nav.down.action==A::None : owned)) {
                            const auto inset=15.f*hud_scale(viewport.width(),viewport.height())/viewport.width();
                            trim.drag((u-hit.x-inset)/(hit.w-2*inset),press);
                        }
                    }
                }
                if(journey.screen==Journey::Music && music.editing()) {
                    if(ev.type==SDL_EVENT_TEXT_INPUT && ev.text.text)
                        music.search(clean_loadout_name(music.query()+ev.text.text));
                    else if(ev.type==SDL_EVENT_KEY_DOWN) {
                        const auto code=ev.key.scancode;
                        if(code==SDL_SCANCODE_BACKSPACE && !music.query().empty()) {
                            auto q=music.query();
                            std::size_t at=q.size()-1;
                            while(at && (q[at]&0xc0)==0x80) --at;
                            music.search(q.substr(0,at));
                        } else if(code==SDL_SCANCODE_RETURN || code==SDL_SCANCODE_KP_ENTER ||
                                  code==SDL_SCANCODE_ESCAPE || code==SDL_SCANCODE_AC_BACK) music.back();
                    }
                    if(ev.type==SDL_EVENT_TEXT_INPUT || ev.type==SDL_EVENT_KEY_DOWN) {
                        music.page(journey.view);nav.invalidate();continue;
                    }
                }
                if (journey.open()) {
                    if (ev.type==SDL_EVENT_FINGER_DOWN) journey.view.key_focus=false;
                    if (nav.scroll_handset(ev,journey.view.scroll)) continue;
                }
                if (nav.pointer(ev,win_w,win_h,drawer(),[&](A action,int index) {
                    if(action==A::MapFocus && ev.type==SDL_EVENT_MOUSE_BUTTON_UP && ev.button.clicks==2 &&
                       index==map_cursor) activate(A::Select,index);
                    else if(action==A::SceneGround) {
                        if(index<0 || !studio.editing()) return;
                        const bool finger=ev.type==SDL_EVENT_FINGER_UP;
                        studio.point(viewport.scene_x(finger?ev.tfinger.x:ev.button.x/win_w),
                                     viewport.scene_y(finger?ev.tfinger.y:ev.button.y/win_h),*world,renderer);
                    } else activate(action,index);
                })) continue;
                const bool pad = ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
                const bool key = ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat;
                const bool shift = key && (ev.key.mod & SDL_KMOD_SHIFT);
                SDL_Scancode sc = key ? ev.key.scancode : SDL_SCANCODE_UNKNOWN;
                if(sc==SDL_SCANCODE_AC_BACK) sc=SDL_SCANCODE_ESCAPE;
                if (pad) {
                    if(paused && !modal() && ev.gbutton.button==SDL_GAMEPAD_BUTTON_SOUTH) {
                        activate(A::Unpause);
                        actions.release_all();
                        continue;
                    }
                    switch (ev.gbutton.button) {
                    case SDL_GAMEPAD_BUTTON_START:
                        if (!prep.editing && !events.map_open) sc = SDL_SCANCODE_ESCAPE;
                        break;
                    case SDL_GAMEPAD_BUTTON_BACK:
                        sc = events.map_open?SDL_SCANCODE_T:modal()?SDL_SCANCODE_ESCAPE:SDL_SCANCODE_L;
                        break;
                    case SDL_GAMEPAD_BUTTON_DPAD_UP:
                        sc = SDL_SCANCODE_UP;
                        break;
                    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                        sc = SDL_SCANCODE_DOWN;
                        break;
                    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
                        sc = SDL_SCANCODE_LEFT;
                        break;
                    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
                        sc = SDL_SCANCODE_RIGHT;
                        break;
                    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
                        if (garage_open)
                            sc = SDL_SCANCODE_LEFTBRACKET;
                        else if (routes_open) sc = SDL_SCANCODE_TAB;
                        else if (can_shift()) sc = SDL_SCANCODE_COMMA;
                        break;
                    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                        if (garage_open)
                            sc = SDL_SCANCODE_RIGHTBRACKET;
                        else if (can_shift()) sc = SDL_SCANCODE_PERIOD;
                        break;
                    case SDL_GAMEPAD_BUTTON_SOUTH:
                        if (modal() || time_trial.phase() == TrialPhase::Workshop || time_trial.phase() == TrialPhase::Finished)
                            sc = SDL_SCANCODE_RETURN;
                        break;
                    case SDL_GAMEPAD_BUTTON_WEST:
                        if (routes_open) sc = SDL_SCANCODE_N;
                        else if (garage_open && garage_tab==0 && !garage_state.styling && !garage_state.naming) {
                            const int pages=active_vehicle==VehicleId::Trail?GarageState::trail_pages:3;
                            sc=garage_state.editing(driving_tuning)?
                                SDL_Scancode(SDL_SCANCODE_1+(garage_state.editor_page()+1)%pages):SDL_SCANCODE_X;
                        }
                        break;
                    case SDL_GAMEPAD_BUTTON_EAST:
                        if (modal() || time_trial.phase() == TrialPhase::Workshop ||
                            time_trial.phase() == TrialPhase::Finished || practice.phase() != PracticePhase::Off)
                            sc = SDL_SCANCODE_ESCAPE;
                        break;
                    case SDL_GAMEPAD_BUTTON_NORTH:
                        sc = routes_open   ? SDL_SCANCODE_DELETE
                             : garage_open ? SDL_SCANCODE_BACKSPACE
                                           : SDL_SCANCODE_R;
                        break;
                    case SDL_GAMEPAD_BUTTON_LEFT_STICK:
                        // Only translated ride actions use this ID for rewind. Garage uses Z for undo.
                        if (ride_button || garage_open) sc = SDL_SCANCODE_Z;
                        break;
                    case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
                        if (ride_button) sc = SDL_SCANCODE_F3;
                        else if(garage_open && garage_tab==0) sc=SDL_SCANCODE_V;
                        break;
                    default:
                        break;
                    }
                }
                if(sound_prompt!=SoundPrompt::None && sc!=SDL_SCANCODE_F11) {
                    if(sc==SDL_SCANCODE_ESCAPE || sc==SDL_SCANCODE_TAB) activate(A::Back);
                    else if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) sound_confirm=sc==SDL_SCANCODE_RIGHT;
                    else if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_SPACE) activate(A::SoundDecision,sound_confirm);
                    continue;
                }
                if(sound_return_tab>=0 && sc!=SDL_SCANCODE_F11) {
                    if(sc==SDL_SCANCODE_ESCAPE || sc==SDL_SCANCODE_TAB) activate(A::Back);
                    else if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN) ui_garage_nav(sc==SDL_SCANCODE_UP?-1:1);
                    else if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) ui_garage_adjust(sc==SDL_SCANCODE_LEFT?-1:1);
                    else if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_SPACE) ui_garage_action();
                    else if(sc==SDL_SCANCODE_BACKSPACE) ui_garage_reset_defaults();
                    continue;
                }
                if(garage_open && garage_state.view.open && sc!=SDL_SCANCODE_F11) {
                    using V=GarageView;
                    if(sc==SDL_SCANCODE_ESCAPE || sc==SDL_SCANCODE_V || sc==SDL_SCANCODE_TAB) activate(A::Back);
                    else if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) activate(A::GarageView,sc==SDL_SCANCODE_LEFT?V::Left:V::Right);
                    else if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN) activate(A::GarageView,sc==SDL_SCANCODE_UP?V::Larger:V::Smaller);
                    else if(sc==SDL_SCANCODE_R || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_NORTH)) activate(A::GarageView,V::Reset);
                    else if(sc==SDL_SCANCODE_H || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_WEST)) activate(A::GarageView,V::Labels);
                    else if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_SPACE) activate(A::GarageView,V::Show);
                    continue;
                }
                if(garage_open && garage_tab==0 && !garage_state.naming && sc==SDL_SCANCODE_V &&
                   (pad || !(ev.key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI|SDL_KMOD_ALT)))) {
                    activate(A::GarageView,GarageView::Open);
                    continue;
                }
                if(trim.open && sc!=SDL_SCANCODE_F11) {
                    if(sc==SDL_SCANCODE_ESCAPE || sc==SDL_SCANCODE_F3) activate(A::Back);
                    else if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN || sc==SDL_SCANCODE_TAB)
                        activate(A::SectionHandle,sc==SDL_SCANCODE_TAB?!trim.end:sc==SDL_SCANCODE_DOWN);
                    else if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT)
                        activate(A::SectionNudge,(trim.end?2:1)*(sc==SDL_SCANCODE_LEFT?-1:1));
                    else if(sc==SDL_SCANCODE_SPACE || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_WEST)) activate(A::SectionPlay);
                    else if(sc==SDL_SCANCODE_RETURN) activate(A::SectionStart);
                    continue;
                }
                if(travel_pending) {
                    if(sc==SDL_SCANCODE_BACKSPACE || sc==SDL_SCANCODE_ESCAPE) activate(A::Back);
                    continue;
                }
                if(!modal() && practice.phase()==PracticePhase::SectionFinished) {
                    if(sc==SDL_SCANCODE_ESCAPE) {activate(A::Leave);continue;}
                    if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN || sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT){
                        result_focus=(result_focus+((sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_LEFT)?3:1))%4;
                        continue;
                    }
                    if(sc==SDL_SCANCODE_RETURN || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_SOUTH)){
                        constexpr A choices[]={A::Retry,A::Section,A::Garage,A::Leave};
                        activate(choices[result_focus]); continue;
                    }
                }
                if(studio.editing() && sc!=SDL_SCANCODE_F11) {
                    if(pad && !studio.file_menu && (ev.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ||
                       ev.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) {
                        const int count=int(Scenery::catalog.size());
                        studio.catalog_cursor=(studio.catalog_cursor+count+
                            (ev.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER?-1:1))%count;
                    } else if(pad && !studio.file_menu && ev.gbutton.button==SDL_GAMEPAD_BUTTON_WEST)
                        activate(A::SceneTool,int(SceneTool::Add)+studio.catalog_cursor);
                    else if(ev.type==SDL_EVENT_DROP_FILE && ev.drop.data)
                        studio.drop(path_from_utf8(ev.drop.data),*world,renderer);
                    else if(auto tool=scene_key(sc,key && (ev.key.mod&SDL_KMOD_CTRL)))
                        activate(A::SceneTool,int(*tool));
                    continue;
                }
                if(!modal() && sc==SDL_SCANCODE_F12) { activate(A::SceneStudio);continue; }
                if (pb.active() && sc!=SDL_SCANCODE_F11) {
                    if (auto command=playback_key(sc,pad?ev.gbutton.button:-1))
                        activate(A::PlaybackCommand,int(*command));
                    continue;
                }
                if (journey.screen==Journey::PlaybackMenu && ev.type==SDL_EVENT_DROP_FILE && ev.drop.data) {
                    pb.import_file(path_from_utf8(ev.drop.data),*world);
                    journey.refresh(budget_context(),rider);
                    continue;
                }
                if (journey.screen==Journey::Skins) {
                    if (ev.type==SDL_EVENT_DROP_FILE && ev.drop.data) {
                        journey.skins.import_file(path_from_utf8(ev.drop.data));
                        journey.refresh(budget_context(),rider);
                        continue;
                    }
                    if (key && (ev.key.mod & SDL_KMOD_CTRL) && (sc==SDL_SCANCODE_V || sc==SDL_SCANCODE_R)) {
                        if (sc==SDL_SCANCODE_V) journey.skins.inspect(read_clipboard());
                        else journey.skins.rename(read_clipboard());
                        journey.refresh(budget_context(),rider);
                        continue;
                    }
                }
                if (sc==SDL_SCANCODE_F4 && free_ride() && !route_origin && !journey.open() && !events.overlay() && !journey.garage_origin &&
                    ((routes_open && !prep.editing && !prep.deleting && !prep.renaming) ||
                     (garage_open && !garage_state.naming && !garage_state.styling))) {
                    if (routes_open && !route_entries.empty()) prep.select(route_entries.at(route_cursor).route);
                    activate(A::Friends);
                    continue;
                }
                if (sc==SDL_SCANCODE_F4 && journey.screen==Journey::Room) { activate(A::Back); continue; }
                if (!drawer() && !nav.settings && (free_ride() || journey.online_race || events.ended() ||
                                  time_trial.phase()==TrialPhase::Finished)) {
                    if (sc==SDL_SCANCODE_F4) { activate(A::Friends); continue; }
                    if (sc==SDL_SCANCODE_F2) { activate(A::Playback,1); continue; }
                    if (shift && sc==SDL_SCANCODE_K) { activate(A::Skins); continue; }
                }
                if (sc == SDL_SCANCODE_ESCAPE) {
                    activate(A::Back);
                    continue;
                }
                if (sc == SDL_SCANCODE_F11 || (key && sc == SDL_SCANCODE_RETURN && (ev.key.mod & SDL_KMOD_ALT))) {
                    activate(A::Fullscreen);
                    continue;
                }
                if (journey.open()) {
                    auto& view=journey.view;
                    const bool desktop=view.page.format==JourneyPage::Home;
                    const bool reply=view.page.phone.app==HandsetContent::Chat &&
                        (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT);
                    if ((desktop || reply || journey.screen==Journey::Music) && nav.move_in_grid(sc,int(view.page.rows.size()),&view)) continue;
                    if (sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN)
                        journey.view.move(sc==SDL_SCANCODE_UP?-1:1);
                    if (desktop && (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT)) {
                        journey.view.move(sc==SDL_SCANCODE_LEFT?-1:1);
                        continue;
                    }
                    if (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_PAGEUP) activate(A::JourneyTurn,-1);
                    if (sc==SDL_SCANCODE_RIGHT || sc==SDL_SCANCODE_PAGEDOWN) activate(A::JourneyTurn,1);
                    if (ev.type==SDL_EVENT_MOUSE_WHEEL && ev.wheel.y) {
                        auto& scroll=journey.view.scroll;
                        if (scroll.limit>0) {
                            scroll.by(-ev.wheel.y*72);
                            nav.invalidate();
                        } else activate(A::JourneyTurn,ev.wheel.y>0?-1:1);
                    }
                    if (journey.screen==Journey::Places &&
                        (sc==SDL_SCANCODE_X || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_WEST)))
                        activate(A::HideOffer);
                    if (sc==SDL_SCANCODE_RETURN) activate(A::JourneyPick,journey.view.focus);
                    if (sc==SDL_SCANCODE_I || (sc==SDL_SCANCODE_F2 && journey.screen==Journey::PlaybackMenu) || (sc==SDL_SCANCODE_Q && journey.screen==Journey::Challenge))
                        activate(A::JourneyClose);
                    if (sc==SDL_SCANCODE_TAB && journey.screen==Journey::Challenge && !journey.budget.exchange()) {
                        apply_journey(journey.open_garage(budget_context(),rider,journey.view.focus));
                    }
                    continue;
                }
                if (events.map_open) {
                    auto& city=events.city;
                    if(events.links.open) {
                        auto& l=events.links;
                        if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN || sc==SDL_SCANCODE_TAB)
                            l.cursor=(l.cursor+l.count+(sc==SDL_SCANCODE_UP?-1:1))%l.count;
                        if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_SPACE)
                            activate(A::PickRideLink,l.cursor);
                        else if(sc==SDL_SCANCODE_Y || sc==SDL_SCANCODE_M) activate(A::Back);
                        continue;
                    }
                    if(city.popup!=CityMap::Popup::None) {
                        const bool categories=city.popup==CityMap::Popup::Categories;
                        if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN || sc==SDL_SCANCODE_TAB ||
                           sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT)
                            city.popup_cursor=categories ? city.next_filter(city.popup_cursor,
                                sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_LEFT ? -1 : 1) : 1-city.popup_cursor;
                        if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_SPACE)
                            activate(categories ? A::CityFilterPick : city.popup_cursor?A::Spawn:A::Back,city.popup_cursor);
                        continue;
                    }
                    if (sc==SDL_SCANCODE_Y || sc==SDL_SCANCODE_M) activate(A::Back);
                    else if((sc==SDL_SCANCODE_J || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_SOUTH)) && events.links.count) {
                        if(pad) {
                            const auto old=city.center;
                            const auto zoom=city.zoom;
                            if(events.links.near_rider) city.selected=events.links.selection;
                            if(city.exploring) activate(A::ExploreSelect,events.survey.cursor);
                            else city.command(CityMap::Focus);
                            if(city.center.x!=old.x || city.center.y!=old.y || city.zoom!=zoom) continue;
                        }
                        activate(A::ShowRideLinks);
                    }
                    else if(sc==SDL_SCANCODE_X || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_STICK && city.exploring))
                        activate(A::Explore);
                    else if(city.exploring) {
                        if(sc==SDL_SCANCODE_TAB || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_NORTH))
                            activate(A::ExploreFilter,events.survey.filter+1);
                        else if(sc==SDL_SCANCODE_PAGEUP || sc==SDL_SCANCODE_PAGEDOWN || sc==SDL_SCANCODE_UP ||
                                sc==SDL_SCANCODE_DOWN || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_WEST))
                            activate(A::ExploreStep,sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_PAGEUP?-1:1);
                        else if(sc==SDL_SCANCODE_N || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_START))
                            activate(A::ExploreGuide);
                        else if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_SPACE)
                            activate(A::ExploreSelect,events.survey.cursor);
                        else {
                            city_map_event(city,ev,win_w,win_h);
                            if(city.probe) { events.survey.pick(city,prep.exploration); nav.invalidate(); }
                        }
                    }
                    else if (sc==SDL_SCANCODE_T && free_ride()) activate(A::Maps);
                    else if (sc==SDL_SCANCODE_N || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_START))
                        activate(A::CityMapCommand,CityMap::Navigate);
                    else city_map_event(events.city,ev,win_w,win_h);
                    continue;
                }
                if (events.panel) {
                    if (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT)
                        activate(A::EventTab,events.tab+(sc==SDL_SCANCODE_LEFT?-1:1));
                    if (sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN)
                        activate(A::EventChoice,sc==SDL_SCANCODE_UP?-1:1);
                    if (sc==SDL_SCANCODE_Q || sc==SDL_SCANCODE_E ||
                        (pad && (ev.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || ev.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)))
                        activate(A::EventOption,sc==SDL_SCANCODE_Q || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ? 0:1);
                    if (sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_SPACE) activate(A::EventStart);
                    if (sc==SDL_SCANCODE_J) activate(A::Back);
                    continue;
                }
                if (events.bus.choosing() || (events.bus.active() && !nav.root)) {
                    if (sc==SDL_SCANCODE_UP) activate(A::BusCommand,BusRide::Previous);
                    if (sc==SDL_SCANCODE_DOWN) activate(A::BusCommand,BusRide::Next);
                    if (sc==SDL_SCANCODE_P) paused=!paused;
                    if (!paused && (sc==SDL_SCANCODE_E || sc==SDL_SCANCODE_RETURN || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_SOUTH)))
                        activate(A::BusCommand,BusRide::Action);
                    continue;
                }
                if (prep.editing) {
                    route_editor_event(*prep.editor,ev,win_w,win_h,activate);
                    continue;
                }
                if (prep.renaming || prep.deleting || garage_state.naming) {
                    if (ev.type==SDL_EVENT_TEXT_INPUT && ev.text.text) {
                        if (prep.renaming) prep.input=clean_loadout_name(prep.input+ev.text.text);
                        else if (garage_state.naming) garage_state.append(ev.text.text);
                    } else if (ev.type==SDL_EVENT_KEY_DOWN && ev.key.scancode==SDL_SCANCODE_BACKSPACE) {
                        if (prep.renaming) prep.erase();
                        else if (garage_state.naming) garage_state.erase();
                    } else if (sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_KP_ENTER) {
                        if (garage_state.naming) garage_command(GarageState::confirm);
                        else activate(prep.renaming ? A::RouteRename : A::RouteDelete,1);
                    }
                    continue;
                }
                if(nav.root && !drawer() && (nav.section==SettingsPage::Guide || nav.section==SettingsPage::About)) {
                    const bool prev=sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_PAGEUP || (sc==SDL_SCANCODE_TAB && shift) ||
                        (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
                    const bool next=sc==SDL_SCANCODE_RIGHT || sc==SDL_SCANCODE_PAGEDOWN || sc==SDL_SCANCODE_TAB ||
                        (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
                    const int dy=win_w/hud_scale(win_w,win_h)<744?3:1;
                    if(prev || next) activate(A::GuideTopic,nav.section_row+(prev?-1:1));
                    else if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN)
                        activate(A::GuideTopic,nav.section_row+(sc==SDL_SCANCODE_UP?-dy:dy));
                    else if(ev.type==SDL_EVENT_MOUSE_WHEEL && ev.wheel.y)
                        activate(A::GuideTopic,nav.section_row+(ev.wheel.y>0?-1:1));
                    else if(sc==SDL_SCANCODE_HOME || sc==SDL_SCANCODE_END) activate(A::GuideTopic,sc==SDL_SCANCODE_HOME?0:guide_chapters-1);
                    else if((sc==SDL_SCANCODE_SPACE || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_WEST)) &&
                        nav.section==SettingsPage::Guide && nav.section_row==0) activate(A::Shortcuts);
                    else if(sc==SDL_SCANCODE_RETURN) activate(A::GuideVisit);
                    continue;
                }
                if(nav.root && !drawer() && nav.section==SettingsPage::Honors) {
                    const float scale=hud_scale(win_w,win_h);
                    const int cols=Honors::columns(win_w/scale);
                    const int page=cols*Honors::rows(win_w/scale,win_h/scale);
                    if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) honors.move(sc==SDL_SCANCODE_LEFT?-1:1);
                    if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN) honors.move(sc==SDL_SCANCODE_UP?-cols:cols);
                    if(sc==SDL_SCANCODE_PAGEUP || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) honors.move(-page);
                    if(sc==SDL_SCANCODE_PAGEDOWN || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) honors.move(page);
                    if(ev.type==SDL_EVENT_MOUSE_WHEEL && ev.wheel.y) honors.move(ev.wheel.y>0?-cols:cols);
                    if(sc==SDL_SCANCODE_H || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_NORTH)) activate(A::HonorNotice);
                    if(sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_SPACE) activate(A::HonorVisit);
                    continue;
                }
                if(nav.root && !drawer() && nav.section==SettingsPage::RideLog) {
                    if(sc==SDL_SCANCODE_RETURN) activate(A::Honors);
                    if(sc==SDL_SCANCODE_RIGHT || sc==SDL_SCANCODE_PAGEDOWN) activate(A::LogPage,1);
                    if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_PAGEUP) activate(A::LogPage,-1);
                    if(ev.type==SDL_EVENT_MOUSE_WHEEL && ev.wheel.y) activate(A::LogPage,ev.wheel.y>0?-1:1);
                    continue;
                }
                if (free_ride() && !nav.settings && (!drawer() || routes_open) &&
                    (sc==SDL_SCANCODE_I || sc==SDL_SCANCODE_Q)) {
                    activate(sc==SDL_SCANCODE_Q?A::Challenges:shift?A::Story:A::Phone);
                    continue;
                }
                if (nav.root && !drawer()) {
                    if (!key && !pad)
                        continue;
                    if(nav.section==SettingsPage::Environment && !sky_locked()) {
                        const bool prev=pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
                        if(sc==SDL_SCANCODE_TAB || prev || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) {
                            const auto& presets=HudEnvironment::presets;
                            const int minute=int(ride_sky.minute);
                            const auto first=std::begin(presets),last=std::end(presets);
                            auto pick=std::upper_bound(first,last,minute);
                            if(prev || shift) {
                                pick=std::lower_bound(first,last,minute);
                                if(pick==first) pick=last;
                                --pick;
                            }
                            activate(A::TimePreset,pick==last?*first:*pick);
                            continue;
                        }
                    }
                    if(nav.section==SettingsPage::Graphics || nav.section==SettingsPage::Controls) {
                        const bool prev=pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
                        if(sc==SDL_SCANCODE_TAB || prev || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) {
                            const bool display=nav.section==SettingsPage::Graphics;
                            activate(display?A::GraphicsTab:A::ControlsTab,
                                (display?nav.graphics_tab:nav.controls_tab)+(prev || shift?-1:1));
                            continue;
                        }
                        if(nav.section==SettingsPage::Graphics && nav.graphics_tab==2 &&
                           (sc==SDL_SCANCODE_SPACE || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_WEST))) {
                            activate(A::CompareEffect);
                            continue;
                        }
                    }
                    const auto entries = ride_menu(nav_state());
                    int n = int(entries.size());
                    int& focus = nav.focus();
                    focus = std::clamp(focus, 0, n - 1);
                    if(free_ride() && !nav.settings && (!nav.nested() || nav.section==SettingsPage::Create ||
                       (nav.section==SettingsPage::RideTools && (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT))) &&
                       nav.move_in_grid(sc,n)) continue;
                    if (sc == SDL_SCANCODE_UP)
                        focus = (focus + n - 1) % n;
                    else if (sc == SDL_SCANCODE_DOWN)
                        focus = (focus + 1) % n;
                    else if ((nav.settings || nav.section==SettingsPage::Works || nav.section==SettingsPage::Library) &&
                             (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT)) {
                        const auto a=entries[focus].action;
                        if(nav.adjustable(a))
                            activate(a,sc==SDL_SCANCODE_LEFT?-1:1);
                        else if(!nav.nested() || nav.section==SettingsPage::Bindings)
                            nav.move_in_grid(sc,n);
                    }
                    else if (sc == SDL_SCANCODE_HOME)
                        focus = 0;
                    else if (sc == SDL_SCANCODE_END)
                        focus = n - 1;
                    else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_SPACE)
                        activate(entries[focus].action);
                    else if (!nav.settings) {
                        if (free_ride() && (sc == SDL_SCANCODE_M || sc == SDL_SCANCODE_Y))
                            activate(A::CityMapOpen,sc==SDL_SCANCODE_M?-1:0);
                        else if (free_ride() && sc==SDL_SCANCODE_J) activate(A::Activities);
                        else if (free_ride() && sc==SDL_SCANCODE_F12 && !sky_locked()) activate(A::SceneStudio);
                        else if ((free_ride() || practice.is_section_drill()) && sc == SDL_SCANCODE_TAB)
                            activate(A::Garage);
                        else if (free_ride() && sc == SDL_SCANCODE_L)
                            activate(A::Routes);
                        else if (sc == SDL_SCANCODE_R && !free_ride() && time_trial.phase() != TrialPhase::Workshop)
                            activate(A::Retry);
                        else if (free_ride() && sc == SDL_SCANCODE_Z)
                            activate(A::Rewind);
                        else if ((free_ride() || practice.is_section_drill()) && sc == SDL_SCANCODE_F3)
                            activate(A::Section);
                        else if (sc == SDL_SCANCODE_C &&
                                 (free_ride() || time_trial.phase() == TrialPhase::Workshop))
                            activate(shift ? A::Undo : A::Place);
                    }
                    continue;
                }
                const bool available = free_ride() || (time_trial.phase() == TrialPhase::Finished && !journey.prior);
                if (!maps_open && !garage_open && available &&
                    (sc==SDL_SCANCODE_J || (pad && routes_open && ev.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER))) {
                    activate(A::Activities);
                    continue;
                }
                if (!modal() && (sc==SDL_SCANCODE_Y || sc==SDL_SCANCODE_M)) { activate(A::CityMapOpen,sc==SDL_SCANCODE_M?-1:0); continue; }
                if (free_ride() && !modal() && (sc==SDL_SCANCODE_E ||
                    (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_SOUTH && (events.bus.nearby(rider.position)>=0 ||
                        nearby_venue(world->campus(),rider.position,rider.speed))))) {
                    if (events.bus.nearby(rider.position)<0 && nearby_venue(world->campus(),rider.position,rider.speed))
                        activate(A::Venue);
                    else activate(A::BusCommand,BusRide::Action);
                    continue;
                }
                if (events.ended()) {
                    if (sc==SDL_SCANCODE_RETURN || sc==SDL_SCANCODE_R || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_SOUTH))
                        activate(A::Retry);
                    continue;
                }
                if (events.session.running() && (sc==SDL_SCANCODE_F || sc==SDL_SCANCODE_BACKSPACE)) {
                    activate(A::EventRecover);
                    continue;
                }
                if (routes_open && (sc==SDL_SCANCODE_S || (pad && ev.gbutton.button==SDL_GAMEPAD_BUTTON_RIGHT_STICK))) {
                    activate(A::SpeedChallenge);
                    continue;
                }
                if (routes_open && sc==SDL_SCANCODE_N && prep.available) {
                    activate(A::OpenEditor);
                    continue;
                }
                if (!modal() && time_trial.phase()==TrialPhase::Finished) {
                    if (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) {
                        activate(A::ResultPage,sc==SDL_SCANCODE_LEFT ? -1 : 1);
                        continue;
                    }
                    if (sc==SDL_SCANCODE_RETURN) {
                        activate(A::Retry);
                        continue;
                    }
                }
                if(garage_open && journey.garage_origin && !garage_state.styling &&
                   ((sc==SDL_SCANCODE_Q && journey.garage_origin->screen==Journey::Challenge) ||
                    (sc==SDL_SCANCODE_F4 && journey.garage_origin->screen==Journey::Room))) {
                    activate(A::Back);
                    continue;
                }
                if(maps_open && (sc==SDL_SCANCODE_M || sc==SDL_SCANCODE_T)) { activate(A::Back); continue; }
                if (sc == SDL_SCANCODE_TAB ||
                    sc == SDL_SCANCODE_L) {
                    if (!available && !(sc==SDL_SCANCODE_TAB && practice.is_section_drill()))
                        show_toast("请先从菜单退出当前活动");
                    else
                        activate(sc == SDL_SCANCODE_TAB ? A::Garage : A::Routes);
                    continue;
                }
                if (routes_open || maps_open) {
                    if(routes_open && key && (ev.key.mod&(SDL_KMOD_CTRL|SDL_KMOD_GUI)) &&
                        (sc==SDL_SCANCODE_C || sc==SDL_SCANCODE_V)) {
                        activate(sc==SDL_SCANCODE_C?A::RouteCopy:A::RoutePaste);
                        continue;
                    }
                    int& cursor = maps_open ? map_cursor : route_cursor;
                    const int n = maps_open ? int(catalog.size()) : int(route_entries.size());
                    if (n > 0) {
                        if(maps_open && (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT))
                            cursor=(cursor+n+(sc==SDL_SCANCODE_LEFT?-1:1))%n;
                        if (sc == SDL_SCANCODE_UP)
                            cursor = (cursor + n - 1) % n;
                        if (sc == SDL_SCANCODE_DOWN)
                            cursor = (cursor + 1) % n;
                        if (ev.type == SDL_EVENT_MOUSE_WHEEL)
                            cursor = std::clamp(cursor - (ev.wheel.y > 0 ? 1 : -1), 0, n - 1);
                        if (sc == SDL_SCANCODE_HOME)
                            cursor = 0;
                        if (sc == SDL_SCANCODE_END)
                            cursor = n - 1;
                        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_SPACE)
                            activate(A::Select, cursor);
                        if (routes_open && sc==SDL_SCANCODE_LEFT) activate(A::Direction);
                        if (routes_open && sc==SDL_SCANCODE_RIGHT) activate(A::Laps);
                        if (routes_open && sc == SDL_SCANCODE_DELETE)
                            activate(A::RouteDelete);
                        if (routes_open && sc == SDL_SCANCODE_F2)
                            activate(A::RouteRename);
                        if (routes_open && sc == SDL_SCANCODE_E && !route_entries[cursor].route.waypoints.empty())
                            activate(A::OpenEditor,1);
                        if (routes_open && !route_origin) prep.select(route_entries[cursor].route);
                    }
                    continue;
                }
                if ((sc==SDL_SCANCODE_COMMA || sc==SDL_SCANCODE_PERIOD) && can_shift()) {
                    activate(A::ShiftCog,sc==SDL_SCANCODE_COMMA?1:2);
                    continue;
                }
                if(garage_open && garage_tab==0 && !garage_state.styling && !garage_state.in_library && key &&
                   (ev.key.mod & (SDL_KMOD_CTRL|SDL_KMOD_GUI)) && (sc==SDL_SCANCODE_Z || sc==SDL_SCANCODE_Y)) {
                    const bool undo=sc==SDL_SCANCODE_Z && !shift;
                    if(garage_state.editing(driving_tuning)) garage_command(undo?GarageState::asm_undo:GarageState::asm_redo);
                    else garage_command(undo?GarageState::undo_setup:GarageState::redo_setup);
                    continue;
                }
                if (garage_open && garage_state.styling) {
                    auto& row=garage_state.style_row;
                    if (sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN)
                        row=(row+(sc==SDL_SCANCODE_UP?5:1))%6;
                    if (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) {
                        int step=sc==SDL_SCANCODE_LEFT?-1:1;
                        if (row==5) garage_state.pending_paint=cycle_bike_paint(garage_state.pending_paint,step);
                        else activate(A::Style,(row+1)*step);
                    }
                    if (sc==SDL_SCANCODE_Q) activate(A::Style,GarageState::rotate_left);
                    if (sc==SDL_SCANCODE_E) activate(A::Style,GarageState::rotate_right);
                    if (sc==SDL_SCANCODE_RETURN) activate(A::Style,GarageState::apply_style);
                    continue;
                }
                if (garage_open) {
                    if (sc==SDL_SCANCODE_K && shift) { activate(A::Skins); continue; }
                    if(garage_tab==0 && garage_state.in_library && key && (ev.key.mod&(SDL_KMOD_CTRL|SDL_KMOD_GUI))
                       && (sc==SDL_SCANCODE_C || sc==SDL_SCANCODE_V)) {
                        garage_command(sc==SDL_SCANCODE_C?GarageState::copy_setup:GarageState::paste_setup);
                        continue;
                    }
                    if (garage_tab==0 && sc==SDL_SCANCODE_T) {
                        activate(A::GarageCommand,GarageState::test_section);
                        continue;
                    }
                    if(garage_tab==0) {
                        using G=GarageState;
                        if(sc==SDL_SCANCODE_X && !garage_state.editing(driving_tuning)) {garage_command(G::asm_open);continue;}
                        if(garage_state.editing(driving_tuning)) {
                            const bool motor=active_vehicle==VehicleId::Trail;
                            if(sc>=SDL_SCANCODE_1 && sc<=(motor?SDL_SCANCODE_1+G::trail_pages-1:SDL_SCANCODE_3)){
                                garage_command((motor?G::asm_trail_page:G::asm_road)+(sc-SDL_SCANCODE_1));continue;
                            }
                            if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN) {
                                garage_state.step_editor_focus(motor,sc==SDL_SCANCODE_UP?-1:1);continue;
                            }
                            if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) {
                                garage_command(garage_state.editor_control_command(motor,sc==SDL_SCANCODE_LEFT?-1:1));continue;
                            }
                            if(sc==SDL_SCANCODE_DELETE) {
                                if(const int cmd=garage_state.editor_delete_command(motor); cmd>=0) garage_command(cmd);
                                continue;
                            }
                            if(sc==SDL_SCANCODE_S){garage_command(G::asm_save_copy);continue;}
                            if(sc==SDL_SCANCODE_Z || sc==SDL_SCANCODE_Y){garage_command(sc==SDL_SCANCODE_Z?G::asm_undo:G::asm_redo);continue;}
                            if(sc==SDL_SCANCODE_RETURN){garage_command(G::asm_install);continue;}
                            if(sc==SDL_SCANCODE_LEFTBRACKET || sc==SDL_SCANCODE_RIGHTBRACKET) {
                                const int page=(garage_tab+(sc==SDL_SCANCODE_LEFTBRACKET?3:1))%4;
                                activate(page==3?A::Skins:A::Tab,page==3?0:page);
                            }
                            continue;
                        }
                    }
                    if (garage_tab==0 && !garage_state.in_library && (sc==SDL_SCANCODE_F2 ||
                        (sc==SDL_SCANCODE_RETURN && garage_slot==6))) { activate(A::Style); continue; }
                    if (sc == SDL_SCANCODE_LEFTBRACKET || sc == SDL_SCANCODE_RIGHTBRACKET) {
                        const int page=(garage_tab+(sc==SDL_SCANCODE_LEFTBRACKET?3:1))%4;
                        activate(page==3?A::Skins:A::Tab,page==3?0:page);
                    } else if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN)
                        ui_garage_nav(sc == SDL_SCANCODE_UP ? -1 : 1);
                    else if (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT)
                        ui_garage_adjust(sc == SDL_SCANCODE_LEFT ? -1 : 1);
                    else if ((sc == SDL_SCANCODE_Q || sc == SDL_SCANCODE_E) && garage_tab == 0)
                        activate(A::Budget, sc == SDL_SCANCODE_Q ? -1 : 1);
                    else if (sc == SDL_SCANCODE_RETURN)
                        ui_garage_action();
                    else if (sc == SDL_SCANCODE_BACKSPACE && garage_tab)
                        ui_garage_reset_defaults();
                    else if (garage_tab == 0) {
                        if (sc == SDL_SCANCODE_BACKSPACE) garage_command(GarageState::library_page);
                        if (sc == SDL_SCANCODE_F2 && garage_state.in_library) garage_command(GarageState::rename);
                        if (sc == SDL_SCANCODE_S && garage_state.in_library) garage_command(GarageState::save);
                        if (sc == SDL_SCANCODE_B && !garage_state.in_library) garage_command(GarageState::personal_best);
                        if (sc == SDL_SCANCODE_A) garage_command(GarageState::rebalance);
                    }
                    continue;
                }
                if (pad && sc == SDL_SCANCODE_UP) {
                    activate(A::Place);
                    continue;
                }
                if (pad && sc == SDL_SCANCODE_DOWN) {
                    activate(A::Undo);
                    continue;
                }
                if (pad && sc == SDL_SCANCODE_RIGHT) {
                    activate(A::Mode);
                    continue;
                }
                if (pad && sc == SDL_SCANCODE_LEFT) {
                    activate(A::QuickRain);
                    continue;
                }
                // A connected rider can be auto-paused by focus loss. Always allow
                // resuming that local pause, without letting P pause a live room.
                if (journey.friends.active() && (sc==SDL_SCANCODE_F1 || (sc==SDL_SCANCODE_P && !paused))) continue;
                if (sc == SDL_SCANCODE_P) {
                    paused = !paused;
                    actions.release_all();
                    continue;
                }
                if (sc == SDL_SCANCODE_B && shift) {
                    activate(A::Bell);
                    continue;
                }
                if (sc == SDL_SCANCODE_H) {
                    hud_visible = !hud_visible;
                    nav.invalidate();
                    continue;
                }
                if (sc == SDL_SCANCODE_V) {
                    activate(A::Camera);
                    continue;
                }
                if (sc == SDL_SCANCODE_U) {
                    activate(A::Mute);
                    show_toast(audio.is_muted() ? "已静音" : "声音已开启");
                    continue;
                }
                if (sc == SDL_SCANCODE_O) {
                    activate(A::Ghost);
                    show_toast(ghost_enabled ? "影子已开启" : "影子已关闭");
                    continue;
                }
                if (sc == SDL_SCANCODE_R) {
                    activate(A::Retry);
                    continue;
                }
                if (sc == SDL_SCANCODE_C) {
                    activate(shift ? A::Undo : A::Place);
                    continue;
                }
                if (sc == SDL_SCANCODE_RETURN) {
                    activate(A::Start);
                    continue;
                }
                if (sc == SDL_SCANCODE_Z) {
                    activate(A::Rewind);
                    continue;
                }
                if (sc == SDL_SCANCODE_F3) {
                    activate(A::Section);
                    continue;
                }
                if (sc == SDL_SCANCODE_F4 || sc == SDL_SCANCODE_F2) {
                    if(practice.is_section_drill()) show_toast("请在暂停菜单中调整练习区间");
                    continue;
                }
                if (!available && sc == SDL_SCANCODE_F1) {
                    show_toast("请先退出当前活动再换车或换件");
                    continue;
                }
                if (sc == SDL_SCANCODE_F1) {
                    switch_vehicle(active_vehicle == VehicleId::Bike ? VehicleId::Trail : VehicleId::Bike);
                    continue;
                }
                if (key && sc == SDL_SCANCODE_BACKSPACE && map_loader.state() == AsyncLoadState::Loading) {
                    if(visiting && !journey.friends.active()) {show_toast("正在离开临时地图");continue;}
                    map_loader.cancel();
                    show_toast("已取消加载");
                    continue;
                }
                if (!modal() && !paused && scripted_inputs.empty()) {
                    const auto stamp = ev.common.timestamp;
                    const double age_ms = stamp && stamp < frame_ns ? (frame_ns - stamp) * 1e-6 : 0.;
                    actions.handle_event(ev, std::max(0., elapsed_ms - age_ms), win_w, win_h, params);
                }
            }

            if (!garage_open) journey.garage_origin.reset();
            if (!routes_open) route_origin.reset();
            if(works.poll() && nav.section==SettingsPage::Works && !drawer()) {
                nav.focus()=std::clamp(nav.focus(),0,int(ride_menu(nav_state()).size())-1);
                nav.invalidate();
            }
            if(refresh_works && !drawer() && nav.section==SettingsPage::Works && !works.view.loading) {
                refresh_works=false;
                works.scan(save_dir,library.maps(),local_enabled,journey.skins,audio.all_sources());
            }
            if(!routes_open && !prep.from_routes && personal_routes) {
                personal_routes=drawing_from_workshop=false;
                refresh_route_list();
            }
            if (!nav.root && !drawer() && !journey.garage_origin) phone_app.reset();
            if (!journey.open() && !journey.garage_origin && !route_origin && !events.map_open && !maps_open && !pb.active()) journey_origin.reset();
            if(events.from_map && !events.panel && !routes_open && !prep.from_routes && !journey_origin)
                events.from_map.reset();
            if (events.map_open && free_ride() && events.city.ready_to_navigate(SDL_GetTicksNS()))
                activate(A::CityMapCommand,CityMap::Navigate);
            const bool typing = prep.renaming || garage_state.naming ||
                                (journey.screen==Journey::Music && music.editing());
            if (typing != SDL_TextInputActive(window)) {
                if (typing) SDL_StartTextInput(window);
                else SDL_StopTextInput(window);
            }
            const bool allow_scene=!visiting && !events.busy() && time_trial.phase()==TrialPhase::FreeRide &&
                                   !sky_locked() && !pb.active();
            studio.sync(allow_scene,*world,rider,renderer);
            const bool sky_free=free_ride() && !sky_locked() && !pb.active();
            const auto race_sky=room.active()?room.environment():sky_locked()?standard_sky(is_rain):ride_sky.at_start();
            auto current_sky=[&] {
                if (practice.phase()!=PracticePhase::Off) {
                    if(time_trial.phase()==TrialPhase::ResultPractice)
                        if(const auto recorded=practice.timed_sky()) return *recorded;
                    const auto* tick=practice.phase()==PracticePhase::LeadInReplay ?
                        practice.recorded_tick_at_cursor() : practice.anchored_takeover_tick();
                    if (tick && tick->sky) return *tick->sky;
                }
                if (sky_free) return ride_sky.sample();
                auto fixed=race_sky;
                if(!room.active() || journey.online_race) fixed.wind_clock=time_trial.elapsed_ms()/1000.;
                return fixed.sample();
            };
            auto sky_frame=current_sky();
            WeatherParams weather=sky_frame.road(params);
            is_rain=weather.rain;
            auto advance_sky=[&] {
                if (sky_free) ride_sky.advance(params.clock.physics_step);
                sky_frame=current_sky();
                if (!traffic_racing && !pb.active() && practice.phase()==PracticePhase::Off)
                    traffic.sync_events(free_traffic_time(sim_ticks+1),
                        !room.active() && journey.phone.active() ? journey.phone.exact_minute() : sky_frame.minute);
                weather=sky_frame.road(params);
                is_rain=weather.rain;
            };
            auto handle_trial_event = [&](const TrialStepEvent& tev) {
                if (tev.countdown_tick) audio.play_countdown(false);
                if (tev.go_signal) audio.play_countdown(true);
                if (tev.gate_crossed && local_timed_ride()) trim.crossing(tev.gate_index,sim_ticks);
                if (tev.gate_crossed && !tev.finished) audio.play_gate();
                if (tev.finished) {
                    if (time_trial.team() && !active_cost(budget_class).illegal &&
                        events.pack.rank(rider,time_trial.next_gate(),true,time_trial.elapsed_ms())==1) {
                        ++profile.team_wins[events.win_id(time_trial.active_route(),active_vehicle,events.pack_difficulty)];
                        persist_profile();
                        sync_honors(false);
                    }
                    if(track_journal && !time_trial.team() && !time_trial.isolated() && time_trial.last_record()) {
                        const auto* c=prep.official(time_trial.active_route());
                        const auto* m=c && c->awards_medals() ? &c->targets(active_vehicle) : nullptr;
                        const auto ms=time_trial.last_record()->time_ms;
                        const bool eligible=m && m->accepts(ms) && !active_cost(budget_class).illegal;
                        journal.finish(eligible && ms<=m->gold_ms,eligible && ms<=m->author_ms);
                    }
                    save_journal();
                    audio.play_finish(tev.new_pb);
                    if (journey.budget.active() && time_trial.last_record())
                        journey.result=journey.budget.finish(*time_trial.last_record());
                    else if (!time_trial.isolated()) prep.select(time_trial.active_route());
                    prep.split_page = 0;
                    if (local_timed_ride() && time_trial.can_practice_result())
                        trim.review(*time_trial.last_record());
                    actions.release_all();
                    toast_text.clear();
                    if (const auto* result=time_trial.speed_result(); result && !time_trial.isolated() &&
                        collect_speed(events.progress,*result,false)) save_activity();
                    if (tev.pb_save_failed)
                        std::cerr << "[RACE] Personal best not saved\n";
                }
            };

            const bool racing_now=time_trial.phase()==TrialPhase::Countdown ||
                time_trial.phase()==TrialPhase::Racing || time_trial.phase()==TrialPhase::Finished ||
                time_trial.phase()==TrialPhase::ResultPractice;
            double room_seconds=free_traffic_time(sim_ticks);
            const auto generation=traffic.generation();
            const bool sharing=!racing_now && room.active() && room.sync_traffic(traffic,rider,room_seconds);
            if (sharing) {
                free_traffic_offset=room_seconds-sim_ticks*params.clock.physics_step;
                if (generation!=traffic.generation()) {
                    time_trial.set_traffic_density(traffic.density());
                    practice.clear_history();
                }
            } else if (racing_now!=traffic_racing || reset_traffic || shared_traffic) {
                seed_traffic(racing_now,sim_ticks*params.clock.physics_step);
            }
            shared_traffic=sharing;
            traffic_racing=racing_now;
            reset_traffic=false;
            // Environment settings are nested inside the home menu. Its
            // existing card and the course list must use the same PB class.
            if(nav.root && !nav.settings && !nav.nested() && !drawer() && free_ride() &&
               listed_standings!=standings_key()) refresh_route_list();
            if (!time_trial.team() && !events.pack.poses().empty()) events.pack.clear();
            if (!free_ride() && !practice.is_section_drill() && events.city.destination) {
                events.city.clear_destination();
                events.navigation.stop();
            }
            if (journey.online_race) {
                online.poses=room.poses();
                online.chasing=chasing;
                online.collision=room.collision();
                for (auto [seat,impulse]:room.take_contacts())
                    if (online.collision && time_trial.phase()==TrialPhase::Racing && !room.locked())
                        online.impulse(rider,seat,impulse,sim_ticks*params.clock.step_ms);
            } else online.poses={};
            if (pb.manual() && (!free_ride() || journey.friends.active() || story.running()))
                show_toast(pb.end_manual()?"已保存自由骑行回放":"录制未能保存");
            const bool frozen = practice.phase()==PracticePhase::SectionFinished || (!journey.online_race && (paused || modal())) || events.ended() || time_trial.phase()==TrialPhase::Finished;
            if(time_trial.phase()==TrialPhase::Countdown) events.discoveries=0;
            auto explore_step=[&](Vec3 from,bool timed) {
                if (!local_discovery() || (timed && time_trial.isolated())) {
                    prep.exploration.reset();
                    return;
                }
                if(!timed) discovery_cooldown-=params.clock.physics_step;
                const auto* watched=timed ? nullptr : events.road.target(events.city,prep.exploration);
                const auto hit=prep.exploration.step(from,rider.position,sim_ticks,events.progress,watched);
                if(watched) {
                    if(hit.next==watched->gates.size()) {
                        events.city.clear_destination();
                        events.navigation.stop();
                        events.road={};
                        const bool announce=hit.first_visit && journal.notices && discovery_cooldown<=0;
                        show_toast((announce ? "新发现  " : "已骑完  ")+watched->name,2,true);
                        if(announce) discovery_cooldown=18;
                        audio.play(SoundSlot::Ping);
                    } else guide_road(hit.next);
                }
                if(!hit.last) return;
                if(timed) {
                    events.discoveries+=hit.added;
                    events.discoveries_pending=true;
                    return;
                }
                save_activity();
                if(journal.notices && journal.latest.empty() && discovery_cooldown<=0 &&
                   toast_timer<=0 && !events.city.destination) {
                    ride_notice("发现"+hit.last->name,Notice::Discovery);
                    discovery_cooldown=18;
                }
            };
            if (frozen || modal()) actions.release_all();
            else actions.check_pad_neutral(params);
            if (!rider.has_terrain_contact || rider.vehicle != rider_feedback.vehicle ||
                (practice.phase()==PracticePhase::LeadInReplay && !camera.current().initialized))
                rider_feedback = {};
            auto recover_ride=[&](bool timed=false) {
                if (!rider.hazard) return false;
                const bool water=*rider.hazard=="water";
                if (!time_trial.recover_hazard(rider,*world,params,timed)) return false;
                if (time_trial.phase()==TrialPhase::Racing) practice.clear_history();
                if (task==Check::Hazard) {
                    if (recovered_tick>=0 || water!=(world->campus()=="tai-tam-tuk") || rider.speed!=0)
                        throw std::runtime_error("Unexpected or repeated hazard recovery");
                    recovered_tick=sim_ticks;
                    if (!capture_dir.empty()) ui_check.capture=(fs::path(capture_dir)/"returned.bmp").string();
                }
                camera.reset();
                rider_feedback = {};
                tire_effects.reset();
                audio.play(water?SoundSlot::Splash:SoundSlot::Hazard);
                show_toast(std::string(water?"落水":"冲出山路")+
                    (timed && time_trial.phase()==TrialPhase::Racing?
                        (time_trial.speed_result()?"，保速中断  +2 秒":"，已返回赛道  +2 秒"):"，已返回安全路段"),2.2);
                return true;
            };
            // Measure from the first consumed input to render_frame's return.
            // This deliberately excludes hardware polling and display scanout.
            PerformanceCheck::Clock::time_point input_start{};
            // The host's menu freezes their controls, while visitors continue
            // riding. Advance the same solver and keep contact feedback local.
            if (frozen && sharing && room.seat()==0 && traffic.density()) {
                const double dt=params.clock.physics_step;
                parked_time+=frame_dt;
                parked.position=rider.position;
                parked.vehicle=rider.vehicle;
                parked.heading=rider.heading;
                parked.traffic.bind(traffic.generation());
                rider.traffic.bind(traffic.generation());
                auto exchange_world=[&] {
                    using std::swap;
                    swap(parked.traffic.active,rider.traffic.active);
                    swap(parked.traffic.bodies,rider.traffic.bodies);
                    swap(parked.traffic.work,rider.traffic.work);
                    swap(parked.traffic.objects,rider.traffic.objects);
                    swap(parked.traffic.region,rider.traffic.region);
                };
                exchange_world();
                while (parked_time>=dt) {
                    room.observe_traffic(traffic);
                    parked.speed=parked.lateral_speed=parked.yaw_rate=0;
                    double x=parked.position.x,z=parked.position.z;
                    const double t=free_traffic_time(sim_ticks);
                    traffic.sync_events(t+dt,sky_frame.minute);
                    traffic.advance_free(t,parked,*world);
                    traffic.resolve(parked,x,z,t+dt,*world,params,[](double,double){return false;});
                    free_traffic_offset+=dt;
                    parked_time-=dt;
                }
                exchange_world();
            } else parked_time=0;
            if (!frozen) {
                if (!scripted_inputs.empty()) {
                    // One initial physics tick shifts the capture phase by half a
                    // render interval. All subsequent frames still advance two ticks.
                    const int steps=script_midpoints && sim_ticks==0 ? 1 : 2;
                    for (int k = 0; k < steps; ++k) {
                        advance_sky();
                        if (perf.trace && k==0) input_start=PerformanceCheck::Clock::now();
                        const DriveInput in = (static_cast<std::size_t>(sim_ticks) < scripted_inputs.size())
                            ? scripted_inputs[static_cast<std::size_t>(sim_ticks)]
                            : DriveInput{};
                        const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                        const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                        const bool pre_had_puddle = rider.in_puddle;
                        const double pre_speed = rider.speed;
                        const bool splash=capture_sound && !rider.in_puddle && rider.speed>params.surface_physics.puddle_splash_min_speed;
                        move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode,
                                     true, *world, params, &traffic, traffic_racing ?
                                     race_traffic_time()+params.clock.physics_step : clock_sec+params.clock.physics_step);
                        recover_ride();
                        if(splash && rider.in_puddle) audio.play(SoundSlot::Splash);
                        rider_feedback.step(rider, params);
                        tire_effects.step(params.clock.physics_step, rider, *world, is_rain);
                        if (puddle_trace.is_open()) {
                            puddle_trace.record(sim_ticks + 1, params, ride_sky, sky_frame, weather, rider, *world,
                                                pre_had_puddle, pre_speed, tire_effects);
                        }
                        ++sim_ticks;
                    }
                } else {
                    accumulator += frame_dt;
                    const auto& practice_ctx=practice_setup.key(world->campus(),active_vehicle,ride_sky.mode,ride_mode,
                                                                  active_parts_ref(),driving_tuning);
                    while (accumulator >= params.clock.physics_step) {
                        if (sharing) room.observe_traffic(traffic);
                        advance_sky();
                        const double sample_ms = elapsed_ms - (accumulator - params.clock.physics_step) * 1000.;
                        const DriveInput in = endurance.enabled()
                            ? endurance.next(rider,params.clock.physics_step,[&](const auto& route){
                                place_rider_at_route_start(rider,camera,params,*world,route,active_parts_ref(),driving_tuning,active_vehicle);
                                practice.clear_history();
                                tire_effects.reset();
                            }) : actions.sample(sample_ms, sim_ticks, params);
                        if(first_ride && (in.gas || in.sprint)) first_ride=false;
                        if(verify_controller) controller.observe(in);
                        const Vec3 prev_pos = rider.position;
                        const double previous_travel=rider.travel;
                        auto record_ride=[&](RideJournal::Mode mode) {
                            if(track_journal) journal.ride(mode,rider.travel-previous_travel,params.clock.physics_step,
                                                          rider.speed,free_traffic_time(sim_ticks));
                        };
                        ride_pose.before_step(rider);
                        const bool pre_had_puddle = rider.in_puddle;
                        const double pre_speed = rider.speed;
                        const bool splash = !rider.in_puddle && rider.speed > params.surface_physics.puddle_splash_min_speed;
                        if (events.bus.active()) {
                            traffic.step_objects(rider,prev_pos.x,prev_pos.z,free_traffic_time(sim_ticks+1),*world,params,false);
                            events.bus.tick(params.clock.physics_step);
                            passenger_pose();
                        } else if (events.session.running()) {
                            if (events.session.countdown())
                                traffic.step_objects(rider,prev_pos.x,prev_pos.z,free_traffic_time(sim_ticks+1),*world,params,false);
                            if (!events.session.countdown()) {
                                const double clock=sim_ticks*params.clock.physics_step;
                                move_cyclist(rider,in,params.clock.physics_step,false,clock,clock*1000,weather,ride_mode,
                                    true,*world,params,&traffic,free_traffic_time(sim_ticks+1));
                                record_ride(RideJournal::Race);
                            }
                            if (recover_ride() || events.session.countdown() || story.task()=="courier")
                                prep.exploration.reset();
                            else explore_step(prev_pos,true);
                            auto& progress=story.task()=="courier"?journey.story_progress:events.progress;
                            auto event=events.session.step(params.clock.physics_step,rider,*world,progress,events.network(prep));
                            if (event.countdown_tick) audio.play_countdown(false);
                            if (event.go) audio.play_countdown(true);
                            if (event.penalty_sec>0) {
                                audio.play(SoundSlot::Hazard);
                                show_toast(event.penalty_sec>2?"发生碰撞，扣除 3 秒":"剧烈颠簸，扣除 1.5 秒",1.4);
                            }
                            if (event.delivered && !event.finished) {
                                audio.play(SoundSlot::Ping);
                                show_toast("已送达 "+std::string(event.stop->name),1.2);
                            }
                            if (event.finished) {
                                toast_text.clear();
                                actions.release_all();
                                auto phase=events.session.phase();
                                if (phase==ActivityPhase::Caught) audio.play(SoundSlot::Catch);
                                else if (phase==ActivityPhase::Delivered) audio.play_finish(false);
                                else if (phase==ActivityPhase::Escaped) audio.play(SoundSlot::Rejoin);
                                else audio.play(SoundSlot::Hazard);
                            }
                            if (event.save && story.task()!="courier") save_activity();
                        } else if (practice.phase() == PracticePhase::LeadInReplay) {
                            if (task==Check::Light && !work_play) if (auto t=practice.recorded_tick_at_cursor())
                                light_check.trace(sim_ticks,t->clock_sec,t->traffic_sec,t->input,rider,true);
                            const PracticeStepResult pres = practice.step_lead_in(rider, *world, weather, ride_mode, params);
                            if (pres.lead_in_finished) {
                                if (!practice.is_section_drill()) {
                                    if (auto tick=practice.anchored_takeover_tick()) {
                                        free_traffic_offset=tick->traffic_sec-(sim_ticks+1)*params.clock.physics_step;
                                        if (tick->sky && !sky_locked()) {
                                            ride_sky.minute=tick->sky->minute;
                                            traffic.sync_events(tick->traffic_sec,ride_sky.minute);
                                        }
                                    }
                                }
                                if (practice.is_section_drill() && section_preview)
                                    rider.bike=build_tuned_vehicle(active_vehicle,section_preview->parts,section_preview->tuning,
                                                                  params.cornering.landing_stability_cap);
                                else if(time_trial.phase()==TrialPhase::ResultPractice) {
                                    const auto& run=*time_trial.last_record();
                                    const auto* tick=practice.anchored_takeover_tick();
                                    drill_tuning=tick?tick->takeover_tuning(run,active_parts_ref(),driving_tuning):driving_tuning;
                                    rider.bike=build_tuned_vehicle(active_vehicle,active_parts_ref(),*drill_tuning,
                                                                  params.cornering.landing_stability_cap);
                                }
                                else if(practice.is_section_drill() && before_kit &&
                                    (active_parts_ref()!=before_kit->parts || driving_tuning!=before_kit->tuning))
                                    rider.bike=build_tuned_vehicle(active_vehicle,active_parts_ref(),driving_tuning,
                                                                  params.cornering.landing_stability_cap);
                                audio.play_countdown(true);
                                show_toast(practice.is_section_drill() ? "开始接管" : "继续骑行", 1.2);
                            }
                        } else if (practice.phase() == PracticePhase::Active) {
                            const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                            const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                            move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode,
                                     true, *world, params, &traffic, traffic_racing ?
                                     race_traffic_time()+params.clock.physics_step : free_traffic_time(sim_ticks)+params.clock.physics_step);
                            record_ride(RideJournal::Practice);
                            const PracticeStepResult pres = practice.step_active(recover_ride()?rider.position:prev_pos, rider, params.clock.step_ms);
                            if (pres.section_finished) {
                                audio.play_finish(pres.new_best);
                                result_focus=0;
                                toast_text.clear();
                                actions.release_all();
                            }
                        } else {
                            if (traffic.dynamic()) traffic.advance(race_traffic_time(),rider,*world);
                            if (time_trial.phase() != TrialPhase::Countdown && !(chasing && room.locked())) {
                                const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                                const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                                auto* pack=time_trial.team()?&events.pack:nullptr;
                                if (pack) pack->step(rider,*world,params.clock.physics_step,time_trial.next_gate(),&traffic);
                                else if (!traffic_racing || (time_trial.phase()==TrialPhase::Racing && local_timed_ride())) {
                                    practice.record_pre_step(sim_ticks,clock_sec,now_ms,rider,in,practice_ctx,sky_frame,
                                        traffic_racing ? race_traffic_time() : free_traffic_time(sim_ticks),
                                        driving_tuning.assembly?driving_tuning.assembly->engaged:0);
                                    if(traffic_racing) practice.set_timed_wind(race_sky.wind,time_trial.elapsed_ms());
                                }
                                if (task==Check::Light && !work_play)
                                    light_check.trace(sim_ticks,clock_sec,free_traffic_time(sim_ticks),in,rider,false);
                                move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode,
                                     true, *world, params, &traffic, traffic_racing ?
                                     race_traffic_time()+params.clock.physics_step : free_traffic_time(sim_ticks+1),pack,journey.online_race?&online:nullptr);
                                if(time_trial.phase()==TrialPhase::FreeRide) record_ride(RideJournal::Ride);
                                else if(time_trial.phase()==TrialPhase::Racing) record_ride(RideJournal::Race);
                                if (traffic.dynamic()) ++traffic_ticks;
                                if (traffic_race.measure && traffic.dynamic())
                                    traffic_race.trace_contact(traffic_ticks,in,rider,traffic);
                                if(perf_maps && perf.committed && !perf.ctrl && in.gas) perf.ctrl=perf.elapsed();
                            }
                            if (!recover_ride(!chasing)) {
                                if (free_ride()) explore_step(prev_pos,false);
                                else if(time_trial.phase()==TrialPhase::Racing) explore_step(prev_pos,true);
                                else prep.exploration.reset();
                                const auto* speed=time_trial.speed_result();
                                const bool pending=speed && speed->verdict==SpeedVerdict::Pending;
                                handle_trial_event(time_trial.step(prev_pos,rider,*world,params.clock.step_ms,chasing));
                                if (pending && speed->verdict==SpeedVerdict::Slow && time_trial.phase()==TrialPhase::Racing)
                                    show_toast("已低于保速目标，继续计时");
                            } else {
                                prep.exploration.reset();
                                if(free_ride() && events.road.target(events.city,prep.exploration)) guide_road(0);
                            }
                        }
                        if (free_ride() && events.city.destination &&
                            !(events.road.target(events.city,prep.exploration) && local_discovery())) {
                            if (events.city.arrived(rider.position,rider.speed,*world)) {
                                show_toast("已到达"+events.city.destination_name,2,true);
                                audio.play(SoundSlot::Ping);
                                events.city.clear_destination();
                                events.navigation.stop();
                            } else events.navigation.guide_to(rider,*world,events.network(prep),*events.city.destination,
                                                              events.city.building_approach);
                        }
                        if (story.playing() && (story.running() || free_ride()) &&
                            story.step(params.clock.physics_step,rider.position,rider.speed,rider.heading)) show_story();
                        if (journey.phone.active() && (free_ride() || events.bus.active())) {
                            auto& phone=journey.phone;
                            const double dt=params.clock.physics_step;
                            journey.pending_dialog|=phone.step(dt,rider.position,rider.heading,rider.speed,rider.travel,
                                                               events.bus.active(),rider.bike.road_speed);
                            phone.track_bus(events.bus);
                            if (auto alert=phone.alert(profile.ride_notices); alert!=journey.last_alert) {
                                journey.last_alert=std::move(alert);
                                if(!journey.last_alert.empty()) {
                                    if(!phone.alert(false).empty()) show_toast(journey.last_alert);
                                    else ride_notice(journey.last_alert,Notice::Message);
                                } else if(notice==Notice::Message) toast_text.clear();
                            }
                            journey.save_clock+=dt;
                            if (journey.save_clock>=4) store_day();
                            if (journey.pending_dialog && !events.bus.active()) {
                                journey.pending_dialog=false;
                                journey_screen(Journey::Handset);
                                store_day();
                            }
                        }
                        if (interactive_profile && !events.bus.active() && time_trial.phase()!=TrialPhase::ResultPractice) {
                            const double tick_time=(sim_ticks+1)*params.clock.physics_step;
                            const auto& peers=journey.online_race?journey.friends.replay_poses():events.pack.poses();
                            pb.record(params.clock.physics_step,rider,tick_time,traffic_racing?race_traffic_time():free_traffic_time(sim_ticks+1),
                                time_trial,events.session,*world,paint_id,is_rain?WeatherKind::Rain:WeatherKind::Day,
                                rider_feedback.brake_pitch,&traffic,journey.skins.active(),peers.empty()?nullptr:&peers.front(),
                                profile.look_for(active_vehicle),active_parts_ref(),peers,chasing,driving_tuning,sky_frame);
                        }
                        if (splash && rider.in_puddle) audio.play(SoundSlot::Splash);
                        accumulator -= params.clock.physics_step;
                        rider_feedback.step(rider, params);
                        tire_effects.step(params.clock.physics_step, rider, *world, is_rain);
                        if (puddle_trace.is_open()) {
                            puddle_trace.record(sim_ticks + 1, params, ride_sky, sky_frame, weather, rider, *world,
                                                pre_had_puddle, pre_speed, tire_effects);
                        }
                        ++sim_ticks;
                        if (practice.phase()==PracticePhase::SectionFinished || events.ended() ||
                            time_trial.phase()==TrialPhase::Finished || journey.open()) { accumulator=0; break; }
                    }
                }
            }

            if(events.discoveries_pending && (frozen || (time_trial.phase()!=TrialPhase::Racing && !events.session.running())))
                save_activity();

            if (free_ride() && !events.city.destination && (journey.phone.active() || story.running())) {
                auto goal=journey.phone.active()?journey.phone.target():story.target();
                if (goal) {
                    if (prep.available && !prep.editor) prep.load_editor(*world,rider.position);
                    events.navigation.guide_to(rider,*world,events.network(prep),*goal);
                }
            }

            int pix_w = win_w, pix_h = win_h;
            SDL_GetWindowSizeInPixels(window, &pix_w, &pix_h);
            const double aspect = (pix_h > 0) ? (static_cast<double>(pix_w) / static_cast<double>(pix_h)) : (16.0 / 9.0);
            const double cam_dt = frozen ? 0.0 : !scripted_inputs.empty() ? (1.0 / 60.0) : frame_dt;
            pb.update(frame_dt);
            if (frozen || !camera.current().initialized || pb.active() || events.bus.active() ||
                studio.editing() || !scripted_inputs.empty()) ride_pose.reset();
            const auto& live=ride_pose.sample(rider,accumulator/params.clock.physics_step);
            renderer.update_grips(live,cam_dt);
            trim.update(frame_dt);
            std::optional<Rider> preview_pose;
            if(trim.open) {
                preview_pose=trim.preview(practice,live);
                camera.reset();
            }
            const auto& shown=preview_pose?*preview_pose:pb.active()?pb.rider():live;
            const bool reset_history=!camera.current().initialized || trim.open ||
                                     practice.phase()==PracticePhase::LeadInReplay;
            const CameraFrame& cam = studio.editing()?studio.camera(*world,aspect):pb.active() && pb.roadside()
                ? camera.roadside(pb.anchor(),shown,pb.side(),*world,aspect)
                : camera.update(shown,*world,aspect,pb.active()?(pb.playing()?frame_dt:0.):cam_dt,
                    (events.bus.onboard() || pb.active()) ? CameraView::Third : active_camera_view,false,events.bus.onboard() && !pb.active());

            trace.record(sim_ticks,shown,cam);
            std::string capture_path;
            if(verify_ride_ui) capture_path=active_check->capture;
            else if (!capture_dir.empty()) {
                if (!capture_ticks.empty()) {
                    for (std::size_t ci = 0; ci < capture_ticks.size(); ++ci) {
                        if (!custom_captured[ci] && sim_ticks >= capture_ticks[ci]) {
                            custom_captured[ci] = true;
                            char fname[64];
                            std::snprintf(fname, sizeof(fname), "frame-%02zu-tick%d.bmp", ci + 1, sim_ticks);
                            capture_path = (fs::path(capture_dir) / fname).string();
                            break;
                        }
                    }
                } else {
                    if (!captured_start && sim_ticks >= 360) {
                        captured_start = true;
                        capture_path = (fs::path(capture_dir) / "01-dam-start.bmp").string();
                    } else if (!captured_apex && sim_ticks >= 1950) {
                        captured_apex = true;
                        capture_path = (fs::path(capture_dir) / "02-bend-apex.bmp").string();
                    } else if (exit_after_ticks > 0 && sim_ticks >= exit_after_ticks && !captured_end) {
                        captured_end = true;
                        capture_path = (fs::path(capture_dir) / "03-end.bmp").string();
                    }
                }
            }

            const bool in_practice = (practice.phase() != PracticePhase::Off);
            std::optional<GhostPose> ghost_opt;
            if (events.session.chase()) {
                ghost_opt=events.session.visible_runner();
            } else if (in_practice && practice.phase() == PracticePhase::Active && ghost_enabled) {
                ghost_opt = practice.practice_ghost(*world);
            } else if (!in_practice && ghost_enabled) {
                ghost_opt = time_trial.current_ghost(*world);
            }
            if (pb.active()) ghost_opt=pb.data().peer.empty()?pb.ghost():std::nullopt;
            if (garage_open && garage_tab==0 && !garage_state.styling) {
                auto& g=garage_state;
                auto candidate=g.preview(active_vehicle,active_parts_ref(),std::clamp(garage_slot-1,0,4));
                auto tune=g.candidate_tuning(active_vehicle,driving_tuning);
                if (g.show_bench) {
                    g.baseline=bench.get(params,active_vehicle,active_parts_ref(),driving_tuning);
                    g.tested=bench.get(params,active_vehicle,candidate,tune);
                    g.original=bench.get(params,active_vehicle,{},{});
                } else {
                    g.baseline.reset();
                    g.tested.reset();
                    g.original.reset();
                }
                g.repeat=practice.is_section_drill() && practice.phase()!=PracticePhase::Off;
                g.test_reason=journey.friends.active() ? "离开好友房间后可在自由骑行中试车"
                    : story.running() || journey.phone.active() ? "回到剧情外的自由骑行后可试车"
                    : prep.from_routes ? "退出赛事准备后再试车"
                    : events.busy() ? "结束当前活动后再试车"
                    : time_trial.phase()!=TrialPhase::FreeRide && !g.repeat ? "返回自由骑行后再试车"
                    : !g.repeat && !practice.has_ride_segment() ? "先在自由骑行中骑过一段路" : "";
                g.can_test=g.test_reason.empty();
            }
            const auto& gs=garage_state;
            const bool library=garage_open && gs.in_library;
            const auto skin=pb.active()?pb.skin():journey.screen==Journey::Skins?journey.skins.preview():journey.skins.active();
            renderer.set_rider_skin(skin);
            renderer.set_arcade(journey.screen==Journey::Shop && journey.venues.id()=="dila-dx" ? &journey.venues : nullptr);
            const bool previewing=section_preview && practice.phase()!=PracticePhase::LeadInReplay &&
                                  !garage_open && !pb.active();
            const auto* preview_style=garage_open?gs.preview_style(active_vehicle):previewing?&*section_preview:nullptr;
            const BikePaint cur_paint=vehicle_paint(shown.vehicle,pb.active()?pb.paint_id():gs.styling?gs.pending_paint:
                preview_style?preview_style->paint_id:paint_id);
            const BikeStyle look=pb.active()?pb.look():gs.styling?gs.pending_style:
                preview_style?preview_style->look:profile.look_for(active_vehicle);
            renderer.set_first_person(active_camera_view==CameraView::First && !events.bus.onboard() && !pb.active() && !studio.editing(),look);
            if (shown.vehicle==VehicleId::Trail && renderer.has_vehicle_pack(VehicleId::Trail)) {
                // Garage and ride share the player buffers. Ghosts keep the stock pack.
                const auto display=[&](const BikeParts& parts,const DrivingTuning& view) {
                    const bool custom=view.assembly || look!=BikeStyle{} || cur_paint.id!="classic" || parts!=BikeParts{};
                    const bool changed=custom && trail_style.select(trail_pack,look,cur_paint,parts,view.assembly);
                    if(changed || trail_styled!=custom)
                        garage_models.assemble(VehicleId::Trail,custom?trail_style.model:trail_pack,true);
                    if(custom && (trail_style.dirty || !trail_styled)) {
                        renderer.set_trail_style(trail_style.model);
                        trail_style.dirty=false;
                    } else if(!custom && trail_styled) renderer.set_trail_style({});
                    trail_styled=custom;
                };
                if(pb.active()) display(pb.parts(),pb.tuning());
                else if(garage_open) display(gs.preview(active_vehicle,active_parts_ref(),std::clamp(garage_slot-1,0,4)),
                                             gs.candidate_tuning(active_vehicle,driving_tuning));
                else if(previewing) display(section_preview->parts,section_preview->tuning);
                else display(active_parts_ref(),driving_tuning);
            }
            if (styles_ready && shown.vehicle==VehicleId::Bike && interactive_profile) {
                const auto parts=pb.active()?pb.parts():garage_open?gs.preview(active_vehicle,active_parts_ref(),
                                      std::clamp(garage_slot-1,0,4)):previewing?section_preview->parts:active_parts_ref();
                try {
                    const auto view=pb.active()?pb.tuning():garage_open?gs.candidate_tuning(active_vehicle,driving_tuning):previewing?section_preview->tuning:driving_tuning;
                    bool changed=style_pack.select(look,parts,cur_paint.id,view.rear_tyre,view.assembly?&*view.assembly:nullptr);
                    if (changed) renderer.set_bicycle_style(style_pack.model,style_pack.grip);
                    if (changed) garage_models.assemble(VehicleId::Bike,style_pack.model,true);
                } catch (const std::exception& e) {
                    std::cerr<<"Garage meshes: "<<e.what()<<'\n';
                    styles_ready=false;
                    show_toast("外观资源缺失，请重新导出车库模型");
                }
            }
            const float cur_paint_rgb[3] = {cur_paint.r, cur_paint.g, cur_paint.b};
            const bool apply_paint = (cur_paint.id != "classic");
            const auto shuttle=events.bus.vehicle();
            std::vector<TrafficDraw> traffic_draws;
            TrafficDrawWork traffic_work;
            const bool optional_notice=notice!=Notice::Feedback && !toast_text.empty();
            const bool pending_notice=optional_notice || !journal.latest.empty();
            const bool hear_world=(capture_sound || audio.active()) && !audio.is_muted() && audio.volume()>0 &&
                (capture_sound || (pb.active()?pb.playing():!frozen || studio.editing()));
            if(hear_world) {
                listener.begin(*world,cam,shown,pb.active() && pb.sky()?*pb.sky():sky_frame,
                    pb.active()?CameraView::Third:active_camera_view,studio.editing() || (pb.active() && pb.roadside()),
                    pb.active() && pb.traffic()?pb.traffic()->generation():traffic.generation());
                if(pb.active()) listener.riders(pb.opponents());
                else if(!events.pack.poses().empty()) listener.riders(events.pack.poses());
                else listener.riders(journey.friends.poses());
            }
            if (pb.active() && !pb.traffic() && traffic_pack) {
                for (const auto& item:pb.street()) {
                    if (item.model>=0 && size_t(item.model)>=barrier_base) continue;
                    const auto mesh=item.model<0 ? barrier_base+size_t(-item.model-1) : size_t(item.model);
                    auto matrix=mat4_placement(item.position);
                    int k=0;
                    for (auto axis:{item.axes.x,item.axes.y,item.axes.z}) {
                        matrix.m[k++]=float(axis.x);
                        matrix.m[k++]=float(axis.y);
                        matrix.m[k++]=float(axis.z);
                        ++k;
                    }
                    traffic_draws.push_back({mesh,matrix,float(item.opacity)});
                }
            }
            if (!pb.active() || pb.traffic())
                traffic_draws=prepare_traffic(pb.active()?*pb.traffic():trim.open && before_section_traffic?*before_section_traffic:traffic,
                    pb.active()?pb.traffic_time():trim.open?practice.source(trim.cursor).traffic_sec:
                        traffic_racing?race_traffic_time():free_traffic_time(sim_ticks),
                    *world,cam,shown,!pb.active() && profile.traffic_hints && !events.bus.active(),
                    !pb.active() && shuttle ? &shuttle->position : nullptr,events.bus.model?events.bus.half_length:markers.half_length,
                    barrier_base,pending_notice?&traffic_work:nullptr,car_base,hear_world?&listener:nullptr);
            const bool music_output=capture_music || (audio.active() && (verify_ride_ui ||
                ((SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0)));
            const int music_volume=audio.settings().gains[int(AudioBus::Music)];
            const auto scene=traffic_racing || events.session.running()?MusicPlayer::Scene::Race:
                (nav.root || garage_open || maps_open || routes_open)?MusicPlayer::Scene::Menu:MusicPlayer::Scene::Ride;
            music.update(capture_music.value_or(scene),capture_music?1./60:frame_dt,
                         music_output && !audio.is_muted() && audio.volume()>0 && music_volume>0,outside_audio,
                         audio.settings().map_music?std::string_view(map_music):std::string_view{});
            if(auto notice=music.notice();!notice.empty()) show_toast(notice,3);
            audio.set_world(hear_world?listener.sound():WorldSound{});
            if(capture_sound) trace.mix(audio,rider,listener.sound());
            else audio.update(pb.active()?shown:rider, pb.active()?pb.playing():
                !frozen && !events.bus.active() && !events.session.countdown() && time_trial.phase()!=TrialPhase::Countdown);
            cue_hold=traffic_work.cue_visible ? .8 : std::max(0.,cue_hold-frame_dt);
            hud_verts.clear();
            GaragePreview garage_preview;
            if ((scripted_inputs.empty() || capture_hud) && (hud_visible || modal() || paused || in_practice || events.bus.active() || events.ended() || time_trial.phase()==TrialPhase::Finished)) {
                nav.reveal = std::min(1.f, nav.reveal + float(frame_dt)*9.f);
                HudState hs;
                if(nav.root && (nav.section==SettingsPage::Graphics || nav.section==SettingsPage::About))
                    hs.menu.photos=renderer.prepare_ui_views();
                hs.menu.release="v" FZ_VERSION "  #" + std::to_string(FZ_BUILD);
                const bool home=nav.root && !nav.nested() && !nav.settings && !drawer() && free_ride();
                if(!home) show_version_link=false;
                else if(profile.last_ui_version!=FZ_VERSION && !protected_profile && !journey.prior) {
                    profile.last_ui_version=FZ_VERSION;
                    show_version_link=profile.ride_notices;
                    persist_profile();
                }
                hs.menu.new_version=show_version_link;
                hs.menu.ride_notices=profile.ride_notices;
                if(nav.section==SettingsPage::Guide || nav.section==SettingsPage::About)
                    hs.menu.chapter_lock=chapter_lock(guide_target(nav.section,nav.section_row));
                nav.decorate(hs);
                hs.menu.journal=&journal;
                hs.menu.honors=&honors;
                bindings.decorate(hs);
                storage.decorate(hs,protected_profile);
                shelf.decorate(hs,local_enabled);
                hs.menu.works=&works.view;
                hs.menu.fullscreen = is_fullscreen;
                hs.garage.from_challenge=journey.garage_origin && journey.garage_origin->screen==Journey::Challenge;
                hs.ride.first_ride=first_ride && free_ride() && !room.active() && !events.session.running() &&
                    !journey.prior && !story.running() && !events.map_open;
                const auto touch = actions.touch();
                hs.input.sizes = actions.sizes();
                hs.menu.graphics=profile.graphics;
                hs.menu.actual_graphics=renderer.choice();
                hs.menu.fsr_available=renderer.fsr_available();
                hs.menu.fsr31_available=renderer.fsr31_available();
                hs.menu.generation_available=renderer.generation_available();
                hs.menu.generation_caution=generation_caution;
                hs.menu.fsr31_active=renderer.fsr31_active();
                hs.menu.temporal_available=renderer.temporal_available();
                hs.menu.transfer_active=renderer.transfer_ready();
                if(nav.section==SettingsPage::Graphics) {
                    using Status=TransferCache::Status;
                    if(renderer.fsr31_active()) hs.menu.temporal_reason="FSR 3.1 正在处理时域画面";
                    else if(!renderer.temporal_supported()) hs.menu.temporal_reason="设备不支持时域管线";
                    else if(!renderer.temporal_available()) hs.menu.temporal_reason="历史画面资源不可用";
                    else if(profile.graphics.temporal && !history_reused) hs.menu.temporal_reason="正在准备连续画面";
                    if(!traffic_pack) hs.menu.place_reason="布景模型尚未载入";
                    else if(!dressing.prepared) hs.menu.place_reason="正在准备布景";
                    else if(dressing.instances.empty()) hs.menu.place_reason="本图没有可布置的位置";
                    if(!renderer.choice().details().volume) hs.menu.transfer_reason="请先开启高级画质里的间接光照";
                    else if(!renderer.has_radiance_grid()) hs.menu.transfer_reason="本图的光照网格未就绪";
                    else if(renderer.transfer_resource_failed()) hs.menu.transfer_reason="光照资源载入或上传失败";
                    else if(renderer.transfer_status()==Status::Unsupported) hs.menu.transfer_reason="不支持此光照缓存版本";
                    else if(renderer.transfer_status()==Status::Mismatch) hs.menu.transfer_reason="光照缓存与当前地图修订不符";
                    else if(renderer.transfer_status()==Status::Invalid) hs.menu.transfer_reason="光照缓存不可读或校验失败";
                    else if(renderer.transfer_prepared()) hs.menu.transfer_reason="方向光照已就绪，低速自由骑行时切换视角或重载生效";
                    else if(renderer.transfer_pending()) hs.menu.transfer_reason="正在准备方向光照，高速骑行时暂停";
                    else if(renderer.transfer_status()==Status::Missing) hs.menu.transfer_reason="未找到本图的方向光照数据";
                    else if(!hs.menu.transfer_active) hs.menu.transfer_reason="等待光照网格更新";
                }
                hs.menu.world_width=int(renderer.last_width());
                hs.menu.world_height=int(renderer.last_height());
                hs.menu.frame_rate=int(std::lround(current_fps));
                if(hs.menu.graphics.developer) {
                    hs.menu.gpu_label=gpu_label;
                    hs.menu.frame_ms=current_fps>0?1000./current_fps:0.;
                    hs.menu.resident_mib=resident_mib;
                    hs.menu.main_draws=main_draws;
                    hs.menu.main_triangles=main_triangles;
                }
                hs.input.touch_joystick = actions.joystick();
                hs.input.touch_swapped = actions.swapped();
                hs.input.touch_gas = touch.gas;
                hs.input.touch_brake = touch.brake;
                hs.input.touch_sprint = touch.sprint;
                hs.input.touching_stick = touch.stick;
                hs.input.stick_x = touch.steering(elapsed_ms);
                hs.input.stick_y = touch.pedal;
                hs.ride.world = world.get();
                hs.ride.position = rider.position;
                hs.ride.heading = rider.heading;
                hs.ride.front_load = rider.front_load;
                hs.ride.has_front_load = rider.has_front_load;
                hs.ride.grip_load = rider.grip_load;
                hs.ride.grade = world->rider_grade(rider.position,rider.heading);
                hs.race.gates = time_trial.phase()==TrialPhase::Workshop ? &time_trial.workshop_gates()
                    : time_trial.phase()==TrialPhase::FreeRide ? nullptr : &time_trial.active_route().gates;
                hs.ride.camera_label = active_camera_view==CameraView::Third?"第三人称":
                    active_camera_view==CameraView::First?"第一人称":
                    active_camera_view==CameraView::Second?"第二人称":"侧视";
                hs.env.weather_locked=sky_locked();
                hs.ride.can_travel=free_ride() && !journey.friends.active() && !story.running() && !journey.prior;
                describe_environment(hs,sky_free?ride_sky:race_sky);
                if(nav.section==SettingsPage::Environment) {
                    hs.env.live_traffic=traffic.density();
                    const auto& actors=traffic.actors();
                    hs.env.scheduled=std::any_of(actors.begin(),actors.end(),[](const auto& a) { return a.departure_band>=0; });
                }
                hs.ride.visible = true;
                hs.ride.map_label = world->preview() ? world->preview_name() : short_map_label(world->campus());
                if(journey.screen==Journey::Handset && !world->preview()) hs.ride.map_id=world->campus();
                hs.ride.history_sec=practice.history_ticks()*params.clock.physics_step;
                if(nav.root && free_ride() && !route_entries.empty()) {
                    const auto& featured=route_entries[home_route_index()];
                    hs.menu.home_course=&featured.route;
                    hs.menu.home_best=featured.pb_ms;
                    if(featured.pb_ranked)
                        if(const auto* c=prep.official(featured.route)) hs.menu.home_medals=&c->targets(active_vehicle);
                }
                hs.env.is_rain = is_rain;
                hs.ride.mode = ride_mode;
                hs.ride.paused = paused;
                hs.ride.muted = audio.is_muted();
                if(journey.screen==Journey::Music || music.mini()) hs.music=music.view(music_volume);
                hs.ride.loading_map = (map_loader.state() == AsyncLoadState::Loading);
                if(hs.ride.loading_map) {
                    const auto* target=find_map_desc(catalog,map_loader.target_id());
                    hs.ride.loading_target = !target?"临时地图":target->preview?target->title:short_map_label(target->id);
                }
                hs.ride.speed_kmh = std::hypot(rider.speed, rider.lateral_speed) * 3.6;
                hs.ride.trip_km = rider.travel / 1000.;
                hs.ride.energy01 = rider.energy;
                hs.ride.sprinting = rider.sprinting;
                hs.ride.boost_available=rider.bike.sprint_enabled;
                hs.ride.drive_available=rider.bike.drive_enabled;
                hs.ride.vehicle = active_vehicle;
                hs.ride.gear = rider.gear;
                hs.ride.rpm = rider.rpm;
                hs.ride.skill_active = !rider.skill.empty();
                hs.ride.skill_label = (rider.skill == "rocket") ? "火箭" : "增压";
                hs.ride.boost_locked = rider.boost_locked;
                hs.garage.parts = previewing?section_preview->parts:active_parts_ref();
                hs.garage.budget_class = budget_class;
                hs.garage.paint_name = library?vehicle_paint(active_vehicle,paint_id).name:cur_paint.name;
                garage_state.equipped_style=profile.look_for(active_vehicle);
                hs.garage.paint_swatch = {cur_paint.r, cur_paint.g, cur_paint.b, 1.0f};
                hs.garage.open = garage_open;
                hs.garage.state = &garage_state;
                hs.garage.preview = &garage_preview;
                hs.garage.tab = garage_tab;
                hs.garage.slot = garage_slot;
                hs.ride.can_shift=can_shift();
                hs.garage.tuning = previewing?section_preview->tuning:riding_tuning();
                hs.garage.tuning_row = tuning_row;
                hs.garage.tuning_preset_label = detect_tuning_preset_label(driving_tuning);
                hs.garage.audio_volume = audio.volume();
                hs.garage.audio_use_custom = audio.use_custom_wavs();
                hs.garage.custom_wav_count = audio.custom_wav_count(audio_scope);
                hs.garage.audio_scope=audio_scope;
                hs.garage.audio_mix=audio.settings();
                hs.garage.audio_row = audio_row;
                hs.garage.audio_preview_slot = audio_preview_slot;
                hs.garage.audio_active=audio.active();
                hs.garage.sound_only=sound_return_tab>=0;
                hs.garage.sound_prompt=sound_prompt;
                hs.garage.sound_confirm=sound_confirm;
                hs.garage.sources=audio.sources(audio_scope);
                hs.garage.effective_sound=audio.effective_slot(audio_preview_slot,audio_scope);
                hs.race.routes_open = routes_open;
                hs.race.my_routes = personal_routes;
                hs.menu.discard_gates=SDL_GetTicks()<discard_gates_until;
                hs.race.workshop_available = prep.available;
                hs.race.draft_available = prep.has_draft();
                hs.race.studio=studio.editing()?&studio:nullptr;
                if(hs.race.studio) hs.race.studio_marker=viewport.marker(studio.marker.value_or(Vec3{.5,.5,0}));
                hs.race.editor = prep.editing ? &*prep.editor : nullptr;
                hs.race.confirm_delete = prep.deleting;
                hs.race.renaming_route = prep.renaming;
                hs.race.route_input = prep.input;
                hs.race.split_page = prep.split_page;
                if (time_trial.phase()==TrialPhase::Finished && time_trial.last_record())
                    hs.race.result = &*time_trial.last_record();
                if (routes_open && !route_entries.empty() && !prep.editing) {
                    hs.race.route_preview = &route_entries[route_cursor].route;
                    hs.race.can_reverse=prep.can_reverse(*hs.race.route_preview);
                    hs.race.can_repeat=prep.can_repeat(*hs.race.route_preview);
                    hs.race.course_roads = &prep.preview_roads(*world, *hs.race.route_preview);
                }
                else if (time_trial.phase()==TrialPhase::Racing || hs.race.result) hs.race.route_preview = &time_trial.active_route();
                const auto& display_route = hs.race.route_preview ? *hs.race.route_preview : time_trial.active_route();
                if (const auto* c=prep.official(display_route)) hs.race.medals=&c->targets(active_vehicle);
                hs.race.laps=display_route.laps;
                hs.race.lap=display_route.current_lap(time_trial.next_gate());
                hs.race.reverse=display_route.reversed;
                hs.race.route_cursor = route_cursor;
                hs.race.choosing_route = route_origin.has_value();
                hs.race.room_route = route_origin && route_origin->screen==Journey::Room;
                if (routes_open && !prep.editing) hs.race.route_items = route_entries;
                hs.menu.maps_open = maps_open;
                hs.menu.map_cursor = map_cursor;
                if(maps_open) hs.menu.map_items=travel_items;
                hs.race.phase = time_trial.phase();
                hs.race.route_name = time_trial.active_route().name;
                hs.race.gate_index = time_trial.next_gate();
                hs.race.first_timed_gate = time_trial.active_route().first_timed_gate();
                hs.race.gate_total = time_trial.active_route().timed_gate_count();
                if(journal.notices && !story.running()) hs.race.discoveries=events.discoveries;
                hs.race.workshop_gate_count = static_cast<int>(time_trial.workshop_gates().size());
                hs.race.countdown_ticks = time_trial.countdown_ticks();
                hs.race.elapsed_ms = time_trial.elapsed_ms();
                if (time_trial.pb_record().has_value()) hs.race.pb_ms = time_trial.pb_record()->time_ms;
                hs.race.last_split_delta_ms = time_trial.last_split_delta_ms();
                hs.race.last_finish_delta_ms = time_trial.last_finish_delta_ms();
                hs.race.last_finish_ms = time_trial.last_finish_ms();
                hs.race.last_new_pb = time_trial.last_was_new_pb();
                hs.race.traffic=routes_open ? time_trial.traffic_density() : profile.traffic;
                hs.race.traffic_hints=profile.traffic_hints;
                hs.race.ghost_enabled = ghost_enabled;
                hs.race.ghost_active = ghost_opt.has_value();
                if (ghost_enabled) {
                    hs.race.ghost_gap_m = in_practice
                        ? practice.practice_ghost_gap_m(rider, *world)
                        : time_trial.ghost_gap_meters(rider, *world);
                }
                hs.practice.trim=trim.open?&trim:nullptr;
                hs.practice.history=&practice;
                hs.practice.from_result=can_practice_result() || time_trial.phase()==TrialPhase::ResultPractice;
                if(hs.race.result && local_timed_ride() && time_trial.can_practice_result())
                    hs.practice.result_sections=&trim;
                hs.practice.testing_kit=section_preview.has_value();
                if(practice.phase()==PracticePhase::SectionFinished && before_kit) {
                    const auto* run=time_trial.phase()==TrialPhase::ResultPractice?&*time_trial.last_record():nullptr;
                    hs.practice.original_cost=summarize_build(active_vehicle,run?run->parts:before_kit->parts,
                        budget_class,run?run->tuning:before_kit->tuning).total_price;
                    hs.practice.practice_cost=section_preview ? summarize_build(active_vehicle,section_preview->parts,budget_class,
                        section_preview->tuning).total_price : active_cost(budget_class).total_price;
                }
                hs.practice.result_focus=result_focus;
                if(practice.is_section_drill() && !practice.practice_gates().empty()) {
                    const auto& goal=practice.practice_gates().front().pos;
                    hs.practice.section_distance=std::hypot(goal.x-rider.position.x,goal.z-rider.position.z);
                }
                hs.practice.phase = practice.phase();
                hs.practice.is_section = practice.is_section_drill();
                hs.practice.lead_in_sec = practice.lead_in_remaining_sec();
                hs.practice.elapsed_ms = practice.elapsed_ms();
                hs.practice.stats = practice.stats();
                hs.practice.entry_offset_sec = practice.entry_section_sec();
                if (const auto* atk = practice.anchored_takeover_tick()) {
                    hs.practice.entry_lean_deg = atk->lean * (180.0 / kPi);
                }
                events.decorate(hs,*world,rider,profile,time_trial,route_entries,route_cursor);
                update_ride_links();
                if(events.map_open && events.links.count) hs.events.links=&events.links;
                if(events.map_open && events.city.exploring) {
                    hs.events.survey=&events.survey;
                    hs.events.exploration=&prep.exploration;
                    hs.events.record_roads=local_discovery();
                }
                if(const auto* challenge=time_trial.speed_result(); challenge && time_trial.phase()==TrialPhase::Racing) {
                    hs.race.speed_failed=challenge->verdict!=SpeedVerdict::Pending;
                    hs.race.speed_status=hs.race.speed_failed ? "保速中断，计时继续" :
                        (time_trial.next_gate()?"保速中  ≥ ":"首门后  ≥ ")+std::to_string(speed_target(active_vehicle))+" km/h";
                }
                if (time_trial.phase()==TrialPhase::Finished && !time_trial.isolated())
                    if (auto result=time_trial.speed_result()) hs.race.speed_result=speed_caption(*result);
                hs.journey.isolated=time_trial.isolated();
                journey.decorate(hs,*world,rider,events);
                hs.journey.playback=pb.active()?&pb:nullptr;
                hs.journey.skin_page=journey.screen==Journey::Skins;
                hs.journey.skin_preview=hs.journey.skin_page ? journey.skins.display() : nullptr;
                hs.journey.skin_studio=&journey.skins;
                if (const auto* displayed=hs.journey.skin_preview) {
                    const bool trail=displayed->trail && (!displayed->bike || rider.vehicle==VehicleId::Trail);
                    hs.journey.skin_vehicle=skin_vehicle(trail);
                    if (hs.journey.skin_vehicle==&style_pack.model) hs.journey.skin_grip=style_pack.grip;
                }
                hs.journey.online_race=journey.online_race;
                hs.race.advice=build_advice();
                if (journey.online_race) {
                    hs.race.result=nullptr;
                    hs.journey.room_status=room.hud();
                    hs.journey.district_chase=room.district();
                    hs.events.peer_points=room.radar();
                    if (chasing) {
                        hs.race.gates=nullptr;
                        hs.race.route_preview=nullptr;
                        hs.race.gate_total=0;
                    } else {
                        hs.events.wake=rider.draft_charge;
                        hs.events.burst=rider.draft_burst;
                    }
                }
                const bool clear_road=pending_notice && free_ride() && !modal() && !paused && !hs.ride.loading_map &&
                    !hs.ride.first_ride && !events.city.destination && !hs.events.navigation && cue_hold<=0 &&
                    !journey.online_race && !room.active() && !story.running() &&
                    hs.journey.venue_prompt.empty() && events.bus.nearby(shown.position)<0;
                const bool message_preview=notice==Notice::Message && journey.phone.active() && !hs.events.marker;
                const bool may_notify=clear_road && (hs.journey.story_hint.empty() || message_preview);
                if((!modal() || !ride_only_toast) && (!optional_notice || may_notify))
                    hs.ride.toast_text=toast_text;
                hs.ride.activity_toast=activity_toast && !hs.ride.toast_text.empty();
                if(clear_road && hs.journey.story_hint.empty() && journal.notices && !journal.latest.empty() && hs.ride.toast_text.empty()) {
                    if(badge_remaining<=0) badge_remaining=2.6;
                    hs.menu.show_badge=true;
                    badge_remaining-=frame_dt;
                    if(badge_remaining<=0) { journal.latest.clear(); hs.menu.show_badge=false; }
                }
                const bool pb_unsaved = time_trial.phase()==TrialPhase::Finished && time_trial.last_pb_save_failed();
                const bool activity_unsaved = events.progress_file.pending();
                if (pb_unsaved && activity_unsaved)
                    hs.ride.save_notice="个人最佳及活动进度未保存";
                else if (pb_unsaved)
                    hs.ride.save_notice="个人最佳未保存";
                else if (activity_unsaved)
                    hs.ride.save_notice=events.progress_file.protected_file() ?
                        "活动档案只读，进度未保存" : "活动进度未保存";
                else if (events.progress_file.protected_file())
                    hs.ride.save_notice="活动档案只读，原档已保留";
                if (room.active() && !journey.open() && !journey.online_race) {
                    hs.events.peer_points=room.radar();
                    if (garage_open) {
                        hs.journey.room_status=room.hud();
                        hs.journey.room_cap=room.cap();
                    } else if (hs.ride.toast_text.empty() && !modal()) hs.ride.toast_text=room.hud();
                }
                JourneyLayout journey_layout;
                viewport.draw_into(hs,pix_w,pix_h,hud_verts,&nav.buttons,&journey_layout);
                journey_layout.apply_to(journey.view);
            } else {
                nav.invalidate();
            }

            const bool ws_mode = (time_trial.phase() == TrialPhase::Workshop);
            const std::vector<RouteGate>* gate_ptr = nullptr;
            int active_gate_idx = ws_mode ? -1 : time_trial.next_gate();
            std::vector<RouteGate> selection_gates;
            const std::vector<RoadArrow>* arrows=nullptr;
            const bool guided_road=free_ride() && !pb.active() && local_discovery() &&
                                   events.road.target(events.city,prep.exploration);
            if(trim.open) {
                for(int i:{trim.first,trim.last}) {
                    const auto& sample=practice.source(i);
                    selection_gates.push_back(make_gate_from_pose(sample.pos,sample.heading,6.0));
                }
                gate_ptr=&selection_gates;active_gate_idx=-1;
            } else if (in_practice && practice.is_section_drill() && !practice.practice_gates().empty()) {
                gate_ptr = &practice.practice_gates();
                active_gate_idx = 0;
            } else if (ws_mode && !time_trial.workshop_gates().empty()) {
                gate_ptr = &time_trial.workshop_gates();
            } else if ((time_trial.phase() == TrialPhase::Countdown || time_trial.phase() == TrialPhase::Racing) &&
                       !time_trial.active_route().gates.empty()) {
                gate_ptr = &time_trial.active_route().gates;
                if (!pb.active() && !chasing)
                    arrows=&arrow_cache.draw(time_trial.active_route(),time_trial.attempt_serial(),
                                             active_gate_idx,shown.position,*world);
            } else if (guided_road && !events.road.path.line.empty()) {
                arrows=&arrow_cache.draw(events.road.arrows,0,events.road.station,shown.position,*world);
            }
            if(!arrows) arrow_cache.invalidate();

            const double time_sec = !scripted_inputs.empty() || fixed_test
                ? (static_cast<double>(sim_ticks) * params.clock.physics_step)
                : (elapsed_ms * 0.001);
            WakePair wake;
            const auto street=events.actors(shown,wake,pb.active()?pb.scene_time():sim_ticks*params.clock.physics_step,
                pb.active()?pb.opponents():journey.friends.poses(),pb.active());
            if (journey.online_race && online.draft.leader>=0) {
                const auto p=rider.position;
                wake={{p.x+.63*std::cos(rider.heading),p.y+.47,p.z+.63*std::sin(rider.heading)},online.draft.rear,true};
            }
            if (traffic_pack && profile.graphics.place_dressing) {
                if (!dressing.prepared) {
                    const auto local=preview_source ? preview_source : installed_map(world->campus(),world->map_revision());
                    dressing.prepare(*world,events.bus,world->preview() ? std::span<const Venue>{} : map_venues(world->campus()),
                        local ? std::span<const RoadsideLandmark>(local->sites) : std::span<const RoadsideLandmark>{});
                    std::cout<<"[Places] map="<<world->campus()<<" instances="<<dressing.instances.size()
                             <<" band="<<traffic.commute_band(free_traffic_time(sim_ticks))<<" sites="<<traffic.site_events().size()<<'\n';
                }
                dressing.append(traffic_draws,place_base,cam,pb.active()?pb.traffic():&traffic,
                    pb.active()?pb.traffic_time():trim.open?practice.source(trim.cursor).traffic_sec:free_traffic_time(sim_ticks));
            }
            if (!pb.active() && shuttle && markers.shuttle) {
                const auto& p=shuttle->position;
                const auto pitch=std::atan(world->rider_grade(p,shuttle->heading));
                traffic_draws.push_back({events.bus.model.value_or(*markers.shuttle),mat4_placement(p,0,-shuttle->heading,pitch),1});
            }
            std::optional<Vec3> destination;
            if (auto site=events.session.target()) destination=Vec3{site->x,site->y,site->z};
            if (free_ride()) {
                destination=events.city.destination;
                if (!destination) destination=journey.phone.target();
                if (!destination) destination=story.target();
            }
            if (pb.active() && pb.target()) markers.append(traffic_draws,*world,shown.position,pb.target(),false,pb.scene_time());
            if (!pb.active()) markers.append(traffic_draws,*world,rider.position,destination,free_ride(),
                                             sim_ticks*params.clock.physics_step,guided_road);
            if (verify_street && !traffic_draws.empty()) ++traffic_frames;
            if (!world->preview() && (!pb.active() || pb.sky()))
                markers.egrets.append(traffic_draws,world->campus(),world->map_revision(),cam,
                    pb.active()?*pb.sky():sky_frame,
                    pb.active()?pb.scene_time():trim.open?practice.source(trim.cursor).clock_sec:
                    sim_ticks*params.clock.physics_step);
            const bool pause_generation=frozen || modal() || studio.editing() || map_loader.state()==AsyncLoadState::Loading;
            const auto& choice=renderer.choice();
            const auto& settings=profile.graphics;
            const auto prior_generated=renderer.generated_frames();
            ride_report.begin((interactive_profile || task==Check::Environment) && !pause_generation && !pb.active(),
                {settings,choice,pacer.target(),pix_w,pix_h});
            const FrameGpuStats st = renderer.render_frame({
                .cam = &cam, .rider = &shown,
                .weather = pb.active() ? pb.weather() : (is_rain ? WeatherKind::Rain : WeatherKind::Day),
                .time_sec = pb.active() ? pb.scene_time() : time_sec,
                .capture_bmp_path = capture_path, .profile_mode = profile_mode,
                .bike_paint_rgb = apply_paint ? cur_paint_rgb : nullptr,
                .brake_pitch = pb.active() ? pb.brake_pitch() : rider_feedback.brake_pitch,
                .rider_motion = (&shown == &live && !events.bus.active()) ? &rider_feedback.motion : nullptr,
                .ghost = ghost_opt.has_value() ? &(*ghost_opt) : nullptr,
                .street = &street, .traffic = &traffic_draws,
                .external = studio.shown() ? &studio_origin : (ext_inst.visible ? &ext_inst : nullptr),
                .sky = pb.active() ? pb.sky() : &sky_frame,
                .tire_effects = pb.active() ? nullptr : &tire_effects,
                .wake = pb.active() ? nullptr : &wake,
                .gates = (pb.active() || chasing) ? nullptr : gate_ptr,
                .active_gate_index = active_gate_idx, .workshop_mode = ws_mode,
                .arrows = arrows, .hud_verts = hud_verts.empty() ? nullptr : &hud_verts,
                .garage_preview = garage_preview.model ? &garage_preview : nullptr,
                .view_key = studio.editing()?9u:pb.active()?(0x80000000u | pb.view_generation()):
                            events.bus.onboard()?5u:unsigned(active_camera_view),
                .reset_history = reset_history,
                .pause_generation = pause_generation,
                .rider_generation = pb.active()?pb.view_generation():time_trial.attempt_serial(),
                .ghost_generation = pb.active()?pb.view_generation():
                    time_trial.attempt_serial()*4+(events.session.chase()?2u:in_practice?1u:0u),
            });

            ride_report.finish(st.rendered,
                std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-now).count(),
                st.swapchain_wait_ms,unsigned(renderer.generated_frames()-prior_generated),renderer,audio,
                st.second_acquire_ms,st.direct_generation);
            if (st.rendered) {
                history_reused=st.history_reused;
                ++valid_frames;
                ++fps_frames;
                const auto frame_end = std::chrono::steady_clock::now();
                if(perf.trace) perf.record(valid_frames,sim_ticks,
                    std::chrono::duration<double,std::milli>(frame_end-prev_valid_frame_time).count(),
                    std::chrono::duration<double,std::milli>(frame_end-now).count(),rider,st,
                    input_start==PerformanceCheck::Clock::time_point{} ? -1. :
                        std::chrono::duration<double,std::milli>(frame_end-input_start).count());
                if(perf_maps) perf.visible(valid_frames,renderer);
                if(paced) {
                    graphics.sample(frame_interval,std::chrono::duration<double>(frame_end-now).count(),
                        pacer.target(),!frozen && !modal() && map_loader.state()!=AsyncLoadState::Loading);
                    if(graphics.choice()!=renderer.choice()) {
                        renderer.configure(graphics.choice());
                        std::cout<<"[GPU] "<<graphics_names[int(renderer.choice().quality)]<<" scale="<<renderer.choice().scale<<'\n';
                    }
                }
                if (valid_frames > warmup_frames) {
                    if (!measure_started) {
                        measure_started = true;
                        measure_start_time = prev_valid_frame_time;
                    }
                    const double dt_ms = std::chrono::duration<double, std::milli>(frame_end - prev_valid_frame_time).count();
                    wall_total += dt_ms;
                    wall_max = std::max(wall_max, dt_ms);
                    if (wall_count < wall_window) wall_intervals_ms.push_back(dt_ms);
                    else wall_intervals_ms[wall_count % wall_window] = dt_ms;
                    ++wall_count;

                    gpu_sum.swapchain_wait_ms += st.swapchain_wait_ms;
                    gpu_sum.limbs_upload_ms   += st.limbs_upload_ms;
                    gpu_sum.shadow_ms         += st.shadow_ms;
                    gpu_sum.reflect_ms        += st.reflect_ms;
                    gpu_sum.scene_pre_wet_ms  += st.scene_pre_wet_ms;
                    gpu_sum.wet_capture_ms    += st.wet_capture_ms;
                    gpu_sum.scene_post_wet_ms += st.scene_post_wet_ms;
                    gpu_sum.rain_ms           += st.rain_ms;
                    gpu_sum.ssao_ms           += st.ssao_ms;
                    gpu_sum.bloom_ms          += st.bloom_ms;
                    gpu_sum.tone_ms           += st.tone_ms;
                    gpu_sum.fxaa_ms           += st.fxaa_ms;
                    gpu_sum.final_blit_ms     += st.final_blit_ms;
                    gpu_sum.total_gpu_ms      += st.total_gpu_ms;
                    shadow_draws_sum += st.draw_calls_shadow;
                    main_draws_sum   += st.draw_calls_main;
                    shadow_tris_sum  += st.tris_shadow;
                    main_tris_sum    += st.tris_main;
                    ++gpu_samples;
                }
                prev_valid_frame_time = frame_end;
            } else {
                ++skipped_frames;
                if (perf.trace && skipped_frames==1)
                    std::cerr<<"[SKIPPED] frame="<<valid_frames<<" flags="<<SDL_GetWindowFlags(window)
                             <<" swap="<<st.swapchain_wait_ms<<" error="<<SDL_GetError()<<'\n';
            }

            fps_timer += frame_interval;
            if (fps_timer >= 0.25) {
                current_fps = static_cast<double>(fps_frames) / fps_timer;
                if(profile.graphics.developer) {
                    resident_mib=int(std::lround(query_process_memory().working_set_mb));
                    main_draws=int(st.draw_calls_main);
                    main_triangles=int(st.tris_main);
                }
                fps_timer = 0.0;
                fps_frames = 0;
                char title[256];
                std::snprintf(
                    title, sizeof(title),
                    "FORZERO 2   " FZ_VERSION "   %.0f FPS",
                    current_fps);
                SDL_SetWindowTitle(window, title);
            }

            if(endurance.enabled() && endurance.sample(elapsed_ms,sim_ticks,st.rendered,
                double(renderer.gpu_static_mesh_bytes())/(1024.*1024.))) running=false;
            if (exit_after_ticks > 0 && sim_ticks >= exit_after_ticks) running = false;
            if (exit_after_frames > 0 && valid_frames >= exit_after_frames) running = false;
        }

        if (headless && !valid_frames) throw std::runtime_error("No offscreen frames rendered");
        if (verify_street) {
            if (sim_ticks<exit_after_ticks || std::find(custom_captured.begin(),custom_captured.end(),false)!=custom_captured.end()
                || (map_id=="whut" && !traffic_frames))
                throw std::runtime_error("Street scene verification failed");
            std::cout<<"[PASS] Street scene, visible traffic frames "<<traffic_frames<<'\n';
        }
        files.finish();
        if(verify_ride_ui && !active_check->passed) throw std::runtime_error("Ride UI verification interrupted");
        persist_profile();

        const auto app_end = std::chrono::steady_clock::now();
        const double total_sec = std::chrono::duration<double>(app_end - app_start).count();
        const double meas_sec = measure_started
            ? std::chrono::duration<double>(app_end - measure_start_time).count()
            : total_sec;
        const double wall_mean = wall_count ? wall_total / static_cast<double>(wall_count) : 0.0;
        const double wall_p50 = percentile(wall_intervals_ms, 0.50);
        const double wall_p95 = percentile(wall_intervals_ms, 0.95);
        const double wall_p99 = percentile(wall_intervals_ms, 0.99);
        const double eff_fps = (gpu_samples > 0 && meas_sec > 1e-4)
            ? (static_cast<double>(gpu_samples) / meas_sec)
            : (static_cast<double>(valid_frames) / std::max(1e-4, total_sec));
        const ProcessMemoryStats mem = query_process_memory();

        std::cout << "[OK] FORZERO 2 app exited cleanly: map=" << world->campus()
                  << " adapter=["<<renderer.device_name()<<"]"
                  << " driver=" << renderer.driver_name()
                  << " hdr=" << renderer.hdr_format_name()
                  << " shadowCache=" << (renderer.shadow_cache_enabled() ? "on" : "off")
                  << " present=" << renderer.active_present_mode_name()
                  << " drawable=" << renderer.display_width() << "x" << renderer.display_height()
                  << " render=" << renderer.last_width() << "x" << renderer.last_height()
                  << " quality=" << graphics_names[int(renderer.choice().quality)] << " scale=" << renderer.choice().scale
                  << " fsr=" << fsr_names[int(renderer.choice().fsr)] << " fsrActive=" << renderer.fsr_active()
                  << " fsrSharpness=" << renderer.choice().sharpness
                  << " fsrAlgorithm=" << fsr_algorithm_names[int(renderer.choice().fsr_algorithm)]
                  << " fsrApplied=" << (renderer.fsr31_active()?"fsr31":renderer.fsr_active()?"fsr1":"off")
                  << " frameGenerationRequested=" << renderer.choice().frame_generation
                  << " frameGeneration=" << renderer.generation_active()
                  << " generatedFrames=" << renderer.generated_frames()
                  << " fxaaQuality=" << fxaa_names[int(renderer.choice().details().fxaa)]
                  << " weather=" << sky_names[int(ride_sky.mode)] << " time=" << ride_sky.time_label()
                  << " validFrames=" << valid_frames
                  << " skippedFrames=" << skipped_frames
                  << " ticks=" << sim_ticks
                  << " wallFps=" << std::fixed << std::setprecision(1) << eff_fps
                  << " wallMs[mean=" << std::setprecision(2) << wall_mean
                  << " p50=" << wall_p50 << " p95=" << wall_p95 << " p99=" << wall_p99 << " max=" << wall_max << "]"
                  << " mem[ws=" << std::setprecision(1) << mem.working_set_mb
                  << " peak=" << mem.peak_working_set_mb << " priv=" << mem.private_mb << "MiB]"
                  << " finalPos=[" << std::setprecision(2) << rider.position.x << "," << rider.position.y << "," << rider.position.z << "]"
                  << " speed=" << rider.speed;
        if (wall_count > wall_window) std::cout << " wallPercentilesLastFrames=" << wall_window;
        std::cout << "\n";

        perf.report();
        if (gpu_samples > 0) {
            const double inv = 1.0 / static_cast<double>(gpu_samples);
            std::cout << "[STATS] samples=" << gpu_samples
                      << " swapWait=" << std::fixed << std::setprecision(3) << (gpu_sum.swapchain_wait_ms * inv) << "ms"
                      << " shadowDraws=" << (shadow_draws_sum / static_cast<std::uint64_t>(gpu_samples))
                      << " shadowTris=" << (shadow_tris_sum / static_cast<std::uint64_t>(gpu_samples))
                      << " mainDraws=" << (main_draws_sum / static_cast<std::uint64_t>(gpu_samples))
                      << " mainTris=" << (main_tris_sum / static_cast<std::uint64_t>(gpu_samples)) << "\n";
            if (profile_mode == GpuProfileMode::SingleFence) {
                std::cout << "[GPU-FRAME] singleFenceGpu=" << std::fixed << std::setprecision(3)
                          << (gpu_sum.total_gpu_ms * inv) << "ms"
                          << " swapWait=" << (gpu_sum.swapchain_wait_ms * inv) << "ms"
                          << " fenceOverhead=" << fence_overhead_ms << "ms\n";
            } else if (profile_mode == GpuProfileMode::PerStage || profile_mode == GpuProfileMode::SplitAO) {
                std::cout << "[GPU-STAGES] fenceOverhead=" << std::fixed << std::setprecision(3) << fence_overhead_ms << "ms"
                          << " | limbs=" << (gpu_sum.limbs_upload_ms * inv)
                          << " shadow=" << (gpu_sum.shadow_ms * inv)
                          << " reflect=" << (gpu_sum.reflect_ms * inv)
                          << " preWet=" << (gpu_sum.scene_pre_wet_ms * inv)
                          << " wetCap=" << (gpu_sum.wet_capture_ms * inv)
                          << " postWet=" << (gpu_sum.scene_post_wet_ms * inv)
                          << " rain=" << (gpu_sum.rain_ms * inv)
                          << " ssao=" << (gpu_sum.ssao_ms * inv)
                          << " bloom=" << (gpu_sum.bloom_ms * inv)
                          << " tone/post=" << (gpu_sum.tone_ms * inv)
                          << " fxaa=" << (gpu_sum.fxaa_ms * inv)
                          << " blit=" << (gpu_sum.final_blit_ms * inv)
                          << " | sum=" << (gpu_sum.total_gpu_ms * inv) << "ms"
                          << " swapWait=" << (gpu_sum.swapchain_wait_ms * inv) << "ms\n";
            }
        }

        if (pb.manual()) pb.end_manual();
        lifecycle.detach();
        journey.story.pause();
        if (journey.phone.active()) journey.save();
        if ((events.discoveries_pending || events.progress_file.pending()) && !flush_activity())
            std::cerr << "[ACTIVITY] Activity progress still not saved at exit\n";
        save_journal();
        actions.disconnect();
        controller.detach();
        music.save();
        audio.shutdown();
        map_loader.cancel_and_wait();
        renderer.shutdown();
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"%s",ex.what());
        // A scripted run reports to the caller and the device log. A blocking
        // native alert here would leave automation waiting for a human tap.
        bool checking=false;
        for(int i=1;i<argc;++i) {
            const std::string_view arg=argv[i];
            if(arg.starts_with("--verify-") || arg.starts_with("--endurance-seconds=") ||
               arg=="--isolate-script-input") checking=true;
        }
        if(!checking) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FORZERO 2", ex.what(), nullptr);
#elif defined(SDL_PLATFORM_WINDOWS)
        if(argc==1) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"FORZERO 2",
            ("无法启动骑行。请确认已完整解压游戏，显卡驱动支持 Vulkan。\n\n"+std::string(ex.what())).c_str(),nullptr);
#endif
        SDL_Quit();
        return 1;
    }
}
