#include "core/math.hpp"
#include "platform/input_actions.hpp"
#include "render/camera.hpp"
#include "render/gltf_loader.hpp"
#include "render/gpu_renderer.hpp"
#include "render/mesh_pack.hpp"
#include "sim/input.hpp"
#include "sim/params.hpp"
#include "sim/rider.hpp"
#include "world/map_world_query.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace forzero;

namespace {

// Hong Kong dam east bend-entry pose (from baselines/hk-dam-r5/manifest.json)
constexpr Vec3 kBendEntryPos = {44.01181980057087, 8.043, 155.92305033593516};
constexpr double kBendEntryHeading = 0.56;
// Mt. Parker Eagle Beak Bend (parker-lmd-downhill @ 290m from FORZERO-6/lab/hong-kong.js)
constexpr Vec3 kRidgeCanopySpawn = {-183.91276346157375, 0.041, -180.2608588223959};
constexpr double kRidgeCanopyHeading = 1.6083649067782826;
constexpr const char* kDefaultExternalGlb = "assets/external/dam-roadblock.glb";

struct ExternalPlacement {
    double x = 0.0;
    double z = 0.0;
    double yaw = 0.0;
    double scale = 1.0;
    bool custom_pos = false;
};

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

int run_external_collision_verify(
    const SimParams& params,
    MapWorldQuery& world,
    const std::string& glb_path,
    const ExternalPlacement& place) {
    const ExternalModel model = load_glb_model(glb_path, place.scale);
    if (model.submeshes.empty()) {
        throw std::runtime_error("External GLB has no submeshes: " + glb_path);
    }

    // Place the barrier 10 m straight ahead of dam start perpendicular to the road
    Rider rider = make_cyclist(params, world);
    const double hdg = rider.heading;
    const double obs_x = place.custom_pos ? place.x : (rider.position.x + std::cos(hdg) * 10.0);
    const double obs_z = place.custom_pos ? place.z : (rider.position.z + std::sin(hdg) * 10.0);
    const double obs_yaw = place.custom_pos ? place.yaw : (kPi * 0.5 - hdg);
    const double obs_y = world.ride_elevation(obs_x, obs_z);

    if (!world.safe_to_ride(obs_x, obs_z, false, true)) {
        throw std::runtime_error("External collision test expects clear road before adding obstacle");
    }

    // Register OBB footprint from loaded GLB bounds
    // Note: mat4_placement(pos, 0, yaw, 0) rotates local +X to (cos(yaw), -sin(yaw)),
    // while MapWorldQuery::close_to_block rotates world delta by +yaw; using -obs_yaw aligns OBB axes.
    world.add_obstacle_footprint(obs_x, obs_z, model.width(), model.depth(), -obs_yaw, obs_y + model.height());
    if (world.safe_to_ride(obs_x, obs_z, false, true)) {
        throw std::runtime_error("External GLB footprint failed to block obstacle center");
    }

    const WeatherParams& day = params.weather_for("day");
    DriveInput throttle_in;
    throttle_in.gas = true;

    double min_dist = 1e9;
    double peak_speed = 0.0;
    bool hit_detected = false;
    bool penetrated = false;

    for (int tick = 0; tick < 600; ++tick) {
        const double prev_speed = rider.speed;
        const double clock_sec = static_cast<double>(tick) * params.clock.physics_step;
        const double now_ms = static_cast<double>(tick) * params.clock.step_ms;
        move_cyclist(rider, throttle_in, params.clock.physics_step, false, clock_sec, now_ms,
                     day, RideMode::Standard, true, world, params);

        const double dx = rider.position.x - obs_x;
        const double dz = rider.position.z - obs_z;
        const double dist = std::hypot(dx, dz);
        min_dist = std::min(min_dist, dist);
        peak_speed = std::max(peak_speed, rider.speed);

        if (dist < 2.2 && (rider.speed < prev_speed - 0.5 || rider.crash_time > 0.0)) {
            hit_detected = true;
        }
        // Rider should never reach the interior core of the obstacle
        if (dist < std::min(model.width(), model.depth()) * 0.35) {
            penetrated = true;
        }
    }

    if (penetrated) {
        throw std::runtime_error("Rider penetrated through external GLB obstacle footprint!");
    }
    if (!hit_detected || min_dist > 2.2) {
        throw std::runtime_error("Rider did not physically collide with external GLB obstacle (minDist=" + std::to_string(min_dist) + ")");
    }

    std::cout << "[OK] External GLB material+collision verified: path=" << glb_path
              << " submeshes=" << model.submeshes.size()
              << " size=[" << std::fixed << std::setprecision(2)
              << model.width() << "x" << model.height() << "x" << model.depth() << "m]"
              << " peakSpeed=" << peak_speed << "m/s"
              << " minDist=" << min_dist << "m"
              << " penetrated=false\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::string baseline_dir = "baselines/hk-dam-r5";
        std::string mesh_path = "assets/hk-dam-r5/scene.fzmesh";
        std::string shader_dir;
        std::string script_inputs_path;
        std::string capture_dir;
        std::string weather_name = "day";
        std::string preset_name = "dam";
        std::string external_model_path;
        ExternalPlacement ext_place;
        std::vector<int> capture_ticks;
        bool start_fullscreen = false;
        bool verify_collision = false;
        bool prefer_low_power = false;
        int init_w = 1280;
        int init_h = 720;
        int exit_after_ticks = -1;

        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg.rfind("--baseline-dir=", 0) == 0) baseline_dir = arg.substr(15);
            else if (arg.rfind("--mesh=", 0) == 0) mesh_path = arg.substr(7);
            else if (arg.rfind("--shader-dir=", 0) == 0) shader_dir = arg.substr(13);
            else if (arg.rfind("--script-inputs=", 0) == 0) script_inputs_path = arg.substr(16);
            else if (arg.rfind("--capture-dir=", 0) == 0) capture_dir = arg.substr(14);
            else if (arg.rfind("--capture-ticks=", 0) == 0) capture_ticks = parse_int_list(arg.substr(16));
            else if (arg.rfind("--weather=", 0) == 0) weather_name = arg.substr(10);
            else if (arg.rfind("--preset=", 0) == 0) preset_name = arg.substr(9);
            else if (arg.rfind("--external-model=", 0) == 0) external_model_path = arg.substr(17);
            else if (arg.rfind("--external-pos=", 0) == 0) {
                if (!parse_external_pos(arg.substr(15), ext_place)) {
                    throw std::runtime_error("Invalid --external-pos=x,z[,yaw[,scale]]");
                }
            }
            else if (arg.rfind("--width=", 0) == 0) init_w = std::max(320, std::stoi(arg.substr(8)));
            else if (arg.rfind("--height=", 0) == 0) init_h = std::max(240, std::stoi(arg.substr(9)));
            else if (arg == "--fullscreen") start_fullscreen = true;
            else if (arg == "--verify-collision") verify_collision = true;
            else if (arg == "--low-power") prefer_low_power = true;
            else if (arg.rfind("--exit-after-ticks=", 0) == 0) exit_after_ticks = std::stoi(arg.substr(19));
            else {
                std::cerr << "Unknown argument: " << arg << "\n";
                return 2;
            }
        }

        const SimParams params = load_sim_params((fs::path(baseline_dir) / "params.json").string());
        MapWorldQuery world((fs::path(baseline_dir) / "world-tai-tam-tuk-r5.json").string(), params.flyover_clearance);

        if (verify_collision) {
            const std::string glb = external_model_path.empty() ? kDefaultExternalGlb : external_model_path;
            return run_external_collision_verify(params, world, glb, ext_place);
        }

        if (shader_dir.empty()) {
            const fs::path exe_dir = fs::path(argv[0]).parent_path();
            if (fs::exists(exe_dir / "shaders")) shader_dir = (exe_dir / "shaders").string();
            else shader_dir = "build/shaders";
        }

        const MeshPack meshes = load_mesh_pack(mesh_path);

        std::vector<DriveInput> scripted_inputs;
        if (!script_inputs_path.empty()) {
            scripted_inputs = load_drive_inputs_jsonl(script_inputs_path);
        }

        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        }

        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
        if (start_fullscreen) flags |= SDL_WINDOW_FULLSCREEN;

        SDL_Window* window = SDL_CreateWindow("FORZERO-2 | HK Dam R5 (P2)", init_w, init_h, flags);
        if (!window) {
            SDL_Quit();
            throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
        }

        GpuRenderer renderer;
        renderer.init(window, shader_dir, meshes, prefer_low_power);

        InputActions actions;
        RideCamera camera;
        Rider rider = make_cyclist(params, world);
        if (preset_name == "bend") {
            relocate_rider(rider, kBendEntryPos, kBendEntryHeading, params);
            rider.speed = 8.5;
        } else if (preset_name == "ridge") {
            const Vec3 rground = world.course_ground(params.course, kRidgeCanopySpawn);
            relocate_rider(rider, rground, kRidgeCanopyHeading, params);
            rider.speed = 0.0;
        }
        RideMode ride_mode = RideMode::Standard;
        bool is_rain = (weather_name == "rain");
        bool is_fullscreen = start_fullscreen;
        bool paused = false;
        bool running = true;

        std::optional<ExternalModel> ext_model;
        ExternalInstance ext_inst{};
        ext_inst.visible = false;

        auto place_external_model = [&](const std::string& glb_path, double x, double z, double yaw, double scale) {
            ext_model = load_glb_model(glb_path, scale);
            renderer.set_external_model(*ext_model);
            const double y = world.ride_elevation(x, z);
            ext_inst.position = {x, y, z};
            ext_inst.yaw = yaw;
            ext_inst.visible = true;
            world.clear_dynamic_obstacles();
            world.add_obstacle_footprint(x, z, ext_model->width(), ext_model->depth(), -yaw, y + ext_model->height());
        };

        if (!external_model_path.empty()) {
            const double hdg = rider.heading;
            const double ex = ext_place.custom_pos ? ext_place.x : (rider.position.x + std::cos(hdg) * 11.5);
            const double ez = ext_place.custom_pos ? ext_place.z : (rider.position.z + std::sin(hdg) * 11.5);
            const double eyaw = ext_place.custom_pos ? ext_place.yaw : (kPi * 0.5 - hdg);
            place_external_model(external_model_path, ex, ez, eyaw, ext_place.scale);
        }

        int sim_ticks = 0;
        double accumulator = 0.0;
        double fps_timer = 0.0;
        int fps_frames = 0;
        double current_fps = 0.0;
        int total_frames = 0;

        std::vector<bool> custom_captured(capture_ticks.size(), false);
        bool captured_start = false;
        bool captured_apex = false;
        bool captured_end = false;

        const auto app_start = std::chrono::steady_clock::now();
        auto prev_time = app_start;

        while (running) {
            const auto now = std::chrono::steady_clock::now();
            const double frame_dt = std::min(0.05, std::chrono::duration<double>(now - prev_time).count());
            prev_time = now;
            const double elapsed_ms = std::chrono::duration<double, std::milli>(now - app_start).count();

            int win_w = 1280, win_h = 720;
            SDL_GetWindowSize(window, &win_w, &win_h);

            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_EVENT_QUIT) {
                    running = false;
                } else if (ev.type == SDL_EVENT_WINDOW_MINIMIZED || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    if (scripted_inputs.empty()) {
                        paused = true;
                        actions.release_all();
                    }
                } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                    if (ev.key.scancode == SDL_SCANCODE_F11 ||
                        (ev.key.scancode == SDL_SCANCODE_RETURN && (ev.key.mod & SDL_KMOD_ALT))) {
                        is_fullscreen = !is_fullscreen;
                        SDL_SetWindowFullscreen(window, is_fullscreen);
                    } else if (ev.key.scancode == SDL_SCANCODE_P || ev.key.scancode == SDL_SCANCODE_ESCAPE) {
                        paused = !paused;
                        if (paused) actions.release_all();
                    } else if (ev.key.scancode == SDL_SCANCODE_R) {
                        relocate_rider(rider, world.course_ground(params.course, params.course.spawn), params.course.heading, params);
                        rider.speed = 0.0;
                        rider.travel = 0.0;
                        camera.reset();
                    } else if (ev.key.scancode == SDL_SCANCODE_B) {
                        relocate_rider(rider, kBendEntryPos, kBendEntryHeading, params);
                        rider.speed = 8.5;
                        camera.reset();
                    } else if (ev.key.scancode == SDL_SCANCODE_G) {
                        relocate_rider(rider, world.course_ground(params.course, kRidgeCanopySpawn), kRidgeCanopyHeading, params);
                        rider.speed = 0.0;
                        camera.reset();
                    } else if (ev.key.scancode == SDL_SCANCODE_T) {
                        is_rain = !is_rain;
                    } else if (ev.key.scancode == SDL_SCANCODE_M) {
                        ride_mode = (ride_mode == RideMode::Standard) ? RideMode::Advanced
                                  : (ride_mode == RideMode::Advanced) ? RideMode::Pro
                                  : RideMode::Standard;
                    } else if (ev.key.scancode == SDL_SCANCODE_X) {
                        if (ext_inst.visible) {
                            ext_inst.visible = false;
                            world.clear_dynamic_obstacles();
                        } else {
                            const std::string glb = external_model_path.empty() ? kDefaultExternalGlb : external_model_path;
                            if (fs::exists(glb)) {
                                const double ex = rider.position.x + std::cos(rider.heading) * 12.0;
                                const double ez = rider.position.z + std::sin(rider.heading) * 12.0;
                                const double eyaw = kPi * 0.5 - rider.heading;
                                place_external_model(glb, ex, ez, eyaw, ext_place.scale);
                            }
                        }
                    }
                }
                actions.handle_event(ev, elapsed_ms, win_w, win_h, params);
            }

            const WeatherParams& weather = params.weather_for(is_rain ? "rain" : "day");
            if (!paused) {
                if (!scripted_inputs.empty()) {
                    for (int k = 0; k < 2; ++k) {
                        const DriveInput in = (static_cast<std::size_t>(sim_ticks) < scripted_inputs.size())
                            ? scripted_inputs[static_cast<std::size_t>(sim_ticks)]
                            : DriveInput{};
                        const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                        const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                        move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode, true, world, params);
                        ++sim_ticks;
                    }
                } else {
                    accumulator += frame_dt;
                    while (accumulator >= params.clock.physics_step) {
                        const DriveInput in = actions.sample(elapsed_ms, sim_ticks, params);
                        const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                        const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                        move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode, true, world, params);
                        accumulator -= params.clock.physics_step;
                        ++sim_ticks;
                    }
                }
            }

            int pix_w = win_w, pix_h = win_h;
            SDL_GetWindowSizeInPixels(window, &pix_w, &pix_h);
            const double aspect = (pix_h > 0) ? (static_cast<double>(pix_w) / static_cast<double>(pix_h)) : (16.0 / 9.0);
            const double cam_dt = !scripted_inputs.empty() ? (1.0 / 60.0) : frame_dt;
            const CameraFrame& cam = camera.update_third_person(rider, world, aspect, cam_dt);

            std::string capture_path;
            if (!capture_dir.empty()) {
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

            const double time_sec = !scripted_inputs.empty()
                ? (static_cast<double>(sim_ticks) * params.clock.physics_step)
                : (elapsed_ms * 0.001);
            renderer.render_frame(cam, rider, is_rain, time_sec, ext_inst.visible ? &ext_inst : nullptr, capture_path);
            ++total_frames;

            fps_timer += frame_dt;
            ++fps_frames;
            if (fps_timer >= 0.25) {
                current_fps = static_cast<double>(fps_frames) / fps_timer;
                fps_timer = 0.0;
                fps_frames = 0;
                char title[256];
                std::snprintf(
                    title, sizeof(title),
                    "FORZERO-2 | %.1f km/h | %s | %s | %.0f FPS%s | WASD/Shift R:Dam B:Bend G:Ridge T:Weather X:GLB F11:FS",
                    rider.speed * 3.6,
                    ride_mode_name(ride_mode).c_str(),
                    is_rain ? "rain" : "day",
                    current_fps,
                    paused ? " [PAUSED]" : "");
                SDL_SetWindowTitle(window, title);
            }

            if (exit_after_ticks > 0 && sim_ticks >= exit_after_ticks) {
                running = false;
            }
        }

        const double total_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - app_start).count();
        std::cout << "[OK] FORZERO-2 app exited cleanly: driver=" << renderer.driver_name()
                  << " drawable=" << renderer.last_width() << "x" << renderer.last_height()
                  << " fullscreen=" << (is_fullscreen ? "true" : "false")
                  << " weather=" << (is_rain ? "rain" : "day")
                  << " ticks=" << sim_ticks
                  << " frames=" << total_frames
                  << " avgFps=" << std::fixed << std::setprecision(1) << (total_frames / std::max(1e-4, total_sec))
                  << " finalPos=[" << std::setprecision(2) << rider.position.x << "," << rider.position.y << "," << rider.position.z << "]"
                  << " speed=" << rider.speed << "\n";

        renderer.shutdown();
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << ex.what() << "\n";
        SDL_Quit();
        return 1;
    }
}
