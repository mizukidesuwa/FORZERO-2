#pragma once

#include "app/ride_events.hpp"
#include "online/friends.hpp"
#include "race/playback.hpp"
#include "race/career.hpp"
#include "race/phone.hpp"
#include "race/venues.hpp"
#include "race/arcade.hpp"
#include "race/story_workshop.hpp"
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace forzero {

struct JourneySetup {
    VehicleId vehicle = VehicleId::Bike;
    BikeParts parts;
    BudgetClass budget = BudgetClass::Open;
    bool rain = false;
    int density = 0;
    DrivingTuning tuning;
};

struct JourneyIntent {
    struct ChallengeStart {
        CustomRoute route;
        VehicleId vehicle = VehicleId::Bike;
        BikeParts parts;
        BudgetClass budget = BudgetClass::Open;
        bool rain = false;
        int traffic = 0;
        DrivingTuning tuning;
        std::string record_key;
        int countdown = 360;
    };
    struct Relocate {
        Vec3 pos{};
        double heading = 0;
        bool snap_elevation = false;
        bool resume_bus = false;
    };
    struct FileOp {
        enum Kind { None, OpenSkin, SaveSkin, SaveSkinText, OpenPlayback, OpenLegacyRide, SavePlayback,
                    OpenChallenge, SaveChallenge, ShareChallenge };
        Kind kind = None;
        std::filesystem::path source;
    };

    bool screen_changed = false;
    bool invalidate_nav = false;
    bool dismiss_ui = false;
    bool unpause = false;
    bool reset_camera = false;
    bool clear_practice = false;
    bool reset_traffic = false;
    bool clear_navigation = false;
    bool load_editor = false;
    bool leave_activity = false;
    bool play_ping = false;
    bool toggle_garage = false;
    int route_focus = -1;
    bool toggle_vehicle = false;
    bool reopen_room = false;
    bool board_bus = false;
    bool install_story = false;
    bool render_skin_sheet = false;
    bool cancel_map_load = false;
    bool enter_free_ride = false;
    bool open_city_map = false;
    bool map_story_pin = false;
    std::optional<Vec3> map_focus;
    std::optional<bool> set_rain;
    std::optional<RideMode> set_ride_mode;
    std::optional<JourneySetup> restore_setup;
    std::optional<ChallengeStart> start_challenge;
    std::optional<Relocate> relocate;
    std::optional<BudgetComparison> garage_rival;
    FileOp file_op;
    std::string switch_map;
    std::string start_story_courier;
    std::string navigate_venue_id;
    std::string toast;
    std::vector<bool> arcade_cues;
};

struct Journey {
    enum Screen { Closed, Handset, Places, Shop, Challenge, Workshop, Skins, Room, PlaybackMenu, Music };
    using Setup = JourneySetup;

    struct PickInput {
        const BudgetContext& budget;
        const Rider& rider;
        Setup current_setup;
        BudgetClass applied_budget = BudgetClass::Open;
        double spawn_y = 0;
        std::string save_root;
        std::function<std::string()> read_clipboard;
        std::function<bool(const std::string&)> write_clipboard;
        FriendsRoom::Maps map_catalog;
    };

    struct FrameInput {
        const BudgetContext& budget;
        const Rider& rider;
        Setup current_setup;
        RideMode ride_mode = RideMode::Standard;
        bool free_ride = false;
        bool map_loading = false;
        bool map_load_cancelled = false;
        bool window_hidden = false;
        double frame_dt = 0;
        TimeTrialSession& time_trial;
        bool activity_ended = false;
        bool activity_delivered = false;
        double activity_elapsed_ms = 0;
        std::function<BudgetContext()> on_map_loaded_refresh_routes;
    };

    SkinStudio skins;
    FriendsRoom friends;
    Playback playback;
    bool manual_available=false;
    bool online_race = false, seeking = false;
    RideMode online_prior_mode = RideMode::Standard;
    int64_t seek_id = 0;
    Screen screen = Closed;
    struct ReturnPoint {
        Screen screen;
        int focus, sheet;
        bool key_focus;
        HandsetScroll scroll;
    };
    std::optional<ReturnPoint> garage_origin;
    JourneyView view;
    VenueSession venues;
    bool offer_hidden = false;
    Phone phone;
    StoryWorkshop story;
    ActivityProgress story_progress;
    BudgetChallenges budget;
    std::string phone_file, result, last_alert;
    bool story_map = false;
    bool writable = false, returning = false, pending_story = false, pending_dialog = false;
    double save_clock = 0, free_minute = 0;
    std::optional<bool> original_weather;
    std::optional<Setup> prior;

    bool load(const std::string& dir);
    bool save();
    bool open() const { return screen != Closed; }
    void show(Screen next);
    void refresh(const BudgetContext& ctx, const Rider& rider);
    void decorate(HudState& s, const MapWorldQuery& world, const Rider& r, const RideEvents& e);

    // Cross-track contract with read-only build_game_hud layout output.
    void sync_layout(int sheets, int pages, int sheet, int reveal) {
        view.pages = std::max(1, pages);
        view.sheet = std::clamp(sheet, 0, view.pages - 1);
        view.reveal = reveal != 0;
        if (sheets >= 0 && int(view.sheets.size()) != sheets)
            view.sheets.assign(std::size_t(sheets), view.sheet);
    }
    void sync_layout(std::span<const int> row_sheets, int pages, int sheet, bool reveal,
                     const HandsetScroll* scroll = nullptr) {
        view.sheets.assign(row_sheets.begin(), row_sheets.end());
        view.pages = std::max(1, pages);
        view.sheet = std::clamp(sheet, 0, view.pages - 1);
        view.reveal = reveal;
        if (scroll) view.scroll = *scroll;
    }

    JourneyIntent suspend_day();
    JourneyIntent end_challenge();
    JourneyIntent stage_challenge(const BudgetLaunch& launch, const Setup& current,
                                  const BudgetContext& ctx, const Rider& rider, int countdown = 360);
    JourneyIntent close_shop(const BudgetContext& ctx, const Rider& rider);
    JourneyIntent handle_phone(const std::string& command, std::string_view story_place,
                               const BudgetContext& ctx, const Rider& rider, bool current_rain);
    JourneyIntent settle_story(const std::string& status, double ms,
                               const BudgetContext& ctx, const Rider& rider);
    JourneyIntent open_workshop(const BudgetContext& ctx, const Rider& rider);
    JourneyIntent open_garage(const BudgetContext& ctx, const Rider& rider, int focus);
    void return_from_garage(const BudgetContext& ctx, const Rider& rider);
    void restore_view(ReturnPoint origin, const BudgetContext& ctx, const Rider& rider);
    JourneyIntent pick(int index, const PickInput& in);
    JourneyIntent update_frame(const FrameInput& in);

private:
    void save_day_into(JourneyIntent& intent);
    void transition(Screen next, const BudgetContext& ctx, const Rider& rider, JourneyIntent& intent);
    void suspend_day_into(JourneyIntent& intent);
    void end_challenge_into(JourneyIntent& intent);
    void stage_challenge_into(const BudgetLaunch& launch, const Setup& current,
                              const BudgetContext& ctx, const Rider& rider, int countdown,
                              JourneyIntent& intent);
    void apply_venue_into(const VenueOutcome& outcome, const BudgetContext& ctx,
                          const Rider& rider, bool allow_ping, JourneyIntent& intent);
    void handle_phone_into(const std::string& command, std::string_view story_place,
                           const BudgetContext& ctx, const Rider& rider, bool current_rain,
                           JourneyIntent& intent);
    void settle_story_into(const std::string& status, double ms,
                           const BudgetContext& ctx, const Rider& rider, JourneyIntent& intent);
    void start_story_into(const BudgetContext& ctx, const Rider& rider,
                          BudgetClass applied_budget, const Setup& current_setup,
                          JourneyIntent& intent);
    void pick_studio_into(const std::string& id, const PickInput& in, JourneyIntent& intent);
};

} // namespace forzero
