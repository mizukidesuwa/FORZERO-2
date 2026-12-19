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

struct JourneyView;
class Playback;
struct RiderSkin;
struct MeshPack;
class SkinStudio;
class VenueSession;
struct GarageState;
struct RouteEditor;
struct MedalTargets;
struct CityMap;
class BusRide;
class ActivitySession;
struct ActivityProgress;

struct HudVertex {
    float x = 0.0f;
    float y = 0.0f;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
    float u = 0.001f, v = 0.001f;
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

enum class UiAction {
    None,
    Menu,
    Back,
    Resume,
    Routes,
    Garage,
    Maps,
    Options,
    Skins, Style, Friends, Playback, PlaybackCommand, PlaybackSeek,
    Phone, Story, Challenges, Venue, JourneyPick, JourneyTurn, JourneyClose,
    Activities, EventTab, EventChoice, EventOption, EventStart, EventRecover,
    CityMapOpen, CityMapCommand, BusCommand,
    Retry,
    Leave,
    Quit,
    Camera,
    Mute,
    Weather,
    Mode,
    Detail,
    Traffic,
    TrafficHints,
    TouchStyle,
    TouchSide,
    Bell,
    Fullscreen,
    Ghost,
    Rewind,
    Section,
    Place,
    Undo,
    Start,
    Tab,
    Adjust,
    Page,
    Select,
    Budget,
    ShiftCog,
    GarageCommand,
    EditorCommand,
    OpenEditor,
    RoutePick,
    Direction,
    Laps,
    RouteDelete,
    RouteRename,
    ResultPage,
    Reset,
    Unpause
};
struct UiButton {
    UiAction action;
    int index;
    float x, y, w, h; // normalized, independent of window pixel density
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};
struct MenuEntry {
    UiAction action;
    std::string name, detail;
};

struct HudState {
    JourneyView* journey = nullptr;
    const Playback* playback=nullptr;
    const SkinStudio* skin_studio=nullptr;
    const RiderSkin* skin_preview=nullptr;
    const MeshPack* skin_vehicle=nullptr;
    Vec3 skin_grip{.43,1.052,.238};
    bool skin_page=false, online_race=false;
    std::string room_status;
    bool district_chase=false;
    int room_cap=-1;
    const VenueSession* arcade = nullptr;
    std::string venue_prompt, story_hint, challenge_result;
    bool isolated = false, phone_available = false;
    int unread = 0;
    const CityMap* city_map = nullptr;
    const BusRide* bus = nullptr;
    const ActivitySession* event = nullptr;
    const ActivitySession* navigation = nullptr;
    std::string destination_name;
    const ActivityProgress* progress = nullptr;
    const std::vector<Vec3>* guide_path = nullptr;
    std::optional<Vec3> marker;
    std::vector<Vec3> peer_points;
    bool can_navigate = false, team_unranked = false;
    bool activities = false, team = false, strong = false;
    int event_tab = 0, team_size = 3, difficulty = 0, team_rank = 0, team_wins = 0;
    std::string event_title, event_note;
    double wake = 0, burst = 0;
    bool menu_open = false;
    bool options_open = false;
    int focus = 0;
    int detail = 0;
    bool fullscreen = false;
    float reveal = 1.f;
    std::string weather_label;
    std::string camera_label;
    const MapWorldQuery* world = nullptr;
    Vec3 position{};
    double heading = 0.0;
    double grade = 0.0;
    double front_load = 0.0;
    double grip_load = 0.0;
    bool has_front_load = false;
    bool touch_ui = false;
    bool touch_joystick = false, touch_swapped = false;
    bool touch_gas = false, touch_brake = false, touch_sprint = false;
    bool touching_stick = false;
    double stick_x = 0, stick_y = 0;
    const std::vector<RouteGate>* gates = nullptr;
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
    bool can_shift = false;
    bool garage_open = false;
    const GarageState* garage_state = nullptr;
    int garage_tab = 0; // 0=PARTS, 1=TUNING, 2=AUDIO
    int garage_slot = 0;

    DrivingTuning tuning;
    int tuning_row = 0; // 0=PRESET, 1..4=params
    std::string tuning_preset_label = "BALANCED";

    float audio_volume = 1.f;
    bool audio_use_custom = true;
    int custom_wav_count = 0;
    int audio_row = 0; // 0=VOL, 1=MUTE, 2=PACK, 3=PREVIEW, 4=RELOAD
    int audio_preview_slot = 0;

    bool routes_open = false;
    bool workshop_available = false;
    bool draft_available = false;
    const RouteEditor* editor = nullptr;
    const CustomRoute* route_preview = nullptr;
    const MedalTargets* medals = nullptr;
    bool can_reverse = false, can_repeat = false;
    int lap = 1, laps = 1;
    bool reverse = false;
    const std::vector<MapWorldQuery::RoadLine>* course_roads = nullptr;
    bool confirm_delete = false, renaming_route = false;
    std::string route_input;
    std::optional<BuildAdvice> advice;
    const RunRecord* result = nullptr;
    int split_page = 0;
    int route_cursor = 0;
    std::vector<HudRouteItem> route_items;

    bool maps_open = false;
    int map_cursor = 0;
    std::vector<HudMapItem> map_items;

    TrialPhase trial_phase = TrialPhase::FreeRide;
    std::string route_name;
    int gate_index = 1;
    int first_timed_gate = 1;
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
    int traffic = 1;
    bool traffic_hints = true;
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

std::vector<MenuEntry> ride_menu(const HudState& s);
std::string format_race_time(double ms);
std::string format_delta_time(double delta_ms);

std::vector<HudVertex> build_game_hud(const HudState& state, int width, int height,
                                      std::vector<UiButton>* buttons = nullptr);

} // namespace forzero
