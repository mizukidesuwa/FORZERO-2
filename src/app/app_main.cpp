#include "core/math.hpp"
#include "platform/input_actions.hpp"
#include "platform/memory_stats.hpp"
#include "render/camera.hpp"
#include "render/gltf_loader.hpp"
#include "render/gpu_renderer.hpp"
#include "render/mesh_pack.hpp"
#include "sim/input.hpp"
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
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace forzero;

namespace {

constexpr Vec3 kBendEntryPos = {44.01181980057087, 8.043, 155.92305033593516};
constexpr double kBendEntryHeading = 0.56;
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

double percentile(std::vector<double> vals, double p) {
    if (vals.empty()) return 0.0;
    std::sort(vals.begin(), vals.end());
    const double idx = clamp(p, 0.0, 1.0) * static_cast<double>(vals.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(std::floor(idx));
    const std::size_t hi = std::min(vals.size() - 1, lo + 1);
    return mix(vals[lo], vals[hi], idx - static_cast<double>(lo));
}

std::vector<MapDescriptor> build_map_catalog() {
    return {
        {"tai-tam-tuk", "HK Tai Tam Dam", "assets/maps/tai-tam-tuk/scene.fzmesh", "assets/maps/tai-tam-tuk/world.fzwq"},
        {"bloomsbury", "London UCL", "assets/maps/bloomsbury/scene.fzmesh", "assets/maps/bloomsbury/world.fzwq"},
        {"yuehai", "SZU Yuehai", "assets/maps/yuehai/scene.fzmesh", "assets/maps/yuehai/world.fzwq"},
    };
}

const MapDescriptor* find_map_desc(const std::vector<MapDescriptor>& catalog, const std::string& id) {
    for (const auto& m : catalog) {
        if (m.id == id) return &m;
    }
    return nullptr;
}

void spawn_rider_on_map(
    Rider& rider,
    RideCamera& camera,
    const SimParams& params,
    MapWorldQuery& world,
    const std::string& preset_name) {
    if (world.campus() == "tai-tam-tuk") {
        rider = make_cyclist(params, world);
        if (preset_name == "bend") {
            relocate_rider(rider, kBendEntryPos, kBendEntryHeading, params);
            rider.speed = 8.5;
        } else if (preset_name == "ridge") {
            const Vec3 rground = world.course_ground(params.course, kRidgeCanopySpawn);
            relocate_rider(rider, rground, kRidgeCanopyHeading, params);
            rider.speed = 0.0;
        }
    } else {
        const MapSpawnPoint* sp = world.find_spawn(preset_name);
        if (!sp && !world.spawns().empty()) sp = &world.spawns().front();
        const double sx = sp ? sp->x : 0.0;
        const double sz = sp ? sp->z : 0.0;
        const double hdg = sp ? sp->heading : 0.0;
        const double sy = world.ride_elevation(sx, sz) + params.course.spawn.y;
        rider = make_cyclist(params, world);
        relocate_rider(rider, {sx, sy, sz}, hdg, params);
        rider.speed = 0.0;
        rider.travel = 0.0;
    }
    camera.reset();
}

void write_corrupted_copy(const std::string& src_path, const std::string& dst_path, bool truncate_only) {
    std::ifstream ifs(src_path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Cannot open source for corrupt test: " + src_path);
    const std::streamsize sz = ifs.tellg();
    ifs.seekg(0, std::ios::beg);
    const std::size_t keep = truncate_only ? std::min<std::size_t>(static_cast<std::size_t>(sz), 200u)
                                           : static_cast<std::size_t>(sz);
    std::vector<char> buf(keep);
    ifs.read(buf.data(), static_cast<std::streamsize>(keep));
    if (!truncate_only && buf.size() > 256u) {
        buf[200] ^= static_cast<char>(0x5A);
        buf[201] ^= static_cast<char>(0xA5);
    }
    fs::create_directories(fs::path(dst_path).parent_path());
    std::ofstream ofs(dst_path, std::ios::binary | std::ios::trunc);
    ofs.write(buf.data(), static_cast<std::streamsize>(buf.size()));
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

    Rider rider = make_cyclist(params, world);
    const double hdg = rider.heading;
    const double obs_x = place.custom_pos ? place.x : (rider.position.x + std::cos(hdg) * 10.0);
    const double obs_z = place.custom_pos ? place.z : (rider.position.z + std::sin(hdg) * 10.0);
    const double obs_yaw = place.custom_pos ? place.yaw : (kPi * 0.5 - hdg);
    const double obs_y = world.ride_elevation(obs_x, obs_z);

    if (!world.safe_to_ride(obs_x, obs_z, false, true)) {
        throw std::runtime_error("External collision test expects clear road before adding obstacle");
    }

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

int run_three_maps_verify(
    const std::vector<MapDescriptor>& catalog,
    const SimParams& params,
    GpuRenderer& renderer,
    SDL_Window* window,
    std::unique_ptr<MapWorldQuery>& active_world,
    bool is_rain,
    const std::string& capture_dir,
    int ride_frames,
    int init_w,
    int init_h) {
    using Clock = std::chrono::steady_clock;
    const WeatherParams& weather = params.weather_for(is_rain ? "rain" : "day");
    RideCamera camera;
    Rider rider;
    spawn_rider_on_map(rider, camera, params, *active_world, "");

    auto pump_quit = [&]() {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) return false;
        }
        return true;
    };

    auto ride_segment = [&](const std::string& tag, int frames, const std::string& bmp_name,
                            double read_ms, double decode_ms, double upload_ms, double first_frame_ms, double first_ctrl_ms) {
        std::vector<double> dt_ms;
        dt_ms.reserve(static_cast<std::size_t>(frames));
        DriveInput gas;
        gas.gas = true;
        int sim_tick = 0;
        const int cap_idx = std::min(std::max(0, frames - 1), 30);
        const Vec3 start_pos = rider.position;
        int valid = 0;
        auto prev_t = Clock::now();
        double seg_first_frame_ms = first_frame_ms;
        double seg_first_ctrl_ms = first_ctrl_ms;

        for (int f = 0; f < frames; ++f) {
            if (!pump_quit()) break;
            for (int k = 0; k < 2; ++k) {
                const double csec = static_cast<double>(sim_tick) * params.clock.physics_step;
                const double nms = static_cast<double>(sim_tick) * params.clock.step_ms;
                move_cyclist(rider, gas, params.clock.physics_step, false, csec, nms,
                             weather, RideMode::Standard, true, *active_world, params);
                ++sim_tick;
            }
            int pw = init_w, ph = init_h;
            SDL_GetWindowSizeInPixels(window, &pw, &ph);
            const double aspect = (ph > 0) ? (static_cast<double>(pw) / static_cast<double>(ph)) : (16.0 / 9.0);
            const CameraFrame& cam = camera.update_third_person(rider, *active_world, aspect, 1.0 / 60.0);

            std::string cap_path;
            if (!capture_dir.empty() && !bmp_name.empty() && f == cap_idx) {
                cap_path = (fs::path(capture_dir) / bmp_name).string();
            }
            const FrameGpuStats st = renderer.render_frame(
                cam, rider, is_rain, static_cast<double>(sim_tick) * params.clock.physics_step, nullptr, cap_path, GpuProfileMode::Off);
            const auto now = Clock::now();
            if (st.rendered) {
                ++valid;
                if (f >= 5 && cap_path.empty()) {
                    dt_ms.push_back(std::chrono::duration<double, std::milli>(now - prev_t).count());
                }
            }
            prev_t = now;
        }
        const double mean_ms = dt_ms.empty() ? 0.0
            : (std::accumulate(dt_ms.begin(), dt_ms.end(), 0.0) / static_cast<double>(dt_ms.size()));
        const double fps = (mean_ms > 1e-4) ? (1000.0 / mean_ms) : 0.0;
        const double p95 = percentile(dt_ms, 0.95);
        const double p99 = percentile(dt_ms, 0.99);
        const double moved = std::hypot(rider.position.x - start_pos.x, rider.position.z - start_pos.z);
        const ProcessMemoryStats mem = query_process_memory();
        const double gpu_mb = static_cast<double>(renderer.gpu_static_mesh_bytes()) / (1024.0 * 1024.0);

        std::cout << "[HOP] " << std::left << std::setw(24) << tag
                  << std::right << std::fixed
                  << " valid=" << valid
                  << " moved=" << std::setprecision(1) << moved << "m"
                  << " fps=" << std::setprecision(1) << fps
                  << " p95=" << std::setprecision(2) << p95
                  << " p99=" << p99 << "ms"
                  << " | read=" << std::setprecision(1) << read_ms
                  << " dec=" << decode_ms
                  << " upl=" << upload_ms
                  << " ff=" << seg_first_frame_ms
                  << " ctrl=" << seg_first_ctrl_ms << "ms"
                  << " | ws=" << std::setprecision(1) << mem.working_set_mb
                  << " peak=" << mem.peak_working_set_mb
                  << " priv=" << mem.private_mb
                  << " gpuStatic=" << gpu_mb << "MiB\n";

        if (valid == 0 || moved < 0.2) {
            throw std::runtime_error("Hop failed basic render/motion check: " + tag);
        }
    };

    auto async_switch = [&](const std::string& dst_id, const std::string& tag, const std::string& bmp_name) {
        const MapDescriptor* desc = find_map_desc(catalog, dst_id);
        if (!desc) throw std::runtime_error("Unknown map id: " + dst_id);

        const auto t_start = Clock::now();
        MapAsyncLoader loader;
        loader.start(*desc, params.flyover_clearance);
        while (loader.state() == AsyncLoadState::Loading) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (loader.state() != AsyncLoadState::Ready) {
            throw std::runtime_error("Async load failed for " + dst_id + ": " + loader.error());
        }
        auto bundle = loader.take_ready();
        const double read_ms = bundle->read_ms;
        const double decode_ms = bundle->decode_ms;
        const double upload_ms = renderer.replace_map_meshes(bundle->mesh, false);
        active_world = std::move(bundle->world);
        bundle.reset(); // Release CPU staging MeshPack before riding
        spawn_rider_on_map(rider, camera, params, *active_world, "");

        int pw = init_w, ph = init_h;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        const double aspect = (ph > 0) ? (static_cast<double>(pw) / static_cast<double>(ph)) : (16.0 / 9.0);
        const CameraFrame& cam = camera.update_third_person(rider, *active_world, aspect, 1.0 / 60.0);
        const FrameGpuStats first_st = renderer.render_frame(cam, rider, is_rain, 0.0, nullptr, "", GpuProfileMode::Off);
        const double first_frame_ms = std::chrono::duration<double, std::milli>(Clock::now() - t_start).count();
        if (!first_st.rendered) throw std::runtime_error("First frame failed to render on " + dst_id);

        DriveInput gas;
        gas.gas = true;
        move_cyclist(rider, gas, params.clock.physics_step, false, 0.0, 0.0,
                     weather, RideMode::Standard, true, *active_world, params);
        const double first_ctrl_ms = std::chrono::duration<double, std::milli>(Clock::now() - t_start).count();

        ride_segment(tag, ride_frames, bmp_name, read_ms, decode_ms, upload_ms, first_frame_ms, first_ctrl_ms);
    };

    std::cout << "=== THREE-MAP VERIFICATION START (driver=" << renderer.driver_name()
              << " hdr=" << renderer.hdr_format_name()
              << " shadowCache=" << (renderer.shadow_cache_enabled() ? "on" : "off")
              << " present=" << renderer.active_present_mode_name()
              << " " << init_w << "x" << init_h
              << " weather=" << (is_rain ? "rain" : "day") << ") ===\n";

    // 1. First visit HK -> London -> HK -> Yuehai -> London -> Yuehai
    ride_segment("1-hk-first", ride_frames, "01-hk-first.bmp", 0.0, 0.0, 0.0, 0.0, 0.0);
    async_switch("bloomsbury", "2-hk->london", "02-london-first.bmp");
    async_switch("tai-tam-tuk", "3-london->hk", "");
    async_switch("yuehai", "4-hk->yuehai", "03-yuehai-first.bmp");
    async_switch("bloomsbury", "5-yuehai->london", "");
    async_switch("yuehai", "6-london->yuehai", "");

    // 7. Mid-load cancellation test
    {
        MapAsyncLoader loader;
        loader.start(*find_map_desc(catalog, "bloomsbury"), params.flyover_clearance);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        loader.cancel_and_wait();
        if (loader.state() != AsyncLoadState::Cancelled || active_world->campus() != "yuehai") {
            throw std::runtime_error("Mid-load cancellation test failed");
        }
        ride_segment("7-cancel-keep-yuehai", 20, "", 0.0, 0.0, 0.0, 0.0, 0.0);
        std::cout << "[PASS] Recovery #1: Mid-load cancel kept yuehai active and rideable\n";
    }

    // 8. Corrupted package recovery test (.fzmesh CRC + .fzwq truncation)
    {
        const fs::path tmp_dir = fs::path("build/tmp-corrupt");
        const std::string bad_mesh = (tmp_dir / "bad.fzmesh").string();
        const std::string bad_world = (tmp_dir / "bad.fzwq").string();
        write_corrupted_copy("assets/maps/tai-tam-tuk/scene.fzmesh", bad_mesh, false);
        write_corrupted_copy("assets/maps/tai-tam-tuk/world.fzwq", bad_world, true);

        auto try_bad = [&](const MapDescriptor& bad_desc, const char* label) {
            MapAsyncLoader loader;
            loader.start(bad_desc, params.flyover_clearance);
            while (loader.state() == AsyncLoadState::Loading) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (loader.state() != AsyncLoadState::Failed) {
                throw std::runtime_error(std::string("Corrupt load unexpectedly succeeded: ") + label);
            }
            std::cout << "[PASS] Recovery #2 (" << label << "): caught \"" << loader.error() << "\"\n";
        };
        try_bad({"corrupt-mesh", "bad", bad_mesh, "assets/maps/tai-tam-tuk/world.fzwq"}, "bad-fzmesh-crc");
        try_bad({"corrupt-world", "bad", "assets/maps/tai-tam-tuk/scene.fzmesh", bad_world}, "truncated-fzwq");

        std::error_code ec;
        fs::remove_all(tmp_dir, ec);
        ride_segment("8-corrupt-keep-yuehai", 20, "", 0.0, 0.0, 0.0, 0.0, 0.0);
    }

    // 9. Injected GPU upload failure rollback + successful retry
    {
        MapAsyncLoader loader;
        loader.start(*find_map_desc(catalog, "bloomsbury"), params.flyover_clearance);
        while (loader.state() == AsyncLoadState::Loading) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (loader.state() != AsyncLoadState::Ready) {
            throw std::runtime_error("Retry preload failed: " + loader.error());
        }
        auto bundle = loader.take_ready();
        const std::size_t before_gpu = renderer.gpu_static_mesh_bytes();
        bool caught = false;
        try {
            renderer.replace_map_meshes(bundle->mesh, /*inject_upload_fail=*/true);
        } catch (const std::exception& e) {
            caught = true;
            std::cout << "[PASS] Recovery #3a (upload-fail rollback): caught \"" << e.what() << "\"\n";
        }
        if (!caught || renderer.gpu_static_mesh_bytes() != before_gpu || active_world->campus() != "yuehai") {
            throw std::runtime_error("GPU upload failure did not cleanly roll back to yuehai");
        }
        ride_segment("9a-rollback-keep-yuehai", 20, "", 0.0, 0.0, 0.0, 0.0, 0.0);

        const double read_ms = bundle->read_ms;
        const double decode_ms = bundle->decode_ms;
        const double retry_upl = renderer.replace_map_meshes(bundle->mesh, /*inject_upload_fail=*/false);
        active_world = std::move(bundle->world);
        bundle.reset();
        spawn_rider_on_map(rider, camera, params, *active_world, "");
        ride_segment("9b-retry-london-ok", 45, "", read_ms, decode_ms, retry_upl, 0.0, 0.0);
        std::cout << "[PASS] Recovery #3b: Retry upload into London succeeded cleanly\n";
    }

    std::cout << "=== THREE-MAP VERIFICATION PASSED ===\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::string baseline_dir = "baselines/hk-dam-r5";
        std::string map_id = "tai-tam-tuk";
        std::string mesh_path;
        std::string world_path;
        std::string shader_dir;
        std::string script_inputs_path;
        std::string capture_dir;
        std::string weather_name = "day";
        std::string preset_name = "dam";
        std::string external_model_path;
        std::string present_mode_str = "vsync";
        std::string profile_gpu_str = "off";
        ExternalPlacement ext_place;
        std::vector<int> capture_ticks;
        bool start_fullscreen = false;
        bool verify_collision = false;
        bool verify_three_maps = false;
        bool prefer_low_power = false;
        bool shadow_cache = true;
        int init_w = 1280;
        int init_h = 720;
        int exit_after_ticks = -1;
        int exit_after_frames = -1;
        int warmup_frames = 20;
        int ride_frames = 90;

        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg.rfind("--baseline-dir=", 0) == 0) baseline_dir = arg.substr(15);
            else if (arg.rfind("--map=", 0) == 0) map_id = arg.substr(6);
            else if (arg.rfind("--mesh=", 0) == 0) mesh_path = arg.substr(7);
            else if (arg.rfind("--world=", 0) == 0) world_path = arg.substr(8);
            else if (arg.rfind("--shader-dir=", 0) == 0) shader_dir = arg.substr(13);
            else if (arg.rfind("--script-inputs=", 0) == 0) script_inputs_path = arg.substr(16);
            else if (arg.rfind("--capture-dir=", 0) == 0) capture_dir = arg.substr(14);
            else if (arg.rfind("--capture-ticks=", 0) == 0) capture_ticks = parse_int_list(arg.substr(16));
            else if (arg.rfind("--weather=", 0) == 0) weather_name = arg.substr(10);
            else if (arg.rfind("--preset=", 0) == 0) preset_name = arg.substr(9);
            else if (arg.rfind("--present-mode=", 0) == 0) present_mode_str = arg.substr(15);
            else if (arg.rfind("--profile-gpu=", 0) == 0) profile_gpu_str = arg.substr(14);
            else if (arg.rfind("--warmup-frames=", 0) == 0) warmup_frames = std::max(0, std::stoi(arg.substr(16)));
            else if (arg.rfind("--ride-frames=", 0) == 0) ride_frames = std::max(20, std::stoi(arg.substr(14)));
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
            else if (arg == "--verify-three-maps") verify_three_maps = true;
            else if (arg == "--low-power") prefer_low_power = true;
            else if (arg == "--shadow-cache=on") shadow_cache = true;
            else if (arg == "--shadow-cache=off") shadow_cache = false;
            else if (arg.rfind("--exit-after-ticks=", 0) == 0) exit_after_ticks = std::stoi(arg.substr(19));
            else if (arg.rfind("--exit-after-frames=", 0) == 0) exit_after_frames = std::stoi(arg.substr(20));
            else {
                std::cerr << "Unknown argument: " << arg << "\n";
                return 2;
            }
        }

        const auto catalog = build_map_catalog();
        const MapDescriptor* init_desc = find_map_desc(catalog, map_id);
        if (mesh_path.empty()) {
            if (init_desc && fs::exists(init_desc->mesh_path)) mesh_path = init_desc->mesh_path;
            else mesh_path = "assets/hk-dam-r5/scene.fzmesh";
        }
        if (world_path.empty()) {
            if (init_desc && fs::exists(init_desc->world_path)) world_path = init_desc->world_path;
            else world_path = (fs::path(baseline_dir) / "world-tai-tam-tuk-r5.json").string();
        }

        PresentModeChoice present_mode = PresentModeChoice::Vsync;
        if (present_mode_str == "immediate") present_mode = PresentModeChoice::Immediate;
        else if (present_mode_str == "mailbox") present_mode = PresentModeChoice::Mailbox;

        GpuProfileMode profile_mode = GpuProfileMode::Off;
        if (profile_gpu_str == "frame") profile_mode = GpuProfileMode::SingleFence;
        else if (profile_gpu_str == "stages") profile_mode = GpuProfileMode::PerStage;

        const SimParams params = load_sim_params((fs::path(baseline_dir) / "params.json").string());
        auto world = std::make_unique<MapWorldQuery>(world_path, params.flyover_clearance);

        if (verify_collision) {
            const std::string glb = external_model_path.empty() ? kDefaultExternalGlb : external_model_path;
            return run_external_collision_verify(params, *world, glb, ext_place);
        }

        if (shader_dir.empty()) {
            const fs::path exe_dir = fs::path(argv[0]).parent_path();
            if (fs::exists(exe_dir / "shaders")) shader_dir = (exe_dir / "shaders").string();
            else shader_dir = "build/shaders";
        }

        const MeshPack meshes = load_mesh_pack(mesh_path, nullptr, /*build_chunks=*/true);

        std::vector<DriveInput> scripted_inputs;
        if (!script_inputs_path.empty()) {
            scripted_inputs = load_drive_inputs_jsonl(script_inputs_path);
        }

        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        }

        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
        if (start_fullscreen) flags |= SDL_WINDOW_FULLSCREEN;

        SDL_Window* window = SDL_CreateWindow("FORZERO-2 | HK / London / Yuehai (P3)", init_w, init_h, flags);
        if (!window) {
            SDL_Quit();
            throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
        }

        GpuRenderer renderer;
        renderer.init(window, shader_dir, meshes, prefer_low_power, present_mode, shadow_cache);

        if (verify_three_maps) {
            const int rc = run_three_maps_verify(
                catalog, params, renderer, window, world, (weather_name == "rain"),
                capture_dir, ride_frames, init_w, init_h);
            renderer.shutdown();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return rc;
        }

        const double fence_overhead_ms = (profile_mode != GpuProfileMode::Off) ? renderer.calibrate_fence_overhead_ms() : 0.0;

        InputActions actions;
        RideCamera camera;
        Rider rider;
        spawn_rider_on_map(rider, camera, params, *world, preset_name);
        RideMode ride_mode = RideMode::Standard;
        bool is_rain = (weather_name == "rain");
        bool is_fullscreen = start_fullscreen;
        bool paused = false;
        bool running = true;

        MapAsyncLoader map_loader;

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
            if (world->campus() == dst_id) return;
            const MapDescriptor* desc = find_map_desc(catalog, dst_id);
            if (!desc || !fs::exists(desc->mesh_path) || !fs::exists(desc->world_path)) {
                std::cerr << "[MAP] Missing package files for " << dst_id << "\n";
                return;
            }
            std::cout << "[MAP] Async loading " << dst_id << " (" << desc->title << ")...\n";
            map_loader.start(*desc, params.flyover_clearance);
        };

        int sim_ticks = 0;
        double accumulator = 0.0;
        double fps_timer = 0.0;
        int fps_frames = 0;
        double current_fps = 0.0;
        int valid_frames = 0;
        int skipped_frames = 0;

        std::vector<double> wall_intervals_ms;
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

        while (running) {
            const auto now = std::chrono::steady_clock::now();
            const double frame_dt = std::min(0.05, std::chrono::duration<double>(now - prev_time).count());
            prev_time = now;
            const double elapsed_ms = std::chrono::duration<double, std::milli>(now - app_start).count();

            // Poll background async map loader
            const AsyncLoadState lstate = map_loader.state();
            if (lstate == AsyncLoadState::Ready) {
                auto bundle = map_loader.take_ready();
                if (bundle) {
                    try {
                        const double upload_ms = renderer.replace_map_meshes(bundle->mesh, false);
                        world = std::move(bundle->world);
                        ext_inst.visible = false;
                        spawn_rider_on_map(rider, camera, params, *world, "");
                        const ProcessMemoryStats mem = query_process_memory();
                        std::cout << "[MAP] Switched to " << world->campus()
                                  << " | read=" << std::fixed << std::setprecision(1) << bundle->read_ms << "ms"
                                  << " decode=" << bundle->decode_ms << "ms"
                                  << " upload=" << upload_ms << "ms"
                                  << " ws=" << mem.working_set_mb << "MiB"
                                  << " gpuStatic=" << (static_cast<double>(renderer.gpu_static_mesh_bytes()) / 1048576.0) << "MiB\n";
                    } catch (const std::exception& e) {
                        std::cerr << "[MAP] GPU swap failed, keeping " << world->campus() << ": " << e.what() << "\n";
                    }
                }
            } else if (lstate == AsyncLoadState::Failed) {
                const std::string err = map_loader.error();
                const std::string tid = map_loader.target_id();
                map_loader.cancel();
                std::cerr << "[MAP] Load failed for " << tid << ", keeping " << world->campus() << ": " << err << "\n";
            }

            int win_w = init_w, win_h = init_h;
            SDL_GetWindowSize(window, &win_w, &win_h);

            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_EVENT_QUIT) {
                    running = false;
                } else if (ev.type == SDL_EVENT_WINDOW_MINIMIZED || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    if (scripted_inputs.empty() && exit_after_frames < 0 && exit_after_ticks < 0) {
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
                    } else if (ev.key.scancode == SDL_SCANCODE_1) {
                        request_map_switch("tai-tam-tuk");
                    } else if (ev.key.scancode == SDL_SCANCODE_2) {
                        request_map_switch("bloomsbury");
                    } else if (ev.key.scancode == SDL_SCANCODE_3) {
                        request_map_switch("yuehai");
                    } else if (ev.key.scancode == SDL_SCANCODE_BACKSPACE) {
                        if (map_loader.state() == AsyncLoadState::Loading) {
                            map_loader.cancel();
                            std::cout << "[MAP] Cancelled pending load, staying on " << world->campus() << "\n";
                        }
                    } else if (ev.key.scancode == SDL_SCANCODE_R) {
                        spawn_rider_on_map(rider, camera, params, *world, "");
                    } else if (ev.key.scancode == SDL_SCANCODE_B && world->campus() == "tai-tam-tuk") {
                        relocate_rider(rider, kBendEntryPos, kBendEntryHeading, params);
                        rider.speed = 8.5;
                        camera.reset();
                    } else if (ev.key.scancode == SDL_SCANCODE_G && world->campus() == "tai-tam-tuk") {
                        relocate_rider(rider, world->course_ground(params.course, kRidgeCanopySpawn), kRidgeCanopyHeading, params);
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
                            world->clear_dynamic_obstacles();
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
                        move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode, true, *world, params);
                        ++sim_ticks;
                    }
                } else {
                    accumulator += frame_dt;
                    while (accumulator >= params.clock.physics_step) {
                        const DriveInput in = actions.sample(elapsed_ms, sim_ticks, params);
                        const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                        const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                        move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode, true, *world, params);
                        accumulator -= params.clock.physics_step;
                        ++sim_ticks;
                    }
                }
            }

            int pix_w = win_w, pix_h = win_h;
            SDL_GetWindowSizeInPixels(window, &pix_w, &pix_h);
            const double aspect = (pix_h > 0) ? (static_cast<double>(pix_w) / static_cast<double>(pix_h)) : (16.0 / 9.0);
            const double cam_dt = !scripted_inputs.empty() ? (1.0 / 60.0) : frame_dt;
            const CameraFrame& cam = camera.update_third_person(rider, *world, aspect, cam_dt);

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
            const FrameGpuStats st = renderer.render_frame(
                cam, rider, is_rain, time_sec, ext_inst.visible ? &ext_inst : nullptr, capture_path, profile_mode);

            if (st.rendered) {
                ++valid_frames;
                ++fps_frames;
                const auto frame_end = std::chrono::steady_clock::now();
                if (valid_frames > warmup_frames) {
                    if (!measure_started) {
                        measure_started = true;
                        measure_start_time = prev_valid_frame_time;
                    }
                    const double dt_ms = std::chrono::duration<double, std::milli>(frame_end - prev_valid_frame_time).count();
                    wall_intervals_ms.push_back(dt_ms);

                    gpu_sum.swapchain_wait_ms += st.swapchain_wait_ms;
                    gpu_sum.limbs_upload_ms   += st.limbs_upload_ms;
                    gpu_sum.shadow_ms         += st.shadow_ms;
                    gpu_sum.scene_pre_wet_ms  += st.scene_pre_wet_ms;
                    gpu_sum.wet_capture_ms    += st.wet_capture_ms;
                    gpu_sum.scene_post_wet_ms += st.scene_post_wet_ms;
                    gpu_sum.rain_ms           += st.rain_ms;
                    gpu_sum.ssao_ms           += st.ssao_ms;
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
            }

            fps_timer += frame_dt;
            if (fps_timer >= 0.25) {
                current_fps = static_cast<double>(fps_frames) / fps_timer;
                fps_timer = 0.0;
                fps_frames = 0;
                char title[256];
                std::snprintf(
                    title, sizeof(title),
                    "FORZERO-2 [%s] | %.1f km/h | %s | %s | %.0f FPS%s%s | 1:HK 2:UCL 3:SZU Backspace:Cancel R:Spawn T:Weather",
                    world->campus().c_str(),
                    rider.speed * 3.6,
                    ride_mode_name(ride_mode).c_str(),
                    is_rain ? "rain" : "day",
                    current_fps,
                    (map_loader.state() == AsyncLoadState::Loading) ? " [LOADING]" : "",
                    paused ? " [PAUSED]" : "");
                SDL_SetWindowTitle(window, title);
            }

            if (exit_after_ticks > 0 && sim_ticks >= exit_after_ticks) running = false;
            if (exit_after_frames > 0 && valid_frames >= exit_after_frames) running = false;
        }

        const auto app_end = std::chrono::steady_clock::now();
        const double total_sec = std::chrono::duration<double>(app_end - app_start).count();
        const double meas_sec = measure_started
            ? std::chrono::duration<double>(app_end - measure_start_time).count()
            : total_sec;
        const double wall_mean = wall_intervals_ms.empty()
            ? 0.0
            : (std::accumulate(wall_intervals_ms.begin(), wall_intervals_ms.end(), 0.0) / static_cast<double>(wall_intervals_ms.size()));
        const double wall_p50 = percentile(wall_intervals_ms, 0.50);
        const double wall_p95 = percentile(wall_intervals_ms, 0.95);
        const double wall_p99 = percentile(wall_intervals_ms, 0.99);
        const double eff_fps = (gpu_samples > 0 && meas_sec > 1e-4)
            ? (static_cast<double>(gpu_samples) / meas_sec)
            : (static_cast<double>(valid_frames) / std::max(1e-4, total_sec));
        const ProcessMemoryStats mem = query_process_memory();

        std::cout << "[OK] FORZERO-2 app exited cleanly: map=" << world->campus()
                  << " driver=" << renderer.driver_name()
                  << " hdr=" << renderer.hdr_format_name()
                  << " shadowCache=" << (renderer.shadow_cache_enabled() ? "on" : "off")
                  << " present=" << renderer.active_present_mode_name()
                  << " drawable=" << renderer.last_width() << "x" << renderer.last_height()
                  << " weather=" << (is_rain ? "rain" : "day")
                  << " validFrames=" << valid_frames
                  << " skippedFrames=" << skipped_frames
                  << " ticks=" << sim_ticks
                  << " wallFps=" << std::fixed << std::setprecision(1) << eff_fps
                  << " wallMs[mean=" << std::setprecision(2) << wall_mean
                  << " p50=" << wall_p50 << " p95=" << wall_p95 << " p99=" << wall_p99 << "]"
                  << " mem[ws=" << std::setprecision(1) << mem.working_set_mb
                  << " peak=" << mem.peak_working_set_mb << " priv=" << mem.private_mb << "MiB]"
                  << " finalPos=[" << std::setprecision(2) << rider.position.x << "," << rider.position.y << "," << rider.position.z << "]"
                  << " speed=" << rider.speed << "\n";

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
            } else if (profile_mode == GpuProfileMode::PerStage) {
                std::cout << "[GPU-STAGES] fenceOverhead=" << std::fixed << std::setprecision(3) << fence_overhead_ms << "ms"
                          << " | limbs=" << (gpu_sum.limbs_upload_ms * inv)
                          << " shadow=" << (gpu_sum.shadow_ms * inv)
                          << " preWet=" << (gpu_sum.scene_pre_wet_ms * inv)
                          << " wetCap=" << (gpu_sum.wet_capture_ms * inv)
                          << " postWet=" << (gpu_sum.scene_post_wet_ms * inv)
                          << " rain=" << (gpu_sum.rain_ms * inv)
                          << " ssao=" << (gpu_sum.ssao_ms * inv)
                          << " tone/post=" << (gpu_sum.tone_ms * inv)
                          << " fxaa=" << (gpu_sum.fxaa_ms * inv)
                          << " blit=" << (gpu_sum.final_blit_ms * inv)
                          << " | sum=" << (gpu_sum.total_gpu_ms * inv) << "ms"
                          << " swapWait=" << (gpu_sum.swapchain_wait_ms * inv) << "ms\n";
            }
        }

        map_loader.cancel_and_wait();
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
