#include "app/client_checks.hpp"
#include "core/json.hpp"
#include "platform/audio_engine.hpp"
#include "platform/memory_stats.hpp"
#include "race/player_profile.hpp"
#include "race/practice_session.hpp"
#include "race/route_store.hpp"
#include "render/ride_transform.hpp"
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
#include <sstream>
#include <thread>

namespace forzero {
namespace fs=std::filesystem;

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

int CheckSession::time_trial() const {
    auto& world=*active_world;
    const std::string weather_str = is_rain ? "rain" : "day";
    const WeatherParams& weather = params.weather_for(weather_str);
    std::cout << "=== P4 VERIFICATION START (map=" << world.campus()
              << " weather=" << weather_str << " " << init_w << "x" << init_h << ") ===\n";

    // 1. Bike build parity vs params.json stock_bike
    const BikeTuning rebuilt = build_vehicle_tuning(VehicleId::Bike, BikeParts{}, params.cornering.landing_stability_cap);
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
    const BikeTuning neutral_tuned = build_tuned_vehicle(VehicleId::Bike, BikeParts{}, DrivingTuning{}, params.cornering.landing_stability_cap);
    check_eq("neutral.road_speed", neutral_tuned.road_speed, ref.road_speed);
    check_eq("neutral.road_grip", neutral_tuned.road_grip, ref.road_grip);
    check_eq("neutral.brake_power", neutral_tuned.brake_power, ref.brake_power);
    check_eq("neutral.steer_scale", neutral_tuned.steer_scale, ref.steer_scale);
    check_eq("neutral.force", neutral_tuned.force, ref.force);
    std::cout << "[PASS] Driving tuning parity: neutral tuning is bit-exact P0 stock\n";

    // 2. Budget validation checks
    const auto presets = vehicle_presets(VehicleId::Bike);
    const BikeParts& stock_parts = presets[0].parts;
    const BikeParts& budget400_parts = presets[1].parts;
    const BikeParts& aero_parts = presets[4].parts;
    BikeParts illegal_parts; illegal_parts.tyres = "glue";
    const auto s400 = summarize_budget(VehicleId::Bike, budget400_parts, BudgetClass::Cap400);
    const auto s_over = summarize_budget(VehicleId::Bike, aero_parts, BudgetClass::Cap400);
    const auto s_ill = summarize_budget(VehicleId::Bike, illegal_parts, BudgetClass::Open);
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
        r.bike = build_tuned_vehicle(VehicleId::Bike, p, tun, params.cornering.landing_stability_cap);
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
    const BikeTuning bt_rain = build_tuned_vehicle(VehicleId::Bike, stock_parts, tun_rain, params.cornering.landing_stability_cap);
    const BikeTuning bt_speed = build_tuned_vehicle(VehicleId::Bike, stock_parts, tun_speed, params.cornering.landing_stability_cap);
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
    RouteStore route_store(save_dir);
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
    auto listed_routes = route_store.list_routes(world, params, BudgetClass::Open, weather_str, VehicleId::Bike);
    if (listed_routes.size() != 3) {
        throw std::runtime_error("Expected 3 routes in library (starter + 2 custom), got " + std::to_string(listed_routes.size()));
    }
    if (!route_store.delete_route(world.campus(), custom2_id)) {
        throw std::runtime_error("Failed to delete custom-2");
    }
    if (route_store.delete_route(world.campus(), listed_routes.front().route.id)) {
        throw std::runtime_error("Built-in starter route must not be deletable");
    }
    listed_routes = route_store.list_routes(world, params, BudgetClass::Open, weather_str, VehicleId::Bike);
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
        hs.ride.map_label = short_map_label(world.campus());
        hs.env.is_rain = is_rain;
        hs.ride.speed_kmh = rider.speed * 3.6;
        hs.ride.energy01 = rider.energy;
        hs.ride.sprinting = rider.sprinting;
        hs.garage.parts = (tt.phase() == TrialPhase::Racing || tt.phase() == TrialPhase::Finished) ? tt.active_parts() : stock_parts;
        if (garage_open) hs.garage.parts = aero_parts;
        hs.garage.budget_class = garage_open ? BudgetClass::Cap700 : BudgetClass::Open;
        hs.garage.paint_name = bp.name;
        hs.garage.paint_swatch = {bp.r, bp.g, bp.b, 1.0f};
        hs.garage.open = garage_open;
        hs.garage.tab = garage_tab;
        hs.garage.slot = 5;
        hs.garage.tuning = tun;
        hs.garage.tuning_row = 1;
        hs.garage.tuning_preset_label = detect_tuning_preset_label(tun);
        hs.garage.audio_volume = 0.85f;
        hs.garage.audio_use_custom = true;
        hs.garage.custom_wav_count = loaded_wavs;
        hs.garage.audio_row = 2;
        hs.garage.audio_preview_slot = 0;
        hs.race.routes_open = routes_open;
        hs.race.route_cursor = 1;
        std::vector<RouteLibraryEntry> entries;
        if (routes_open) {
            entries = route_store.list_routes(world, params, BudgetClass::Open, weather_str, VehicleId::Bike);
            hs.race.route_cursor = std::min(hs.race.route_cursor,int(entries.size())-1);
            hs.race.route_preview = &entries.at(hs.race.route_cursor).route;
            hs.race.route_items = entries;
        }
        hs.race.phase = tt.phase();
        hs.race.route_name = tt.active_route().name;
        hs.race.gate_index = tt.next_gate();
        hs.race.first_timed_gate = tt.active_route().first_timed_gate();
        hs.race.gate_total = tt.active_route().timed_gate_count();
        hs.race.workshop_gate_count = static_cast<int>(tt.workshop_gates().size());
        hs.race.countdown_ticks = tt.countdown_ticks();
        hs.race.elapsed_ms = tt.elapsed_ms();
        if (tt.pb_record().has_value()) hs.race.pb_ms = tt.pb_record()->time_ms;
        hs.race.last_split_delta_ms = tt.last_split_delta_ms();
        hs.race.last_finish_delta_ms = tt.last_finish_delta_ms();
        hs.race.last_finish_ms = tt.last_finish_ms();
        hs.race.last_new_pb = tt.last_was_new_pb();
        hs.race.ghost_enabled = true;
        hs.race.ghost_active = ghost.has_value();
        hs.race.ghost_gap_m = tt.ghost_gap_meters(rider, world);
        hs.ride.toast_text = toast;

        const auto hud = build_game_hud(hs, pw, ph);
        const bool ws_mode = (tt.phase() == TrialPhase::Workshop);
        const std::vector<RouteGate>& gate_list = ws_mode ? tt.workshop_gates() : tt.active_route().gates;
        const std::string cap = (!capture_dir.empty() && !bmp_name.empty())
            ? (fs::path(capture_dir) / bmp_name).string()
            : "";
        renderer.render_frame({
            .cam = &cam, .rider = &rider,
            .weather = is_rain ? WeatherKind::Rain : WeatherKind::Day,
            .time_sec = sim_t, .capture_bmp_path = cap,
            .bike_paint_rgb = apply_paint ? paint_rgb : nullptr,
            .ghost = ghost.has_value() ? &(*ghost) : nullptr,
            .gates = gate_list.empty() ? nullptr : &gate_list,
            .active_gate_index = ws_mode ? -1 : tt.next_gate(),
            .workshop_mode = ws_mode,
            .hud_verts = &hud,
        });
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
    const auto reloaded_route = route_store.load_route(tt.active_route().campus, tt.active_route().id);
    const auto reloaded_rec = route_store.load_best(tt.active_route(), BudgetClass::Open, weather_str, VehicleId::Bike);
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
    prof.sizes={85,185,105};
    prof.graphics={GraphicsMode::Standard,85,90};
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
        !prof2.touch_joystick || !prof2.touch_swapped || prof2.sizes!=prof.sizes || prof2.graphics!=prof.graphics ||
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

int CheckSession::practice() const {
    auto& world=*active_world;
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
        hs.ride.map_label = short_map_label(world.campus());
        hs.env.is_rain = is_rain;
        hs.ride.mode = mode;
        hs.ride.speed_kmh = rider.speed * 3.6;
        hs.ride.energy01 = rider.energy;
        hs.ride.sprinting = rider.sprinting;
        hs.garage.parts = stock_parts;
        hs.garage.budget_class = BudgetClass::Open;
        hs.race.ghost_enabled = true;
        hs.race.ghost_active = ghost.has_value();
        hs.race.ghost_gap_m = practice.practice_ghost_gap_m(rider, world);
        hs.practice.phase = practice.phase();
        hs.practice.is_section = practice.is_section_drill();
        hs.practice.lead_in_sec = practice.lead_in_remaining_sec();
        hs.practice.elapsed_ms = practice.elapsed_ms();
        hs.practice.stats = practice.stats();
        hs.practice.entry_offset_sec = practice.entry_section_sec();
        hs.practice.entry_lean_deg = rider.lean * (180.0 / kPi);
        hs.ride.toast_text = toast;

        const auto hud = build_game_hud(hs, pw, ph);
        const auto& pgates = practice.practice_gates();
        const std::string cap = (!capture_dir.empty() && !bmp_name.empty())
            ? (fs::path(capture_dir) / bmp_name).string()
            : "";
        renderer.render_frame({
            .cam = &cam, .rider = &rider,
            .weather = is_rain ? WeatherKind::Rain : WeatherKind::Day,
            .time_sec = sim_t, .capture_bmp_path = cap,
            .ghost = ghost.has_value() ? &(*ghost) : nullptr,
            .gates = pgates.empty() ? nullptr : &pgates,
            .active_gate_index = 0,
            .hud_verts = &hud,
        });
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

int CheckSession::trail() const {
    auto& world=*active_world;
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
        hs.ride.visible = true;
        hs.ride.map_label = short_map_label(world.campus());
        hs.env.is_rain = is_rain;
        hs.ride.mode = RideMode::Advanced;
        hs.ride.vehicle = r.vehicle;
        hs.ride.gear = r.gear;
        hs.ride.rpm = r.rpm;
        hs.ride.skill_active = !r.skill.empty();
        hs.ride.skill_label = (r.skill == "rocket") ? "ROCKET" : "BOOST";
        hs.ride.boost_locked = r.boost_locked;
        hs.ride.speed_kmh = r.speed * 3.6;
        hs.ride.energy01 = r.energy;
        hs.garage.parts = parts;
        hs.garage.budget_class = bcls;
        hs.garage.open = garage_open;
        hs.garage.tab = 0;
        hs.garage.slot = 0;
        if (tt) {
            hs.race.phase = tt->phase();
            hs.race.route_name = tt->active_route().name;
            hs.race.gate_index = tt->next_gate();
            hs.race.first_timed_gate = tt->active_route().first_timed_gate();
            hs.race.gate_total = tt->active_route().timed_gate_count();
            hs.race.elapsed_ms = tt->elapsed_ms();
            if (tt->pb_record().has_value()) hs.race.pb_ms = tt->pb_record()->time_ms;
            hs.race.ghost_enabled = true;
            hs.race.ghost_active = (ghost != nullptr);
            hs.race.ghost_gap_m = tt->ghost_gap_meters(r, world);
        }
        if (pr) {
            hs.practice.phase = pr->phase();
            hs.practice.is_section = pr->is_section_drill();
            hs.practice.lead_in_sec = pr->lead_in_remaining_sec();
            hs.practice.elapsed_ms = pr->elapsed_ms();
            hs.practice.stats = pr->stats();
            hs.practice.entry_offset_sec = pr->entry_section_sec();
            if (const auto* atk = pr->anchored_takeover_tick()) {
                hs.practice.entry_lean_deg = atk->lean * (180.0 / kPi);
            }
        }
        hs.ride.toast_text = toast;
        const auto hud = build_game_hud(hs, pix_w, pix_h);
        const std::string out_path = capture_dir.empty() ? "" : (fs::path(capture_dir) / fname).string();
        renderer.render_frame({
            .cam = &cam, .rider = &r,
            .weather = is_rain ? WeatherKind::Rain : WeatherKind::Day,
            .time_sec = time_sec, .capture_bmp_path = out_path,
            .ghost = ghost, .gates = gates, .active_gate_index = active_gate,
            .hud_verts = &hud,
        });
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
    const RouteStore trail_store(save_dir);
    const std::string trail_rec = trail_store.record_path(dam_route, BudgetClass::Open, is_rain ? "rain" : "day", VehicleId::Trail);
    const std::string bike_rec = trail_store.record_path(dam_route, BudgetClass::Open, is_rain ? "rain" : "day", VehicleId::Bike);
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

} // namespace forzero
