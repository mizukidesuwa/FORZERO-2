#include "render/hud_canvas.hpp"
#include "render/hud_overlay.hpp"

#include "app/garage.hpp"
#include "race/activities.hpp"
#include "world/bus_ride.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace forzero {

std::string format_race_time(double ms) {
    const int t = static_cast<int>(std::llround(std::max(0., ms)));
    return hud::fmt("%02d:%02d.%03d", t / 60000, t / 1000 % 60, t % 1000);
}

std::string format_delta_time(double ms) {
    return hud::fmt("%+.3f s", ms * .001);
}

void build_game_hud_into(const HudState& s, int width, int height,std::vector<HudVertex>& vertices,
                         std::vector<UiButton>* buttons,HudMargins margins,
                         JourneyLayout* out_journey_layout) {
    using namespace hud;
    vertices.clear();
    if (buttons) buttons->clear();
    if (out_journey_layout) *out_journey_layout = {};
    if (!s.ride.visible || width <= 0 || height <= 0) return;

    Canvas c(width, height, buttons,vertices);
    c.margins = margins;
    float ride_notice_y = 0, notice_width = c.w - 32;

    if(s.menu.maps_open && !s.menu.map_items.empty()) draw_travel(c,s);
    else if (s.practice.trim) draw_section_editor(c, s);
    else if (s.race.studio) draw_scene_studio(c, s);
    else if (s.journey.playback) draw_playback(c, s);
    else if (s.journey.view) draw_journey(c, s, out_journey_layout);
    else if (s.events.city_map) draw_city_map(c, s);
    else if (s.events.panel_open) draw_activity_panel(c, s);
    else if (s.events.bus && (s.events.bus->choosing() || (s.events.bus->active() && !s.menu.open && !s.ride.paused)))
        draw_bus_ride(c, s);
    else if (s.race.editor) draw_route_editor(c, s);
    else if (s.race.routes_open && (s.race.route_preview || s.race.my_routes)) draw_route_library(c, s);
    else if (s.garage.open && s.garage.tab == 0) draw_garage_parts(c, s);
    else if (s.menu.maps_open || s.race.routes_open || s.garage.open) draw_drawer(c, s);
    else if (s.menu.open && s.menu.section==SettingsPage::Honors && s.menu.honors) draw_honors(c,s);
    else if (s.menu.open && s.menu.section==SettingsPage::RideLog && s.menu.journal) draw_ride_log(c,s);
    else if (s.menu.open && s.menu.section == SettingsPage::Shortcuts) draw_ride_guide(c, s);
    else if (s.menu.open && (s.menu.section==SettingsPage::Guide || s.menu.section==SettingsPage::About))
        draw_guide_book(c,s);
    else if (s.menu.open && s.menu.section == SettingsPage::Sizes) draw_sizes_preview(c, s, width, height);
    else if (s.menu.open) draw_menu(c, s);
    else if (s.practice.phase == PracticePhase::SectionFinished && !s.ride.paused) draw_section_result(c, s);
    else if (s.race.result && !s.ride.paused) draw_trial_result(c, s);
    else {
        if (s.events.active && !s.events.active->running()) draw_event_result(c, s);
        else {
            const float unit = s.input.sizes.scale(width, height);
            c.w = width / unit;
            c.h = height / unit;
            notice_width = c.w - 32;
            const bool bus_stop = s.events.bus && !s.events.bus->active() && s.events.bus->nearby(s.ride.position) >= 0;
            const bool prompt = bus_stop || !s.journey.story_hint.empty() || !s.journey.venue_prompt.empty();
            if (TouchDashboard::shown(s) ||
                (s.input.touch_ui && s.race.phase == TrialPhase::FreeRide && s.practice.phase == PracticePhase::Off)) {
                const TouchDashboard f(c, s);
                ride_notice_y = f.notice_y + (bus_stop ? 52 : 0);
                notice_width = f.notice_w;
            }
            draw_instruments(c, s);
            draw_performance_hud(c, s);
            if (s.ride.first_ride && !s.ride.paused && !s.ride.loading_map && !prompt && !s.events.navigation &&
                !s.events.active && s.ride.toast_text.empty())
                draw_launch_hint(c, s);
            draw_race_info(c, s);
            if (s.events.active || s.events.navigation) draw_event_status(c, s);
            if (s.journey.phone_available) draw_journey_prompt(c, s, bus_stop);
            if (bus_stop) draw_bus_prompt(c, s);
            if(s.menu.show_badge && !prompt && !s.ride.paused) draw_badge_notice(c,s);
        }
        if (s.ride.paused) {
            c.box(c.w / 2 - 107, c.h / 2 - 28, 214, 56, ink);
            c.text(c.w / 2, c.h / 2 + 7, 18,
                   s.input.touch_ui ? "轻触继续骑行" : s.input.controller ? "按下方键继续骑行" : "按 P 继续骑行",
                   white, Face::Bold, .5f);
            c.hit(Action::Unpause, 0, c.w / 2 - 107, c.h / 2 - 28, 214, 56);
        }
    }

    if(s.menu.pending_confirmation!=Action::None || (s.menu.open && !s.input.waiting_for.empty()))
        draw_confirmation(c,s);

    // The workbench has a reserved feedback line beside the current action.
    const bool bench_note = s.garage.open && (s.garage.tab == 2 || (s.garage.tab == 0 && s.garage.state &&
                            (!s.garage.state->styling || s.garage.state->view.open)));
    // Save failures have their own line on activity and result panels. During
    // timed riding, keep the countdown and instruments clear of those notices.
    const bool activity_status = s.events.panel_open ||
        s.race.result || (s.events.active && !s.events.active->running()) ||
        s.race.phase == TrialPhase::Countdown || s.race.phase == TrialPhase::Racing;
    const std::string message = s.ride.loading_map ? (s.menu.maps_open?"":"正在加载" + s.ride.loading_target)
        : bench_note || (s.ride.activity_toast && (activity_status || s.ride.save_notice.empty())) ? "" : s.ride.toast_text;
    if (!message.empty()) {
        const float tw = std::min({notice_width,c.w-32,c.measure(message, 16, Face::Bold)+42});
        const bool drawer_open = s.garage.open || s.menu.maps_open || s.race.routes_open || s.menu.open;
        const bool free_ride = s.race.phase == TrialPhase::FreeRide && s.practice.phase == PracticePhase::Off;
        float y = s.input.touch_ui || c.w < 650 ? c.h - 69 : c.h - 92;
        if (ride_notice_y > 0) y = ride_notice_y;
        else if (s.garage.open && s.garage.tab == 0 && !s.ride.loading_map) y = c.h * .20f - 22;
        else if (s.race.routes_open && c.w < 810) y = c.h * .5f - 22;
        else if (drawer_open) y = c.h - 47;
        else if (s.input.touch_ui && c.w < tw + 645) y = free_ride ? 272 : c.h - 285;
        c.box((c.w - tw) / 2, y, tw, 44, ink);
        c.text(c.w / 2, y + 28, 16, message, white, Face::Bold, .5f, tw - 24);
    }
}

std::vector<HudVertex> build_game_hud(const HudState& s,int width,int height,
                                     std::vector<UiButton>* buttons,HudMargins margins,
                                     JourneyLayout* out_journey_layout) {
    std::vector<HudVertex> vertices;
    build_game_hud_into(s,width,height,vertices,buttons,margins,out_journey_layout);
    return vertices;
}

} // namespace forzero
