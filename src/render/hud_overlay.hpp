#pragma once

#include "core/touch_layout.hpp"
#include "core/audio_settings.hpp"
#include "race/journey_page.hpp"
#include "race/music_view.hpp"
#include "race/practice_session.hpp"
#include "race/time_trial.hpp"
#include "render/graphics.hpp"
#include "sim/bike_build.hpp"
#include "sim/params.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace forzero {

enum class SettingsPage { Root, Bindings, RideTools, Create, Community, Environment, Sizes, Graphics, Storage, Library, Guide, Honors, RideLog,
                          RouteCreation, Works, Controls, Interface, About, Shortcuts };
struct SectionEditor;
class SectionComparison;
class SceneStudio;
class Playback;
struct RiderSkin;
struct MeshPack;
class SkinStudio;
class VenueSession;
struct GarageState;
struct GaragePreview;
struct WorkCollection;
struct RouteEditor;
struct MedalTargets;
struct CityMap;
class BusRide;
class ActivitySession;
struct CourierGuide;
struct RideLinks;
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

struct HudMapItem {
    std::string id;
    std::string label;
    int key_num = 1;
    bool active = false;
    std::string progress;
    std::vector<Vec3> course;
    bool installed=true;
};

enum class UiAction {
    None,
    Menu,
    Back,
    Resume,
    Routes,
    Garage,
    Maps,
    Options, Bindings, Device, Bind, ResetBindings, Guide, RideTools, Create, Community,
    RouteCreation, DrawRoute, MyRoutes, StoryStudio, Works, SaveRoute,
    WorkType, WorkMap, WorkPage, WorkOpen, WorkRefresh,
    Controls, ControlsTab, Interface, About, GraphicsTab, GraphicsFocus, GraphicsDecrease, CompareEffect,
    ConfirmChoice, RestoreBinding, SelectMode,
    GuideTopic, GuideVisit, Shortcuts, VersionLink, RideNotices,
    Skins, Style, Friends, Playback, ChaseMoment, ReplaySegment, PlaybackCommand, PlaybackSeek, PlaybackRoute,
    Phone, Story, Challenges, Venue, JourneyPick, JourneyTurn, JourneyClose, PhoneDesktop, PhoneNotice, HideOffer,
    Activities, EventTab, EventChoice, EventOption, EventStart, EventRecover,
    CityMapOpen, CityMapCommand, CityFilters, CityFilterPick, BusCommand,
    Explore, ExploreFilter, ExploreSelect, ExploreStep, ExploreGuide, ExploreFold, ExploreRemember, ExploreRecall,
    ShowRideLinks, PickRideLink, RideLinksPage,
    Honors, HonorSelect, HonorStep, HonorVisit, HonorNotice, SpeedChallenge, RideLog, LogPage,
    Retry, ReturnToTrack, PerformanceExport,
    Leave,
    Quit,
    Camera,
    Mute, Sounds, SoundSlotPick, SoundDecision, SoundPanel, MusicMini,
    Environment, Weather, QuickRain, Hour, Minute, DayLength, WindSpeed, WindDirection, Gusts,
    Timeline, TimePreset,
    Mode,
    Detail,
    Traffic,
    TrafficHints,
    TouchStyle,
    TouchSide,
    Sizes, ButtonSize, StickSize, InstrumentSize, ResetSizes,
    Graphics, Quality, RenderScale, Fsr, FsrAlgorithm, FsrSharpness, FrameLimit, FrameGeneration, ResetGraphics,
    Fxaa, Shadows, Reflections, Occlusion, VolumeLight, Bloom, Scenery, AirMotes, ShowFps, Developer,
    SkyLighting, SurfaceResponse, Temporal, MotionFilter, PlaceDressing, TransferLighting,
    Library, MapCycle, MapImport, MapExport, MapEdit, MapNew, MapDelete, MapRide, MapPage, MapFocus,
    Storage, ProfileCycle, ProfileNew, Backup, Restore, StoryImport,
#ifdef __ANDROID__
    RepairContent,
#endif
    Bell,
    Fullscreen,
    Ghost,
    Rewind,
    Section, SectionSplit, SectionStart, SectionCompare, SectionPlay, SectionTrack, SectionHandle, SectionNudge, Spawn,
    Place,
    Undo,
    Start,
    Tab,
    Adjust,
    Page,
    Select,
    Budget,
    ShiftCog,
    GarageCommand, GarageView,
    EditorCommand,
    OpenEditor,
    SceneStudio, SceneTool, SceneGround,
    RoutePick, RouteCopy, RoutePaste,
    Direction,
    Laps,
    RouteDelete,
    RouteRename,
    ResultPage, ResultReference, ResultSegments,
    Reset,
    Unpause
};

struct UiButton {
    UiAction action = UiAction::None;
    int index = 0;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f; // normalized, independent of window pixel density
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

struct MenuEntry {
    UiAction action;
    std::string name, detail;
};

inline constexpr int guide_chapters=9;
UiAction guide_target(SettingsPage page,int topic);

constexpr bool menu_adjustable(UiAction action) {
    using A = UiAction;
    switch (action) {
    case A::Weather: case A::Hour: case A::Minute: case A::DayLength:
    case A::WindSpeed: case A::WindDirection: case A::Gusts: case A::Traffic:
    case A::WorkType: case A::WorkMap: case A::WorkPage:
    case A::MapCycle: case A::ProfileCycle: case A::Quality: case A::RenderScale: case A::Fsr: case A::FsrAlgorithm:
    case A::FsrSharpness: case A::FrameLimit:
    case A::Fxaa: case A::Shadows: case A::Reflections: case A::Occlusion: case A::Bloom: case A::Scenery:
    case A::ButtonSize: case A::StickSize: case A::InstrumentSize: return true;
    default: return false;
    }
}

// Computed pagination and scroll state emitted by read-only HUD layout.
// Callers apply it back to JourneyView after build_game_hud returns.
struct JourneyLayout {
    std::vector<int> sheets;
    HandsetScroll scroll{};
    int pages = 1;
    int sheet = 0;
    int focus = 0;
    bool reveal = false;
    bool has_scroll = false;
    bool valid = false;

    void apply_to(JourneyView& view) const {
        if (!valid) return;
        view.sheets = sheets;
        view.pages = pages;
        view.sheet = sheet;
        view.focus = focus;
        view.reveal = reveal;
        if (has_scroll) view.scroll = scroll;
    }
};

struct HudRide {
    bool visible = true;
    const MapWorldQuery* world = nullptr;
    std::string map_label;
    std::string map_id;
    Vec3 position{};
    double heading = 0.0;
    double grade = 0.0;
    double front_load = 0.0;
    double grip_load = 0.0;
    bool has_front_load = false;
    double speed_kmh = 0.0;
    bool sidewalk_load = false;
    double trip_km = 0.0;
    double energy01 = 1.0;
    bool sprinting = false;
    bool boost_available = true;
    bool drive_available = true;
    VehicleId vehicle = VehicleId::Bike;
    int gear = 0;
    double rpm = 1300.0;
    bool skill_active = false;
    std::string skill_label;
    bool boost_locked = false;
    RideMode mode = RideMode::Standard;
    bool paused = false;
    bool muted = false;
    bool loading_map = false;
    std::string loading_target;
    bool first_ride = false;
    std::string camera_label;
    double history_sec = 0.0;
    bool can_shift = false;
    bool can_travel = false;
    std::string toast_text;
    bool activity_toast = false;
    std::string_view save_notice;
};

struct HudInput {
    float pointer_x=-1, pointer_y=-1;
    UiButton pressed{};
    bool touch_ui = false;
    bool controller = false;
    bool touch_joystick = false;
    bool touch_swapped = false;
    bool touch_gas = false;
    bool touch_brake = false;
    bool touch_sprint = false;
    bool touching_stick = false;
    double stick_x = 0.0;
    double stick_y = 0.0;
    RideSizes sizes{};
    std::vector<MenuEntry> binding_rows;
    std::string_view waiting_for{};
    bool binding_pad=false;
    std::vector<std::pair<std::string, std::string>> key_names;

    std::string shortcut(const std::string& original, std::string_view fallback = {}) const {
        for (const auto& [base, key] : key_names)
            if (base == original) return key;
        return fallback.empty() ? original : std::string(fallback);
    }
};

struct HudEnvironment {
    static constexpr int presets[]{390,720,1080,1320};
    int preview_minute = -1;
    int live_traffic = 0;
    bool scheduled = false;
    bool is_rain = false;
    bool weather_locked = false;
    bool gusts = false;
    int clock_minute = 720;
    std::string weather_label;
    std::string clock_label;
    std::string cycle_label;
    std::string wind_speed;
    std::string wind_direction;
};

struct HudMenu {
    const struct Honors* honors=nullptr;
    const struct RideJournal* journal=nullptr;
    bool show_badge=false;
    std::string release;
    bool new_version=false, ride_notices=true;
    std::string_view chapter_lock;
    bool open = false;
    bool options_open = false;
    bool can_quit = true;
    bool fullscreen = false;
    SettingsPage section = SettingsPage::Root;
    int focus = 0;
    int detail = 0;
    float reveal = 1.0f;
    const CustomRoute* home_course = nullptr;
    std::optional<double> home_best;
    const MedalTargets* home_medals = nullptr;

    bool maps_open = false;
    int map_cursor = 0;
    std::span<const HudMapItem> map_items;
    bool photos=false;

    std::string current_profile;
    std::string next_profile;
    std::string local_name, local_version, local_count;
    const CustomRoute* local_preview=nullptr;
    const WorkCollection* works=nullptr;
    int local_sites=0;
    bool discard_gates=false;
    bool local_delete=false, local_enabled=false;
    bool transfer_busy = false;

    GraphicsSettings graphics{};
    RenderChoice actual_graphics{};
    int graphics_tab=0, controls_tab=0;
    UiAction pending_confirmation=UiAction::None;
    bool confirm_selected=false,compare_after=true;
    bool generation_available=false, generation_caution=false;
    bool temporal_available=false, fsr_available=true, fsr31_available=false, fsr31_active=false;
    bool transfer_active=false;
    std::string_view transfer_reason,place_reason,temporal_reason;
    int world_width = 0;
    int world_height = 0;
    int frame_rate = 0;
    std::string gpu_label;
    double frame_ms = 0.0;
    int resident_mib = 0;
    int main_draws = 0;
    int main_triangles = 0;
};

enum class SoundPrompt { None, Reset, Replace, Remove, Pack, PackSlot };
enum SoundPackRow { PackAll=11+bus_count, PackOne, PackExport, MapMusic, MapAmbient, SoundRows };

struct HudGarage {
    bool open = false;
    bool from_challenge = false;
    const GarageState* state = nullptr;
    GaragePreview* preview = nullptr;
    int tab = 0;  // 0=PARTS, 1=TUNING, 2=AUDIO
    int slot = 0;

    BikeParts parts;
    BudgetClass budget_class = BudgetClass::Open;
    std::string paint_name = "TEAL";
    HudColor paint_swatch{0.161f, 0.455f, 0.427f, 1.0f};

    DrivingTuning tuning;
    int tuning_row = 0;  // 0=PRESET, 1..4=params
    std::string tuning_preset_label = "BALANCED";

    float audio_volume = 1.0f;
    bool audio_use_custom = true;
    int custom_wav_count = 0;
    int audio_row = 0;
    int audio_preview_slot = 0, audio_scope = 0;
    AudioSettings audio_mix;
    bool sound_only = false, sound_confirm = false, audio_active = false;
    SoundPrompt sound_prompt = SoundPrompt::None;
    std::array<SoundSource,SoundCount> sources{};
    SlotSetting effective_sound{};
};

struct HudRace {
    const SpeedResult* speed_result = nullptr;
    std::string speed_status;
    bool speed_failed=false;
    bool routes_open = false;
    bool my_routes = false;
    bool workshop_available = false;
    bool draft_available = false;
    const RouteEditor* editor = nullptr;
    const SceneStudio* studio = nullptr;
    Vec3 studio_marker{};
    const CustomRoute* route_preview = nullptr;
    const MedalTargets* medals = nullptr;
    const std::vector<RouteGate>* gates = nullptr;
    const std::vector<MapWorldQuery::RoadLine>* course_roads = nullptr;
    bool can_reverse = false;
    bool can_repeat = false;
    bool choosing_route = false, room_route = false;
    int lap = 1;
    int laps = 1;
    bool reverse = false;
    bool confirm_delete = false;
    bool renaming_route = false;
    std::string route_input;
    std::optional<BuildAdvice> advice;
    const RunRecord* result = nullptr;
    int split_page = 0;
    int route_cursor = 0;
    std::span<const RouteLibraryEntry> route_items;

    TrialPhase phase = TrialPhase::FreeRide;
    std::string route_name;
    int gate_index = 1;
    GateMiss gate_miss=GateMiss::None;
    int first_timed_gate = 1;
    int gate_total = 0;
    int discoveries = 0;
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
    int traffic = 1;
    bool traffic_hints = true;
};

struct HudPractice {
    const SectionEditor* trim = nullptr;
    const PracticeSession* history = nullptr;
    bool from_result = false;
    const SectionEditor* result_sections = nullptr;
    PracticePhase phase = PracticePhase::Off;
    bool is_section = false;
    bool testing_kit = false;
    int original_cost = 0;
    const SectionComparison* comparison = nullptr;
    int result_focus = 0;
    double section_distance = 0.0;
    double lead_in_sec = 0.0;
    double elapsed_ms = 0.0;
    PracticeSectionStats stats;
    double entry_offset_sec = 0.0;
    double entry_lean_deg = 0.0;
};

struct HudEvents {
    std::string unavailable;
    const struct ExplorationMap* survey = nullptr;
    const class Exploration* exploration = nullptr;
    std::string collection,awards;
    const CityMap* city_map = nullptr;
    const RideLinks* links = nullptr;
    const BusRide* bus = nullptr;
    const ActivitySession* active = nullptr;
    const CourierGuide* navigation = nullptr;
    std::string_view guide_status, guide_hint;
    const ActivityProgress* progress = nullptr;
    std::string destination_name;
    const std::vector<Vec3>* guide_path = nullptr;
    std::optional<Vec3> marker;
    std::vector<Vec3> peer_points;
    bool can_navigate = false;
    bool record_roads = false;
    bool panel_open = false;
    bool choose_next_stop = false;
    bool pursuit_replay = false;
    bool team = false;
    bool team_unranked = false;
    bool strong = false;
    int tab = 0;
    int team_size = 3;
    int difficulty = 0;
    int team_rank = 0;
    std::span<const int> gate_ranks{};
    bool timed_replay=false;
    int team_wins = 0;
    double pace_ms=0;
    bool pace_personal=false,pace_has_record=false;
    std::string title;
    std::string note;
    double wake = 0.0;
    double burst = 0.0;
};

struct HudJourney {
    const JourneyView* view = nullptr;
    const Playback* playback = nullptr;
    bool playback_route=false;
    const SkinStudio* skin_studio = nullptr;
    const RiderSkin* skin_preview = nullptr;
    const MeshPack* skin_vehicle = nullptr;
    Vec3 skin_grip{0.43, 1.052, 0.238};
    bool skin_page = false;
    bool online_race = false;
    std::string room_status;
    bool district_chase = false;
    int room_cap = -1;
    const VenueSession* arcade = nullptr;
    std::string venue_prompt;
    std::string story_hint;
    std::string challenge_result;
    bool isolated = false;
    bool phone_available = false;
    bool handset = false;
    int unread = 0;
};

struct HudState {
    HudRide ride;
    HudInput input;
    HudEnvironment env;
    HudMenu menu;
    HudGarage garage;
    HudRace race;
    HudPractice practice;
    HudEvents events;
    HudJourney journey;
    MusicView music;

    std::string shortcut(const std::string& original, std::string_view fallback = {}) const {
        return input.shortcut(original, fallback);
    }
};

std::vector<MenuEntry> ride_menu(const HudState& s);
std::string format_race_time(double ms);
std::string format_delta_time(double delta_ms);

// Fractions relative to the usable width and height. Only panel backgrounds
// extend here. Text, icons and hit targets remain inside the safe rectangle.
struct HudMargins { float left = 0, top = 0, right = 0, bottom = 0; };
void build_game_hud_into(const HudState& state, int width, int height,std::vector<HudVertex>& vertices,
                         std::vector<UiButton>* buttons = nullptr,HudMargins margins = {},
                         JourneyLayout* out_journey_layout = nullptr);
std::vector<HudVertex> build_game_hud(const HudState& state, int width, int height,
                                      std::vector<UiButton>* buttons = nullptr,
                                      HudMargins margins = {},
                                      JourneyLayout* out_journey_layout = nullptr);

} // namespace forzero
