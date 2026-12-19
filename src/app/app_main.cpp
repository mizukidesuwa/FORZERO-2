#include "app/verify_ride_ui.hpp"
#include "app/verify_workshop.hpp"
#include "app/verify_courses.hpp"
#include "app/verify_events.hpp"
#include "app/ride_events.hpp"
#include "app/journey.hpp"
#include "app/verify_budget.hpp"
#include "app/verify_friends.hpp"
#include "app/verify_skin.hpp"
#include "app/verify_style.hpp"
#include "app/bench_queue.hpp"
#include "app/verify_bike_lab.hpp"
#include "app/verify_assembly.hpp"
#include "app/verify_playback.hpp"
#include "app/playback_input.hpp"
#include "app/verify_phone.hpp"
#include "app/verify_pin.hpp"
#include "app/verify_story.hpp"
#include "render/street_markers.hpp"
#include "world/city_map_input.hpp"
#include "app/race_prep.hpp"
#include "app/garage.hpp"
#include "app/route_editor_input.hpp"
#include "render/trail_pose.hpp"
#include "app/ride_navigation.hpp"
#include "core/json.hpp"
#include "core/math.hpp"
#include "platform/audio_engine.hpp"
#include "platform/input_actions.hpp"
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
constexpr double kBendEntryHeading = 0.6383393881110514;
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
        {"shunde", "Shunde Shunfeng", "assets/maps/shunde/scene.fzmesh", "assets/maps/shunde/world.fzwq"},
        {"shunde2", "Qiai Lake Ridge", "assets/maps/shunde2/scene.fzmesh", "assets/maps/shunde2/world.fzwq"},
        {"gdut", "GDUT University Town", "assets/maps/gdut/scene.fzmesh", "assets/maps/gdut/world.fzwq"},
        {"zzu", "ZZU Main Campus", "assets/maps/zzu/scene.fzmesh", "assets/maps/zzu/world.fzwq"},
        {"whut", "WHUT Nanhu Campus", "assets/maps/whut/scene.fzmesh", "assets/maps/whut/world.fzwq"},
    };
}

const MapDescriptor* find_map_desc(const std::vector<MapDescriptor>& catalog, const std::string& id) {
    for (const auto& m : catalog) {
        if (m.id == id) return &m;
    }
    return nullptr;
}

std::string short_map_label(const std::string& id) {
    if (id == "bloomsbury") return "伦敦布卢姆斯伯里";
    if (id == "yuehai") return "深圳大学粤海校区";
    if (id == "shunde") return "顺峰山公园";
    if (id == "shunde2") return "栖霭湖";
    if (id == "gdut") return "广东工业大学";
    if (id == "zzu") return "郑州大学";
    if (id == "whut") return "武汉理工大学";
    return "香港大潭水坝";
}

BudgetClass cycle_budget_class(BudgetClass cls, int dir) {
    constexpr BudgetClass kOrder[] = {BudgetClass::Cap400, BudgetClass::Cap700, BudgetClass::Open, BudgetClass::Party};
    int idx = 2;
    for (int i = 0; i < 4; ++i) {
        if (kOrder[i] == cls) { idx = i; break; }
    }
    idx = (idx + dir + 4) % 4;
    return kOrder[idx];
}

void write_test_wav_pcm16(const std::string& path, double freq_hz, double duration_sec) {
    fs::create_directories(fs::path(path).parent_path());
    constexpr std::uint32_t kRate = 48000;
    const std::uint32_t num_samples = static_cast<std::uint32_t>(std::max(1.0, duration_sec * kRate));
    const std::uint32_t data_bytes = num_samples * 2u;
    const std::uint32_t riff_size = 36u + data_bytes;
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    auto write_u32 = [&](std::uint32_t v) { ofs.write(reinterpret_cast<const char*>(&v), 4); };
    auto write_u16 = [&](std::uint16_t v) { ofs.write(reinterpret_cast<const char*>(&v), 2); };
    ofs.write("RIFF", 4); write_u32(riff_size); ofs.write("WAVE", 4);
    ofs.write("fmt ", 4); write_u32(16); write_u16(1); write_u16(1);
    write_u32(kRate); write_u32(kRate * 2u); write_u16(2); write_u16(16);
    ofs.write("data", 4); write_u32(data_bytes);
    for (std::uint32_t i = 0; i < num_samples; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kRate);
        const std::int16_t s = static_cast<std::int16_t>(std::sin(2.0 * kPi * freq_hz * t) * 8000.0);
        ofs.write(reinterpret_cast<const char*>(&s), 2);
    }
}

void spawn_rider_on_map(
    Rider& rider,
    RideCamera& camera,
    const SimParams& params,
    MapWorldQuery& world,
    const std::string& preset_name,
    const BikeParts& parts,
    const DrivingTuning& tuning = {},
    VehicleId vehicle = VehicleId::Bike) {
    if (world.campus() == "tai-tam-tuk") {
        rider = make_vehicle_rider(vehicle, params.stock_bike, params, world);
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
        rider = make_vehicle_rider(vehicle, params.stock_bike, params, world);
        relocate_rider(rider, {sx, sy, sz}, hdg, params);
        rider.speed = 0.0;
        rider.travel = 0.0;
    }
    rider.bike = build_tuned_vehicle(vehicle, parts, tuning, params.cornering.landing_stability_cap);
    camera.reset();
}

void place_rider_at_route_start(
    Rider& rider,
    RideCamera& camera,
    const SimParams& params,
    MapWorldQuery& world,
    const CustomRoute& route,
    const BikeParts& parts,
    const DrivingTuning& tuning = {},
    VehicleId vehicle = VehicleId::Bike) {
    rider = make_vehicle_rider(vehicle, params.stock_bike, params, world);
    const double sx = route.start_pos.x;
    const double sz = route.start_pos.z;
    const double sy = route.starts_before_gate ? route.start_pos.y : world.ride_elevation(sx, sz) + params.course.spawn.y;
    relocate_rider(rider, {sx, sy, sz}, route.start_heading, params);
    rider.speed = 0.0;
    rider.travel = 0.0;
    rider.bike = build_tuned_vehicle(vehicle, parts, tuning, params.cornering.landing_stability_cap);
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
    BikeParts stock_parts;
    spawn_rider_on_map(rider, camera, params, *active_world, "", stock_parts);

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
                cam, rider, is_rain ? WeatherKind::Rain : WeatherKind::Day, static_cast<double>(sim_tick) * params.clock.physics_step, nullptr, cap_path, GpuProfileMode::Off);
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
        const double upload_ms = renderer.replace_map_meshes(bundle->mesh, false, &bundle->props, &bundle->signs);
        active_world = std::move(bundle->world);
        bundle.reset();
        spawn_rider_on_map(rider, camera, params, *active_world, "", stock_parts);

        int pw = init_w, ph = init_h;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        const double aspect = (ph > 0) ? (static_cast<double>(pw) / static_cast<double>(ph)) : (16.0 / 9.0);
        const CameraFrame& cam = camera.update_third_person(rider, *active_world, aspect, 1.0 / 60.0);
        const FrameGpuStats first_st = renderer.render_frame(cam, rider, is_rain ? WeatherKind::Rain : WeatherKind::Day, 0.0, nullptr, "", GpuProfileMode::Off);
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

    ride_segment("1-hk-first", ride_frames, "01-hk-first.bmp", 0.0, 0.0, 0.0, 0.0, 0.0);
    async_switch("bloomsbury", "2-hk->london", "02-london-first.bmp");
    async_switch("tai-tam-tuk", "3-london->hk", "");
    async_switch("yuehai", "4-hk->yuehai", "03-yuehai-first.bmp");
    async_switch("bloomsbury", "5-yuehai->london", "");
    async_switch("yuehai", "6-london->yuehai", "");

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
            renderer.replace_map_meshes(bundle->mesh, true, &bundle->props, &bundle->signs);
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
        const double retry_upl = renderer.replace_map_meshes(bundle->mesh, false, &bundle->props, &bundle->signs);
        active_world = std::move(bundle->world);
        bundle.reset();
        spawn_rider_on_map(rider, camera, params, *active_world, "", stock_parts);
        ride_segment("9b-retry-london-ok", 45, "", read_ms, decode_ms, retry_upl, 0.0, 0.0);
        std::cout << "[PASS] Recovery #3b: Retry upload into London succeeded cleanly\n";
    }

    std::cout << "=== THREE-MAP VERIFICATION PASSED ===\n";
    return 0;
}

int run_p4_verify(
    const SimParams& params,
    MapWorldQuery& world,
    GpuRenderer& renderer,
    SDL_Window* window,
    bool is_rain,
    const std::string& capture_dir,
    const std::string& save_dir,
    int init_w,
    int init_h) {
    const std::string weather_str = is_rain ? "rain" : "day";
    const WeatherParams& weather = params.weather_for(weather_str);
    std::cout << "=== P4 VERIFICATION START (map=" << world.campus()
              << " weather=" << weather_str << " " << init_w << "x" << init_h << ") ===\n";

    // 1. Bike build parity vs params.json stock_bike
    const BikeTuning rebuilt = build_bike(BikeParts{}, params.cornering.landing_stability_cap);
    const BikeTuning& ref = params.stock_bike;
    auto check_eq = [](const char* name, double a, double b) {
        if (std::abs(a - b) > 1e-12) {
            throw std::runtime_error(std::string("stock_bike mismatch on ") + name +
                                     ": got=" + std::to_string(a) + " expected=" + std::to_string(b));
        }
    };
    check_eq("road_speed", rebuilt.road_speed, ref.road_speed);
    check_eq("sprint_speed", rebuilt.sprint_speed, ref.sprint_speed);
    check_eq("grass_speed", rebuilt.grass_speed, ref.grass_speed);
    check_eq("force", rebuilt.force, ref.force);
    check_eq("high_force", rebuilt.high_force, ref.high_force);
    check_eq("road_grip", rebuilt.road_grip, ref.road_grip);
    check_eq("grass_grip", rebuilt.grass_grip, ref.grass_grip);
    check_eq("corner_pace", rebuilt.corner_pace, ref.corner_pace);
    check_eq("rolling", rebuilt.rolling, ref.rolling);
    check_eq("grass_rolling", rebuilt.grass_rolling, ref.grass_rolling);
    check_eq("grass_slowdown", rebuilt.grass_slowdown, ref.grass_slowdown);
    check_eq("brake_power", rebuilt.brake_power, ref.brake_power);
    check_eq("brake_turn_loss", rebuilt.brake_turn_loss, ref.brake_turn_loss);
    check_eq("steer_scale", rebuilt.steer_scale, ref.steer_scale);
    check_eq("sprint_force", rebuilt.sprint_force, ref.sprint_force);
    check_eq("sprint_drain", rebuilt.sprint_drain, ref.sprint_drain);
    check_eq("sprint_recover", rebuilt.sprint_recover, ref.sprint_recover);
    check_eq("gravel_ratio", rebuilt.gravel_ratio, ref.gravel_ratio);
    std::cout << "[PASS] Bike build parity: build_bike(stock) matches params.stock_bike (< 1e-12)\n";

    // 1b. Neutral DrivingTuning bit-exact parity
    const BikeTuning neutral_tuned = build_tuned_bike(BikeParts{}, DrivingTuning{}, params.cornering.landing_stability_cap);
    check_eq("neutral.road_speed", neutral_tuned.road_speed, ref.road_speed);
    check_eq("neutral.road_grip", neutral_tuned.road_grip, ref.road_grip);
    check_eq("neutral.brake_power", neutral_tuned.brake_power, ref.brake_power);
    check_eq("neutral.steer_scale", neutral_tuned.steer_scale, ref.steer_scale);
    check_eq("neutral.force", neutral_tuned.force, ref.force);
    std::cout << "[PASS] Driving tuning parity: neutral tuning is bit-exact P0 stock\n";

    // 2. Budget validation checks
    const auto presets = bike_presets();
    const BikeParts& stock_parts = presets[0].parts;
    const BikeParts& budget400_parts = presets[1].parts;
    const BikeParts& aero_parts = presets[4].parts;
    BikeParts illegal_parts; illegal_parts.tyres = "glue";
    const auto s400 = summarize_budget(budget400_parts, BudgetClass::Cap400);
    const auto s_over = summarize_budget(aero_parts, BudgetClass::Cap400);
    const auto s_ill = summarize_budget(illegal_parts, BudgetClass::Open);
    if (!s400.valid || s400.total_price != 400) throw std::runtime_error("Cap400 budget400 preset check failed");
    if (s_over.valid || s_over.over <= 0) throw std::runtime_error("Cap400 aero over-budget rejection failed");
    if (s_ill.valid || !s_ill.illegal) throw std::runtime_error("Illegal glue tyre rejection failed");
    std::cout << "[PASS] Budget rules: budget400=Y" << s400.total_price << " OK, aero rejected (+"
              << s_over.over << "), glue rejected (illegal)\n";

    // 3. Pure bike-build physics checks on a flat open paved test world (no parapet collisions)
    struct FlatPavedWorld final : WorldQuery {
        std::string campus_id = "flat-test";
        std::string rev = "1";
        const std::string& campus() const override { return campus_id; }
        const std::string& map_revision() const override { return rev; }
        Vec3 course_ground(const CourseParams&, const Vec3& spawn) override { return {spawn.x, spawn.y, spawn.z}; }
        std::string course_surface_kind(const CourseParams&, const Vec3&) override { return "paved"; }
        std::optional<double> flyover_at(double, double) override { return std::nullopt; }
        double ride_elevation(double, double) override { return 0.0; }
        std::string surface_kind_at(double, double, bool, bool) override { return "paved"; }
        std::optional<std::string> detail_at(double, double, const std::string&, bool) override { return std::nullopt; }
        double rider_grade(const Vec3&, double) override { return 0.0; }
        std::optional<double> terrain_mesh_height(double, double) override { return 0.0; }
        bool in_bounds(double, double) override { return true; }
        bool water_hazard_at(double, double, std::optional<double>) override { return false; }
        bool cliff_hazard_at(double, double, double, std::optional<double>) override { return false; }
        bool safe_to_ride(double, double, bool, bool) override { return true; }
    };
    FlatPavedWorld flat_world;
    const BikeParts& climb_parts = presets[3].parts;
    auto measure_flat = [&](const BikeParts& p, const DrivingTuning& tun, int ticks, bool sprint) {
        Rider r = make_cyclist(params, flat_world);
        r.bike = build_tuned_bike(p, tun, params.cornering.landing_stability_cap);
        DriveInput in;
        in.gas = true;
        in.sprint = sprint;
        for (int t = 0; t < ticks; ++t) {
            move_cyclist(r, in, params.clock.physics_step, false,
                         t * params.clock.physics_step, t * params.clock.step_ms,
                         weather, RideMode::Standard, true, flat_world, params);
        }
        return r.speed;
    };
    const auto t_presets = tuning_presets();
    const DrivingTuning& tun_balanced = t_presets[0].tuning;
    const DrivingTuning& tun_rain = t_presets[1].tuning;
    const DrivingTuning& tun_speed = t_presets[3].tuning;

    const double launch_stock = measure_flat(stock_parts, tun_balanced, 300, true);
    const double launch_climb = measure_flat(climb_parts, tun_balanced, 300, true);
    const double cruise_stock = measure_flat(stock_parts, tun_balanced, 1800, false);
    const double cruise_aero  = measure_flat(aero_parts, tun_balanced, 1800, false);
    const double cruise_speed_tun = measure_flat(stock_parts, tun_speed, 1800, false);
    if (!(launch_climb > launch_stock + 0.3)) {
        throw std::runtime_error("Expected climb launch faster than stock");
    }
    if (!(cruise_aero > cruise_stock + 0.5)) {
        throw std::runtime_error("Expected aero cruise faster than stock (stock=" +
                                 std::to_string(cruise_stock) + " aero=" + std::to_string(cruise_aero) + ")");
    }
    const BikeTuning bt_rain = build_tuned_bike(stock_parts, tun_rain, params.cornering.landing_stability_cap);
    const BikeTuning bt_speed = build_tuned_bike(stock_parts, tun_speed, params.cornering.landing_stability_cap);
    if (!(cruise_speed_tun > cruise_stock + 0.3) || !(bt_rain.road_grip > bt_speed.road_grip + 0.5)) {
        throw std::runtime_error("Driving tuning physics check failed");
    }
    std::cout << "[PASS] Build physics: launch300t stock=" << std::fixed << std::setprecision(2)
              << (launch_stock * 3.6) << " vs climb=" << (launch_climb * 3.6)
              << " km/h | cruise1800t stock=" << (cruise_stock * 3.6)
              << " vs aero=" << (cruise_aero * 3.6) << " km/h\n";
    std::cout << "[PASS] Tuning physics: SPEED cruise=" << (cruise_speed_tun * 3.6)
              << " km/h > BALANCED=" << (cruise_stock * 3.6)
              << " km/h | RAIN grip=" << bt_rain.road_grip
              << " > SPEED grip=" << bt_speed.road_grip << "\n";

    // 4. Multi-route library CRUD + Workshop -> Run 1 (fast climb PB) -> Run 2 (stock chases ghost ahead!) -> Disk Round-Trip
    TimeTrialSession tt;
    tt.set_save_root(save_dir);
    std::error_code ec;


    RideCamera camera;
    Rider rider;
    spawn_rider_on_map(rider, camera, params, world, "", stock_parts);
    struct DamGate { double x, z, hdg; };
    const DamGate dam_gates[] = {
        {-65.03, 117.13, 0.0904},
        {-20.94, 125.09, 0.3434},
        { 24.92, 146.46, 0.4636},
    };
    auto drop_dam_gates = [&]() {
        tt.enter_workshop(world.campus(), world.map_revision());
        for (const auto& dg : dam_gates) {
            const double gy = world.ride_elevation(dg.x, dg.z) + params.course.spawn.y;
            if (!tt.drop_gate({dg.x, gy, dg.z}, dg.hdg, world, 10.0)) {
                throw std::runtime_error("Failed to drop workshop gate");
            }
        }
    };

    // Create custom-1 and custom-2, verify list=3, delete custom-2, verify list=2
    drop_dam_gates();
    if (!tt.finish_workshop_and_race(world, BudgetClass::Open, weather_str, climb_parts, 0)) {
        throw std::runtime_error("finish_workshop_and_race custom-1 failed");
    }
    const std::string custom1_id = tt.active_route().id;
    drop_dam_gates();
    if (!tt.finish_workshop_and_race(world, BudgetClass::Open, weather_str, climb_parts, 0)) {
        throw std::runtime_error("finish_workshop_and_race custom-2 failed");
    }
    const std::string custom2_id = tt.active_route().id;
    if (custom1_id != "custom-1" || custom2_id != "custom-2") {
        throw std::runtime_error("Expected sequential custom route IDs custom-1/custom-2, got " + custom1_id + "/" + custom2_id);
    }
    auto listed_routes = tt.list_routes_for_map(world, params, BudgetClass::Open, weather_str);
    if (listed_routes.size() != 3) {
        throw std::runtime_error("Expected 3 routes in library (starter + 2 custom), got " + std::to_string(listed_routes.size()));
    }
    if (!tt.delete_custom_route(world.campus(), custom2_id)) {
        throw std::runtime_error("Failed to delete custom-2");
    }
    if (tt.delete_custom_route(world.campus(), listed_routes.front().route.id)) {
        throw std::runtime_error("Built-in starter route must not be deletable");
    }
    listed_routes = tt.list_routes_for_map(world, params, BudgetClass::Open, weather_str);
    if (listed_routes.size() != 2) {
        throw std::runtime_error("Expected 2 routes after delete, got " + std::to_string(listed_routes.size()));
    }
    std::cout << "[PASS] Route library CRUD: created custom-1/custom-2, listed=3, deleted custom-2, remaining=2\n";

    // Custom WAV loader + restore-default check (works headless without audio playback device)
    const fs::path tmp_audio_dir = fs::path(save_dir) / "tmp-audio";
    write_test_wav_pcm16((tmp_audio_dir / "freehub.wav").string(), 1400.0, 0.05);
    write_test_wav_pcm16((tmp_audio_dir / "gate.wav").string(), 880.0, 0.12);
    AudioEngine test_audio;
    const int loaded_wavs = test_audio.reload_custom_wavs(tmp_audio_dir.string());
    if (loaded_wavs != 2 || test_audio.custom_wav_count() != 2 ||
        !test_audio.has_custom_wav(AudioEngine::kSlotFreehub) ||
        !test_audio.has_custom_wav(AudioEngine::kSlotGate)) {
        throw std::runtime_error("Custom WAV reload verification failed (loaded=" + std::to_string(loaded_wavs) + ")");
    }
    test_audio.set_use_custom_wavs(false);
    if (test_audio.use_custom_wavs()) throw std::runtime_error("Restore default audio toggle failed");
    test_audio.set_use_custom_wavs(true);
    std::cout << "[PASS] Audio custom WAV: loaded=" << loaded_wavs << " (freehub.wav, gate.wav), restore-default toggle OK\n";

    // Reload custom-1 for workshop view + timed runs
    drop_dam_gates();
    const BikePaint yellow_paint = find_bike_paint("shared");

    auto render_view = [&](const std::string& bmp_name, bool garage_open, int garage_tab, bool routes_open,
                           const std::string& paint_id, const DrivingTuning& tun,
                           const std::string& toast, double sim_t) {
        int pw = init_w, ph = init_h;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        const double aspect = (ph > 0) ? (static_cast<double>(pw) / static_cast<double>(ph)) : (16.0 / 9.0);
        const CameraFrame& cam = camera.update_third_person(rider, world, aspect, 1.0 / 60.0);
        const auto ghost = tt.current_ghost(world);
        const BikePaint bp = find_bike_paint(paint_id);
        const float paint_rgb[3] = {bp.r, bp.g, bp.b};
        const bool apply_paint = (bp.id != "classic");

        HudState hs;
        hs.map_label = short_map_label(world.campus());
        hs.is_rain = is_rain;
        hs.speed_kmh = rider.speed * 3.6;
        hs.energy01 = rider.energy;
        hs.sprinting = rider.sprinting;
        hs.parts = (tt.phase() == TrialPhase::Racing || tt.phase() == TrialPhase::Finished) ? tt.active_parts() : stock_parts;
        if (garage_open) hs.parts = aero_parts;
        hs.budget_class = garage_open ? BudgetClass::Cap700 : BudgetClass::Open;
        hs.paint_name = bp.name;
        hs.paint_swatch = {bp.r, bp.g, bp.b, 1.0f};
        hs.garage_open = garage_open;
        hs.garage_tab = garage_tab;
        hs.garage_slot = 5;
        hs.tuning = tun;
        hs.tuning_row = 1;
        hs.tuning_preset_label = detect_tuning_preset_label(tun);
        hs.audio_volume = 0.85f;
        hs.audio_use_custom = true;
        hs.custom_wav_count = loaded_wavs;
        hs.audio_row = 2;
        hs.audio_preview_slot = 0;
        hs.routes_open = routes_open;
        hs.route_cursor = 1;
        std::vector<RouteLibraryEntry> entries;
        if (routes_open) {
            entries = tt.list_routes_for_map(world, params, BudgetClass::Open, weather_str);
            hs.route_cursor = std::min(hs.route_cursor,int(entries.size())-1);
            hs.route_preview = &entries.at(hs.route_cursor).route;
            for (const auto& e : entries) {
                hs.route_items.push_back({e.route.id, e.route.name, e.route.timed_gate_count(), e.builtin, e.pb_ms});
            }
        }
        hs.trial_phase = tt.phase();
        hs.route_name = tt.active_route().name;
        hs.gate_index = tt.next_gate();
        hs.first_timed_gate = tt.active_route().first_timed_gate();
        hs.gate_total = tt.active_route().timed_gate_count();
        hs.workshop_gate_count = static_cast<int>(tt.workshop_gates().size());
        hs.countdown_ticks = tt.countdown_ticks();
        hs.elapsed_ms = tt.elapsed_ms();
        if (tt.pb_record().has_value()) hs.pb_ms = tt.pb_record()->time_ms;
        hs.last_split_delta_ms = tt.last_split_delta_ms();
        hs.last_finish_delta_ms = tt.last_finish_delta_ms();
        hs.last_finish_ms = tt.last_finish_ms();
        hs.last_new_pb = tt.last_was_new_pb();
        hs.ghost_enabled = true;
        hs.ghost_active = ghost.has_value();
        hs.ghost_gap_m = tt.ghost_gap_meters(rider, world);
        hs.toast_text = toast;

        const auto hud = build_game_hud(hs, pw, ph);
        const bool ws_mode = (tt.phase() == TrialPhase::Workshop);
        const std::vector<RouteGate>& gate_list = ws_mode ? tt.workshop_gates() : tt.active_route().gates;
        const std::string cap = (!capture_dir.empty() && !bmp_name.empty())
            ? (fs::path(capture_dir) / bmp_name).string()
            : "";
        renderer.render_frame(
            cam, rider, is_rain ? WeatherKind::Rain : WeatherKind::Day, sim_t, nullptr, cap, GpuProfileMode::Off,
            ghost.has_value() ? &(*ghost) : nullptr,
            gate_list.empty() ? nullptr : &gate_list,
            ws_mode ? -1 : tt.next_gate(),
            ws_mode,
            &hud,
            apply_paint ? paint_rgb : nullptr);
    };

    // Capture workshop gates view
    render_view("01-workshop-gates.bmp", false, 0, false, "classic", tun_balanced, "3 GATES DROPPED", 0.0);

    // Switch back to custom-1 for timed runs (custom-2 already deleted above)
    tt.start_route(listed_routes.back().route, BudgetClass::Open, weather_str, climb_parts, 0);

    auto run_attempt = [&](const BikeParts& parts, const DrivingTuning& tun, bool sprint,
                           bool capture_mid, double* out_gap_at_cap) -> double {
        place_rider_at_route_start(rider, camera, params, world, tt.active_route(), parts, tun);
        bool mid_captured = false;
        bool saw_ghost = false;
        for (int t = 0; t < 2400 && tt.phase() == TrialPhase::Racing; ++t) {
            const Vec3 prev = rider.position;
            DriveInput in;
            in.gas = true;
            in.sprint = sprint;
            const int gi = tt.next_gate();
            if (gi >= 0 && static_cast<std::size_t>(gi) < tt.active_route().gates.size()) {
                const auto& tg = tt.active_route().gates[static_cast<std::size_t>(gi)];
                const double aim = std::atan2(tg.pos.z - rider.position.z, tg.pos.x - rider.position.x);
                const double err = std::atan2(std::sin(aim - rider.heading), std::cos(aim - rider.heading));
                in.has_steering = true;
                in.steering = clamp(err * 2.4, -1.0, 1.0);
            }
            move_cyclist(rider, in, params.clock.physics_step, false,
                         t * params.clock.physics_step, t * params.clock.step_ms,
                         weather, RideMode::Standard, true, world, params);
            const auto ev = tt.step(prev, rider, world, params.clock.step_ms);
            if (tt.current_ghost(world).has_value()) saw_ghost = true;
            if (capture_mid && !mid_captured && t >= 420) {
                mid_captured = true;
                const auto gap = tt.ghost_gap_meters(rider, world);
                if (out_gap_at_cap && gap.has_value()) *out_gap_at_cap = *gap;
                render_view("02-timetrial-ghost-ahead.bmp", false, 0, false, "classic", tun, "CHASE THE PB GHOST", t * params.clock.physics_step);
            }
            if (ev.finished) break;
        }
        if (tt.phase() != TrialPhase::Finished) {
            throw std::runtime_error(
                "Timed run did not cross finish gate (nextGate=" + std::to_string(tt.next_gate()) +
                " pos=[" + std::to_string(rider.position.x) + "," + std::to_string(rider.position.z) +
                "] hdg=" + std::to_string(rider.heading) + " spd=" + std::to_string(rider.speed) + ")");
        }
        if (capture_mid && !saw_ghost) {
            throw std::runtime_error("Run 2 did not produce an active PB ghost");
        }
        return tt.last_finish_ms();
    };

    // Run 1: fast climb + sprint (BALANCED) sets PB
    const double run1_ms = run_attempt(climb_parts, tun_balanced, true, false, nullptr);
    std::cout << "[PASS] Timed Run 1 (climb+sprint BALANCED, Open PB): finished in " << format_race_time(run1_ms)
              << " newPB=" << (tt.last_was_new_pb() ? "true" : "false") << "\n";

    // Run 2: slower stock chases fast cyan 3D ghost clearly AHEAD on the dam road
    double gap_at_cap = 0.0;
    tt.retry(BudgetClass::Open, weather_str, stock_parts, 0);
    const double run2_ms = run_attempt(stock_parts, tun_balanced, false, true, &gap_at_cap);
    if (!(run2_ms > run1_ms) || !(gap_at_cap < -2.0)) {
        throw std::runtime_error("Expected ghost clearly ahead during Run 2 (gap=" + std::to_string(gap_at_cap) + "m)");
    }
    std::cout << "[PASS] Timed Run 2 (stock chasing climb ghost): finished in " << format_race_time(run2_ms)
              << " delta=" << format_delta_time(run2_ms - run1_ms)
              << " ghostGapAtT420=" << std::fixed << std::setprecision(2) << gap_at_cap << "m (ahead!)\n";

    // Run 3: climb + sprint + SPEED tuning
    tt.retry(BudgetClass::Open, weather_str, climb_parts, 0);
    const double run3_ms = run_attempt(climb_parts, tun_speed, true, false, nullptr);
    std::cout << "[INFO] Timed Run 3 (climb+sprint SPEED tuning): finished in " << format_race_time(run3_ms)
              << " deltaVsRun1=" << format_delta_time(run3_ms - run1_ms)
              << " newPB=" << (tt.last_was_new_pb() ? "true" : "false") << "\n";
    const double best_ms = std::min(run1_ms, run3_ms);

    // Capture Garage/Tuning/Audio + Yellow Paint views and Route Library view
    camera.reset();
    render_view("03-garage-paint-yellow.bmp", true, 0, false, yellow_paint.id, tun_speed, "PAINT: YELLOW", 2.5);
    render_view("04-tuning-drawer.bmp", true, 1, false, yellow_paint.id, tun_speed, "TUNING: SPEED", 2.5);
    render_view("05-audio-drawer.bmp", true, 2, false, yellow_paint.id, tun_speed, "AUDIO: 2 CUSTOM WAVS", 2.5);
    render_view("06-route-library.bmp", false, 0, true, yellow_paint.id, tun_speed, "ROUTE LIBRARY", 2.5);

    fs::remove_all(tmp_audio_dir, ec);

    // 5. Disk round-trip checks (route, record, player profile)
    const auto reloaded_route = load_route_json(tt.route_path_for(tt.active_route()));
    const auto reloaded_rec = load_record_json(tt.record_path_for(tt.active_route(), BudgetClass::Open, weather_str));
    if (!reloaded_route.has_value() || reloaded_route->gates.size() != 3) {
        throw std::runtime_error("Route JSON round-trip failed");
    }
    if (!reloaded_rec.has_value() || std::abs(reloaded_rec->time_ms - best_ms) > 1e-2 || reloaded_rec->samples.size() < 5) {
        throw std::runtime_error("Record JSON round-trip failed");
    }

    PlayerProfile prof;
    prof.last_map = "bloomsbury";
    prof.is_rain = true;
    prof.ride_mode = RideMode::Advanced;
    prof.parts = aero_parts;
    prof.budget_class = BudgetClass::Cap700;
    prof.paint_id = "shared";
    prof.tuning = {-0.5, 0.25, 0.75, -0.25};
    prof.ghost_enabled = false;
    prof.touch_joystick = prof.touch_swapped = true;
    prof.audio_muted = true;
    prof.audio_volume = 0.65f;
    prof.audio_use_custom = false;
    prof.map_poses["tai-tam-tuk"] = {{12.5, 8.0, 140.25}, 0.42};
    const std::string prof_path = (fs::path(save_dir) / "profile.json").string();
    PlayerProfile prof2;
    if (!save_player_profile(prof, prof_path) || !load_player_profile(prof_path, prof2)) {
        throw std::runtime_error("PlayerProfile save/load failed");
    }
    if (prof2.last_map != "bloomsbury" || !prof2.is_rain || prof2.ride_mode != RideMode::Advanced ||
        prof2.parts != aero_parts || prof2.budget_class != BudgetClass::Cap700 ||
        prof2.paint_id != "shared" || prof2.ghost_enabled || !prof2.audio_muted ||
        !prof2.touch_joystick || !prof2.touch_swapped ||
        std::abs(prof2.audio_volume - 0.65f) > 1e-4f || prof2.audio_use_custom ||
        std::abs(prof2.tuning.steer_response - 0.75) > 1e-5 ||
        prof2.map_poses.count("tai-tam-tuk") == 0) {
        throw std::runtime_error("PlayerProfile round-trip field mismatch");
    }

    std::cout << "[PASS] Disk persistence: route gates=" << reloaded_route->gates.size()
              << " record=" << format_race_time(reloaded_rec->time_ms)
              << " samples=" << reloaded_rec->samples.size()
              << " profile=OK\n";
    std::cout << "=== P4 VERIFICATION PASSED ===\n";
    return 0;
}

int run_p5_practice_verify(
    const SimParams& params,
    MapWorldQuery& world,
    GpuRenderer& renderer,
    SDL_Window* window,
    bool is_rain,
    const std::string& capture_dir,
    const std::string& save_dir,
    int init_w,
    int init_h) {
    const std::string weather_str = is_rain ? "rain" : "day";
    const WeatherParams& weather = params.weather_for(weather_str);
    const RideMode mode = RideMode::Advanced;
    std::error_code ec;


    std::cout << "=== P5 PRACTICE VERIFICATION START (map=" << world.campus()
              << " weather=" << weather_str << " mode=advanced " << init_w << "x" << init_h << ") ===\n";

    BikeParts stock_parts;
    RideCamera camera;
    const CustomRoute dam_route = make_starter_route(world, params);
    Rider rider;
    place_rider_at_route_start(rider, camera, params, world, dam_route, stock_parts);
    rider.speed = 11.8;

    PracticeSession practice;
    const std::string ctx = world.campus() + "|" + weather_str + "|advanced|stock";

    // 1. Drive 660 ticks (5.5s) along verified on-road HK Dam R5 gates with real trail-braking + lean in the curve
    std::vector<RecordedTick> ref_states;
    std::vector<Rider> ref_riders;
    ref_states.reserve(660);
    ref_riders.reserve(660);
    bool had_real_corner_state = false;
    std::size_t wp_idx = 1;

    for (int t = 0; t < 660; ++t) {
        const double clock_sec = static_cast<double>(t) * params.clock.physics_step;
        const double now_ms = static_cast<double>(t) * params.clock.step_ms;
        if (wp_idx + 1 < dam_route.gates.size()) {
            const auto& g = dam_route.gates[wp_idx];
            if (std::hypot(g.pos.x - rider.position.x, g.pos.z - rider.position.z) < 8.0) ++wp_idx;
        }
        const auto& tg = dam_route.gates[wp_idx];
        const double aim = std::atan2(tg.pos.z - rider.position.z, tg.pos.x - rider.position.x);
        const double err = std::atan2(std::sin(aim - rider.heading), std::cos(aim - rider.heading));

        DriveInput in;
        in.has_steering = true;
        in.steering = clamp(err * 2.5, -1.0, 1.0);
        if (t >= 340 && t < 470) {
            in.brake = true;
            in.brake_pressure = 0.40;
            in.digital_brake = false;
        } else {
            in.gas = true;
            in.gas_pressure = (t >= 470 && t < 540) ? 0.72 : 1.0;
        }

        practice.record_pre_step(t, clock_sec, now_ms, rider, in, ctx);
        ref_riders.push_back(rider);
        RecordedTick rt;
        rt.sim_tick = t; rt.input = in; rt.pos = rider.position;
        rt.speed = rider.speed; rt.lean = rider.lean;
        ref_states.push_back(rt);

        move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, mode, true, world, params);

        if (t >= 340 && t <= 480) {
            if (rider.speed > 4.0 && std::abs(rider.lean) > 0.04 &&
                (std::abs(rider.suspension.front.travel) > 1e-5 || rider.brake > 0.1)) {
                had_real_corner_state = true;
            }
        }
    }
    if (!had_real_corner_state) {
        throw std::runtime_error("Scripted bend run did not produce real corner-entry lean/brake/suspension state");
    }
    std::cout << "[PASS] Recorded 660 ticks (5.5s) on HK Dam asphalt (paved=" << (rider.paved ? "true" : "false")
              << ") with live lean/brake/suspension state\n";

    auto render_practice_view = [&](const std::string& bmp_name, const std::string& toast, double sim_t) {
        int pw = init_w, ph = init_h;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        const double aspect = (ph > 0) ? (static_cast<double>(pw) / static_cast<double>(ph)) : (16.0 / 9.0);
        const CameraFrame& cam = camera.update_third_person(rider, world, aspect, 1.0 / 60.0);
        const auto ghost = practice.practice_ghost(world);

        HudState hs;
        hs.map_label = short_map_label(world.campus());
        hs.is_rain = is_rain;
        hs.ride_mode = mode;
        hs.speed_kmh = rider.speed * 3.6;
        hs.energy01 = rider.energy;
        hs.sprinting = rider.sprinting;
        hs.parts = stock_parts;
        hs.budget_class = BudgetClass::Open;
        hs.ghost_enabled = true;
        hs.ghost_active = ghost.has_value();
        hs.ghost_gap_m = practice.practice_ghost_gap_m(rider, world);
        hs.practice_phase = practice.phase();
        hs.practice_is_section = practice.is_section_drill();
        hs.practice_lead_in_sec = practice.lead_in_remaining_sec();
        hs.practice_elapsed_ms = practice.elapsed_ms();
        hs.practice_stats = practice.stats();
        hs.practice_entry_offset_sec = practice.entry_section_sec();
        hs.practice_entry_lean_deg = rider.lean * (180.0 / kPi);
        hs.toast_text = toast;

        const auto hud = build_game_hud(hs, pw, ph);
        const auto& pgates = practice.practice_gates();
        const std::string cap = (!capture_dir.empty() && !bmp_name.empty())
            ? (fs::path(capture_dir) / bmp_name).string()
            : "";
        renderer.render_frame(
            cam, rider, is_rain ? WeatherKind::Rain : WeatherKind::Day, sim_t, nullptr, cap, GpuProfileMode::Off,
            ghost.has_value() ? &(*ghost) : nullptr,
            pgates.empty() ? nullptr : &pgates,
            0, false, &hud);
    };

    // 2. Anchor section (lookback=3.0s, lead_in=0.8s) and verify bit-exact reconstruction at takeover
    if (!practice.anchor_section_from_history(3.0, 0.8, rider, world, weather, mode, params)) {
        throw std::runtime_error("anchor_section_from_history failed");
    }
    const int takeover_tick = practice.takeover_sim_tick();
    const Rider& orig_at_takeover = ref_riders.at(static_cast<std::size_t>(takeover_tick));

    int lead_steps = 0;
    while (practice.phase() == PracticePhase::LeadInReplay && lead_steps < 200) {
        practice.step_lead_in(rider, world, weather, mode, params);
        ++lead_steps;
    }
    if (practice.phase() != PracticePhase::Active) {
        throw std::runtime_error("LeadInReplay did not transition to Active");
    }
    const double pos_err = std::hypot(rider.position.x - orig_at_takeover.position.x,
                                      rider.position.z - orig_at_takeover.position.z);
    const double spd_err = std::abs(rider.speed - orig_at_takeover.speed);
    const double lean_err = std::abs(rider.lean - orig_at_takeover.lean);
    const double susp_err = std::abs(rider.suspension.front.travel - orig_at_takeover.suspension.front.travel);
    if (pos_err > 1e-12 || spd_err > 1e-12 || lean_err > 1e-12 || susp_err > 1e-12) {
        throw std::runtime_error(
            "Bit-exact corner takeover mismatch: posErr=" + std::to_string(pos_err) +
            " spdErr=" + std::to_string(spd_err) + " leanErr=" + std::to_string(lean_err) +
            " suspErr=" + std::to_string(susp_err));
    }

    // Feed exact original recorded inputs from takeover onward to verify section timing parity
    for (int t = takeover_tick; t < 660 && practice.phase() == PracticePhase::Active; ++t) {
        const Vec3 prev = rider.position;
        const auto& rt = ref_states[static_cast<std::size_t>(t)];
        move_cyclist(rider, rt.input, params.clock.physics_step, false,
                     t * params.clock.physics_step, t * params.clock.step_ms,
                     weather, mode, true, world, params);
        practice.step_active(prev, rider, params.clock.step_ms);
    }
    if (practice.phase() != PracticePhase::SectionFinished) {
        throw std::runtime_error("Original-input section replay did not cross exit gate");
    }
    const double orig_time_err_ms = std::abs(practice.stats().section_ms - practice.stats().orig_section_ms);
    if (orig_time_err_ms > 20.0) {
        throw std::runtime_error("Original-input section time diverged unexpectedly: errMs=" + std::to_string(orig_time_err_ms));
    }
    std::cout << "[PASS] Bit-exact takeover: tick=" << takeover_tick
              << " posErr=" << std::scientific << std::setprecision(2) << pos_err
              << " spdErr=" << spd_err << " leanErr=" << lean_err << " suspErr=" << susp_err
              << " | replayErr=" << std::fixed << std::setprecision(3) << orig_time_err_ms << "ms\n";

    // 3. Restart section, capture Lead-In -> Active w/ Practice Ghost -> Faster Completion + PB Isolation
    if (!practice.restart_section(rider, world, weather, mode, params)) {
        throw std::runtime_error("restart_section failed");
    }
    camera.reset();
    int lcap = 0;
    while (practice.phase() == PracticePhase::LeadInReplay) {
        practice.step_lead_in(rider, world, weather, mode, params);
        ++lcap;
        if (lcap == 40) {
            render_practice_view("01-practice-leadin.bmp", "REPLAYING ENTRY LINE", lcap * params.clock.physics_step);
        }
    }
    bool saw_practice_ghost = false;
    bool captured_active = false;
    const RouteGate& exit_gate = practice.practice_gates().front();
    for (int t = 0; t < 1200 && practice.phase() == PracticePhase::Active; ++t) {
        const Vec3 prev = rider.position;
        DriveInput in;
        in.gas = true;
        in.sprint = true;
        const double aim = std::atan2(exit_gate.pos.z - rider.position.z, exit_gate.pos.x - rider.position.x);
        const double err = std::atan2(std::sin(aim - rider.heading), std::cos(aim - rider.heading));
        in.has_steering = true;
        in.steering = clamp(err * 2.2, -1.0, 1.0);
        move_cyclist(rider, in, params.clock.physics_step, false,
                     (takeover_tick + t) * params.clock.physics_step,
                     (takeover_tick + t) * params.clock.step_ms,
                     weather, mode, true, world, params);
        practice.step_active(prev, rider, params.clock.step_ms);
        if (practice.practice_ghost(world).has_value()) saw_practice_ghost = true;
        if (!captured_active && t == 140) {
            captured_active = true;
            camera.reset();
            render_practice_view("02-practice-active.bmp", "BEAT ORIGINAL CORNER LINE", t * params.clock.physics_step);
        }
    }
    if (practice.phase() != PracticePhase::SectionFinished || !saw_practice_ghost ||
        !(practice.stats().section_ms < practice.stats().orig_section_ms)) {
        throw std::runtime_error(
            "Improved practice drill check failed: phase=" + std::to_string(static_cast<int>(practice.phase())) +
            " ghost=" + std::to_string(saw_practice_ghost) +
            " ms=" + std::to_string(practice.stats().section_ms) +
            " orig=" + std::to_string(practice.stats().orig_section_ms));
    }
    camera.reset();
    render_practice_view("03-practice-summary.bmp", "UNOFFICIAL PRACTICE RESULT", 3.2);

    // Verify ZERO files written into official records dir
    const fs::path records_dir = fs::path(save_dir) / "records";
    if (fs::exists(records_dir, ec) && !fs::is_empty(records_dir, ec)) {
        throw std::runtime_error("Practice mode polluted official records/ directory!");
    }
    std::cout << "[PASS] Improved drill + PB isolation: " << format_race_time(practice.stats().section_ms)
              << " vs orig " << format_race_time(practice.stats().orig_section_ms)
              << " (" << format_delta_time(practice.stats().section_ms - practice.stats().orig_section_ms)
              << ") | official records untouched=true\n";

    // 4. Shift entry earlier (-0.5s or -1.0s) and verify section length increased & takeover moved earlier
    const double prev_span = practice.entry_section_sec();
    const int prev_to_tick = practice.takeover_sim_tick();
    if (!practice.shift_entry_seconds(-0.5, rider, world, weather, mode, params)) {
        throw std::runtime_error("shift_entry_seconds(-0.5) failed");
    }
    if (!(practice.entry_section_sec() > prev_span + 0.4) || !(practice.takeover_sim_tick() < prev_to_tick)) {
        throw std::runtime_error("shift_entry_seconds did not move entry earlier");
    }
    std::cout << "[PASS] Shift entry earlier: span " << std::fixed << std::setprecision(2)
              << prev_span << "s -> " << practice.entry_section_sec()
              << "s (tick " << prev_to_tick << " -> " << practice.takeover_sim_tick() << ")\n";

    // 5. Quick Rewind check (returns seamlessly to Off after lead-in replay)
    practice.exit_practice();
    if (!practice.start_quick_rewind(2.5, 0.8, rider, world, weather, mode, params) ||
        practice.phase() != PracticePhase::LeadInReplay) {
        throw std::runtime_error("start_quick_rewind failed");
    }
    int qw_steps = 0;
    while (practice.phase() == PracticePhase::LeadInReplay && qw_steps < 200) {
        practice.step_lead_in(rider, world, weather, mode, params);
        ++qw_steps;
    }
    if (practice.phase() != PracticePhase::Off || rider.speed <= 1.0) {
        throw std::runtime_error("Quick rewind did not cleanly restore FreeRide momentum");
    }
    std::cout << "[PASS] Quick Rewind: replayed " << qw_steps << " ticks -> seamless FreeRide (speed="
              << std::setprecision(2) << (rider.speed * 3.6) << " km/h)\n";
    std::cout << "=== P5 PRACTICE VERIFICATION PASSED ===\n";
    return 0;
}

int run_p5_trail_verify(
    const SimParams& params,
    MapWorldQuery& world,
    GpuRenderer& renderer,
    SDL_Window* window,
    bool is_rain,
    const std::string& capture_dir,
    const std::string& save_dir,
    int init_w,
    int init_h) {
    (void)init_w;
    (void)init_h;
    std::cout << "=== P5 TRAIL MOTORCYCLE VERIFICATION (" << renderer.driver_name()
              << ", " << (is_rain ? "rain" : "day") << ") ===\n";

    if (!renderer.has_vehicle_pack(VehicleId::Trail)) {
        throw std::runtime_error("Trail motorcycle mesh pack not loaded (run: node tools/export-vehicles.mjs)");
    }

    std::error_code ec;

    fs::create_directories(save_dir, ec);
    if (!capture_dir.empty()) fs::create_directories(capture_dir, ec);

    const WeatherParams& weather = params.weather_for(is_rain ? "rain" : "day");
    const auto tpresets = vehicle_presets(VehicleId::Trail);
    const BikeParts stock_parts = tpresets[0].parts;
    const BikeParts climb_parts = tpresets[1].parts;   // Y400
    const BikeParts circuit_parts = tpresets[4].parts; // Y1010
    BikeParts illegal_parts = stock_parts;
    illegal_parts.slot(1) = "rocket";

    // 1. Budget rules check
    const auto bud_climb = summarize_budget(VehicleId::Trail, climb_parts, BudgetClass::Cap400);
    if (!capture_dir.empty()) {
        RiderLimbsBuilder builder;
        std::ofstream out(fs::path(capture_dir) / "trail-arms.bin", std::ios::binary);
        for (double turn : {0., -1., 1., -.34, .5}) {
            for (double pitch : {0., .165, -.155, .016, -.02}) {
                const auto steer = mat4_multiply(mat4_placement({.48, .67, 0}, 0, -.25 * turn),
                                                 mat4_placement({-.48, -.67, 0}));
                const auto& mesh = builder.build_trail(steer, pitch);
                if (mesh.vertices.empty() || mesh.indices.empty()) throw std::runtime_error("Missing trail arms");
                out.write(reinterpret_cast<const char*>(mesh.vertices.data()), mesh.vertices.size() * sizeof(float));
                out.write(reinterpret_cast<const char*>(mesh.indices.data()), mesh.indices.size() * sizeof(uint32_t));
            }
        }
        if (!out.flush()) throw std::runtime_error("Cannot write trail arm samples");
    }
    const auto bud_circuit = summarize_budget(VehicleId::Trail, circuit_parts, BudgetClass::Cap400);
    const auto bud_rocket = summarize_budget(VehicleId::Trail, illegal_parts, BudgetClass::Open);
    if (!bud_climb.valid || bud_climb.total_price != 400 || bud_circuit.valid || bud_rocket.valid) {
        throw std::runtime_error("Trail budget verification failed");
    }
    std::cout << "[PASS] Trail budget rules: CLIMB=Y" << bud_climb.total_price
              << " OK, CIRCUIT rejected in CAP400, ROCKET rejected in OPEN\n";

    const CustomRoute dam_route = make_starter_route(world, params);
    auto steer_to_gate = [&](const Rider& r, int gate_idx) {
        const auto& g = dam_route.gates[static_cast<std::size_t>(std::clamp(gate_idx, 0, static_cast<int>(dam_route.gates.size()) - 1))];
        const double desired = std::atan2(g.pos.z - r.position.z, g.pos.x - r.position.x);
        const double err = wrap_angle(desired - r.heading);
        return clamp(err * 2.2, -0.85, 0.85);
    };

    RideCamera camera;
    int pix_w = 1280, pix_h = 720;
    SDL_GetWindowSizeInPixels(window, &pix_w, &pix_h);
    const double aspect = pix_h > 0 ? static_cast<double>(pix_w) / static_cast<double>(pix_h) : (16.0 / 9.0);

    auto render_snap = [&](const std::string& fname, const Rider& r, const BikeParts& parts, BudgetClass bcls,
                           bool garage_open, const std::string& toast,
                           const GhostPose* ghost = nullptr, const std::vector<RouteGate>* gates = nullptr,
                           int active_gate = -1, const TimeTrialSession* tt = nullptr,
                           const PracticeSession* pr = nullptr, double time_sec = 2.0) {
        const CameraFrame& cam = camera.update_third_person(r, world, aspect, 0.0);
        HudState hs;
        hs.visible = true;
        hs.map_label = short_map_label(world.campus());
        hs.is_rain = is_rain;
        hs.ride_mode = RideMode::Advanced;
        hs.vehicle = r.vehicle;
        hs.gear = r.gear;
        hs.rpm = r.rpm;
        hs.skill_active = !r.skill.empty();
        hs.skill_label = (r.skill == "rocket") ? "ROCKET" : "BOOST";
        hs.boost_locked = r.boost_locked;
        hs.speed_kmh = r.speed * 3.6;
        hs.energy01 = r.energy;
        hs.parts = parts;
        hs.budget_class = bcls;
        hs.garage_open = garage_open;
        hs.garage_tab = 0;
        hs.garage_slot = 0;
        if (tt) {
            hs.trial_phase = tt->phase();
            hs.route_name = tt->active_route().name;
            hs.gate_index = tt->next_gate();
            hs.first_timed_gate = tt->active_route().first_timed_gate();
            hs.gate_total = tt->active_route().timed_gate_count();
            hs.elapsed_ms = tt->elapsed_ms();
            if (tt->pb_record().has_value()) hs.pb_ms = tt->pb_record()->time_ms;
            hs.ghost_enabled = true;
            hs.ghost_active = (ghost != nullptr);
            hs.ghost_gap_m = tt->ghost_gap_meters(r, world);
        }
        if (pr) {
            hs.practice_phase = pr->phase();
            hs.practice_is_section = pr->is_section_drill();
            hs.practice_lead_in_sec = pr->lead_in_remaining_sec();
            hs.practice_elapsed_ms = pr->elapsed_ms();
            hs.practice_stats = pr->stats();
            hs.practice_entry_offset_sec = pr->entry_section_sec();
            if (const auto* atk = pr->anchored_takeover_tick()) {
                hs.practice_entry_lean_deg = atk->lean * (180.0 / kPi);
            }
        }
        hs.toast_text = toast;
        const auto hud = build_game_hud(hs, pix_w, pix_h);
        const std::string out_path = capture_dir.empty() ? "" : (fs::path(capture_dir) / fname).string();
        renderer.render_frame(cam, r, is_rain ? WeatherKind::Rain : WeatherKind::Day, time_sec, nullptr, out_path, GpuProfileMode::Off,
                              ghost, gates, active_gate, false, &hud, nullptr);
    };

    // Shot 1: Garage with Trail Moto selected
    Rider rider;
    place_rider_at_route_start(rider, camera, params, world, dam_route, climb_parts, {}, VehicleId::Trail);
    camera.reset();
    render_snap("01-trail-garage.bmp", rider, climb_parts, BudgetClass::Cap400, true, "TRAIL MOTO GARAGE");

    // 2. Race Run 1 (CIRCUIT + downshift boost) to set Trail PB & capture Shot 2
    TimeTrialSession tt;
    tt.set_save_root(save_dir);
    tt.set_vehicle(VehicleId::Trail);
    tt.start_route(dam_route, BudgetClass::Open, is_rain ? "rain" : "day", circuit_parts, 0);
    place_rider_at_route_start(rider, camera, params, world, dam_route, circuit_parts, {}, VehicleId::Trail);

    int max_gear = 0;
    double peak_kmh = 0.0;
    bool saw_boost = false;
    bool shot2_done = false;
    for (int t = 0; t < 2400 && tt.phase() == TrialPhase::Racing; ++t) {
        const Vec3 prev_pos = rider.position;
        DriveInput in;
        in.tick = t;
        in.t_ms = static_cast<double>(t) * params.clock.step_ms;
        in.gas = true;
        in.gas_pressure = 1.0;
        in.sprint = (t >= 90 && t <= 360);
        in.steering = steer_to_gate(rider, tt.next_gate());
        in.has_steering = true;
        move_cyclist(rider, in, params.clock.physics_step, false,
                     static_cast<double>(t) * params.clock.physics_step, in.t_ms,
                     weather, RideMode::Advanced, true, world, params);
        tt.step(prev_pos, rider, world, params.clock.step_ms);
        max_gear = std::max(max_gear, rider.gear);
        peak_kmh = std::max(peak_kmh, rider.speed * 3.6);
        if (rider.skill == "downshift") saw_boost = true;
        if (!shot2_done && t >= 220 && rider.skill == "downshift" && rider.gear >= 2 && rider.paved) {
            shot2_done = true;
            camera.reset();
            render_snap("02-trail-boost-corner.bmp", rider, circuit_parts, BudgetClass::Open, false,
                        "DOWNSHIFT BOOST ACTIVE", nullptr, &dam_route.gates, tt.next_gate(), &tt, nullptr, 3.0);
        }
    }
    if (tt.phase() != TrialPhase::Finished || !saw_boost || max_gear < 2) {
        throw std::runtime_error("Trail Run 1 failed: phase=" + std::to_string(static_cast<int>(tt.phase())) +
                                 " boost=" + std::to_string(saw_boost) + " maxGear=" + std::to_string(max_gear));
    }
    const double run1_ms = tt.last_finish_ms();
    const std::string trail_rec = tt.record_path_for(dam_route, BudgetClass::Open, is_rain ? "rain" : "day", VehicleId::Trail);
    const std::string bike_rec = tt.record_path_for(dam_route, BudgetClass::Open, is_rain ? "rain" : "day", VehicleId::Bike);
    if (!fs::exists(trail_rec) || fs::exists(bike_rec)) {
        throw std::runtime_error("Trail PB isolation check failed!");
    }
    std::cout << "[PASS] Trail Run 1: " << format_race_time(run1_ms)
              << " peak=" << std::fixed << std::setprecision(1) << peak_kmh
              << " km/h maxG=" << (max_gear + 1) << " boost=" << saw_boost
              << " | bike PB untouched=true\n";

    // 3. Race Run 2 (STOCK Trail pursuing faster CIRCUIT ghost so cyan trail ghost is clearly visible ahead!)
    tt.start_route(dam_route, BudgetClass::Open, is_rain ? "rain" : "day", stock_parts, 0);
    place_rider_at_route_start(rider, camera, params, world, dam_route, stock_parts, {}, VehicleId::Trail);
    bool shot3_done = false;
    for (int t = 0; t < 1200 && tt.phase() == TrialPhase::Racing; ++t) {
        const Vec3 prev_pos = rider.position;
        DriveInput in;
        in.tick = t;
        in.t_ms = static_cast<double>(t) * params.clock.step_ms;
        in.gas = true;
        in.gas_pressure = 0.72; // slightly gentler throttle so CIRCUIT ghost rides clearly in front
        in.sprint = false;
        in.steering = steer_to_gate(rider, tt.next_gate());
        in.has_steering = true;
        move_cyclist(rider, in, params.clock.physics_step, false,
                     static_cast<double>(t) * params.clock.physics_step, in.t_ms,
                     weather, RideMode::Advanced, true, world, params);
        tt.step(prev_pos, rider, world, params.clock.step_ms);
        const auto gap = tt.ghost_gap_meters(rider, world);
        const auto ghost = tt.current_ghost(world);
        if (!shot3_done && ghost.has_value() && gap.has_value() && *gap <= -3.5 && *gap >= -12.0 && t >= 220) {
            if (ghost->vehicle != VehicleId::Trail) {
                throw std::runtime_error("Ghost vehicle mismatch: expected Trail");
            }
            shot3_done = true;
            camera.reset();
            render_snap("03-trail-ghost-race.bmp", rider, stock_parts, BudgetClass::Open, false,
                        "TRAIL GHOST PURSUIT", &(*ghost), &dam_route.gates, tt.next_gate(), &tt, nullptr, 4.0);
            std::cout << "[PASS] Trail Ghost pursuit captured at t=" << t
                      << " gap=" << std::showpos << *gap << std::noshowpos << "m (vehicle=trail)\n";
            break;
        }
    }
    if (!shot3_done) {
        throw std::runtime_error("Did not capture visible trail ghost in Run 2");
    }

    // 4. Trail Practice Drill bit-exact takeover check + Shot 4 (Lead-in banner)
    PracticeSession pr;
    place_rider_at_route_start(rider, camera, params, world, dam_route, circuit_parts, {}, VehicleId::Trail);
    const std::string ctx = "tai-tam-tuk|trail|" + std::string(is_rain ? "rain" : "day") + "|advanced|circuit";
    int gate_cursor = 1;
    for (int t = 0; t < 540; ++t) {
        if (gate_cursor + 1 < static_cast<int>(dam_route.gates.size())) {
            const auto& g = dam_route.gates[static_cast<std::size_t>(gate_cursor)];
            if (std::hypot(g.pos.x - rider.position.x, g.pos.z - rider.position.z) < 8.0) ++gate_cursor;
        }
        DriveInput in;
        in.tick = t;
        in.t_ms = static_cast<double>(t) * params.clock.step_ms;
        in.gas = !(t >= 300 && t < 380);
        in.gas_pressure = in.gas ? 1.0 : 0.0;
        in.brake = (t >= 300 && t < 380);
        in.brake_pressure = in.brake ? 0.65 : 0.0;
        in.digital_brake = in.brake;
        in.sprint = (t >= 120 && t < 290);
        in.steering = steer_to_gate(rider, gate_cursor);
        in.has_steering = true;
        pr.record_pre_step(t, static_cast<double>(t) * params.clock.physics_step, in.t_ms, rider, in, ctx);
        move_cyclist(rider, in, params.clock.physics_step, false,
                     static_cast<double>(t) * params.clock.physics_step, in.t_ms,
                     weather, RideMode::Advanced, true, world, params);
    }
    if (!pr.anchor_section_from_history(3.5, 0.8, rider, world, weather, RideMode::Advanced, params)) {
        throw std::runtime_error("Trail practice anchor_section_from_history failed");
    }
    const int to_tick = pr.takeover_sim_tick();
    // Re-simulate cleanly from route start to to_tick to verify literal bit-exact takeover
    Rider truth;
    place_rider_at_route_start(truth, camera, params, world, dam_route, circuit_parts, {}, VehicleId::Trail);
    for (int t = 0; t < to_tick; ++t) {
        const auto* rt = pr.recorded_tick_by_sim_tick(t);
        if (!rt) throw std::runtime_error("Missing recorded tick for trail takeover check");
        move_cyclist(truth, rt->input, params.clock.physics_step, false, rt->clock_sec, rt->now_ms,
                     weather, RideMode::Advanced, true, world, params);
    }
    bool shot4_done = false;
    while (pr.phase() == PracticePhase::LeadInReplay) {
        pr.step_lead_in(rider, world, weather, RideMode::Advanced, params);
        if (!shot4_done && pr.lead_in_remaining_sec() <= 0.52) {
            shot4_done = true;
            camera.reset();
            render_snap("04-trail-practice-leadin.bmp", rider, circuit_parts, BudgetClass::Open, false,
                        "TRAIL LEAD-IN REPLAY", nullptr, &pr.practice_gates(), 0, nullptr, &pr, 5.0);
        }
    }
    const double pos_err = std::max({std::abs(rider.position.x - truth.position.x),
                                     std::abs(rider.position.y - truth.position.y),
                                     std::abs(rider.position.z - truth.position.z)});
    const double spd_err = std::abs(rider.speed - truth.speed);
    const double lean_err = std::abs(rider.lean - truth.lean);
    const double rpm_err = std::abs(rider.rpm - truth.rpm);
    const double boost_err = std::abs(rider.boost_bonus - truth.boost_bonus);
    const double susp_err = std::abs((rider.has_suspension ? rider.suspension.front.travel : 0.0) -
                                     (truth.has_suspension ? truth.suspension.front.travel : 0.0));
    if (rider.gear != truth.gear || pos_err > 0.0 || spd_err > 0.0 || lean_err > 0.0 ||
        rpm_err > 0.0 || boost_err > 0.0 || susp_err > 0.0) {
        throw std::runtime_error("Trail practice takeover was not bit-exact!");
    }
    std::cout << "[PASS] Trail bit-exact takeover: tick=" << to_tick
              << " G" << (rider.gear + 1)
              << " posErr=" << std::scientific << std::setprecision(2) << pos_err
              << " spdErr=" << spd_err << " leanErr=" << lean_err
              << " rpmErr=" << rpm_err << " boostErr=" << boost_err
              << " suspErr=" << susp_err << "\n";
    std::cout << "=== P5 TRAIL MOTORCYCLE VERIFICATION PASSED ===\n";
    return 0;
}

int run_eight_maps_verify(
    const std::vector<MapDescriptor>& catalog,
    const SimParams& params,
    GpuRenderer& renderer,
    SDL_Window* window,
    std::unique_ptr<MapWorldQuery>& active_world,
    bool is_rain,
    const std::string& capture_dir,
    int init_w,
    int init_h, int ride_frames, int loops) {
    using Clock = std::chrono::steady_clock;
    const WeatherParams& weather = params.weather_for(is_rain ? "rain" : "day");
    RideCamera camera;
    Rider rider;
    BikeParts stock_parts;
    if (!capture_dir.empty()) {
        fs::create_directories(capture_dir);
    }

    auto pump_quit = [&]() {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) return false;
        }
        return true;
    };

    auto make_hud_verts = [&](const MapWorldQuery& w, const Rider& r, VehicleId veh, int pw, int ph, bool show_maps_overlay) {
        HudState hs;
        hs.visible = true;
        hs.map_label = short_map_label(w.campus());
        hs.is_rain = is_rain;
        hs.ride_mode = RideMode::Standard;
        hs.speed_kmh = r.speed * 3.6;
        hs.energy01 = r.energy;
        hs.vehicle = veh;
        hs.gear = r.gear;
        hs.rpm = r.rpm;
        hs.maps_open = show_maps_overlay;
        if (show_maps_overlay) {
            for (std::size_t i = 0; i < catalog.size(); ++i) {
                const bool act = (catalog[i].id == w.campus());
                if (act) hs.map_cursor = static_cast<int>(i);
                hs.map_items.push_back({catalog[i].id, short_map_label(catalog[i].id), static_cast<int>(i + 1), act});
            }
        }
        return build_game_hud(hs, pw, ph);
    };

    const std::vector<std::string> circuit = {
        "tai-tam-tuk", "shunde", "shunde2", "gdut", "zzu", "whut", "bloomsbury", "yuehai", "shunde"
    };
    std::vector<std::string> tour;
    for (int pass=0;pass<loops;++pass) tour.insert(tour.end(),circuit.begin(),circuit.end());

    double first_shunde_ws = -1.0;
    double final_shunde_ws = -1.0;
    double peak_ws_overall = 0.0;

    for (std::size_t hop = 0; hop < tour.size(); ++hop) {
        if (!pump_quit()) throw std::runtime_error("Eight-map verification interrupted");
        const std::string& dst_id = tour[hop];
        double read_ms = 0.0, decode_ms = 0.0, upload_ms = 0.0;

        if (active_world->campus() != dst_id) {
            const MapDescriptor* desc = find_map_desc(catalog, dst_id);
            if (!desc) throw std::runtime_error("Unknown map id in tour: " + dst_id);
            MapAsyncLoader loader;
            loader.start(*desc, params.flyover_clearance);
            while (loader.state() == AsyncLoadState::Loading) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (loader.state() != AsyncLoadState::Ready) {
                throw std::runtime_error("Async load failed for " + dst_id + ": " + loader.error());
            }
            auto bundle = loader.take_ready();
            read_ms = bundle->read_ms;
            decode_ms = bundle->decode_ms;
            upload_ms = renderer.replace_map_meshes(bundle->mesh, false, &bundle->props, &bundle->signs);
            active_world = std::move(bundle->world);
            bundle.reset();
        }

        // 1. Spawn & elevation check
        spawn_rider_on_map(rider, camera, params, *active_world, "", stock_parts, {}, VehicleId::Bike);
        const double sx = rider.position.x, sz = rider.position.z;
        const double sy = active_world->ride_elevation(sx, sz);
        if (!std::isfinite(sy) || !active_world->safe_to_ride(sx, sz, false, false)) {
            throw std::runtime_error("Spawn unsafe or non-finite on " + dst_id);
        }
        const std::string spawn_surf = active_world->surface_kind_at(sx, sz, false, false);
        if (spawn_surf != "paved") {
            throw std::runtime_error("Spawn not paved on " + dst_id + ": " + spawn_surf);
        }

        // 2. Starter route verification
        const CustomRoute starter = make_starter_route(*active_world, params);
        if (starter.gates.size() < 3) {
            throw std::runtime_error("Starter route has < 3 gates on " + dst_id);
        }
        for (std::size_t gi = 0; gi < starter.gates.size(); ++gi) {
            const auto& g = starter.gates[gi];
            if (!active_world->safe_to_ride(g.pos.x, g.pos.z, false, false)) {
                throw std::runtime_error("Starter gate " + std::to_string(gi) + " unsafe on " + dst_id);
            }
            const std::string gs = active_world->surface_kind_at(g.pos.x, g.pos.z, false, false);
            if (gs != "paved") {
                throw std::runtime_error("Starter gate " + std::to_string(gi) + " not paved on " + dst_id + ": " + gs);
            }
        }

        // 3. 240-tick (2.0s) Bike ride check
        DriveInput gas;
        gas.gas = true;
        gas.gas_pressure = 1.0;
        const Vec3 p0 = rider.position;
        const auto initial=rider;
        for (int t = 0; t < 240; ++t) {
            move_cyclist(rider, gas, params.clock.physics_step, false,
                         static_cast<double>(t) * params.clock.physics_step,
                         static_cast<double>(t) * params.clock.step_ms,
                         weather, RideMode::Standard, true, *active_world, params);
        }
        const double bike_moved = std::hypot(rider.position.x - p0.x, rider.position.z - p0.z);
        if (!std::isfinite(rider.position.x) || !std::isfinite(rider.position.y) || !std::isfinite(rider.position.z) ||
            rider.position.y < -10.0 || bike_moved < 5.0) {
            throw std::runtime_error("Bike 240-tick check failed on " + dst_id + " moved=" + std::to_string(bike_moved));
        }

        // 4. Optional Trail check on shunde2 and whut
        double trail_moved = -1.0;
        if ((dst_id == "shunde2" || dst_id == "whut") && renderer.has_vehicle_pack(VehicleId::Trail)) {
            Rider tr;
            RideCamera tc;
            spawn_rider_on_map(tr, tc, params, *active_world, "", stock_parts, {}, VehicleId::Trail);
            const Vec3 tp0 = tr.position;
            for (int t = 0; t < 240; ++t) {
                move_cyclist(tr, gas, params.clock.physics_step, false,
                             static_cast<double>(t) * params.clock.physics_step,
                             static_cast<double>(t) * params.clock.step_ms,
                             weather, RideMode::Standard, true, *active_world, params);
            }
            trail_moved = std::hypot(tr.position.x - tp0.x, tr.position.z - tp0.z);
            if (!std::isfinite(tr.position.y) || tr.position.y < -10.0 || trail_moved < 5.0) {
                throw std::runtime_error("Trail 240-tick check failed on " + dst_id + " moved=" + std::to_string(trail_moved));
            }
        }

        // 5. Run the actual 120 Hz physics under a 60 Hz camera. The old
        // check drew a stationary endpoint 16 times regardless of --ride-frames.
        rider=initial;
        int pw = init_w, ph = init_h;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        const double aspect = (ph > 0) ? (static_cast<double>(pw) / static_cast<double>(ph)) : (16.0 / 9.0);
        camera.reset();
        std::vector<double> dt_ms;
        auto prev_t = Clock::now();
        int valid = 0;
        const bool is_return_shunde = (hop+1==tour.size());
        const bool want_cap = !capture_dir.empty() && (hop<8 || is_return_shunde);
        const std::string cap_name = is_return_shunde ? "p6_map_selector.bmp" : ("p6_" + dst_id + ".bmp");
        for (int f=0; f<ride_frames; ++f) {
            for (int sub=0;sub<2;++sub) {
                const double tick=2.*f+sub;
                move_cyclist(rider,gas,params.clock.physics_step,false,tick*params.clock.physics_step,
                              tick*params.clock.step_ms,weather,RideMode::Standard,true,*active_world,params);
            }
            if (!pump_quit()) throw std::runtime_error("Eight-map verification interrupted");
            const CameraFrame& cam = camera.update_third_person(rider, *active_world, aspect, 1.0 / 60.0);
            const auto hv = make_hud_verts(*active_world, rider, VehicleId::Bike, pw, ph, is_return_shunde);
            std::string cap_path;
            if (want_cap && f==ride_frames-2) {
                cap_path = (fs::path(capture_dir) / cap_name).string();
            }
            const FrameGpuStats st = renderer.render_frame(
                cam, rider, is_rain ? WeatherKind::Rain : WeatherKind::Day, 1.0 + f * (1.0 / 60.0), nullptr, cap_path, GpuProfileMode::Off,
                nullptr, nullptr, -1, false, hv.empty() ? nullptr : &hv, nullptr);
            const auto now = Clock::now();
            if (st.rendered) {
                ++valid;
                if (f >= 4 && cap_path.empty()) {
                    dt_ms.push_back(std::chrono::duration<double, std::milli>(now - prev_t).count());
                }
            }
            prev_t = now;
        }
        const double mean_ms = dt_ms.empty() ? 0.0
            : (std::accumulate(dt_ms.begin(), dt_ms.end(), 0.0) / static_cast<double>(dt_ms.size()));
        const double fps = (mean_ms > 1e-4) ? (1000.0 / mean_ms) : 0.0;
        const ProcessMemoryStats mem = query_process_memory();
        peak_ws_overall = std::max(peak_ws_overall, mem.peak_working_set_mb);
        if (hop == 1 && dst_id == "shunde") first_shunde_ws = mem.working_set_mb;
        if (is_return_shunde) final_shunde_ws = mem.working_set_mb;
        const double gpu_mb = static_cast<double>(renderer.gpu_static_mesh_bytes()) / (1024.0 * 1024.0);

        std::cout << "[P6-MAP] hop=" << (hop + 1) << "/" << tour.size() << " "
                  << std::left << std::setw(12) << dst_id << std::right << std::fixed
                  << " valid=" << valid
                  << " bike=" << std::setprecision(1) << bike_moved << "m";
        if (trail_moved >= 0.0) std::cout << " trail=" << trail_moved << "m";
        std::cout << " gates=" << starter.gates.size()
                  << " fps=" << fps
                  << " ms=" << std::setprecision(2) << mean_ms
                  << " | r=" << std::setprecision(1) << read_ms
                  << " d=" << decode_ms
                  << " u=" << upload_ms << "ms"
                  << " | ws=" << mem.working_set_mb
                  << " private=" << mem.private_mb << " peak=" << mem.peak_working_set_mb
                  << " gpu=" << gpu_mb << "MiB"
                  << (want_cap ? (" | shot=" + cap_name) : "") << "\n";
        if (valid < std::max(10,ride_frames-2)) {
            throw std::runtime_error("Too few valid frames rendered on " + dst_id);
        }
    }

    const double ws_delta = (first_shunde_ws >= 0.0 && final_shunde_ws >= 0.0)
        ? (final_shunde_ws - first_shunde_ws) : 0.0;
    std::cout << "[VERIFY-EIGHT-MAPS] PASS | hops=" << tour.size()
              << " peakWS=" << std::fixed << std::setprecision(1) << peak_ws_overall << "MiB"
              << " shundeReturnDelta=" << std::showpos << ws_delta << std::noshowpos << "MiB\n";
    return 0;
}

int run_visual_parity_verify(
    const std::string& baseline_dir,
    const SimParams& params,
    MapWorldQuery& world,
    GpuRenderer& renderer,
    SDL_Window* window,
    int init_w,
    int init_h) {
    if (world.campus() != "tai-tam-tuk") {
        throw std::runtime_error("--verify-visual-parity requires tai-tam-tuk map");
    }
    const std::string inputs_path = (fs::path(baseline_dir) / "drive_inputs.jsonl").string();
    const std::string manifest_path = (fs::path(baseline_dir) / "visuals" / "visual-manifest.json").string();
    const auto inputs = load_drive_inputs_jsonl(inputs_path);
    std::ifstream ifs(manifest_path);
    if (!ifs) throw std::runtime_error("Cannot open visual manifest: " + manifest_path);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    const JsonValue manifest = parse_json(oss.str());
    const JsonValue& stills_obj = manifest.at("stills");

    SDL_SetWindowSize(window, init_w, init_h);
    SDL_SyncWindow(window);
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {}

    struct StillSpec { const char* name; int tick; };
    const StillSpec specs[] = {
        {"dam-start", 360},
        {"bend-entry", 1625},
        {"bend-apex", 1950},
        {"bend-exit", 2355},
    };
    const char* weathers[] = {"day", "rain"};
    const std::string out_dir = "build/visual-parity";
    fs::create_directories(out_dir);

    double max_pos_err = 0.0;
    double max_eye_err = 0.0;
    constexpr int kSettleFrames = 45;
    constexpr double kCaptureTimeSec = 0.7333333492279053;

    // capture-visuals.mjs captures both day and rain stills at the exact same day-trace poses
    const WeatherParams& day_weather = params.weather_for("day");
    Rider trace_rider = make_cyclist(params, world);
    int snap_idx = 0;
    Rider snaps[4]{};
    for (int tick = 0; tick <= 2355; ++tick) {
        if (tick < static_cast<int>(inputs.size())) {
            const double clock_sec = static_cast<double>(tick) * params.clock.physics_step;
            const double now_ms = static_cast<double>(tick) * params.clock.step_ms;
            move_cyclist(trace_rider, inputs[static_cast<std::size_t>(tick)], params.clock.physics_step,
                         false, clock_sec, now_ms, day_weather, RideMode::Standard, true, world, params);
        }
        if (snap_idx < 4 && tick == specs[snap_idx].tick) {
            snaps[snap_idx] = trace_rider;
            ++snap_idx;
        }
    }

    for (const char* wname : weathers) {
        const bool is_rain = (std::string(wname) == "rain");
        const JsonValue& w_stills = stills_obj.at(wname);

        for (int s = 0; s < 4; ++s) {
            while (SDL_PollEvent(&ev)) {}
            const JsonValue& entry = w_stills.at(specs[s].name);
            const auto& exp_rpos = entry.at("rider").at("position").as_array();
            const auto& exp_eye = entry.at("scene").at("eye").as_array();

            const Rider& sr = snaps[s];
            const double pos_err = std::hypot(
                sr.position.x - exp_rpos[0].as_number(),
                sr.position.y - exp_rpos[1].as_number(),
                sr.position.z - exp_rpos[2].as_number());
            max_pos_err = std::max(max_pos_err, pos_err);

            int pix_w = init_w, pix_h = init_h;
            SDL_GetWindowSizeInPixels(window, &pix_w, &pix_h);
            const double aspect = (pix_h > 0) ? (static_cast<double>(pix_w) / static_cast<double>(pix_h)) : (16.0 / 9.0);

            RideCamera cam;
            cam.reset();
            for (int f = 0; f < kSettleFrames; ++f) {
                cam.update(sr, world, aspect, 1.0 / 60.0, CameraView::Third, false);
            }
            const CameraFrame& cf = cam.current();
            const double eye_err = std::hypot(
                cf.eye.x - exp_eye[0].as_number(),
                cf.eye.y - exp_eye[1].as_number(),
                cf.eye.z - exp_eye[2].as_number());
            max_eye_err = std::max(max_eye_err, eye_err);

            // Warm up 2 frames so far shadow cache & reflection settle cleanly before BMP readback
            renderer.render_frame(cf, sr, is_rain ? WeatherKind::Rain : WeatherKind::Day, kCaptureTimeSec, nullptr, "", GpuProfileMode::Off);
            const std::string bmp_path = (fs::path(out_dir) / (std::string(wname) + "-" + specs[s].name + ".bmp")).string();
            renderer.render_frame(cf, sr, is_rain ? WeatherKind::Rain : WeatherKind::Day, kCaptureTimeSec, nullptr, bmp_path, GpuProfileMode::Off);

            std::cout << "[PARITY] " << wname << "-" << specs[s].name
                      << " tick=" << specs[s].tick
                      << " drawable=" << renderer.last_width() << "x" << renderer.last_height()
                      << " riderPosErr=" << std::scientific << std::setprecision(2) << pos_err
                      << " eyeErr=" << std::fixed << std::setprecision(4) << eye_err << "m"
                      << " saved=" << bmp_path << "\n";
        }
    }

    const bool ok = (max_pos_err < 1e-4) && (max_eye_err < 0.05);
    std::cout << "[VERIFY-VISUAL-PARITY] " << (ok ? "PASS" : "FAIL")
              << " | maxRiderPosErr=" << std::scientific << std::setprecision(2) << max_pos_err
              << " maxEyeErr=" << std::fixed << std::setprecision(4) << max_eye_err << "m\n";
    return ok ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    try {
        // Allow launching the development build directly from its output directory.
        if (!fs::exists("baselines/hk-dam-r5/params.json") && fs::exists("../baselines/hk-dam-r5/params.json") &&
            fs::exists("../assets/maps") && fs::exists("shaders/hud.vert.spv")) {
            fs::current_path("..");
        }
        std::string baseline_dir = "baselines/hk-dam-r5";
        std::string map_id = "tai-tam-tuk";
        std::string mesh_path;
        std::string world_path;
        std::string shader_dir;
        std::string script_inputs_path;
        std::string capture_dir;
        std::string save_dir = "saves";
        std::string weather_name = "day";
        std::string preset_name = "dam";
        std::string vehicle_name = "bike";
        std::string external_model_path;
        std::string present_mode_str = "vsync";
        std::string profile_gpu_str = "off";
        std::string camera_name = "third";
        ExternalPlacement ext_place;
        std::vector<int> capture_ticks;
        bool start_fullscreen = false;
        bool verify_collision = false;
        bool verify_three_maps = false;
        bool verify_eight_maps = false;
        bool verify_p4 = false;
        bool verify_p5_practice = false;
        bool verify_p5_trail = false;
        bool verify_visual_parity = false;
        bool verify_ride_ui = false;
        bool verify_workshop = false, verify_courses=false, verify_street=false;
        CourseCheck course_check;
        EventCheck event_check;
        bool verify_events=false, verify_budget=false;
        BudgetCheck budget_check;
        bool verify_friends=false,verify_playback=false,verify_skin=false;
        FriendsCheck friends_check;
        PlaybackCheck playback_check;
        SkinCheck skin_check;
        bool verify_style=false,try_bedford=false;
        StyleCheck style_check;
        AssemblyCheck assembly_check;
        bool verify_assembly=false;
        BikeLabCheck lab_check;
        bool verify_lab=false,try_lab=false,try_assembly=false;
        bool verify_phone=false,verify_arcade=false,try_arcade=false;
        PhoneCheck phone_check;
        bool verify_pin=false;
        PinCheck pin_check;
        bool verify_story=false;
        StoryCheck story_check;
        std::string reopen_workshop;
        std::string verify_route;
        bool prefer_low_power = false;
        bool shadow_cache = true;
        bool enable_audio = true;
        bool cli_map_set = false;
        bool cli_weather_set = false;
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
            if (arg.rfind("--baseline-dir=", 0) == 0) baseline_dir = arg.substr(15);
            else if (arg.rfind("--map=", 0) == 0) { map_id = arg.substr(6); cli_map_set = true; }
            else if (arg.rfind("--mesh=", 0) == 0) mesh_path = arg.substr(7);
            else if (arg.rfind("--world=", 0) == 0) world_path = arg.substr(8);
            else if (arg.rfind("--shader-dir=", 0) == 0) shader_dir = arg.substr(13);
            else if (arg.rfind("--script-inputs=", 0) == 0) script_inputs_path = arg.substr(16);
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
            else if (arg == "--fullscreen") start_fullscreen = true;
            else if (arg == "--verify-collision") verify_collision = true;
            else if (arg == "--verify-three-maps") verify_three_maps = true;
            else if (arg == "--verify-eight-maps") verify_eight_maps = true;
            else if (arg == "--verify-p4") verify_p4 = true;
            else if (arg == "--verify-p5-practice") verify_p5_practice = true;
            else if (arg == "--verify-p5-trail") verify_p5_trail = true;
            else if (arg == "--verify-ride-ui") verify_ride_ui = true;
            else if (arg=="--verify-story") verify_story=verify_ride_ui=true;
            else if (arg=="--verify-pin") verify_pin=verify_ride_ui=true;
            else if (arg=="--try-arcade") try_arcade=true;
            else if (arg=="--verify-arcade") verify_arcade=verify_phone=verify_ride_ui=true;
            else if (arg=="--verify-phone") verify_phone=verify_ride_ui=true;
            else if (arg=="--try-bedford") try_bedford=true;
            else if (arg=="--try-assembly") try_assembly=try_lab=true;
            else if (arg=="--try-bike-lab") try_lab=true;
            else if (arg=="--verify-assembly") verify_assembly=verify_ride_ui=true;
            else if (arg=="--verify-bike-lab") verify_lab=verify_ride_ui=true;
            else if (arg=="--verify-style") verify_style=verify_ride_ui=true;
            else if (arg=="--verify-skin") verify_skin=verify_ride_ui=true;
            else if (arg=="--verify-playback") verify_playback=verify_ride_ui=true;
            else if (arg=="--verify-host" || arg=="--verify-guest") {
                verify_friends=verify_ride_ui=true;
                friends_check.host=arg=="--verify-host";
            }
            else if (arg=="--verify-budget") verify_budget=verify_ride_ui=true;
            else if (arg=="--verify-events" || arg=="--verify-chase" || arg=="--verify-team" || arg=="--verify-bus" || arg=="--verify-delivery") {
                verify_events=verify_ride_ui=true;
                event_check.team=arg=="--verify-team";
                event_check.pursuit=arg=="--verify-chase";
                event_check.bus=arg=="--verify-bus";
                event_check.delivery=arg=="--verify-delivery";
            }
            else if (arg=="--verify-street") verify_street=true;
            else if (arg=="--verify-courses" || arg=="--verify-designed") {
                verify_courses=verify_ride_ui=true;
                course_check.designed=arg=="--verify-designed";
            }
            else if (arg == "--verify-workshop" || arg.rfind("--verify-workshop-reopen=",0)==0) {
                verify_workshop=verify_ride_ui=true;
                if (arg != "--verify-workshop") reopen_workshop=arg.substr(arg.find('=')+1);
            }
            else if (arg.rfind("--verify-route=", 0) == 0) {
                verify_route = arg.substr(15);
                verify_ride_ui = true;
            }
            else if (arg == "--verify-visual-parity") verify_visual_parity = true;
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

        if (verify_street) {
            if (map_id!="whut" && map_id!="shunde2") throw std::runtime_error("Choose whut or shunde2 for street verification");
            exit_after_ticks=745;
            capture_ticks={480,672,735};
            if (capture_dir.empty()) capture_dir="build/street-"+map_id;
            fs::create_directories(capture_dir);
        }
        RideUiCheck ui_check;
        WorkshopCheck workshop_check;
        if (verify_workshop) {
            if (!cli_map_set) map_id="bloomsbury";
            cli_map_set=true;
        }
        // No verification command may clear or overwrite the player's save directory.
        if (verify_ride_ui || verify_p4 || verify_p5_practice || verify_p5_trail) {
            const auto root = save_dir=="saves" ? fs::path("build") : fs::path(save_dir);
            auto scratch = root/("verify-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            if (!fs::create_directories(scratch)) throw std::runtime_error("Cannot create isolated verification directory");
            save_dir = scratch.string();
            if (verify_workshop && !reopen_workshop.empty()) {
                const fs::path source = reopen_workshop;
                fs::copy_file(source/"profile.json",scratch/"profile.json");
                for (const auto* folder : {"routes","records"}) {
                    fs::create_directories(scratch/folder);
                    for (const auto& entry : fs::directory_iterator(source/folder)) {
                        if (entry.is_regular_file() && entry.path().extension()==".json")
                            fs::copy_file(entry.path(), scratch/folder/entry.path().filename());
                    }
                }
                workshop_check.reopen=true;
            }
            if(!capture_dir.empty()) fs::create_directories(capture_dir);
        }
        const auto catalog = build_map_catalog();
        const bool interactive_profile = (!verify_ride_ui || verify_assembly || verify_lab || verify_workshop || verify_events || verify_budget || verify_friends || verify_playback || verify_style || verify_skin || verify_phone || verify_story) &&
            script_inputs_path.empty() && !verify_collision && !verify_three_maps && !verify_eight_maps && !verify_p4 &&
            !verify_p5_practice && !verify_p5_trail && !verify_visual_parity && exit_after_frames < 0 && exit_after_ticks < 0;
        const std::string profile_path = (fs::path(save_dir) / "profile.json").string();
        PlayerProfile profile;
        const bool had_profile = interactive_profile && load_player_profile(profile_path, profile);
        if (had_profile && !cli_map_set && mesh_path.empty() && world_path.empty()) {
            if (const MapDescriptor* pd = find_map_desc(catalog, profile.last_map);
                pd && fs::exists(pd->mesh_path) && fs::exists(pd->world_path)) {
                map_id = profile.last_map;
            }
        }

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

        MeshPack meshes = load_mesh_pack(mesh_path, nullptr, /*build_chunks=*/true);
        GarageModels garage_models;
        garage_models.project(VehicleId::Bike, meshes);
        StylePack style_pack;
        bool styles_ready=fs::exists("assets/garage/classic.fzms");
        float model_angle=0;
        std::copy_n(meshes.front,3,style_pack.model.front);
        std::copy_n(meshes.rear,3,style_pack.model.rear);
        std::copy_n(meshes.pivot,3,style_pack.model.pivot);

        std::vector<DriveInput> scripted_inputs;
        if (!script_inputs_path.empty()) {
            scripted_inputs = load_drive_inputs_jsonl(script_inputs_path);
        }

        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        }

        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
        if (start_fullscreen) flags |= SDL_WINDOW_FULLSCREEN;

        SDL_Window* window = SDL_CreateWindow("FORZERO 2", init_w, init_h, flags);
        if (!window) {
            SDL_Quit();
            throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
        }

        GpuRenderer renderer;
        {
            const auto file=fs::path("assets/maps")/world->campus()/"signs.fzsg";
            const auto signs=fs::is_regular_file(file) ? load_sign_pack(file.string()) : SignPack{};
            const auto props=load_prop_pack((file.parent_path()/"props.fzpr").string());
            renderer.init(window, shader_dir, meshes, prefer_low_power, present_mode, shadow_cache,&signs,&props);
        }
        // After upload only the original bike meshes are needed by skin previews.
        // Match the lifetime of the transient world data used on later map loads.
        std::erase_if(meshes.submeshes,[](const auto& mesh){return !mesh.name.starts_with("bike_");});
        std::vector<std::uint8_t>{}.swap(meshes.cover_pixels);
        std::vector<Vec3>{}.swap(meshes.lamp_sites);
        const bool traffic_pack=fs::is_regular_file("assets/traffic/vehicles.fzms");
        StreetMarkers markers;
        if (traffic_pack) {
            const auto models=load_mesh_pack("assets/traffic/vehicles.fzms",nullptr,false);
            renderer.load_traffic_pack(models);
            if (fs::exists("assets/traffic/markers.json"))
                markers.load("assets/traffic/markers.json",models.submeshes.size());
        }
        MeshPack trail_pack;
        if (fs::exists("assets/vehicles/trail.fzmesh")) {
            try {
                trail_pack = load_mesh_pack("assets/vehicles/trail.fzmesh", nullptr, false);
                renderer.load_vehicle_pack(VehicleId::Trail, trail_pack);
                garage_models.project(VehicleId::Trail, trail_pack);
            } catch (const std::exception& e) {
                std::cerr << "[WARN] Failed to load trail.fzmesh: " << e.what() << "\n";
            }
        }

        if (verify_three_maps) {
            const int rc = run_three_maps_verify(
                catalog, params, renderer, window, world, (weather_name == "rain"),
                capture_dir, ride_frames, init_w, init_h);
            renderer.shutdown();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return rc;
        }

        if (verify_eight_maps) {
            const int rc = run_eight_maps_verify(
                catalog, params, renderer, window, world, (weather_name == "rain"),
                capture_dir, init_w, init_h, ride_frames, map_loops);
            renderer.shutdown();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return rc;
        }

        if (verify_p4) {
            const int rc = run_p4_verify(
                params, *world, renderer, window, (weather_name == "rain"),
                capture_dir, save_dir, init_w, init_h);
            renderer.shutdown();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return rc;
        }

        if (verify_p5_practice) {
            const int rc = run_p5_practice_verify(
                params, *world, renderer, window, (weather_name == "rain"),
                capture_dir, save_dir, init_w, init_h);
            renderer.shutdown();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return rc;
        }

        if (verify_p5_trail) {
            const int rc = run_p5_trail_verify(
                params, *world, renderer, window, (weather_name == "rain"),
                capture_dir, save_dir, init_w, init_h);
            renderer.shutdown();
            SDL_DestroyWindow(window);
            SDL_Quit();
            return rc;
        }

        if (verify_visual_parity) {
            const int rc = run_visual_parity_verify(
                baseline_dir, params, *world, renderer, window, init_w, init_h);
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
        audio.init(enable_audio && scripted_inputs.empty());

        InputActions actions;
        if (verify_ride_ui) RideUiCheck::verify_contacts(actions, params);
        actions.configure_touch(profile.touch_joystick, profile.touch_swapped);
        RideCamera camera;
        VehicleId active_vehicle = (had_profile && !cli_vehicle_set) ? profile.vehicle : parse_vehicle_id(vehicle_name);
        double rider_brake_pitch = 0.;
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
        auto active_cost=[&](BudgetClass budget) {
            return build_cost(active_vehicle,active_parts_ref(),budget,driving_tuning);
        };
        auto compatible_budget = [&] {
            if (!active_cost(budget_class).valid)
                budget_class = active_cost(BudgetClass::Open).valid
                    ? BudgetClass::Open : BudgetClass::Party;
        };
        compatible_budget();
        BudgetClass applied_budget = budget_class;
        GarageState garage_state;
        auto award_scan=std::async(std::launch::async,[save_dir]{ PaintAwards awards; awards.refresh(save_dir); return awards; });
        garage_state.models = &garage_models;
        garage_state.params = &params;
        garage_state.library = &profile.loadouts;
        RacePrep prep;
        prep.set_map(*world);
        if (had_profile && profile.last_map==world->campus()) {
            prep.selected_id=profile.last_route;
            prep.reverse=profile.reverse;
            prep.laps=profile.laps;
        }
        std::string paint_id = had_profile ? profile.paint_id : "classic";
        bool ghost_enabled = had_profile ? profile.ghost_enabled : true;
        bool garage_open = false;
        int garage_tab = 0;
        int garage_slot = 0;
        int tuning_row = 0;
        int tuning_preset_idx = 0;
        int audio_row = 0;
        int audio_preview_slot = 0;
        bool routes_open = false;
        int route_cursor = 0;
        std::vector<RouteLibraryEntry> route_entries;
        bool maps_open = false;
        int map_cursor = 0;
        RideNavigation nav;
        int touch_count=0;
        SDL_free(SDL_GetTouchDevices(&touch_count));
        nav.touch_ui=touch_count>0;
        bool hud_visible = true;
        std::string toast_text;
        double toast_timer = 0.0;

        if (had_profile) {
            audio.set_muted(profile.audio_muted);
            audio.set_volume(profile.audio_volume);
            audio.set_use_custom_wavs(profile.audio_use_custom);
        }

        auto show_toast = [&](const std::string& msg, double sec = 2.0) {
            toast_text = msg;
            toast_timer = sec;
        };

        Rider rider;
        spawn_rider_on_map(rider, camera, params, *world, preset_name, active_parts_ref(), driving_tuning, active_vehicle);
        if (had_profile && !cli_preset_set) {
            if (auto it = profile.map_poses.find(world->campus()); it != profile.map_poses.end()) {
                const SavedPose& sp = it->second;
                if (world->safe_to_ride(sp.position.x, sp.position.z, false, true)) {
                    const double sy = world->ride_elevation(sp.position.x, sp.position.z) + params.course.spawn.y;
                    relocate_rider(rider, {sp.position.x, sy, sp.position.z}, sp.heading, params);
                    rider.speed = 0.0;
                    camera.reset();
                }
            }
        }
        RideMode ride_mode = had_profile ? profile.ride_mode : RideMode::Standard;
        bool is_rain = (had_profile && !cli_weather_set) ? profile.is_rain : (weather_name == "rain");
        bool is_fullscreen = start_fullscreen;
        const WeatherKind dry_weather = weather_name == "rain" ? WeatherKind::Day : parse_weather_kind(weather_name);
        TireEffectsState tire_effects;
        bool paused = false;
        bool running = true;

        TimeTrialSession time_trial;
        time_trial.set_save_root(save_dir);
        time_trial.set_vehicle(active_vehicle);
        if (!verify_route.empty()) {
            auto route = load_route_json(verify_route);
            if (!route || route->campus != world->campus() || route->map_revision != world->map_revision())
                throw std::runtime_error("Route doesn't match the active map and revision");
            route->id = "workshop-test";
            if (!save_route_json(*route, time_trial.route_path_for(*route)))
                throw std::runtime_error("Cannot stage verification route");
            ui_check.expected_route = route->id;
        }
        TrafficSystem traffic;
        auto load_traffic=[&](const MapWorldQuery& map) {
            TrafficSystem result;
            if (traffic_pack && fs::is_regular_file("assets/traffic/"+map.campus()+".json"))
                result.load("assets/traffic",map.campus());
            return result;
        };
        traffic=load_traffic(*world);
        RideEvents events;
        Journey journey;
        auto& pb=journey.playback;
        PeerRide online;
        online.send=[&](int seat,double x,double z){ journey.friends.send_contact(seat,x,z); };
        if (interactive_profile) {
            journey.skins.load(save_dir);
            pb.bind(save_dir,*world);
        }
        if (interactive_profile && !journey.load(save_dir)) show_toast("剧情存档无法读取，原文件已保留");
        events.bus.reset(*world);
        events.progress_file=(fs::path(save_dir)/"activities.json").string();
        if (interactive_profile && fs::exists(events.progress_file) && !events.progress.load(events.progress_file))
            show_toast("未能读取本机活动纪录");
        if (try_bedford || event_check.team || event_check.pursuit || verify_budget || (verify_friends && friends_check.host) || verify_playback) {
            if (world->campus()!="bloomsbury") throw std::runtime_error("Use --map=bloomsbury for --verify-team");
            prep.load_editor(*world,rider.position);
            auto route=prep.editor->network.build({WorkshopCheck::from,WorkshopCheck::to})
                .make_trial(*world,"team-bedford",WorkshopCheck::name);
            prep.select(route);
            const auto path=time_trial.route_path_for(route);
            if (!fs::exists(path) && !save_route_json(route,path)) throw std::runtime_error("Cannot stage Bedford route");
        }
        if (verify_story) {
            if (world->campus()!="whut") throw std::runtime_error("Use --map=whut for --verify-story");
            fs::create_directories(fs::path(save_dir)/"stories");
            fs::copy_file("tools/story/example.json",fs::path(save_dir)/"stories"/"example.json");
            for (auto& p:roadside_landmarks("whut",world->map_revision())) if (p.id=="canteen") {
                relocate_rider(rider,{p.x,world->ride_elevation(p.x,p.z)+params.course.spawn.y,p.z},0,params);
                camera.reset();
                break;
            }
        }
        if (verify_phone || try_arcade) {
            phone_check.arcade=verify_arcade;
            bool placed=false;
            if (world->campus()!="whut") throw std::runtime_error("Use --map=whut for the phone and arcade demo");
            for (auto& v:map_venues(world->campus())) {
                Vec3 p{v.x,world->ride_elevation(v.x,v.z)+params.course.spawn.y,v.z};
                if (v.arcade==(verify_arcade || try_arcade) && !v.items.empty() && events.bus.nearby(p)<0 && nearby_venue("whut",p,0)==&v) {
                    relocate_rider(rider,p,0,params);
                    camera.reset();
                    placed=true;
                    break;
                }
            }
            if (!placed) throw std::runtime_error("Unable to stage the venue entrance");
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
            relocate_rider(rider,{x,world->ride_elevation(x,z)+params.course.spawn.y,z},heading,params);
            camera.reset();
        }
        PracticeSession practice;
        practice.set_traffic(&traffic);
        constexpr const char* traffic_modes[]{"off","sparse","standard","rush","auto"};
        auto seed_traffic=[&](bool racing,double free_clock) {
            const auto& r=time_trial.active_route();
            const auto* c=prep.official(r);
            const auto suffix=std::string(r.reversed?"reverse:":"forward:")+std::to_string(r.laps)+
                              (is_rain?":rain:none":":day:none");
            // Keep the preview, retries, ghosts and leaderboard on the same resolved density.
            const bool fixed=racing && journey.budget.active();
            traffic.reset(traffic_modes[racing ? time_trial.traffic_density() : profile.traffic],
                          journey.online_race ? journey.friends.traffic_spawn() : rider.position,racing,rider.heading,
                          fixed?journey.budget.course_id():(c?c->base_id:r.id),journey.online_race ? 5. : 3.,
                          verify_street ? std::optional<std::uint32_t>(1234) : std::nullopt,
                          fixed ? 0 : verify_street ? 3 : -1,fixed ? journey.budget.traffic_suffix() : suffix,free_clock);
            if (!racing) time_trial.set_traffic_density(traffic.density());
            rider.traffic={};
            practice.clear_history();
        };
        seed_traffic(false,0);
        MapAsyncLoader map_loader;

        auto refresh_route_list = [&]() {
            route_entries = time_trial.list_routes_for_map(*world, params, budget_class, is_rain ? "rain" : "day");
            prep.append_courses(route_entries,*world,time_trial,budget_class,is_rain ? "rain" : "day");
            for (size_t i = 0; i < route_entries.size(); ++i)
                if (route_entries[i].route.id == prep.selected_id) route_cursor = int(i);
            if (route_entries.empty()) route_cursor = 0;
            else route_cursor = std::clamp(route_cursor, 0, static_cast<int>(route_entries.size()) - 1);
            garage_state.best_tuning = route_entries.empty()?std::nullopt:route_entries[route_cursor].best_tuning;
            garage_state.best = route_entries.empty() ? std::nullopt : route_entries[route_cursor].best_parts;
        };

        auto persist_profile = [&]() {
            if (!interactive_profile || journey.prior) return;
            profile.last_map = world->campus();
            profile.last_route = prep.selected_id;
            profile.reverse = prep.reverse;
            profile.laps = prep.laps;
            profile.is_rain = journey.original_weather.value_or(is_rain);
            profile.ride_mode = ride_mode;
            profile.vehicle = active_vehicle;
            profile.parts = bike_parts;
            profile.trail_parts = trail_parts;
            profile.budget_class = applied_budget;
            profile.paint_id = paint_id;
            (active_vehicle==VehicleId::Bike?profile.tuning:profile.trail_tuning)=driving_tuning;
            profile.ghost_enabled = ghost_enabled;
            profile.touch_joystick = actions.joystick();
            profile.touch_swapped = actions.swapped();
            profile.audio_muted = audio.is_muted();
            profile.audio_volume = audio.volume();
            profile.audio_use_custom = audio.use_custom_wavs();
            if (!journey.phone.active() && !events.bus.active() && time_trial.phase() == TrialPhase::FreeRide &&
                world->safe_to_ride(rider.position.x, rider.position.z, false, true)) {
                profile.map_poses[world->campus()] = {rider.position, rider.heading};
            }
            if (!save_player_profile(profile, profile_path)) show_toast("无法保存本机配置");
        };

        const auto tun_presets = tuning_presets();
        auto apply_parts_if_valid = [&](const BikeParts& next_parts) {
            const auto bud = build_cost(active_vehicle,next_parts,budget_class,driving_tuning);
            if (bud.valid) {
                active_parts_ref() = next_parts;
                applied_budget = budget_class;
                rider.bike = build_tuned_vehicle(active_vehicle, active_parts_ref(), driving_tuning, params.cornering.landing_stability_cap);
            } else {
                show_toast(bud.illegal ? "当前组别不能用这款零件" : "已超出预算 " + std::to_string(bud.over) + " 元");
                return false;
            }
            persist_profile();
            return true;
        };
        auto apply_tuning = [&](const DrivingTuning& next_tun) {
            if (active_vehicle==VehicleId::Bike) {
                GarageState::remember(garage_state.undo,{"",bike_parts,paint_id,profile.look,driving_tuning});
                garage_state.redo.clear();
            }
            const auto mounted=driving_tuning.assembly;
            driving_tuning = next_tun;
            driving_tuning.assembly=mounted;
            driving_tuning.rear_tyre=(active_vehicle==VehicleId::Bike?profile.tuning.rear_tyre:std::string{});
            rider.bike = build_tuned_vehicle(active_vehicle, active_parts_ref(), driving_tuning, params.cornering.landing_stability_cap);
            persist_profile();
        };
        auto switch_vehicle = [&](VehicleId next_v) {
            if (next_v == active_vehicle) return;
            if (next_v == VehicleId::Trail && !renderer.has_vehicle_pack(VehicleId::Trail)) {
                show_toast("摩托车模型缺失或版本过旧，请更新车辆资源");
                return;
            }
            garage_state.rival.reset();
            active_vehicle = next_v;
            driving_tuning=active_vehicle==VehicleId::Bike?profile.tuning:profile.trail_tuning;
            garage_state.selected=0;
            garage_state.clear_history();
            compatible_budget();
            applied_budget = budget_class;
            garage_state.reset();
            time_trial.enter_free_ride();
            time_trial.set_vehicle(active_vehicle);
            practice.exit_practice();
            practice.clear_history();
            const Vec3 pos = rider.position;
            const double hdg = rider.heading;
            rider = make_vehicle_rider(active_vehicle, params.stock_bike, params, *world);
            rider.bike = build_tuned_vehicle(active_vehicle, active_parts_ref(), driving_tuning, params.cornering.landing_stability_cap);
            relocate_rider(rider, pos, hdg, params);
            rider.speed = 0.0;
            garage_slot = 0;
            camera.reset();
            if (routes_open || garage_open) refresh_route_list();
            persist_profile();
            show_toast(std::string("切换车辆  ") + vehicle_display_name(active_vehicle));
        };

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
            show_toast("LOADING " + dst_id);
            map_loader.start(*desc, params.flyover_clearance);
        };

        int sim_ticks = 0;
        bool traffic_racing=false, reset_traffic=false;
        const auto race_traffic_time=[&] {
            return time_trial.phase()==TrialPhase::Countdown ? -time_trial.countdown_ticks()*params.clock.physics_step
                                                           : time_trial.elapsed_ms()*.001;
        };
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
            const Uint64 frame_ns = SDL_GetTicksNS();
            const double frame_dt = std::min(0.05, std::chrono::duration<double>(now - prev_time).count());
            prev_time = now;
            const double elapsed_ms = std::chrono::duration<double, std::milli>(now - app_start).count();
            if (toast_timer > 0.0) {
                toast_timer -= frame_dt;
                if (toast_timer <= 0.0) toast_text.clear();
            }

            const AsyncLoadState lstate = map_loader.state();
            if (lstate == AsyncLoadState::Ready) {
                auto bundle = map_loader.take_ready();
                if (bundle) {
                    try {
                        if (!journey.friends.accept_map(*bundle->world)) throw std::runtime_error("Room map revision mismatch");
                        if (!journey.phone.active() && time_trial.phase() == TrialPhase::FreeRide &&
                            world->safe_to_ride(rider.position.x, rider.position.z, false, true)) {
                            profile.map_poses[world->campus()] = {rider.position, rider.heading};
                        }
                        RacePrep next_prep;
                        next_prep.set_map(*bundle->world);
                        auto next_traffic=load_traffic(*bundle->world);
                        BusRide next_bus;
                        next_bus.reset(*bundle->world);
                        const double upload_ms = renderer.replace_map_meshes(bundle->mesh, false, &bundle->props, &bundle->signs);
                        if (journey.phone.active()) {
                            journey.phone.suspend();
                            if (journey.original_weather) is_rain=*journey.original_weather;
                            journey.original_weather.reset();
                            journey.save();
                        }
                        journey.show(Journey::Closed);
                        journey.returning=false;
                        world = std::move(bundle->world);
                        if (interactive_profile) pb.bind(save_dir,*world);
                        prep=std::move(next_prep);
                        traffic=std::move(next_traffic);
                        events.leave();
                        events.bus=std::move(next_bus);
                        events.site=0;
                        events.city={};
                        events.navigation.stop();
                        traffic_racing=false;
                        reset_traffic=false;
                        route_cursor = 0;
                        route_entries.clear();
                        tire_effects.reset();
                        ext_inst.visible = false;
                        time_trial.enter_free_ride();
                        practice.exit_practice();
                        practice.clear_history();
                        spawn_rider_on_map(rider, camera, params, *world, "", active_parts_ref(), driving_tuning, active_vehicle);
                        if (interactive_profile) {
                            if (auto it = profile.map_poses.find(world->campus()); it != profile.map_poses.end()) {
                                const SavedPose& sp = it->second;
                                if (world->safe_to_ride(sp.position.x, sp.position.z, false, true)) {
                                    const double sy = world->ride_elevation(sp.position.x, sp.position.z) + params.course.spawn.y;
                                    relocate_rider(rider, {sp.position.x, sy, sp.position.z}, sp.heading, params);
                                    rider.speed = 0.0;
                                    camera.reset();
                                }
                            }
                            persist_profile();
                        }
                        seed_traffic(false,sim_ticks*params.clock.physics_step);
                        if (routes_open || garage_open) refresh_route_list();
                        const ProcessMemoryStats mem = query_process_memory();
                        std::cout << "[MAP] Switched to " << world->campus()
                                  << " | read=" << std::fixed << std::setprecision(1) << bundle->read_ms << "ms"
                                  << " decode=" << bundle->decode_ms << "ms"
                                  << " upload=" << upload_ms << "ms"
                                  << " ws=" << mem.working_set_mb << "MiB"
                                  << " gpuStatic=" << (static_cast<double>(renderer.gpu_static_mesh_bytes()) / 1048576.0) << "MiB\n";
                        show_toast("已到达" + short_map_label(world->campus()));
                    } catch (const std::exception& e) {
                        std::cerr << "[MAP] GPU swap failed, keeping " << world->campus() << ": " << e.what() << "\n";
                        show_toast("切换地图失败");
                    }
                }
            } else if (lstate == AsyncLoadState::Failed) {
                const std::string err = map_loader.error();
                const std::string tid = map_loader.target_id();
                map_loader.cancel();
                std::cerr << "[MAP] Load failed for " << tid << ", keeping " << world->campus() << ": " << err << "\n";
                show_toast("地图加载失败");
            }

            int win_w = init_w, win_h = init_h;
            SDL_GetWindowSize(window, &win_w, &win_h);

            // Shared UI helpers used by both keyboard and SDL_Gamepad
            auto close_garage = [&]() {
                if (!garage_open) return;
                if (applied_budget != budget_class) {
                    budget_class = applied_budget;
                    show_toast("当前配装不符合新预算，已保留原组别");
                } else toast_text.clear();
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
                if(award_scan.valid()) garage_state.awards=award_scan.get();
                garage_state.awards.refresh(save_dir);
                garage_state.rival=journey.friends.rival_parts();
                routes_open = maps_open = false;
                refresh_route_list();
                actions.release_all();
            };
            auto garage_command = [&](int code) {
                const auto result = garage_state.command(code, active_vehicle, garage_slot, active_parts_ref(),
                                                         budget_class, paint_id, profile);
                if (!result.toast.empty()) show_toast(result.toast);
                if (result.install) {
                    const auto previous=driving_tuning;
                    if (result.tuning) driving_tuning=*result.tuning;
                    if (!apply_parts_if_valid(*result.install)) driving_tuning=previous;
                }
                else if (result.save) persist_profile();
                nav.invalidate();
            };
            auto ui_toggle_routes = [&]() {
                toast_text.clear();
                if (garage_open) {
                    prep.from_routes = false;
                    close_garage();
                }
                routes_open = !routes_open;
                if (routes_open) { garage_open = false; maps_open = false; actions.release_all(); refresh_route_list(); }
            };
            auto ui_toggle_maps = [&]() {
                close_garage();
                maps_open = !maps_open;
                if (maps_open) {
                    garage_open = false;
                    routes_open = false;
                    actions.release_all();
                    for (std::size_t i = 0; i < catalog.size(); ++i) {
                        if (catalog[i].id == world->campus()) {
                            map_cursor = static_cast<int>(i);
                            break;
                        }
                    }
                }
            };
            auto start_pack = [&](const CustomRoute& route) {
                const auto pb=load_record_json(time_trial.record_path_for(route,budget_class,is_rain?"rain":"day",active_vehicle));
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
                prep.select(sel);
                persist_profile();
                time_trial.set_vehicle(active_vehicle);
                if (team && !start_pack(sel)) return;
                if (!team) events.pack.clear();
                time_trial.set_tuning(driving_tuning);
                time_trial.start_route(sel, budget_class, is_rain ? "rain" : "day", active_parts_ref(), 360,team);
                reset_traffic=true;
                place_rider_at_route_start(rider, camera, params, *world, sel, active_parts_ref(), driving_tuning, active_vehicle);
                routes_open = false;
                show_toast("准备发车");
            };
            auto ui_delete_selected_route = [&]() {
                if (route_entries.empty()) return;
                const auto& sel = route_entries[static_cast<std::size_t>(route_cursor)];
                if (sel.builtin) show_toast("内置路线无法删除");
                else if (time_trial.delete_custom_route(world->campus(), sel.route.id)) {
                    show_toast("已删除  " + sel.route.name);
                    prep.selected_id.clear();
                    refresh_route_list();
                } else show_toast("无法删除这条路线");
            };
            auto ui_garage_nav = [&](int dy) {
                if (garage_tab == 0) {
                    if (garage_state.in_library) { garage_command(dy < 0 ? GarageState::prev : GarageState::next); return; }
                    if(active_vehicle!=VehicleId::Bike || garage_state.pending>=0) garage_state.reset();
                    const int nrows = (active_vehicle == VehicleId::Trail) ? 6 : 7;
                    garage_slot = (garage_slot + dy + nrows) % nrows;
                    if (active_vehicle==VehicleId::Bike && garage_slot>=1 && garage_slot<=5)
                        garage_command(GarageState::part+garage_slot-1);
                }
                else if (garage_tab == 1) tuning_row = (tuning_row + dy + 5) % 5;
                else audio_row = (audio_row + dy + 5) % 5;
            };
            auto ui_garage_adjust = [&](int dir) {
                if (garage_tab == 0) {
                    if (garage_state.in_library || (garage_slot >= 1 && garage_slot <= 5)) {
                        garage_command(dir < 0 ? GarageState::prev : GarageState::next);
                    } else if (garage_slot == 0) {
                        switch_vehicle(active_vehicle == VehicleId::Bike ? VehicleId::Trail : VehicleId::Bike);
                    } else if (garage_slot == 6 && active_vehicle == VehicleId::Bike) {
                        garage_state.reset();
                        do { paint_id = cycle_bike_paint(paint_id, dir); } while (!garage_state.awards.allowed(paint_id));
                        show_toast("涂装  " + find_bike_paint(paint_id).name);
                        persist_profile();
                    }
                } else if (garage_tab == 1) {
                    if (tuning_row == 0) {
                        const int np = static_cast<int>(tun_presets.size());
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
                        show_toast(audio.use_custom_wavs() ? "优先使用自定义音效" : "使用原版音效");
                        persist_profile();
                    } else if (audio_row == 3) {
                        audio_preview_slot = (audio_preview_slot + dir + SoundCount) % SoundCount;
                    }
                }
            };
            auto ui_garage_action = [&]() {
                if (garage_tab == 0 && (garage_state.in_library || garage_state.preview_slot >= 0 || garage_state.assembly ||
                                        garage_state.pending >= 0 || garage_state.draft)) garage_command(GarageState::confirm);
                if (garage_tab != 2) return;
                if (audio_row == 3) {
                    audio.preview_sound(audio_preview_slot);
                    show_toast(std::string("正在试听") + AudioEngine::preview_slot_label(audio_preview_slot) + "音效");
                } else if (audio_row == 4) {
                    const int n = audio.reload_custom_wavs();
                    show_toast("已载入音效  " + std::to_string(n));
                }
            };
            auto ui_garage_reset_defaults = [&]() {
                if (garage_tab == 1) {
                    tuning_preset_idx = 0;
                    apply_tuning(DrivingTuning{});
                    show_toast("调校已重置");
                } else if (garage_tab == 2) {
                    audio.set_volume(1.f);
                    audio.set_muted(false);
                    audio.set_use_custom_wavs(false);
                    show_toast("声音已重置");
                    persist_profile();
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
                    if (time_trial.finish_workshop_and_race(*world, budget_class, is_rain ? "rain" : "day", active_parts_ref(), 360)) {
                        prep.select(time_trial.active_route());
                        place_rider_at_route_start(rider, camera, params, *world, time_trial.active_route(), active_parts_ref(), driving_tuning, active_vehicle);
                        show_toast("自定路线挑战");
                    } else {
                        show_toast("无法写入路线，检查门已保留");
                    }
                } else {
                    const CustomRoute starter = make_starter_route(*world, params);
                    prep.select(starter);
                    time_trial.set_tuning(driving_tuning);
                    time_trial.start_route(starter, budget_class, is_rain ? "rain" : "day", active_parts_ref(), 360);
                    place_rider_at_route_start(rider, camera, params, *world, starter, active_parts_ref(), driving_tuning, active_vehicle);
                    show_toast("准备发车");
                }
            };
            auto ui_retry_or_respawn = [&]() {
                if (practice.phase() != PracticePhase::Off && practice.is_section_drill()) {
                    const WeatherParams& wp = params.weather_for(is_rain ? "rain" : "day");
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
                        reset_traffic=true;
                        if (time_trial.team() && !start_pack(time_trial.active_route())) return;
                        time_trial.set_tuning(driving_tuning);
                        time_trial.retry(budget_class, is_rain ? "rain" : "day", active_parts_ref(), 360);
                        place_rider_at_route_start(rider, camera, params, *world, time_trial.active_route(), active_parts_ref(), driving_tuning, active_vehicle);
                        show_toast("重新开始");
                    }
                } else {
                    practice.clear_history();
                    spawn_rider_on_map(rider, camera, params, *world, "", active_parts_ref(), driving_tuning, active_vehicle);
                    reset_traffic=true;
                    audio.play(SoundSlot::Rejoin);
                }
            };
            auto ui_quick_rewind = [&]() {
                const WeatherParams& wp = params.weather_for(is_rain ? "rain" : "day");
                time_trial.enter_free_ride();
                if (practice.start_quick_rewind(3.0, 0.8, rider, *world, wp, ride_mode, params)) {
                    actions.release_all();
                    camera.reset();
                    show_toast("倒回 3 秒");
                } else {
                    show_toast("骑行至少 1 秒后可倒回");
                }
            };
            auto ui_anchor_practice = [&]() {
                const WeatherParams& wp = params.weather_for(is_rain ? "rain" : "day");
                time_trial.enter_free_ride();
                if (practice.anchor_section_from_history(4.0, 0.8, rider, *world, wp, ride_mode, params)) {
                    actions.release_all();
                    camera.reset();
                    show_toast("已选定练习区间");
                } else {
                    show_toast("骑行至少 2 秒后可练习");
                }
            };
            auto ui_shift_practice = [&](double delta_sec) {
                if (practice.phase() == PracticePhase::Off || !practice.is_section_drill()) return;
                const WeatherParams& wp = params.weather_for(is_rain ? "rain" : "day");
                if (practice.shift_entry_seconds(delta_sec, rider, *world, wp, ride_mode, params)) {
                    camera.reset();
                    show_toast(delta_sec < 0.0 ? "接管点提前 1 秒" : "接管点延后 1 秒");
                }
            };

            using A = UiAction;
            auto drawer = [&] { return pb.active() || journey.open() || garage_open || routes_open || maps_open || events.overlay(); };
            auto modal = [&] { return nav.root || drawer(); };
            auto can_shift = [&] {
                return active_vehicle==VehicleId::Bike && driving_tuning.assembly && !modal() &&
                    !pb.active() && !journey.online_race && !journey.prior &&
                    practice.phase()!=PracticePhase::LeadInReplay;
            };
            auto free_ride = [&] {
                return !events.busy() && time_trial.phase() == TrialPhase::FreeRide && practice.phase() == PracticePhase::Off;
            };
            auto dismiss = [&] {
                close_garage();
                events.panel=events.map_open=false;
                prep.editing = prep.renaming = prep.deleting = false;
                maps_open = garage_open = routes_open = false;
                nav.close();
                actions.release_all();
            };
            auto nav_state = [&] {
                HudState state;
                nav.decorate(state);
                state.vehicle=active_vehicle;
                state.online_race=journey.online_race;
                state.trial_phase = time_trial.phase();
                state.practice_phase = practice.phase();
                state.team = time_trial.team();
                state.practice_is_section = practice.is_section_drill();
                if (events.session.active()) state.event=&events.session;
                if (events.bus.active()) state.bus=&events.bus;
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
                        if (route_entries.empty()) return false;
                        const auto& selected=route_entries.at(route_cursor).route;
                        const auto* course=prep.official(selected);
                        const auto bud=active_cost(budget_class);
                        if (!bud.valid) { show_toast("请先调整配装以符合预算"); return false; }
                        const auto pb=load_record_json(time_trial.record_path_for(selected,budget_class,is_rain?"rain":"day",active_vehicle));
                        const auto env=std::string(is_rain?"rain:":"day:")+std::to_string(time_trial.traffic_density());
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
                    events.session=std::move(next);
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
            auto read_clipboard=[] {
                char* text=SDL_GetClipboardText();
                std::string result=text ? text : "";
                SDL_free(text);
                return result;
            };
            const bool was_online=journey.online_race;
            #include "app/journey_actions.inl"
            auto& room=journey.friends;
            const bool chasing=journey.online_race && room.chasing();
            if (was_online!=journey.online_race) {
                online.until={};
                online.draft={};
                online.leader_seat=-1;
                rider.rival_drift={};
                rider.drafting=false;
                rider.draft_charge=rider.draft_burst=0;
            }
            auto activate = [&](A action, int index = 0) {
                auto close_for_action = [&] {
                    dismiss();
                    paused = false;
                };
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
                    if (action!=A::Friends && action!=A::JourneyPick && action!=A::JourneyTurn &&
                        action!=A::JourneyClose && action!=A::Back && action!=A::Menu && action!=A::Resume &&
                        action!=A::Fullscreen && action!=A::Camera && action!=A::Mute && action!=A::Bell)
                        return;
                }
                if (journey.friends.active() && (action==A::Start || action==A::Maps || action==A::Playback ||
                    action==A::Place || action==A::Activities || action==A::Challenges || action==A::Phone ||
                    action==A::BusCommand || action==A::Story || action==A::Section || action==A::Rewind || action==A::Venue)) {
                    show_toast("请先退出好友房间"); return;
                }
                if (story.running() && action==A::Leave && !events.bus.active()) {
                    dismiss();
                    story_result("cancelled");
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
                case A::Playback:
                    if (map_loader.state()==AsyncLoadState::Loading) break;
                    if (free_ride() || events.ended() || time_trial.phase()==TrialPhase::Finished) {
                        close_for_action();
                        journey_screen(Journey::PlaybackMenu);
                    }
                    break;
                case A::Friends:
                    if (map_loader.state()==AsyncLoadState::Loading || story.running() || (!free_ride() && !journey.online_race)) break;
                    if (journey.phone.active()) suspend_day();
                    close_for_action();
                    if (!journey.online_race) refresh_route_list();
                    journey_screen(Journey::Room);
                    break;
                case A::Skins:
                    if (garage_open || free_ride()) {
                        if (!garage_open) close_for_action();
                        journey_screen(Journey::Skins);
                    }
                    break;
                case A::Phone:
                case A::Story:
                case A::Challenges:
                case A::Venue:
                    if (!free_ride()) break;
                    if (routes_open && !route_entries.empty()) prep.select(route_entries[route_cursor].route);
                    close_for_action();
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
                case A::JourneyTurn: journey.view.turn(index); nav.invalidate(); break;
                case A::JourneyClose:
                    if (journey.screen==Journey::Shop) handle_venue(VenueAction::Close);
                    else if (journey.screen==Journey::Handset && journey.phone.dialogue()) phone_action(journey.phone.back());
                    else journey_screen(Journey::Closed);
                    break;
                case A::Back:
                case A::Menu:
                    if (journey.open()) {
                        if (journey.screen==Journey::Handset) phone_action(journey.phone.back());
                        else if (journey.screen==Journey::Shop) handle_venue(VenueAction::Close);
                        else if (journey.screen==Journey::Workshop) {
                            if (journey.story.back()) journey_screen(Journey::Workshop);
                            else journey_screen(Journey::Handset);
                        }
                        else journey_screen(journey.screen==Journey::Places?Journey::Handset:Journey::Closed);
                    } else if (events.map_open) {
                        events.map_open=false;
                        if (journey.returning) journey_screen(journey.story_map ? Journey::Workshop : Journey::Handset);
                        journey.returning=false;
                    }
                    else if (events.panel) events.panel=false;
                    else if (events.bus.choosing()) events.bus.command(BusRide::Cancel,rider.position);
                    else if (prep.renaming || prep.deleting)
                        prep.renaming = prep.deleting = false;
                    else if (prep.editing) {
                        prep.editing = false;
                        prep.editor->cancel_pointer();
                    } else if (garage_open && garage_state.styling) garage_state.reset();
                    else if (garage_open && (garage_state.naming || garage_state.in_library))
                        garage_command(GarageState::cancel);
                    else if (garage_open)
                        close_garage();
                    else if (drawer())
                        maps_open = garage_open = routes_open = false;
                    else if (nav.settings)
                        nav.settings = false;
                    else if (nav.root)
                        nav.close();
                    else {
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
                case A::Options:
                    nav.settings = true;
                    nav.settings_row = 0;
                    nav.invalidate();
                    break;
                case A::Quit:
                    running = false;
                    break;
                case A::Garage:
                    ui_toggle_garage();
                    if (index==1 && garage_open) {
                        if (auto tip=time_trial.advice();tip && active_vehicle==time_trial.last_record()->vehicle) {
                            garage_state.reset();
                            garage_slot=tip->slot+1;
                            garage_state.preview_slot=tip->slot;
                            garage_state.preview_key=tip->part;
                        }
                    }
                    nav.invalidate();
                    break;
                case A::CityMapOpen:
                    if (!events.bus.active()) {
                        events.city.open(*world,rider.position);
                        events.map_open=true;
                        actions.release_all();
                        nav.invalidate();
                    }
                    break;
                case A::CityMapCommand:
                    if (index==CityMap::Navigate) {
                        if (!free_ride() || (!events.city.can_route() && !events.city.destination)) break;
                        journey.returning=false;
                        events.city.command(index,world.get());
                        events.navigation.stop();
                        if (events.city.destination) {
                            if (prep.available) prep.load_editor(*world,rider.position);
                            events.navigation.guide_to(rider,*world,events.network(prep),*events.city.destination);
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
                        } else show_toast(events.bus.waiting()?"请等车辆进站":"请先骑到车站附近");
                    }
                    break;
                case A::Activities:
                    if (free_ride() || time_trial.phase()==TrialPhase::Finished) {
                        if (!routes_open) refresh_route_list();
                        events.panel=true;
                        events.tab=0;
                        events.cycle(route_entries,route_cursor,0,*world);
                        actions.release_all();
                        nav.invalidate();
                        toast_text.clear();
                    }
                    break;
                case A::EventTab:
                    events.tab=(index+3)%3;
                    events.cycle(route_entries,route_cursor,0,*world);
                    nav.invalidate();
                    break;
                case A::EventChoice:
                    events.cycle(route_entries,route_cursor,index,*world);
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
                    if (events.panel && start_event()) close_for_action();
                    break;
                case A::EventRecover:
                    if (events.session.rejoin(rider,*world)) {
                        close_for_action();
                        camera.reset();
                        audio.play(SoundSlot::Rejoin);
                        show_toast("已回到路上，追捕用时增加 2 秒");
                    }
                    break;
                case A::Routes:
                    ui_toggle_routes();
                    nav.invalidate();
                    break;
                case A::Maps:
                    if (!free_ride() && time_trial.phase() != TrialPhase::Finished) {
                        show_toast("请先从菜单退出当前活动");
                        break;
                    }
                    ui_toggle_maps();
                    nav.invalidate();
                    break;
                case A::Retry:
                    if (events.bus.active()) break;
                    if (story.task()=="courier") {
                        auto id=story.parameters().at("landmarkId").as_string();
                        events.session.stop();
                        if (!events.session.start_courier(*world,rider,journey.story_progress,events.network(prep),id))
                            story_result("failed");
                        else close_for_action();
                        break;
                    }
                    if (events.session.active()) {
                        if (start_event()) close_for_action();
                        break;
                    }
                    close_for_action();
                    if (journey.prior && !story.running() && !journey.budget.activate_retry()) { end_challenge(); break; }
                    ui_retry_or_respawn();
                    break;
                case A::Leave:
                    if (events.bus.active()) {
                        events.bus.command(BusRide::Cancel,rider.position);
                        passenger_pose();
                    }
                    end_challenge();
                    events.leave();
                    practice.exit_practice();
                    time_trial.enter_free_ride();
                    dismiss();
                    show_toast("已返回自由骑行");
                    break;
                case A::Detail:
                    nav.detail = (nav.detail + 1) % 3;
                    break;
                case A::Weather:
                    if (free_ride() && !journey.phone.active()) {
                        is_rain = !is_rain;
                        persist_profile();
                    }
                    break;
                case A::Bell:
                    if (!paused && !modal()) audio.play(SoundSlot::Bell);
                    break;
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
                        profile.traffic=(profile.traffic+1)%5;
                        practice.clear_history();
                        reset_traffic=true;
                        persist_profile();
                    }
                    break;
                case A::TrafficHints:
                    profile.traffic_hints=!profile.traffic_hints;
                    persist_profile();
                    break;
                case A::TouchStyle:
                    actions.configure_touch(!actions.joystick(), actions.swapped());
                    persist_profile();
                    break;
                case A::TouchSide:
                    actions.configure_touch(actions.joystick(), !actions.swapped());
                    persist_profile();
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
                    if (SDL_SetWindowFullscreen(window, !is_fullscreen))
                        is_fullscreen = !is_fullscreen;
                    break;
                case A::Camera:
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
                case A::Section:
                    if (!free_ride()) break;
                    close_for_action();
                    ui_anchor_practice();
                    break;
                case A::Place:
                    if (!free_ride() && time_trial.phase() != TrialPhase::Workshop)
                        break;
                    dismiss();
                    if (time_trial.drop_gate(rider.position, rider.heading, *world, 10.0))
                        show_toast("已放置第 " + std::to_string(time_trial.workshop_gates().size()) + " 道检查门");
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
                    garage_state.reset();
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
                    if (!garage_open || active_vehicle!=VehicleId::Bike) break;
                    if (garage_state.edit_style(index,profile,paint_id)) {
                        persist_profile();
                        show_toast("已保存自行车外观");
                    }
                    nav.invalidate();
                    break;
                case A::ShiftCog: {
                    if(!can_shift())break;
                    auto& kit=*driving_tuning.assembly;
                    const auto m=resolve_assembly(kit);
                    const auto pos=std::find(m.cogs.begin(),m.cogs.end(),m.cog)-m.cogs.begin();
                    int next=int(pos)+(index==1?1:-1);
                    if(!m.chain || next<0 || next>=int(m.cogs.size()))break;
                    kit.engaged=m.cogs[next];
                    profile.tuning=driving_tuning;
                    rider.bike=build_tuned_vehicle(active_vehicle,active_parts_ref(),driving_tuning,params.cornering.landing_stability_cap);
                    break;
                }
                case A::GarageCommand:
                    if (index==GarageState::test_section && !garage_state.can_test) {
                        show_toast("先在自由骑行中骑过一段路");
                        break;
                    }
                    if (index==GarageState::test_section && garage_open && garage_state.can_test) {
                        auto& g=garage_state;
                        if (g.in_library || g.pending>=0 || g.preview_slot>=0 || g.assembly || g.draft) {
                            if (g.pending==GarageState::save || g.pending==GarageState::restore || g.pending==GarageState::remove) break;
                            garage_command(GarageState::confirm);
                            if (g.in_library || g.pending>=0 || g.preview_slot>=0 || g.assembly || g.draft) break;
                        }
                        const auto& wp=params.weather_for(is_rain?"rain":"day");
                        bool ok=g.repeat?practice.restart_section(rider,*world,wp,ride_mode,params)
                                        :practice.anchor_section_from_history(6.,.8,rider,*world,wp,ride_mode,params);
                        if (ok) {
                            close_for_action();
                            camera.reset();
                            show_toast("在原来的入弯状态接管，按 Tab 继续改车");
                        } else show_toast("先骑一段路再来试车");
                        break;
                    }
                    garage_command(index);
                    break;
                case A::OpenEditor:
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
                            prep.save_draft(time_trial, *world, route_entries);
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
                            prep.select(entry.route);
                            time_trial.refresh_best(entry,budget_class,is_rain ? "rain" : "day");
                            garage_state.best=entry.best_parts;
                            garage_state.best_tuning=entry.best_tuning;
                            persist_profile();
                        } catch (const std::exception& e) {
                            std::cerr << "[Direction] " << e.what() << '\n';
                            show_toast("无法还原这条路线，已保留当前走线");
                        }
                        nav.invalidate();
                    }
                    break;
                case A::RoutePick:
                    if (routes_open && index>=0 && index<int(route_entries.size())) {
                        route_cursor=index;
                        prep.select(route_entries[index].route);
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
                    } else if (prep.renaming && !prep.rename(time_trial,route_entries[route_cursor].route))
                        show_toast("请填写名称并确认可以保存");
                    nav.invalidate();
                    break;
                case A::ResultPage:
                    prep.split_page=std::clamp(prep.split_page+index,0,std::max(0,(time_trial.active_route().timed_gate_count()-1)/5));
                    break;
                case A::Reset:
                    ui_garage_reset_defaults();
                    break;
                case A::Adjust:
                    set_row(std::abs(index) - 1);
                    ui_garage_adjust(index < 0 ? -1 : 1);
                    break;
                case A::Page:
                    if (routes_open && !route_entries.empty()) {
                        route_cursor = std::clamp(route_cursor + index, 0, int(route_entries.size()) - 1);
                        prep.select(route_entries[route_cursor].route);
                        nav.invalidate();
                    }
                    break;
                case A::Select:
                    if (maps_open && index >= 0 && index < int(catalog.size())) {
                        map_cursor = index;
                        request_map_switch(catalog[map_cursor].id);
                        dismiss();
                    } else if (routes_open && index >= 0 && index < int(route_entries.size())) {
                        route_cursor = index;
                        if (journey.friends.active()) {
                            prep.select(route_entries[index].route);
                            close_for_action();
                            journey_screen(Journey::Room);
                            break;
                        }
                        ui_start_selected_route();
                        if (!routes_open)
                            close_for_action();
                    } else if (garage_open) {
                        set_row(index);
                        if (garage_tab == 2)
                            ui_garage_action();
                    }
                    break;
                default:
                    break;
                }
            };
            if (try_lab) {
                ui_toggle_garage();
                if(try_assembly) garage_command(AssemblyEditor::open);
                try_lab=false;
            }
            if (verify_assembly) {
                assembly_check.advance(nav,garage_state,profile,profile_path,sim_ticks,win_w,win_h,capture_dir,rider,practice,elapsed_ms);
                ui_check.capture=assembly_check.capture;
                ui_check.passed=assembly_check.passed;
                if(ui_check.passed) break;
            } else if (verify_lab) {
                lab_check.advance(nav,garage_state,profile,profile_path,sim_ticks,win_w,win_h,capture_dir,rider,practice,elapsed_ms);
                ui_check.capture=lab_check.capture;
                ui_check.passed=lab_check.passed;
                if(ui_check.passed) break;
            } else if (verify_story) {
                story_check.advance(nav,journey,time_trial,win_w,win_h,capture_dir,elapsed_ms);
                ui_check.capture=story_check.capture;
                ui_check.passed=story_check.passed;
                if (ui_check.passed) break;
            } else if (verify_pin) {
                pin_check.advance(nav,events,win_w,win_h,capture_dir,elapsed_ms);
                ui_check.capture=pin_check.capture;
                ui_check.passed=pin_check.passed;
                if (ui_check.passed) break;
            } else if (verify_phone) {
                phone_check.advance(nav,journey,events,rider,win_w,win_h,capture_dir,elapsed_ms);
                ui_check.capture=phone_check.capture;
                ui_check.passed=phone_check.passed;
                if (ui_check.passed) break;
            } else if (verify_style) {
                if (!styles_ready || elapsed_ms>30000) throw std::runtime_error("Garage model unavailable or test timed out");
                style_check.advance(nav,garage_state,profile,profile_path,sim_ticks,win_w,win_h,capture_dir);
                ui_check.capture=style_check.capture;
                ui_check.passed=style_check.passed;
                if (ui_check.passed) break;
            } else if (verify_playback || verify_friends || verify_skin) {
                auto advance_check=[&](auto& test){
                    test.advance(nav,journey,time_trial,win_w,win_h,capture_dir,elapsed_ms);
                    ui_check.capture=test.capture;
                    ui_check.passed=test.passed;
                };
                if (verify_playback) advance_check(playback_check);
                else if (verify_friends) advance_check(friends_check);
                else advance_check(skin_check);
                if (ui_check.passed) break;
            } else if (verify_budget) {
                budget_check.advance(nav,journey,time_trial,win_w,win_h,capture_dir,elapsed_ms);
                ui_check.capture=budget_check.capture;
                ui_check.passed=budget_check.passed;
                if (ui_check.passed) break;
            } else if (verify_events) {
                event_check.advance(nav,events,time_trial,rider,sim_ticks,win_w,win_h,capture_dir,elapsed_ms);
                ui_check.capture=event_check.capture;
                ui_check.passed=event_check.passed;
                if (ui_check.passed) break;
            } else if (verify_courses) {
                course_check.advance(nav,prep,route_entries,route_cursor,routes_open,time_trial,win_w,win_h,capture_dir,elapsed_ms);
                ui_check.capture=course_check.capture;
                ui_check.passed=course_check.passed;
                if (ui_check.passed) break;
            } else if (verify_workshop) {
                workshop_check.advance(nav,prep,garage_state,route_entries,route_cursor,routes_open,garage_open,
                                       active_parts_ref(),budget_class,time_trial,rider,win_w,win_h,capture_dir,elapsed_ms);
                ui_check.capture=workshop_check.capture;
                ui_check.passed=workshop_check.passed;
                if (ui_check.passed) break;
            } else if (verify_ride_ui) {
                ui_check.advance(nav, actions, maps_open, garage_open, routes_open, paused, sim_ticks, time_trial,
                                 rider, active_camera_view, win_w, win_h, capture_dir, elapsed_ms);
                if (ui_check.passed) {
                    std::cout
                        << "[PASS] Ride UI: pause, focus, map, camera, garage, settings, race, explicit exit, "
                           "touch steering, pedals, mirrored controls and stick\n";
                    break;
                }
            }
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_EVENT_QUIT) {
                    running = false;
                    continue;
                }
                if (ev.type == SDL_EVENT_WINDOW_MINIMIZED || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    journey.seeking=false;
                    if (prep.editing) prep.editor->cancel_pointer();
                    if (events.map_open) city_map_event(events.city,ev,win_w,win_h);
                    if (!verify_ride_ui && scripted_inputs.empty() && exit_after_frames < 0 &&
                        exit_after_ticks < 0) {
                        if (!modal() && !journey.online_race)
                            paused = true;
                        actions.release_all();
                        nav.invalidate();
                    }
                    continue;
                }
                if (pb.active() && playback_pointer(journey,nav,ev,win_w,win_h)) continue;
                if (nav.pointer(ev, win_w, win_h, drawer(), activate))
                    continue;
                if (ev.type == SDL_EVENT_GAMEPAD_ADDED || ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
                    actions.handle_event(ev, elapsed_ms, win_w, win_h, params);
                    continue;
                }
                const bool pad = ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
                const bool key = ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat;
                const bool shift = key && (ev.key.mod & SDL_KMOD_SHIFT);
                SDL_Scancode sc = key ? ev.key.scancode : SDL_SCANCODE_UNKNOWN;
                if (pad) {
                    switch (ev.gbutton.button) {
                    case SDL_GAMEPAD_BUTTON_START:
                        if (!prep.editing && !events.map_open) sc = SDL_SCANCODE_ESCAPE;
                        break;
                    case SDL_GAMEPAD_BUTTON_BACK:
                        sc = modal() ? SDL_SCANCODE_ESCAPE : SDL_SCANCODE_L;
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
                        break;
                    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                        if (garage_open)
                            sc = SDL_SCANCODE_RIGHTBRACKET;
                        break;
                    case SDL_GAMEPAD_BUTTON_SOUTH:
                        if (modal() || time_trial.phase() == TrialPhase::Workshop || time_trial.phase() == TrialPhase::Finished)
                            sc = SDL_SCANCODE_RETURN;
                        break;
                    case SDL_GAMEPAD_BUTTON_WEST:
                        if (routes_open) sc = SDL_SCANCODE_N;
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
                        sc = SDL_SCANCODE_Z;
                        break;
                    case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
                        sc = SDL_SCANCODE_F3;
                        break;
                    default:
                        break;
                    }
                }
                if (pb.active() && sc!=SDL_SCANCODE_F11) {
                    if (auto command=playback_key(sc,pad?ev.gbutton.button:-1))
                        activate(A::PlaybackCommand,int(*command));
                    continue;
                }
                if (journey.screen==Journey::PlaybackMenu && ev.type==SDL_EVENT_DROP_FILE && ev.drop.data) {
                    pb.import_file(fs::path(reinterpret_cast<const char8_t*>(ev.drop.data)),*world);
                    journey.refresh(budget_context(),rider);
                    continue;
                }
                if (journey.screen==Journey::Skins) {
                    if (ev.type==SDL_EVENT_DROP_FILE && ev.drop.data) {
                        journey.skins.import_file(fs::path(reinterpret_cast<const char8_t*>(ev.drop.data)));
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
                if (sc==SDL_SCANCODE_F4 && free_ride() && !journey.open() &&
                    ((routes_open && !prep.editing && !prep.deleting && !prep.renaming) ||
                     (garage_open && !garage_state.naming && !garage_state.styling))) {
                    if (routes_open && !route_entries.empty()) prep.select(route_entries.at(route_cursor).route);
                    activate(A::Friends);
                    continue;
                }
                if (sc==SDL_SCANCODE_F4 && journey.screen==Journey::Room) { activate(A::Back); continue; }
                if (!drawer() && (free_ride() || journey.online_race || events.ended() ||
                                  time_trial.phase()==TrialPhase::Finished)) {
                    if (sc==SDL_SCANCODE_F4) { activate(A::Friends); continue; }
                    if (sc==SDL_SCANCODE_F2) { activate(A::Playback); continue; }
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
                    if (sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN)
                        journey.view.move(sc==SDL_SCANCODE_UP?-1:1);
                    if (sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_PAGEUP) activate(A::JourneyTurn,-1);
                    if (sc==SDL_SCANCODE_RIGHT || sc==SDL_SCANCODE_PAGEDOWN) activate(A::JourneyTurn,1);
                    if (ev.type==SDL_EVENT_MOUSE_WHEEL && ev.wheel.y) activate(A::JourneyTurn,ev.wheel.y>0?-1:1);
                    if (sc==SDL_SCANCODE_RETURN) activate(A::JourneyPick,journey.view.focus);
                    if (sc==SDL_SCANCODE_I || (sc==SDL_SCANCODE_Q && journey.screen==Journey::Challenge))
                        activate(A::JourneyClose);
                    if (sc==SDL_SCANCODE_TAB && journey.screen==Journey::Challenge) {
                        activate(A::JourneyClose); activate(A::Garage);
                    }
                    continue;
                }
                if (free_ride() && !prep.editing && !prep.renaming && !prep.deleting && !nav.settings &&
                    (!drawer() || routes_open) && (sc==SDL_SCANCODE_I || sc==SDL_SCANCODE_Q)) {
                    activate(sc==SDL_SCANCODE_Q?A::Challenges:shift?A::Story:A::Phone);
                    continue;
                }
                if (events.map_open) {
                    if (sc==SDL_SCANCODE_Y) activate(A::Back);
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
                if (nav.root && !drawer()) {
                    if (!key && !pad)
                        continue;
                    const auto entries = ride_menu(nav_state());
                    int n = int(entries.size());
                    int& focus = nav.focus();
                    focus = std::clamp(focus, 0, n - 1);
                    if (sc == SDL_SCANCODE_UP)
                        focus = (focus + n - 1) % n;
                    else if (sc == SDL_SCANCODE_DOWN)
                        focus = (focus + 1) % n;
                    else if (sc == SDL_SCANCODE_HOME)
                        focus = 0;
                    else if (sc == SDL_SCANCODE_END)
                        focus = n - 1;
                    else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_SPACE)
                        activate(entries[focus].action);
                    else if (!nav.settings) {
                        if (free_ride() && (sc == SDL_SCANCODE_M || sc == SDL_SCANCODE_N))
                            activate(A::Maps);
                        else if (free_ride() && sc == SDL_SCANCODE_TAB)
                            activate(A::Garage);
                        else if (free_ride() && sc == SDL_SCANCODE_L)
                            activate(A::Routes);
                        else if (sc == SDL_SCANCODE_R && !free_ride() && time_trial.phase() != TrialPhase::Workshop)
                            activate(A::Retry);
                        else if (free_ride() && sc == SDL_SCANCODE_Z)
                            activate(A::Rewind);
                        else if (free_ride() && sc == SDL_SCANCODE_F3)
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
                if (!modal() && sc==SDL_SCANCODE_Y) { activate(A::CityMapOpen); continue; }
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
                if (sc == SDL_SCANCODE_M || sc == SDL_SCANCODE_N || sc == SDL_SCANCODE_TAB ||
                    sc == SDL_SCANCODE_L) {
                    if (!available && !(sc==SDL_SCANCODE_TAB && practice.is_section_drill() && active_vehicle==VehicleId::Bike))
                        show_toast("请先从菜单退出当前活动");
                    else
                        activate(sc == SDL_SCANCODE_TAB ? A::Garage : sc == SDL_SCANCODE_L ? A::Routes : A::Maps);
                    continue;
                }
                if (routes_open || maps_open) {
                    int& cursor = maps_open ? map_cursor : route_cursor;
                    const int n = maps_open ? int(catalog.size()) : int(route_entries.size());
                    if (n > 0) {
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
                        if (routes_open) prep.select(route_entries[cursor].route);
                    }
                    continue;
                }
                if ((sc==SDL_SCANCODE_COMMA || sc==SDL_SCANCODE_PERIOD) && can_shift()) {
                    activate(A::ShiftCog,sc==SDL_SCANCODE_COMMA?1:2);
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
                    if (garage_tab==0 && active_vehicle==VehicleId::Bike && sc==SDL_SCANCODE_T) {
                        activate(A::GarageCommand,GarageState::test_section);
                        continue;
                    }
                    if(garage_tab==0 && active_vehicle==VehicleId::Bike) {
                        using E=AssemblyEditor;
                        auto& e=garage_state.editor;
                        if(sc==SDL_SCANCODE_X && !garage_state.editing(driving_tuning)) {garage_command(E::open);continue;}
                        if(garage_state.editing(driving_tuning)) {
                            if(sc>=SDL_SCANCODE_1 && sc<=SDL_SCANCODE_3){garage_command(E::road+(sc-SDL_SCANCODE_1));continue;}
                            if(sc==SDL_SCANCODE_UP || sc==SDL_SCANCODE_DOWN) {
                                e.focus=(e.focus+e.count()+(sc==SDL_SCANCODE_UP?-1:1))%e.count();continue;
                            }
                            if(sc==SDL_SCANCODE_LEFT || sc==SDL_SCANCODE_RIGHT) {
                                garage_command(e.control(sc==SDL_SCANCODE_LEFT?-1:1));continue;
                            }
                            if(sc==SDL_SCANCODE_DELETE) {
                                if(e.page==0 || (e.page==1 && e.focus<2))garage_command(E::detach+(e.page?4:0)+e.focus);
                                continue;
                            }
                            if(sc==SDL_SCANCODE_S){garage_command(E::save_copy);continue;}
                            if(sc==SDL_SCANCODE_Z || sc==SDL_SCANCODE_Y){garage_command(sc==SDL_SCANCODE_Z?E::undo:E::redo);continue;}
                            if(sc==SDL_SCANCODE_RETURN){garage_command(E::install);continue;}
                        }
                    }
                    if (garage_tab==0 && !garage_state.in_library && (sc==SDL_SCANCODE_F2 ||
                        (sc==SDL_SCANCODE_RETURN && garage_slot==6))) { activate(A::Style); continue; }
                    if (sc == SDL_SCANCODE_LEFTBRACKET || sc == SDL_SCANCODE_RIGHTBRACKET)
                        activate(A::Tab, (garage_tab + (sc == SDL_SCANCODE_LEFTBRACKET ? 2 : 1)) % 3);
                    else if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN)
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
                    if (sc < SDL_SCANCODE_F5 || sc > SDL_SCANCODE_F9)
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
                    activate(A::Weather);
                    continue;
                }
                if (journey.friends.active() && ((sc>=SDL_SCANCODE_1 && sc<=SDL_SCANCODE_8) ||
                    sc==SDL_SCANCODE_X || sc==SDL_SCANCODE_F1 || sc==SDL_SCANCODE_P || sc==SDL_SCANCODE_F10)) continue;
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
                if (sc == SDL_SCANCODE_V || sc == SDL_SCANCODE_K) {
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
                if (sc == SDL_SCANCODE_T) {
                    activate(A::Weather);
                    continue;
                }
                if (sc == SDL_SCANCODE_F10) {
                    activate(A::Mode);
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
                    ui_shift_practice(sc == SDL_SCANCODE_F4 ? -1. : 1.);
                    continue;
                }
                if (!available && (sc == SDL_SCANCODE_F1 || (sc >= SDL_SCANCODE_F5 && sc <= SDL_SCANCODE_F9))) {
                    show_toast("请先退出当前活动再换车或换件");
                    continue;
                }
                if (sc == SDL_SCANCODE_F1) {
                    switch_vehicle(active_vehicle == VehicleId::Bike ? VehicleId::Trail : VehicleId::Bike);
                    continue;
                }
                bool consumed_by_ui = false;
                if (key) {

                    if (!available && (sc==SDL_SCANCODE_B || sc==SDL_SCANCODE_G || sc==SDL_SCANCODE_X)) continue;
                    if (!available && (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_8)) {
                        show_toast("请先从菜单退出当前活动");
                        continue;
                    }
                    if (sc >= SDL_SCANCODE_F5 && sc <= SDL_SCANCODE_F9) {
                        const auto vp = vehicle_presets(active_vehicle);
                        const int preset = sc - SDL_SCANCODE_F5;
                        if (preset == 1) budget_class = BudgetClass::Cap400;
                        if (preset == 2) budget_class = BudgetClass::Cap700;
                        if (preset >= 3) budget_class = BudgetClass::Open;
                        const auto previous=driving_tuning;
                        driving_tuning.assembly.reset();
                        driving_tuning.rear_tyre.clear();
                        driving_tuning.front_brake_share=driving_tuning.drive_ratio=0;
                        if (apply_parts_if_valid(vp.at(preset).parts)) {
                            garage_state.reset();
                            if (garage_open) refresh_route_list();
                            show_toast("预设  " + vp[preset].name);
                        } else {budget_class = applied_budget; driving_tuning=previous;}
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_1) {
                        request_map_switch("tai-tam-tuk");
                        maps_open = false;
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_2) {
                        request_map_switch("bloomsbury");
                        maps_open = false;
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_3) {
                        request_map_switch("yuehai");
                        maps_open = false;
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_4) {
                        request_map_switch("shunde");
                        maps_open = false;
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_5) {
                        request_map_switch("shunde2");
                        maps_open = false;
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_6) {
                        request_map_switch("gdut");
                        maps_open = false;
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_7) {
                        request_map_switch("zzu");
                        maps_open = false;
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_8) {
                        request_map_switch("whut");
                        maps_open = false;
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_BACKSPACE) {
                        if (map_loader.state() == AsyncLoadState::Loading) {
                            map_loader.cancel();
                            show_toast("已取消加载");
                        }
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_B && world->campus() == "tai-tam-tuk") {
                        time_trial.enter_free_ride();
                        relocate_rider(rider, kBendEntryPos, kBendEntryHeading, params);
                        rider.speed = 8.5;
                        camera.reset();
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_G && world->campus() == "tai-tam-tuk") {
                        time_trial.enter_free_ride();
                        relocate_rider(rider, world->course_ground(params.course, kRidgeCanopySpawn),
                                       kRidgeCanopyHeading, params);
                        rider.speed = 0.0;
                        camera.reset();
                        consumed_by_ui = true;
                    } else if (sc == SDL_SCANCODE_X) {
                        if (ext_inst.visible) {
                            ext_inst.visible = false;
                            world->clear_dynamic_obstacles();
                        } else {
                            const std::string glb =
                                external_model_path.empty() ? kDefaultExternalGlb : external_model_path;
                            if (fs::exists(glb)) {
                                const double ex = rider.position.x + std::cos(rider.heading) * 12.0;
                                const double ez = rider.position.z + std::sin(rider.heading) * 12.0;
                                const double eyaw = kPi * 0.5 - rider.heading;
                                place_external_model(glb, ex, ez, eyaw, ext_place.scale);
                            }
                        }
                        consumed_by_ui = true;
                    }
                }
                if (!consumed_by_ui && !modal() && !paused && scripted_inputs.empty()) {
                    const auto stamp = ev.common.timestamp;
                    const double age_ms = stamp && stamp < frame_ns ? (frame_ns - stamp) * 1e-6 : 0.;
                    actions.handle_event(ev, std::max(0., elapsed_ms - age_ms), win_w, win_h, params);
                }
            }

            if (events.map_open && free_ride() && events.city.ready_to_navigate(SDL_GetTicksNS()))
                activate(A::CityMapCommand,CityMap::Navigate);
            const bool typing = prep.renaming || garage_state.naming;
            if (typing != SDL_TextInputActive(window)) {
                if (typing) SDL_StartTextInput(window);
                else SDL_StopTextInput(window);
            }
            const WeatherParams& weather = params.weather_for(is_rain ? "rain" : "day");
            auto handle_trial_event = [&](const TrialStepEvent& tev) {
                if (tev.countdown_tick) audio.play_countdown(false);
                if (tev.go_signal) audio.play_countdown(true);
                if (tev.gate_crossed && !tev.finished) audio.play_gate();
                if (tev.finished) {
                    if (time_trial.team() && !active_cost(budget_class).illegal &&
                        events.pack.rank(rider,time_trial.next_gate(),true,time_trial.elapsed_ms())==1) {
                        ++profile.team_wins[events.win_id(time_trial.active_route(),active_vehicle,events.pack_difficulty)];
                        persist_profile();
                    }
                    audio.play_finish(tev.new_pb);
                    if (journey.budget.active() && time_trial.last_record())
                        journey.result=journey.budget.finish(*time_trial.last_record());
                    else if (!time_trial.isolated()) prep.select(time_trial.active_route());
                    prep.split_page = 0;
                    actions.release_all();
                    toast_text.clear();
                }
            };

            const bool racing_now=time_trial.phase()==TrialPhase::Countdown ||
                time_trial.phase()==TrialPhase::Racing || time_trial.phase()==TrialPhase::Finished;
            if (racing_now!=traffic_racing || reset_traffic) {
                traffic_racing=racing_now;
                reset_traffic=false;
                seed_traffic(racing_now,sim_ticks*params.clock.physics_step);
            }
            if (!time_trial.team() && !events.pack.poses().empty()) events.pack.clear();
            if (!free_ride() && events.city.destination) {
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
            const bool frozen = (!journey.online_race && (paused || modal())) || events.ended() || time_trial.phase()==TrialPhase::Finished;
            if (frozen || modal()) actions.release_all();
            else actions.check_pad_neutral(params);
            if (!frozen) {
                if (!scripted_inputs.empty()) {
                    for (int k = 0; k < 2; ++k) {
                        const DriveInput in = (static_cast<std::size_t>(sim_ticks) < scripted_inputs.size())
                            ? scripted_inputs[static_cast<std::size_t>(sim_ticks)]
                            : DriveInput{};
                        const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                        const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                        move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode,
                                     true, *world, params, &traffic, traffic_racing ?
                                     race_traffic_time()+params.clock.physics_step : clock_sec+params.clock.physics_step);
                        tire_effects.step(params.clock.physics_step, rider, *world, is_rain);
                        ++sim_ticks;
                    }
                } else {
                    accumulator += frame_dt;
                    const auto& ap = active_parts_ref();
                    std::string practice_ctx = world->campus() + "|" + vehicle_id_name(active_vehicle) + "|" + (is_rain ? "rain" : "day") + "|" +
                        ride_mode_name(ride_mode) + "|" + ap.slot(0) + "," + ap.slot(1) + "," +
                        ap.slot(2) + "," + ap.slot(3) + "," + ap.slot(4) + "|" +
                        std::to_string(static_cast<int>(std::llround(driving_tuning.tyre_pressure * 100.0))) + "," +
                        std::to_string(static_cast<int>(std::llround(driving_tuning.brake_bias * 100.0))) + "," +
                        std::to_string(static_cast<int>(std::llround(driving_tuning.steer_response * 100.0))) + "," +
                        std::to_string(static_cast<int>(std::llround(driving_tuning.gear_trim * 100.0))) + "," +
                        driving_tuning.rear_tyre + "," + std::to_string(driving_tuning.front_brake_share) + "," +
                        std::to_string(driving_tuning.drive_ratio);
                    // Gear changes are inputs, component changes start a separate run.
                    if(driving_tuning.assembly)for(const auto& part:driving_tuning.assembly->items)
                        practice_ctx+="|"+part.mount+"="+part.key+","+std::to_string(part.teeth);
                    while (accumulator >= params.clock.physics_step) {
                        const double sample_ms = elapsed_ms - (accumulator - params.clock.physics_step) * 1000.;
                        const DriveInput in = actions.sample(sample_ms, sim_ticks, params);
                        const Vec3 prev_pos = rider.position;
                        const bool splash = !rider.in_puddle && rider.speed > params.surface_physics.puddle_splash_min_speed;
                        if (events.bus.active()) {
                            events.bus.tick(params.clock.physics_step);
                            passenger_pose();
                        } else if (events.session.running()) {
                            if (!events.session.countdown()) {
                                const double clock=sim_ticks*params.clock.physics_step;
                                move_cyclist(rider,in,params.clock.physics_step,false,clock,clock*1000,weather,ride_mode,
                                    true,*world,params,&traffic,clock+params.clock.physics_step);
                            }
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
                            if (event.save && story.task()!="courier" && interactive_profile && !events.progress.save(events.progress_file))
                                show_toast("无法保存本机活动纪录");
                        } else if (practice.phase() == PracticePhase::LeadInReplay) {
                            const PracticeStepResult pres = practice.step_lead_in(rider, *world, weather, ride_mode, params);
                            if (pres.lead_in_finished) {
                                rider.bike=build_tuned_vehicle(active_vehicle,active_parts_ref(),driving_tuning,params.cornering.landing_stability_cap);
                                audio.play_countdown(true);
                                show_toast(practice.is_section_drill() ? "开始接管" : "继续骑行", 1.2);
                            }
                        } else if (practice.phase() == PracticePhase::Active) {
                            const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                            const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                            move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode,
                                     true, *world, params, &traffic, traffic_racing ?
                                     race_traffic_time()+params.clock.physics_step : clock_sec+params.clock.physics_step);
                            const PracticeStepResult pres = practice.step_active(prev_pos, rider, params.clock.step_ms);
                            if (pres.section_finished) {
                                audio.play_finish(pres.new_best);
                                show_toast(pres.new_best ? "刷新练习最佳" : "区间完成   R 重试", 2.5);
                            }
                        } else if (practice.phase() == PracticePhase::SectionFinished) {
                            const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                            const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                            move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode,
                                     true, *world, params, &traffic, traffic_racing ?
                                     race_traffic_time()+params.clock.physics_step : clock_sec+params.clock.physics_step);
                        } else {
                            if (time_trial.phase() != TrialPhase::Countdown && !(chasing && room.locked())) {
                                const double clock_sec = static_cast<double>(sim_ticks) * params.clock.physics_step;
                                const double now_ms = static_cast<double>(sim_ticks) * params.clock.step_ms;
                                auto* pack=time_trial.team()?&events.pack:nullptr;
                                if (pack) pack->step(rider,*world,params.clock.physics_step,time_trial.next_gate(),&traffic);
                                else if (!journey.online_race) practice.record_pre_step(sim_ticks, clock_sec, now_ms, rider, in, practice_ctx);
                                move_cyclist(rider, in, params.clock.physics_step, false, clock_sec, now_ms, weather, ride_mode,
                                     true, *world, params, &traffic, traffic_racing ?
                                     race_traffic_time()+params.clock.physics_step : clock_sec+params.clock.physics_step,pack,journey.online_race?&online:nullptr);
                            }
                            const TrialStepEvent tev = time_trial.step(prev_pos, rider, *world, params.clock.step_ms,chasing);
                            handle_trial_event(tev);
                        }
                        if (free_ride() && events.city.destination) {
                            if (events.city.arrived(rider.position,rider.speed)) {
                                show_toast("已到达"+events.city.destination_name);
                                audio.play(SoundSlot::Ping);
                                events.city.clear_destination();
                                events.navigation.stop();
                            } else events.navigation.guide_to(rider,*world,events.network(prep),*events.city.destination);
                        }
                        if (story.playing() && (story.running() || free_ride()) &&
                            story.step(params.clock.physics_step,rider.position,rider.speed,rider.heading)) show_story();
                        if (journey.phone.active() && (free_ride() || events.bus.active())) {
                            auto& phone=journey.phone;
                            const double dt=params.clock.physics_step;
                            journey.pending_dialog|=phone.step(dt,rider.position,rider.heading,rider.speed,rider.travel,
                                                               events.bus.active(),rider.bike.road_speed);
                            phone.track_bus(events.bus);
                            if (phone.alert()!=journey.last_alert) {
                                journey.last_alert=phone.alert();
                                if (!journey.last_alert.empty()) show_toast(journey.last_alert);
                            }
                            journey.save_clock+=dt;
                            if (journey.save_clock>=4) store_day();
                            if (journey.pending_dialog && !events.bus.active()) {
                                journey.pending_dialog=false;
                                journey_screen(Journey::Handset);
                                store_day();
                            }
                        }
                        if (interactive_profile && !events.bus.active() && story.task()!="courier") {
                            const double tick_time=(sim_ticks+1)*params.clock.physics_step;
                            const auto& peers=journey.online_race?journey.friends.replay_poses():events.pack.poses();
                            pb.record(params.clock.physics_step,rider,tick_time,traffic_racing?race_traffic_time():tick_time,
                                time_trial,events.session,*world,paint_id,is_rain?WeatherKind::Rain:dry_weather,
                                rider_brake_pitch,&traffic,journey.skins.active(),peers.empty()?nullptr:&peers.front(),
                                profile.look,active_parts_ref(),peers,chasing,driving_tuning);
                        }
                        if (splash && rider.in_puddle) audio.play(SoundSlot::Splash);
                        accumulator -= params.clock.physics_step;
                        tire_effects.step(params.clock.physics_step, rider, *world, is_rain);
                        ++sim_ticks;
                        if (events.ended() || journey.open()) { accumulator=0; break; }
                    }
                }
            }

            if (free_ride() && !events.city.destination && (journey.phone.active() || story.running())) {
                auto goal=journey.phone.active()?journey.phone.target():story.target();
                if (goal) {
                    if (prep.available && !prep.editor) prep.load_editor(*world,rider.position);
                    events.navigation.guide_to(rider,*world,events.network(prep),*goal);
                }
            }
            audio.update(rider, !frozen && !events.bus.active() && !events.session.countdown() && time_trial.phase() != TrialPhase::Countdown);

            int pix_w = win_w, pix_h = win_h;
            SDL_GetWindowSizeInPixels(window, &pix_w, &pix_h);
            const double aspect = (pix_h > 0) ? (static_cast<double>(pix_w) / static_cast<double>(pix_h)) : (16.0 / 9.0);
            const double cam_dt = frozen ? 0.0 : !scripted_inputs.empty() ? (1.0 / 60.0) : frame_dt;
            rider_brake_pitch = trail_brake_pitch(rider, params, rider_brake_pitch, cam_dt);
            renderer.update_grips(rider,cam_dt);
            pb.update(frame_dt);
            const auto& shown=pb.active()?pb.rider():rider;
            const CameraFrame& cam = pb.active() && pb.roadside()
                ? camera.roadside(pb.anchor(),shown,pb.side(),*world,aspect)
                : camera.update(shown,*world,aspect,pb.active()?(pb.playing()?frame_dt:0.):cam_dt,
                    (events.bus.onboard() || pb.active()) ? CameraView::Third : active_camera_view,false);

            std::string capture_path;
            if(verify_ride_ui) capture_path=ui_check.capture;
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
            if (garage_open && active_vehicle==VehicleId::Bike && garage_tab==0 && !garage_state.styling) {
                auto& g=garage_state;
                auto candidate=g.preview(active_vehicle,bike_parts,std::clamp(garage_slot-1,0,4));
                auto tune=g.candidate_tuning(active_vehicle,driving_tuning);
                g.baseline=bench.get(params,bike_parts,driving_tuning);
                g.tested=bench.get(params,candidate,tune);
                g.original=bench.get(params,{},{});
                g.repeat=practice.is_section_drill() && practice.phase()!=PracticePhase::Off;
                g.can_test=time_trial.phase()==TrialPhase::FreeRide && !events.busy() && !story.running()
                    && !journey.phone.active() && !journey.friends.active() && !prep.from_routes
                    && (g.repeat || practice.has_ride_segment());
            }
            const auto& gs=garage_state;
            const bool library=garage_open && gs.in_library;
            const auto skin=pb.active()?pb.skin():journey.screen==Journey::Skins?journey.skins.preview():journey.skins.active();
            renderer.set_rider_skin(skin);
            renderer.set_arcade(journey.screen==Journey::Shop && journey.venues.id()=="dila-dx" ? &journey.venues : nullptr);
            renderer.set_first_person(active_camera_view==CameraView::First && !events.bus.onboard() && !pb.active(),profile.look);
            const BikePaint cur_paint=find_bike_paint(pb.active()?pb.paint_id():gs.styling?gs.pending_paint:
                library?gs.selection(active_vehicle).paint_id:gs.donor?gs.donor->paint_id:paint_id);
            if (styles_ready && shown.vehicle==VehicleId::Bike && interactive_profile) {
                const BikeStyle look=pb.active()?pb.look():gs.styling?gs.pending_style:
                    library?gs.selection(active_vehicle).look:gs.donor?gs.donor->look:profile.look;
                const auto parts=pb.active()?pb.parts():garage_open?gs.preview(active_vehicle,active_parts_ref(),
                                      std::clamp(garage_slot-1,0,4)):active_parts_ref();
                try {
                    const auto view=pb.active()?pb.tuning():garage_open?gs.candidate_tuning(active_vehicle,driving_tuning):driving_tuning;
                    bool changed=style_pack.select(look,parts,cur_paint.id,view.rear_tyre,view.assembly?&*view.assembly:nullptr);
                    if (changed) renderer.set_bicycle_style(style_pack.model,style_pack.grip);
                    if (changed || model_angle!=gs.angle) {
                        garage_models.project(VehicleId::Bike,style_pack.model,gs.angle,true);
                        model_angle=gs.angle;
                    }
                } catch (const std::exception& e) {
                    std::cerr<<"Garage meshes: "<<e.what()<<'\n';
                    styles_ready=false;
                    show_toast("外观资源缺失，请重新导出车库模型");
                }
            }
            const float cur_paint_rgb[3] = {cur_paint.r, cur_paint.g, cur_paint.b};
            const bool apply_paint = (cur_paint.id != "classic");
            std::vector<HudVertex> hud_verts;
            if (scripted_inputs.empty() && (hud_visible || modal() || paused || events.bus.active() || events.ended() || time_trial.phase()==TrialPhase::Finished)) {
                nav.reveal = std::min(1.f, nav.reveal + float(frame_dt)*9.f);
                HudState hs;
                nav.decorate(hs);
                hs.fullscreen = is_fullscreen;
                hs.touch_ui = nav.touch_ui;
                const auto touch = actions.touch();
                hs.touch_joystick = actions.joystick();
                hs.touch_swapped = actions.swapped();
                hs.touch_gas = touch.gas;
                hs.touch_brake = touch.brake;
                hs.touch_sprint = touch.sprint;
                hs.touching_stick = touch.stick;
                hs.stick_x = touch.steering(elapsed_ms);
                hs.stick_y = touch.pedal;
                hs.world = world.get();
                hs.position = rider.position;
                hs.heading = rider.heading;
                hs.front_load = rider.front_load;
                hs.has_front_load = rider.has_front_load;
                hs.grip_load = rider.grip_load;
                hs.grade = world->rider_grade(rider.position,rider.heading);
                hs.gates = time_trial.phase()==TrialPhase::Workshop ? &time_trial.workshop_gates()
                    : time_trial.phase()==TrialPhase::FreeRide ? nullptr : &time_trial.active_route().gates;
                hs.camera_label = active_camera_view==CameraView::Third?"第三人称":
                    active_camera_view==CameraView::First?"第一人称":
                    active_camera_view==CameraView::Second?"第二人称":"侧视";
                hs.weather_label = dry_weather==WeatherKind::Night?"夜晚":dry_weather==WeatherKind::Sunset?"黄昏":"晴天";
                hs.visible = true;
                hs.map_label = short_map_label(world->campus());
                hs.is_rain = is_rain;
                hs.ride_mode = ride_mode;
                hs.paused = paused;
                hs.muted = audio.is_muted();
                hs.loading_map = (map_loader.state() == AsyncLoadState::Loading);
                hs.loading_target = short_map_label(map_loader.target_id());
                hs.speed_kmh = rider.speed * 3.6;
                hs.energy01 = rider.energy;
                hs.sprinting = rider.sprinting;
                hs.vehicle = active_vehicle;
                hs.gear = rider.gear;
                hs.rpm = rider.rpm;
                hs.skill_active = !rider.skill.empty();
                hs.skill_label = (rider.skill == "rocket") ? "火箭" : "增压";
                hs.boost_locked = rider.boost_locked;
                hs.parts = active_parts_ref();
                hs.budget_class = budget_class;
                hs.paint_name = library?find_bike_paint(paint_id).name:cur_paint.name;
                garage_state.equipped_style=profile.look;
                hs.paint_swatch = {cur_paint.r, cur_paint.g, cur_paint.b, 1.0f};
                hs.garage_open = garage_open;
                hs.garage_state = &garage_state;
                hs.garage_tab = garage_tab;
                hs.garage_slot = garage_slot;
                hs.can_shift=can_shift();
                hs.tuning = driving_tuning;
                hs.tuning_row = tuning_row;
                hs.tuning_preset_label = detect_tuning_preset_label(driving_tuning);
                hs.audio_volume = audio.volume();
                hs.audio_use_custom = audio.use_custom_wavs();
                hs.custom_wav_count = audio.custom_wav_count();
                hs.audio_row = audio_row;
                hs.audio_preview_slot = audio_preview_slot;
                hs.routes_open = routes_open;
                hs.workshop_available = prep.available;
                hs.draft_available = prep.editor && !prep.editor->waypoints.empty();
                hs.editor = prep.editing ? &*prep.editor : nullptr;
                hs.confirm_delete = prep.deleting;
                hs.renaming_route = prep.renaming;
                hs.route_input = prep.input;
                hs.split_page = prep.split_page;
                if (time_trial.phase()==TrialPhase::Finished && time_trial.last_record())
                    hs.result = &*time_trial.last_record();
                if (routes_open && !route_entries.empty() && !prep.editing) {
                    hs.route_preview = &route_entries[route_cursor].route;
                    hs.can_reverse=prep.can_reverse(*hs.route_preview);
                    hs.can_repeat=prep.can_repeat(*hs.route_preview);
                    hs.course_roads = &prep.preview_roads(*world, *hs.route_preview);
                }
                else if (time_trial.phase()==TrialPhase::Racing) hs.route_preview = &time_trial.active_route();
                const auto& display_route = hs.route_preview ? *hs.route_preview : time_trial.active_route();
                if (const auto* c=prep.official(display_route)) hs.medals=&c->targets(active_vehicle);
                hs.laps=display_route.laps;
                hs.lap=display_route.current_lap(time_trial.next_gate());
                hs.reverse=display_route.reversed;
                hs.route_cursor = route_cursor;
                if (routes_open && !prep.editing) {
                    for (const auto& e : route_entries) {
                        hs.route_items.push_back({e.route.id, e.route.name, e.route.timed_gate_count(), e.builtin, e.pb_ms});
                    }
                }
                hs.maps_open = maps_open;
                hs.map_cursor = map_cursor;
                if (maps_open) {
                    for (std::size_t i = 0; i < catalog.size(); ++i) {
                        hs.map_items.push_back({catalog[i].id, short_map_label(catalog[i].id), static_cast<int>(i + 1), catalog[i].id == world->campus()});
                    }
                }
                hs.trial_phase = time_trial.phase();
                hs.route_name = time_trial.active_route().name;
                hs.gate_index = time_trial.next_gate();
                hs.first_timed_gate = time_trial.active_route().first_timed_gate();
                hs.gate_total = time_trial.active_route().timed_gate_count();
                hs.workshop_gate_count = static_cast<int>(time_trial.workshop_gates().size());
                hs.countdown_ticks = time_trial.countdown_ticks();
                hs.elapsed_ms = time_trial.elapsed_ms();
                if (time_trial.pb_record().has_value()) hs.pb_ms = time_trial.pb_record()->time_ms;
                hs.last_split_delta_ms = time_trial.last_split_delta_ms();
                hs.last_finish_delta_ms = time_trial.last_finish_delta_ms();
                hs.last_finish_ms = time_trial.last_finish_ms();
                hs.last_new_pb = time_trial.last_was_new_pb();
                hs.traffic=routes_open ? time_trial.traffic_density() : profile.traffic;
                hs.traffic_hints=profile.traffic_hints;
                hs.ghost_enabled = ghost_enabled;
                hs.ghost_active = ghost_opt.has_value();
                if (ghost_enabled) {
                    hs.ghost_gap_m = in_practice
                        ? practice.practice_ghost_gap_m(rider, *world)
                        : time_trial.ghost_gap_meters(rider, *world);
                }
                hs.practice_phase = practice.phase();
                hs.practice_is_section = practice.is_section_drill();
                hs.practice_lead_in_sec = practice.lead_in_remaining_sec();
                hs.practice_elapsed_ms = practice.elapsed_ms();
                hs.practice_stats = practice.stats();
                hs.practice_entry_offset_sec = practice.entry_section_sec();
                if (const auto* atk = practice.anchored_takeover_tick()) {
                    hs.practice_entry_lean_deg = atk->lean * (180.0 / kPi);
                }
                events.decorate(hs,*world,rider,profile,time_trial,route_entries,route_cursor);
                hs.isolated=time_trial.isolated();
                journey.decorate(hs,*world,rider,events);
                hs.playback=pb.active()?&pb:nullptr;
                hs.skin_page=journey.screen==Journey::Skins;
                hs.skin_preview=skin.get();
                hs.skin_studio=&journey.skins;
                if (hs.skin_page && skin) {
                    const bool trail=skin->trail && (!skin->bike || rider.vehicle==VehicleId::Trail);
                    const bool styled=styles_ready && !style_pack.key.empty() && rider.vehicle==VehicleId::Bike;
                    hs.skin_vehicle=trail?&trail_pack:styled?&style_pack.model:&meshes;
                    if (hs.skin_vehicle==&style_pack.model) hs.skin_grip=style_pack.grip;
                }
                hs.online_race=journey.online_race;
                hs.advice=time_trial.advice();
                if (journey.online_race) {
                    hs.result=nullptr;
                    hs.room_status=room.hud();
                    hs.district_chase=room.district();
                    hs.peer_points=room.radar();
                    if (chasing) {
                        hs.gates=nullptr;
                        hs.route_preview=nullptr;
                        hs.gate_total=0;
                    } else {
                        hs.wake=rider.draft_charge;
                        hs.burst=rider.draft_burst;
                    }
                }
                hs.toast_text=toast_text;
                if (room.active() && !journey.open() && !journey.online_race) {
                    if (garage_open) {
                        hs.room_status=room.hud();
                        hs.room_cap=room.cap();
                    } else if (hs.toast_text.empty() && !modal()) hs.toast_text=room.hud();
                }
                hud_verts = build_game_hud(hs, pix_w, pix_h, &nav.buttons);
            } else {
                nav.invalidate();
            }

            const bool ws_mode = (time_trial.phase() == TrialPhase::Workshop);
            const std::vector<RouteGate>* gate_ptr = nullptr;
            int active_gate_idx = ws_mode ? -1 : time_trial.next_gate();
            if (in_practice && practice.is_section_drill() && !practice.practice_gates().empty()) {
                gate_ptr = &practice.practice_gates();
                active_gate_idx = 0;
            } else if (ws_mode && !time_trial.workshop_gates().empty()) {
                gate_ptr = &time_trial.workshop_gates();
            } else if ((time_trial.phase() == TrialPhase::Countdown || time_trial.phase() == TrialPhase::Racing) &&
                       !time_trial.active_route().gates.empty()) {
                gate_ptr = &time_trial.active_route().gates;
            }

            const double time_sec = !scripted_inputs.empty()
                ? (static_cast<double>(sim_ticks) * params.clock.physics_step)
                : (elapsed_ms * 0.001);
            WakePair wake;
            const auto street=events.actors(*world,shown,wake,pb.active()?pb.scene_time():sim_ticks*params.clock.physics_step,
                pb.active()?pb.opponents():journey.friends.poses(),pb.active());
            if (journey.online_race && online.draft.leader>=0) {
                const auto p=rider.position;
                wake={{p.x+.63*std::cos(rider.heading),p.y+.47,p.z+.63*std::sin(rider.heading)},online.draft.rear,true};
            }
            const auto shuttle=events.bus.vehicle();
            auto traffic_draws=prepare_traffic(pb.active() && pb.traffic()?*pb.traffic():traffic,
                pb.active()?pb.traffic_time():traffic_racing?race_traffic_time():sim_ticks*params.clock.physics_step,
                *world,cam,shown,!pb.active() && profile.traffic_hints && !events.bus.active(),
                !pb.active() && shuttle ? &shuttle->position : nullptr,markers.half_length);
            if (pb.active() && !pb.traffic()) traffic_draws.clear();
            if (!pb.active() && shuttle && markers.shuttle) {
                const auto& p=shuttle->position;
                const auto pitch=std::atan(world->rider_grade(p,shuttle->heading));
                traffic_draws.push_back({*markers.shuttle,mat4_placement(p,0,-shuttle->heading,pitch),1,1});
            }
            std::optional<Vec3> destination;
            if (auto site=events.session.target()) destination=Vec3{site->x,site->y,site->z};
            if (free_ride()) {
                destination=events.city.destination;
                if (!destination) destination=journey.phone.target();
                if (!destination) destination=story.target();
            }
            if (!pb.active()) markers.append(traffic_draws,*world,rider.position,destination,free_ride(),sim_ticks*params.clock.physics_step);
            if (verify_street && !traffic_draws.empty()) ++traffic_frames;
            const FrameGpuStats st = renderer.render_frame(
                cam, shown, pb.active()?pb.weather():is_rain ? WeatherKind::Rain : dry_weather, pb.active()?pb.scene_time():time_sec, ext_inst.visible ? &ext_inst : nullptr, capture_path, profile_mode,
                ghost_opt.has_value() ? &(*ghost_opt) : nullptr,
                pb.active() || chasing?nullptr:gate_ptr,
                active_gate_idx,
                ws_mode,
                hud_verts.empty() ? nullptr : &hud_verts,
                apply_paint ? cur_paint_rgb : nullptr, pb.active()?nullptr:&tire_effects, pb.active()?nullptr:&wake,
                pb.active()?pb.brake_pitch():rider_brake_pitch, &traffic_draws,&street);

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
                    gpu_sum.reflect_ms        += st.reflect_ms;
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
                    "FORZERO 2   %.0f FPS",
                    current_fps);
                SDL_SetWindowTitle(window, title);
            }

            if (exit_after_ticks > 0 && sim_ticks >= exit_after_ticks) running = false;
            if (exit_after_frames > 0 && valid_frames >= exit_after_frames) running = false;
        }

        if (verify_street) {
            if (sim_ticks<735 || (map_id=="whut" && !traffic_frames))
                throw std::runtime_error("Street scene verification failed");
            std::cout<<"[PASS] Street scene, visible traffic frames "<<traffic_frames<<'\n';
        }
        if(verify_ride_ui && !ui_check.passed) throw std::runtime_error("Ride UI verification interrupted");
        persist_profile();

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

        std::cout << "[OK] FORZERO 2 app exited cleanly: map=" << world->campus()
                  << " driver=" << renderer.driver_name()
                  << " hdr=" << renderer.hdr_format_name()
                  << " shadowCache=" << (renderer.shadow_cache_enabled() ? "on" : "off")
                  << " present=" << renderer.active_present_mode_name()
                  << " drawable=" << renderer.last_width() << "x" << renderer.last_height()
                  << " weather=" << (is_rain ? "rain" : weather_kind_name(dry_weather))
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
                          << " reflect=" << (gpu_sum.reflect_ms * inv)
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

        journey.story.pause();
        if (journey.phone.active()) journey.save();
        audio.shutdown();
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
