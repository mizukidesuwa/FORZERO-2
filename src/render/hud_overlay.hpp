#pragma once

#include "race/practice_session.hpp"
#include "race/time_trial.hpp"
#include "sim/bike_build.hpp"
#include "sim/params.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace forzero {

struct HudVertex {
    float x = 0.0f;
    float y = 0.0f;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct HudColor {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct HudRouteItem {
    std::string id;
    std::string name;
    int gates = 0;
    bool builtin = false;
    std::optional<double> pb_ms;
};

struct HudMapItem {
    std::string id;
    std::string label;
    int key_num = 1;
    bool active = false;
};

struct HudState {
    bool visible = true;
    std::string map_label;
    bool is_rain = false;
    RideMode ride_mode = RideMode::Standard;
    bool paused = false;
    bool muted = false;
    bool loading_map = false;
    std::string loading_target;

    double speed_kmh = 0.0;
    double energy01 = 1.0;
    bool sprinting = false;
    VehicleId vehicle = VehicleId::Bike;
    int gear = 0;
    double rpm = 1300.0;
    bool skill_active = false;
    std::string skill_label;
    bool boost_locked = false;

    BikeParts parts;
    BudgetClass budget_class = BudgetClass::Open;
    std::string paint_name = "TEAL";
    HudColor paint_swatch{0.161f, 0.455f, 0.427f, 1.0f};
    bool garage_open = false;
    int garage_tab = 0; // 0=PARTS, 1=TUNING, 2=AUDIO
    int garage_slot = 0;

    DrivingTuning tuning;
    int tuning_row = 0; // 0=PRESET, 1..4=params
    std::string tuning_preset_label = "BALANCED";

    float audio_volume = 0.85f;
    bool audio_use_custom = true;
    int custom_wav_count = 0;
    int audio_row = 0; // 0=VOL, 1=MUTE, 2=PACK, 3=PREVIEW, 4=RELOAD
    int audio_preview_slot = 0;

    bool routes_open = false;
    int route_cursor = 0;
    std::vector<HudRouteItem> route_items;

    bool maps_open = false;
    int map_cursor = 0;
    std::vector<HudMapItem> map_items;

    TrialPhase trial_phase = TrialPhase::FreeRide;
    std::string route_name;
    int gate_index = 1;
    int gate_total = 0;
    int workshop_gate_count = 0;
    int countdown_ticks = 0;
    double elapsed_ms = 0.0;
    std::optional<double> pb_ms;
    std::optional<double> last_split_delta_ms;
    std::optional<double> last_finish_delta_ms;
    double last_finish_ms = 0.0;
    bool last_new_pb = false;
    bool ghost_enabled = true;
    bool ghost_active = false;
    std::optional<double> ghost_gap_m;

    PracticePhase practice_phase = PracticePhase::Off;
    bool practice_is_section = false;
    double practice_lead_in_sec = 0.0;
    double practice_elapsed_ms = 0.0;
    PracticeSectionStats practice_stats;
    double practice_entry_offset_sec = 0.0;
    double practice_entry_lean_deg = 0.0;

    std::string toast_text;
};

class HudBuilder {
public:
    HudBuilder(int width, int height);

    void add_rect(float x, float y, float w, float h, HudColor c);
    void add_bar(float x, float y, float w, float h, float fill01, HudColor fg, HudColor bg);
    void add_text(float x, float y, float scale, const std::string& text, HudColor c);
    float measure_text(float scale, const std::string& text) const;

    const std::vector<HudVertex>& vertices() const { return verts_; }

private:
    float inv_w_ = 1.0f / 1280.0f;
    float inv_h_ = 1.0f / 720.0f;
    std::vector<HudVertex> verts_;

    void push_quad(float x0, float y0, float x1, float y1, HudColor c);
};

std::string format_race_time(double ms);
std::string format_delta_time(double delta_ms);

std::vector<HudVertex> build_game_hud(const HudState& state, int width, int height);

} // namespace forzero
