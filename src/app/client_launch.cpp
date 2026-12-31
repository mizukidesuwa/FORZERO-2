#include "app/client_launch.hpp"
#include "app/endurance.hpp"
#include "app/verify_performance.hpp"
#include "app/verify_traffic_race.hpp"
#include "platform/client_paths.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <sstream>

namespace forzero {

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

bool ClientLaunch::parse(int argc,char** argv,EnduranceRide& endurance,
                         TrafficRaceCheck& traffic_race,PerformanceCheck& perf) {
    const ClientPaths paths;
    shader_dir=paths.shaders;
    save_dir=paths.saves;
    std::string present_mode_str = "vsync";
    std::string profile_gpu_str = "off";
#if defined(SDL_PLATFORM_WINDOWS) || defined(SDL_PLATFORM_MACOS)
    bool visible=false;
#endif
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
                throw std::runtime_error("--script-budget expects 400, 700 or open");
            script_budget = solo_budget_class(*script_budget);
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
            return false;
        }
    }

    verification.validate(show_version,endurance.enabled(),!script_inputs_path.empty());
    if ((script_mode || script_start || isolate_script_input || script_loadout || script_budget) && script_inputs_path.empty())
        throw std::runtime_error("Script settings require --script-inputs");
    if (script_budget && !script_loadout) throw std::runtime_error("--script-budget requires --script-loadout");
    if (show_version) return true;
    using Check=ClientCheck;
    const auto task=verification.task();
    if (script_midpoints && (!headless || task!=Check::None || script_inputs_path.empty() ||
                             !trace_camera || capture_sound || endurance.enabled()))
        throw std::runtime_error("--script-midpoints requires a headless --script-inputs --trace-camera ride");
    const bool perf_ride=task==Check::PerfRide;
    perf_maps=task==Check::PerfMaps;
    // A scripted benchmark uses an isolated profile. Allow the normal
    // free-ride presets for both timing and deterministic camera captures.
    perf_traffic=task==Check::None && perf.trace && !script_inputs_path.empty() &&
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
    work_play=task==Check::Light &&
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
    fixed_test=perf_ride || perf_maps || task==Check::TrafficRace || (task==Check::Light && !work_play) ||
        (perf.trace && (task==Check::Style || task==Check::Ride));
    if (perf_ride || perf_maps) {
        map_id=perf_ride?"whut":"bloomsbury";
        perf.trace=true;
    }
    if(perf.trace) perf.frames.reserve(2048);
    verify_ride_ui=verification.drives_ui() && !work_play;
    const bool verify_street=task==Check::Street;
    // A street check advances by simulation ticks. An OS pause or menu event
    // can otherwise freeze that clock while the window keeps rendering.
    isolate_check_input=headless || verify_ride_ui || verify_street || isolate_script_input;
    if ((task==Check::Workshop || task==Check::Reopen) && map_id.empty()) map_id="bloomsbury";
    if (task==Check::TrafficStop) {
        if (!map_id.empty() && map_id!="whut") throw std::runtime_error("Traffic stop requires --map=whut");
        map_id="whut";
    }
    if (task==Check::BikeLab || task==Check::TrailLab || task==Check::TrailAssembly || (task==Check::Hazard && !cli_vehicle_set)) {
        vehicle_name=task==Check::BikeLab?"bike":"trail";
        cli_vehicle_set=true;
    }

    requested_vsync=present_mode_str=="vsync";
    if (present_mode_str == "immediate") present_mode = PresentModeChoice::Immediate;
    else if (present_mode_str == "mailbox") present_mode = PresentModeChoice::Mailbox;
    if (headless) present_mode=PresentModeChoice::Offscreen;

    if (profile_gpu_str == "frame") profile_mode = GpuProfileMode::SingleFence;
    else if (profile_gpu_str == "stages") profile_mode = GpuProfileMode::PerStage;
    else if (profile_gpu_str == "stages-ao") profile_mode = GpuProfileMode::SplitAO;

    prepare_paths(paths.saves,endurance.enabled());
    return true;
}

void ClientLaunch::prepare_paths(const std::string& default_saves,bool endurance) {
    namespace fs=std::filesystem;
    if(endurance) {
        enable_audio=false;
        fs::path root=save_dir;
        if (save_dir==default_saves) {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
            root=fs::path(default_saves).parent_path()/"checks"/"endurance";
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
    if (verification.task()==ClientCheck::Street) {
        if (map_id!="whut" && map_id!="shunde2") throw std::runtime_error("Choose whut or shunde2 for street verification");
        exit_after_ticks=745;
        capture_ticks={480,672,735};
        if (capture_dir.empty()) capture_dir="build/street-"+map_id;
        fs::create_directories(capture_dir);
    }
    save_dir=verification.scratch(save_dir);
    if ((verify_ride_ui || verification.standalone()) && !capture_dir.empty()) fs::create_directories(capture_dir);
    if (!preview_dir.empty()) {
        if (!map_id.empty() || !mesh_path.empty() || !world_path.empty())
            throw std::runtime_error("--preview-map cannot override an official map");
        // Always isolate the preview from the active profile, even when
        // the caller supplies --save-dir or the user changes vehicles.
        save_dir=(fs::path("build/map-preview/sessions")/std::to_string(std::chrono::system_clock::now().time_since_epoch().count())).string();
    }
    interactive_profile = verification.uses_profile() && !endurance &&
        script_inputs_path.empty() && exit_after_frames < 0 && exit_after_ticks < 0;
}

} // namespace forzero
