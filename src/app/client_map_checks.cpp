#include "app/client_checks.hpp"
#include "app/map_switch.hpp"
#include "platform/audio_engine.hpp"
#include "platform/memory_stats.hpp"
#include "race/player_profile.hpp"
#include "race/practice_session.hpp"
#include "render/ride_transform.hpp"
#include "render/ride_font.hpp"
#include "render/trail_pose.hpp"
#include "sim/input.hpp"
#include "sim/rider.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <thread>

namespace forzero {
namespace fs=std::filesystem;

int CheckSession::run(ClientCheck check) const {
    switch(check) {
        case ClientCheck::ThreeMaps: return three_maps();
        case ClientCheck::EightMaps: return eight_maps();
        case ClientCheck::TimeTrial: return time_trial();
        case ClientCheck::Practice: return practice();
        case ClientCheck::Trail: return trail();
        case ClientCheck::Framing: return framing();
        default: throw std::logic_error("No standalone check selected");
    }
}

static void write_corrupted_copy(const std::string& src_path, const std::string& dst_path, bool truncate_only) {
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

    Rider rider = make_cyclist(world);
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

void CheckSession::check_device_uploads() const {
    const auto models=renderer.model_uploads();
    // One partly filled final page per nonempty model pack is allowed.
    if (!models.packs || models.parts < models.packs || models.bytes < models.parts ||
        models.submissions < models.packs || models.submissions*models.page_limit < models.bytes ||
        models.submissions > (models.bytes-models.packs)/models.page_limit + models.packs)
        throw std::runtime_error("Unexpected startup model upload count");
    if (!models.peak_staging_bytes || models.peak_staging_bytes > models.page_limit ||
        models.submissions * models.peak_staging_bytes < models.bytes)
        throw std::runtime_error("Unexpected startup model staging size");
    std::cout<<"[MODEL-UPLOAD] packs="<<models.packs<<" parts="<<models.parts<<" submissions="<<models.submissions
             <<" bytes="<<models.bytes<<" peak_staging="<<models.peak_staging_bytes<<"\n";
    RideCamera camera;
    Rider rider;
    spawn_rider_on_map(rider,camera,params,*active_world,"",BikeParts{});
    int w=init_w,h=init_h;
    SDL_GetWindowSizeInPixels(window,&w,&h);
    const auto& cam=camera.update_third_person(rider,*active_world,double(w)/std::max(h,1),1./60.);
    HudState state;
    state.ride.toast_text="计时起点";
    const auto hud=build_game_hud(state,w,h);
    const std::vector<RouteGate> gates{{rider.position,{0,0,1},{1,0,0}}};
    auto draw=[&] {
        return renderer.render_frame({.cam=&cam,.rider=&rider,.gates=&gates,.active_gate_index=0,.workshop_mode=true,.hud_verts=&hud});
    };
    const auto first=draw(),again=draw();
    if(!first.rendered || !again.rendered || first.font_bytes!=FontSheet::side*FontSheet::side ||
       !first.gate_bytes || again.font_bytes || again.gate_bytes || !again.gates_reused)
        throw std::runtime_error("HUD or route gate cache did not follow device lifetime");

    if (renderer.shadow_cache_enabled() && (SDL_GetWindowFlags(window)&SDL_WINDOW_HIDDEN)) {
        // A translucent actor skips both shadow passes. Reject its invalid
        // mesh later, after the far map was recorded but before submission.
        const std::vector<TrafficDraw> invalid{{std::size_t(-1),{},.25f}};
        renderer.invalidate_shadows();
        try {
            renderer.render_frame({.cam=&cam,.rider=&rider,.traffic=&invalid});
            throw std::runtime_error("Invalid traffic mesh accepted");
        } catch (const std::out_of_range&) {}
        const auto retry=draw(), cached=draw();
        if (!retry.rendered || !retry.shadow_refresh || !cached.rendered || cached.shadow_refresh)
            throw std::runtime_error("Far shadow cache survived an abandoned frame or failed to recover");
        std::cout<<"[PASS] Abandoned frame invalidated far shadow, retry refreshed once\n";
    }
}

static void check_map_page_budget() {
    // The planner reads dimensions only. Count the whole rows that fit in
    // each page independently of its estimate, without allocating pixels.
    MeshPack mesh;
    SignPack signs;
    auto& image=signs.groups.emplace_back();
    image.width=image.height=1024;
    constexpr std::size_t row=1024*4;
    constexpr auto limit=MeshUpload::page_limit;
    for(unsigned layers:{1u,3u,5u,7u,9u,11u,19u,21u}) {
        image.layer_count=layers;
        const auto page=MeshUpload::map_page_bytes(mesh,{},signs);
        if(page<row || page>limit || page%65536)
            throw std::runtime_error("Invalid interactive map page size");
        const auto rows=std::size_t(layers)*image.height;
        const auto minimum=(rows*row+limit-1)/limit;
        const auto slots=minimum<=3 ? minimum : (minimum+1)/2*2;
        const auto blocks=(rows+page/row-1)/(page/row);
        if(blocks>slots || (slots>minimum && page*minimum>=rows*row))
            throw std::runtime_error("Map staging exceeded its round or memory budget");
    }
    auto& part=mesh.submeshes.emplace_back();
    part.indices.resize(MeshUpload::chunk_threshold);
    if(MeshUpload::map_page_bytes(mesh,{},signs)!=limit)
        throw std::runtime_error("Unpartitioned geometry lost its upload reserve");
    if (MeshUpload::map_page_bytes(mesh,{},signs,true)!=limit)
        throw std::runtime_error("Serial staging lost the unpartitioned geometry reserve");
    mesh.submeshes.clear();
    image.layer_count=1;
    const auto serial=MeshUpload::map_page_bytes(mesh,{},signs,true);
    if(serial<row*image.height || serial>=limit || serial%65536)
        throw std::runtime_error("Invalid single-batch serial staging budget");
    image.width=std::uint32_t(limit/4);
    image.height=1;
    if(MeshUpload::map_page_bytes(mesh,{},signs,true)!=limit)
        throw std::runtime_error("Serial staging split a texture row");
}

int CheckSession::three_maps() const {
    check_map_page_budget();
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
            const FrameGpuStats st = renderer.render_frame({
                .cam = &cam, .rider = &rider,
                .weather = is_rain ? WeatherKind::Rain : WeatherKind::Day,
                .time_sec = static_cast<double>(sim_tick) * params.clock.physics_step,
                .capture_bmp_path = cap_path,
            });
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
        const double upload_ms = renderer.replace_map_meshes(bundle->mesh, false, &bundle->props, &bundle->signs, &bundle->light);
        active_world = std::move(bundle->world);
        bundle.reset();
        spawn_rider_on_map(rider, camera, params, *active_world, "", stock_parts);

        int pw = init_w, ph = init_h;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        const double aspect = (ph > 0) ? (static_cast<double>(pw) / static_cast<double>(ph)) : (16.0 / 9.0);
        const CameraFrame& cam = camera.update_third_person(rider, *active_world, aspect, 1.0 / 60.0);
        const FrameGpuStats first_st = renderer.render_frame({
            .cam = &cam, .rider = &rider,
            .weather = is_rain ? WeatherKind::Rain : WeatherKind::Day,
        });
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
        const fs::path tmp_dir = fs::path(save_dir)/"tmp-corrupt";
        const auto dam=select_start_map(catalog,"tai-tam-tuk","","","");
        const std::string bad_mesh = (tmp_dir / ("bad"+fs::path(dam.mesh_path).extension().string())).string();
        const std::string bad_world = (tmp_dir / "bad.fzwq").string();
        write_corrupted_copy(dam.mesh_path, bad_mesh, false);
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
        try_bad({"tai-tam-tuk", "bad", bad_mesh, "assets/maps/tai-tam-tuk/world.fzwq"}, "bad-fzmesh-crc");
        try_bad({"tai-tam-tuk", "bad", dam.mesh_path, bad_world}, "truncated-fzwq");

        std::error_code ec;
        fs::remove(bad_mesh,ec);
        fs::remove(bad_world,ec);
        fs::remove(tmp_dir,ec);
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
            renderer.replace_map_meshes(bundle->mesh, true, &bundle->props, &bundle->signs, &bundle->light);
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
        const double retry_upl = renderer.replace_map_meshes(bundle->mesh, false, &bundle->props, &bundle->signs, &bundle->light);
        active_world = std::move(bundle->world);
        bundle.reset();
        spawn_rider_on_map(rider, camera, params, *active_world, "", stock_parts);
        ride_segment("9b-retry-london-ok", 45, "", read_ms, decode_ms, retry_upl, 0.0, 0.0);
        std::cout << "[PASS] Recovery #3b: Retry upload into London succeeded cleanly\n";
    }

    {
        // Exercise the client path before and after all copies are submitted.
        MapAsyncLoader loader;
        const auto start=[&](const char* id,bool fail=false) {
            loader.start(*find_map_desc(catalog,id),params.flyover_clearance,
                         std::make_unique<RideMapSwitch>(renderer,false,true,fail));
        };
        const auto wait=[&] {
            const auto end=Clock::now()+std::chrono::seconds(20);
            while(loader.advance()==AsyncLoadState::Loading && Clock::now()<end)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return loader.state();
        };
        const auto old=renderer.gpu_static_mesh_bytes();
        struct Partial final : MapPreparation {
            RideMapSwitch step;
            bool& submitted;
            Partial(GpuRenderer& renderer,bool& submitted):step(renderer,false,true),submitted(submitted) {}
            void prepare(LoadedMapBundle& map,const std::atomic_bool& cancel) override {
                step.prepare(map,cancel);
            }
            bool advance(LoadedMapBundle& map) override {
                const bool complete=step.advance(map);
                submitted=true;
                return complete;
            }
        };
        bool submitted=false;
        loader.start(*find_map_desc(catalog,"yuehai"),params.flyover_clearance,
                     std::make_unique<Partial>(renderer,submitted));
        const auto end=Clock::now()+std::chrono::seconds(20);
        while(!submitted && loader.advance()==AsyncLoadState::Loading && Clock::now()<end)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if(!submitted || loader.state()!=AsyncLoadState::Loading)
            throw std::runtime_error("Missing in-flight upload: "+loader.error());
        loader.cancel_and_wait();
        if(loader.state()!=AsyncLoadState::Cancelled || loader.take_ready() ||
           renderer.gpu_static_mesh_bytes()!=old || active_world->campus()!="bloomsbury")
            throw std::runtime_error("In-flight upload was published");
        ride_segment("10-in-flight-cancel",20,"",0.,0.,0.,0.,0.);
        start("yuehai",true);
        if(wait()!=AsyncLoadState::Failed || loader.error().find("Injected GPU upload failure")==std::string::npos ||
           loader.take_ready() || renderer.gpu_static_mesh_bytes()!=old)
            throw std::runtime_error("Partial upload published: "+loader.error());
        start("yuehai");
        if(wait()!=AsyncLoadState::Ready || renderer.gpu_static_mesh_bytes()!=old)
            throw std::runtime_error("Upload touched active scene: "+loader.error());
        loader.cancel_and_wait();
        if(loader.state()!=AsyncLoadState::Cancelled || loader.take_ready() || active_world->campus()!="bloomsbury")
            throw std::runtime_error("Cancelled upload still visible");
        ride_segment("10-staged-rollback",20,"",0.,0.,0.,0.,0.);
        start("whut");
        start("yuehai");
        if(wait()!=AsyncLoadState::Ready) throw std::runtime_error("Staged retry failed: "+loader.error());
        const auto status=loader.diagnostics();
        if(status.target!="yuehai" || !status.advances || !status.error.empty())
            throw std::runtime_error("Stale load diagnostics");
        std::cout<<"[LOAD] target="<<status.target<<" generation="<<status.generation
                 <<" advances="<<status.advances<<'\n';
        auto bundle=loader.take_ready();
        if(!bundle || bundle->world->campus()!="yuehai" || !bundle->preparation)
            throw std::runtime_error("Stale map generation won");
        auto& next=dynamic_cast<RideMapSwitch&>(*bundle->preparation);
        const auto& stats=next.stats;
        if(!stats.upload_blocks || !stats.page_bytes || stats.page_bytes>MeshUpload::page_limit ||
           stats.page_bytes%4 || !stats.staging_bytes || stats.staging_bytes%stats.page_bytes ||
           stats.staging_bytes>stats.page_bytes*std::min(stats.upload_blocks,MeshUpload::map_slots(stats.upload_blocks)) ||
           stats.upload_blocks>stats.upload_frames*MeshUpload::ring_size)
            throw std::runtime_error("Invalid staged page accounting");
        std::cout<<"[UPLOAD] blocks="<<stats.upload_blocks<<" page_bytes="<<stats.page_bytes
                 <<" staging="<<stats.staging_bytes<<" moved_bytes="<<stats.moved_bytes<<'\n';
        const std::vector<RouteGate> test_gates(1);
        const std::vector<RoadArrow> test_arrows{{rider.position.x,rider.position.z,0.,1.,rider.position.y,0.,0.}};
        {
            int pw=init_w, ph=init_h;
            SDL_GetWindowSizeInPixels(window,&pw,&ph);
            const double aspect=ph>0?double(pw)/double(ph):16./9.;
            const CameraFrame& cam=camera.update_third_person(rider,*active_world,aspect,1./60.);
            const FrameGpuStats pre=renderer.render_frame({
                .cam=&cam, .rider=&rider, .weather=is_rain?WeatherKind::Rain:WeatherKind::Day,
                .gates=&test_gates, .active_gate_index=1, .arrows=&test_arrows,
            });
            if(!pre.rendered || renderer.uploaded_arrow_count()!=test_arrows.size())
                throw std::runtime_error("Pre-switch road arrow upload failed");
        }
        next.install(*bundle);
        if(renderer.uploaded_arrow_count()!=0)
            throw std::runtime_error("install_map did not clear uploaded_arrows_");
        loader.retire_sources(*bundle);
        active_world=std::move(bundle->world);
        spawn_rider_on_map(rider,camera,params,*active_world,"",stock_parts);
        {
            int pw=init_w, ph=init_h;
            SDL_GetWindowSizeInPixels(window,&pw,&ph);
            const double aspect=ph>0?double(pw)/double(ph):16./9.;
            const CameraFrame& cam=camera.update_third_person(rider,*active_world,aspect,1./60.);
            const FrameGpuStats post=renderer.render_frame({
                .cam=&cam, .rider=&rider, .weather=is_rain?WeatherKind::Rain:WeatherKind::Day,
                .gates=&test_gates, .active_gate_index=1, .arrows=&test_arrows,
            });
            if(!post.rendered || !post.gate_bytes || post.gates_reused || renderer.uploaded_arrow_count()!=test_arrows.size())
                throw std::runtime_error("Post-switch road arrow re-upload was skipped or reused stale cache");
        }
        if(!next.stats.geometry_bytes || next.stats.old_bytes!=old)
            throw std::runtime_error("Missing staged resources");
        ride_segment("11-worker-retry",45,"",bundle->read_ms,bundle->decode_ms,next.upload_ms,0.,0.);
        std::cout<<"[PASS] Recovery #4: staged upload failure, in-flight and ready cancel, supersession, arrow cache reset and retry\n";
    }
    std::cout << "=== THREE-MAP VERIFICATION PASSED ===\n";
    return 0;
}

int CheckSession::eight_maps() const {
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
        hs.ride.visible = true;
        hs.ride.map_label = short_map_label(w.campus());
        hs.env.is_rain = is_rain;
        hs.ride.mode = RideMode::Standard;
        hs.ride.speed_kmh = r.speed * 3.6;
        hs.ride.energy01 = r.energy;
        hs.ride.vehicle = veh;
        hs.ride.gear = r.gear;
        hs.ride.rpm = r.rpm;
        hs.menu.maps_open = show_maps_overlay;
        std::vector<HudMapItem> items;
        if (show_maps_overlay) {
            hs.menu.photos=renderer.prepare_ui_views();
            for (std::size_t i = 0; i < catalog.size(); ++i) {
                const bool act = (catalog[i].id == w.campus());
                if (act) hs.menu.map_cursor = static_cast<int>(i);
                items.push_back({catalog[i].id, short_map_label(catalog[i].id), static_cast<int>(i + 1), act,{},{}});
            }
            hs.menu.map_items=items;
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
    const auto adapter = renderer.device_name();

    for (std::size_t hop = 0; hop < tour.size(); ++hop) {
        if (!pump_quit()) throw std::runtime_error("Eight-map verification interrupted");
        const std::string& dst_id = tour[hop];
        double read_ms = 0.0, decode_ms = 0.0, upload_ms = 0.0;

        if (active_world->campus() != dst_id) {
            const MapDescriptor* desc = find_map_desc(catalog, dst_id);
            if (!desc) throw std::runtime_error("Unknown map id in tour: " + dst_id);
            const auto before = query_process_memory(adapter);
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
            const auto decoded = query_process_memory(adapter);
            MapUploadStats upload{};
            upload_ms = renderer.replace_map_meshes(bundle->mesh, false, &bundle->props, &bundle->signs, &bundle->light, &upload);
            active_world = std::move(bundle->world);
            bundle.reset();
            const auto installed = query_process_memory(adapter);
            const auto log_memory = [&](const char* stage, const ProcessMemoryStats& m) {
                std::cout << "[MAP-MEM] " << hop + 1 << " " << dst_id << " " << stage << std::fixed
                          << std::setprecision(1) << " ws=" << m.working_set_mb << " private=" << m.private_mb
                          << " peak=" << m.peak_working_set_mb << " commitPeak=" << m.peak_commit_mb
                          << " local=" << m.gpu_local_mb << " shared=" << m.gpu_nonlocal_mb << "\n";
            };
            log_memory("before", before);
            log_memory("decoded", decoded);
            log_memory("overlap", upload.overlap);
            log_memory("installed", installed);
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
        const CustomRoute starter = make_starter_route(*active_world);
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
            const FrameGpuStats st = renderer.render_frame({
                .cam = &cam, .rider = &rider,
                .weather = is_rain ? WeatherKind::Rain : WeatherKind::Day,
                .time_sec = 1.0 + f * (1.0 / 60.0),
                .capture_bmp_path = cap_path,
                .hud_verts = hv.empty() ? nullptr : &hv,
            });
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

int CheckSession::framing() const {
    auto& world=*active_world;
    if (world.campus() != "tai-tam-tuk" || world.map_revision() != "5")
        throw std::runtime_error("Framing anchors require the Tai Tam R5 scene");
    // Road markers and settled third-person framing. Both weathers use the
    // same static poses, independent of handling, acceleration and tick rate.
    struct Shot {
        const char* name;
        Vec3 position;
        double heading, speed, lean, steering, slide, travel;
        Vec3 eye;
    };
    constexpr Shot shots[]{
        {"dam-start", {-50.738217,8.043,118.432847}, .090782,11.85,0,0,0,19.55, {-57.09749,11.093,118.79784}},
        {"bend-entry",{44.011820,8.043,155.923050}, .638339,6.30,.1438,.66,-.02065,122.52, {38.35195,11.093,152.97836}},
        {"bend-apex", {51.476477,7.648217,170.014177}, 1.195867,5.36,-.0138,0,-.00208,138.67, {48.28833,10.69822,164.49855}},
        {"bend-exit", {60.354965,6.629862,186.031521}, .910511,5.39,-.0196,0,-.00280,157.09, {55.74123,9.67986,181.63785}},
    };
    SDL_SetWindowSize(window, init_w, init_h);
    SDL_SyncWindow(window);
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {}

    const fs::path out_dir = capture_dir.empty() ? fs::path("build/framing") : fs::path(capture_dir);
    fs::create_directories(out_dir);
    const auto bike = build_vehicle_tuning(VehicleId::Bike, {});
    double max_pos_err = 0.0;
    double max_eye_err = 0.0;
    constexpr int kSettleFrames = 45;
    constexpr double kCaptureTimeSec = 0.7333333492279053;

    for (const char* wname : {"day", "rain"}) {
        const bool is_rain = std::string_view(wname) == "rain";
        for (const auto& shot : shots) {
            const auto& p = shot.position;
            auto sr = make_vehicle_rider(VehicleId::Bike, bike, world,
                {{p.x, params.terrain_contact.paved_offset, p.z}, shot.heading, shot.speed});
            if (!sr.paved) throw std::runtime_error(std::string("Framing marker off road: ") + shot.name);
            sr.travel = shot.travel;
            sr.steering = shot.steering;
            sr.lean = shot.lean;
            sr.slide_angle = shot.slide;
            sr.has_terrain_contact = true;
            sr.terrain_contact.front = sr.terrain_contact.rear = sr.terrain_contact.grounded_support = true;
            sr.terrain_contact.pitch = std::atan(world.rider_grade(sr.position, sr.heading));
            const double pos_err = std::hypot(sr.position.x - p.x, sr.position.y - p.y, sr.position.z - p.z);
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
            const double eye_err = std::hypot(cf.eye.x - shot.eye.x, cf.eye.y - shot.eye.y, cf.eye.z - shot.eye.z);
            if (!std::isfinite(pos_err + eye_err) || !cf.initialized)
                throw std::runtime_error(std::string("Invalid framing: ") + shot.name);
            max_eye_err = std::max(max_eye_err, eye_err);

            // Warm up 2 frames so far shadow cache & reflection settle cleanly before BMP readback
            renderer.render_frame({.cam = &cf, .rider = &sr, .weather = is_rain ? WeatherKind::Rain : WeatherKind::Day, .time_sec = kCaptureTimeSec});
            const std::string bmp_path = (out_dir / (std::string(wname) + "-" + shot.name + ".bmp")).string();
            renderer.render_frame({.cam = &cf, .rider = &sr, .weather = is_rain ? WeatherKind::Rain : WeatherKind::Day, .time_sec = kCaptureTimeSec, .capture_bmp_path = bmp_path});

            std::cout << "[FRAMING] " << wname << "-" << shot.name
                      << " drawable=" << renderer.display_width() << "x" << renderer.display_height()
                  << " render=" << renderer.last_width() << "x" << renderer.last_height()
                  << " quality=" << graphics_names[int(renderer.choice().quality)] << " scale=" << renderer.choice().scale
                      << " riderPosErr=" << std::scientific << std::setprecision(2) << pos_err
                      << " eyeErr=" << std::fixed << std::setprecision(4) << eye_err << "m"
                      << " saved=" << bmp_path << "\n";
        }
    }

    const bool ok = (max_pos_err < 1e-4) && (max_eye_err < 0.05);
    std::cout << "[VERIFY-FRAMING] " << (ok ? "PASS" : "FAIL")
              << " | maxRiderPosErr=" << std::scientific << std::setprecision(2) << max_pos_err
              << " maxEyeErr=" << std::fixed << std::setprecision(4) << max_eye_err << "m\n";
    return ok ? 0 : 1;
}

} // namespace forzero
