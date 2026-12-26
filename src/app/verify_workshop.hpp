#pragma once
#include "app/verify_ride_ui.hpp"
#include "app/garage.hpp"
#include "app/race_prep.hpp"
#include "tools/workshop_driver.hpp"
#include <iostream>

namespace forzero {

// Shared by the editor ride and the imported footbridge course.
struct WorkshopRideInput : RideUiCheck {
    std::optional<WorkshopDriver> driver;
    DriveInput held{};
    void drive(const Rider &rider, double limit = 10.8) {
        const auto next = driver->controls(rider, limit);
        auto change = [](SDL_Scancode sc, bool old, bool down) {
            if (old == down) return;
            auto e=input_event();
            e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            e.key.down=down;
            e.key.scancode = sc;
            push(e);
        };
        change(SDL_SCANCODE_A, held.left, next.left);
        change(SDL_SCANCODE_D, held.right, next.right);
        change(SDL_SCANCODE_W, held.gas, next.gas);
        change(SDL_SCANCODE_S, held.brake, next.brake);
        held = next;
    }
};

// All changes to the game's state come through SDL. Keep London's held
// throttle test and steer the other five courses with the stock test driver.
struct WorkshopCheck : WorkshopRideInput {
    int step = 0;
    BikeParts installed;
    std::string id;
    bool reopen = false;
    static constexpr auto from = "560.1,361.3", to = "669.2,512.6";
    static constexpr auto name = "贝德福德短程";
    struct Sample {
        const char *start, *end, *title, *build;
    };
    Sample sample{from, to, name, "伦敦计时"};
    bool zoomed_finish = false, midway = false;
    std::size_t gate_view = 0;
    void choose(const std::string &map) {
        if (map == "gdut") sample = {"north", "southArts", "知行大道短程", "广工计时"};
        else if (map == "zzu") sample = {"liu", "boEast", "郑大短程", "郑大计时"};
        else if (map == "whut") sample = {"xWest", "xGate", "武理短程", "武理计时"};
        else if (map == "shunde2") sample = {"bridgeNorth", "eastReturn", "栖霭湖短程", "湖畔计时"};
        else if (map == "yuehai") sample = {"p276", "p291", "粤海短程", "粤海计时"};
        else if (map != "bloomsbury") throw std::runtime_error("No workshop sample for " + map);
    }
    static void type(const char *text) {
        auto e=input_event();
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = text;
        push(e);
    }
    void advance(const RideNavigation &nav, const RacePrep &prep, const GarageState &garage,
                 const std::vector<RouteLibraryEntry> &entries, int cursor, bool routes_open, bool garage_open,
                 const BikeParts &parts, BudgetClass budget, const TimeTrialSession &trial, const Rider &rider, int w,
                 int h, const std::string &dir, double ms) {
        using A = UiAction;
        using G = GarageState;
        using E = RouteEditor;
        capture.clear();
        auto check = [&](bool ok, const std::string &label) {
            if (!ok)
                throw std::runtime_error("Workshop step " + std::to_string(step) + ": " + label);
        };
        check(ms < 65000, "timeout, next gate " + std::to_string(trial.next_gate()) +
                              ", x=" + std::to_string(rider.position.x) + ", z=" + std::to_string(rider.position.z));
        auto save = [&](const char *file) {
            if (!dir.empty())
                capture = (std::filesystem::path(dir) / (std::string(file) + ".bmp")).string();
        };
        auto tap = [&](A a, int index = -1) { click(nav, a, true, w, h, index); };
        auto select_node = [&](const char *node) {
            const auto &e = *prep.editor;
            const auto v = e.view(w, h);
            const auto p = e.node(node).p;
            const auto screen = v.project(p);
            check(e.nearest(v, v.pixel(p), 22.f) == e.indices.at(node), "junction not selectable");
            stick(SDL_EVENT_FINGER_DOWN, screen.x, screen.y);
            stick(SDL_EVENT_FINGER_UP, screen.x, screen.y);
        };
        const size_t official_count = std::count_if(prep.courses.begin(),prep.courses.end(),
            [](const auto& c){return !c.reverse && c.laps==1;});
        auto zoom_to = [&](const char *node) {
            const auto &e = *prep.editor;
            auto point = e.view(w, h).project(e.node(node).p);
            auto ev=input_event();
            ev.type = SDL_EVENT_MOUSE_WHEEL;
            ev.wheel.y = 7.5f;
            ev.wheel.mouse_x = point.x * w;
            ev.wheel.mouse_y = point.y * h;
            push(ev);
        };
        if (driver && (step == 30 || step == 31) && trial.phase() == TrialPhase::Racing)
            drive(rider);
        switch (step) {
        case 0:
            choose(prep.network_file.parent_path().filename().string());
            key(SDL_SCANCODE_L);
            break;
        case 1:
            check(routes_open && prep.available, "library open="+std::to_string(routes_open)+
                  " garage="+std::to_string(garage_open)+" network="+std::to_string(prep.available)+
                  " buttons="+std::to_string(nav.buttons.size()));
            if (reopen) {
                check(entries.size() == 2u+official_count && entries.at(1).route.name == sample.title && entries.at(1).pb_ms.has_value() &&
                          entries.at(1).best_parts == parts && budget == BudgetClass::Cap400 &&
                          parts != BikeParts{} && garage.library->bike[0].name == sample.build &&
                          garage.library->bike[0].parts == parts,
                      "restored profile and record");
                check(cursor==1, "last selected course restored, cursor=" + std::to_string(cursor) +
                      " selected=" + prep.selected_id + " expected=" + entries.at(1).route.id);
                tap(A::RoutePick, 1);
                step = 49;
            } else
                tap(A::OpenEditor);
            save("01-editor");
            break;
        case 2:
            check(prep.editing, "editor open");
            zoom_to(sample.start);
            break;
        case 3:
            select_node(sample.start);
            key(SDL_SCANCODE_HOME);
            break;
        case 4:
            check(prep.editor->waypoints.size() == 1, "first junction");
            if (!zoomed_finish) {
                zoom_to(sample.end);
                zoomed_finish = true;
                return;
            }
            select_node(sample.end);
            key(SDL_SCANCODE_F);
            break;
        case 5:
            check(prep.editor->ready(), "open course");
            tap(A::EditorCommand, E::Loop);
            break;
        case 6:
            check(prep.editor->waypoints.size() == 3 &&
                      prep.editor->waypoints.front() == prep.editor->waypoints.back(),
                  "close loop");
            tap(A::EditorCommand, E::Undo);
            save("02-draft");
            break;
        case 7:
            check(prep.editor->ready() && prep.editor->waypoints.size() == 2, "undo");
            tap(A::EditorCommand,E::Reset);
            save("02a-clear");
            step=69;
            return;
        case 69:
            check(nav.pending_confirmation==A::EditorCommand,"clear route confirmation");
            // While the question is up, editor shortcuts cannot consume
            // a route point. The default pad action cancels the reset.
            key(SDL_SCANCODE_Z);
            pad(SDL_GAMEPAD_BUTTON_SOUTH);
            step=70;
            return;
        case 70:
            check(nav.pending_confirmation==A::None && prep.editor->ready() &&
                  prep.editor->waypoints.size()==2,"cancel clear preserves draft");
            tap(A::EditorCommand, E::Save);
            step=8;
            return;
        case 8:
            check(routes_open && !prep.editing && cursor == 1 && entries.size() == 2u+official_count, "save and return");
            check(entries[1].route.waypoints == std::vector<std::string>{sample.start, sample.end} &&
                      !entries[1].route.preview.empty(),
                  "stored route");
            id = entries[1].route.id;
            tap(A::RouteRename);
            break;
        case 9:
            type(sample.title);
            key(SDL_SCANCODE_RETURN);
            save("03-preview");
            break;
        case 10:
            check(entries.at(cursor).route.name == sample.title, "rename");
            tap(A::OpenEditor, 1);
            break;
        case 11:
            check(prep.editor->ready() && prep.editor->route.code == entries.at(cursor).route.route_code, "re-edit");
            tap(A::EditorCommand, E::Undo);
            step=71;
            return;
        case 71:
            check(prep.dirty_draft() && prep.editor->waypoints.size()==1,"modified saved route");
            tap(A::Back);
            break;
        case 72:
            tap(A::OpenEditor, 1);
            save("03a-replace");
            break;
        case 73:
            check(nav.pending_confirmation==A::OpenEditor,"replace draft confirmation");
            tap(A::ConfirmChoice,0);
            break;
        case 74:
            check(!prep.editing && prep.dirty_draft() && prep.editor->waypoints.size()==1,"cancel keeps draft");
            tap(A::OpenEditor,1);
            break;
        case 75:
            tap(A::ConfirmChoice,1);
            break;
        case 76:
            check(prep.editing && !prep.dirty_draft() && prep.editor->ready() &&
                  prep.editor->waypoints==entries.at(cursor).route.waypoints,"replace restores original");
            tap(A::Back);
            step=12;
            return;
        case 12:
            tap(A::Garage);
            break;
        case 13:
            check(garage_open && prep.from_routes, "garage");
            key(SDL_SCANCODE_Q);
            key(SDL_SCANCODE_Q);
            break;
        case 14:
            check(budget == BudgetClass::Cap400, "budget");
            tap(A::GarageCommand, G::part);
            break;
        case 15:
            tap(A::GarageCommand, G::option + 1);
            save("04-parts");
            break;
        case 16:
            check(garage.preview_slot == 0 && parts == BikeParts{}, "preview unchanged");
            tap(A::GarageCommand, G::confirm);
            break;
        case 17:
            check(parts != BikeParts{} && summarize_budget(trial.active_vehicle(), parts, budget).valid, "install");
            installed = parts;
            tap(A::GarageCommand, G::library_page);
            break;
        case 18:
            tap(A::GarageCommand, G::save);
            break;
        case 19:
            tap(A::GarageCommand, G::confirm);
            break;
        case 20:
            tap(A::GarageCommand, G::rename);
            break;
        case 21:
            type(sample.build);
            key(SDL_SCANCODE_RETURN);
            save("05-loadouts");
            break;
        case 22:
            check(garage.library->bike[0].name == sample.build && garage.library->bike[0].parts == installed,
                  "saved loadout");
            tap(A::GarageCommand, G::library_page);
            break;
        case 23:
            tap(A::GarageCommand, G::stock);
            break;
        case 24:
            tap(A::GarageCommand, G::confirm);
            break;
        case 25:
            check(parts == BikeParts{}, "stock");
            tap(A::GarageCommand, G::library_page);
            break;
        case 26:
            tap(A::GarageCommand, G::confirm);
            break;
        case 27:
            check(parts == installed, "loadout applied");
            tap(A::Back);
            save("06-grid");
            break;
        case 28:
            check(routes_open && entries.at(cursor).route.id == id, "selection survived garage");
            tap(A::Select, cursor);
            save("06-start");
            break;
        case 29:
            check(trial.phase() == TrialPhase::Countdown && trial.active_route().id == id &&
                      trial.active_parts() == installed,
                  "start");
            key(SDL_SCANCODE_F1);
            key(SDL_SCANCODE_F5);
            key(SDL_SCANCODE_F9);
            key(SDL_SCANCODE_W, true);
            held.gas = true;
            check(prep.editor && prep.editor->ready() &&
                      prep.editor->route.code == trial.active_route().route_code, "loaded course for steering");
            if (prep.editor->campus != "bloomsbury")
                driver.emplace(prep.editor->route);
            break;
        case 30:
            check(trial.active_vehicle() == VehicleId::Bike && parts == installed && budget == BudgetClass::Cap400,
                  "race lock");
            if (trial.phase() != TrialPhase::Racing || trial.elapsed_ms() < 900)
                return;
            save("07-ride");
            break;
        case 31:
            if (!midway && trial.phase() == TrialPhase::Racing &&
                trial.elapsed_ms() >= trial.active_route().length_m / 10.8 * 500) {
                midway = true;
                save("07-midway");
            }
            // Track one physical arch from the first straight through the
            // target change. Shorter segments simply skip out-of-range views.
            if (!dir.empty() && capture.empty() && trial.phase() == TrialPhase::Racing &&
                trial.active_route().gates.size() > 2) {
                static constexpr struct { double distance; const char *name; } views[] = {
                    {110, "07a-far"}, {109, "07b-far-motion"}, {50, "07c-middle"},
                    {10, "07d-near"}, {1, "07e-at-line"}
                };
                if (trial.next_gate() == 1 && gate_view < std::size(views)) {
                    const auto p = trial.active_route().gates[1].pos;
                    const double d = std::hypot(p.x - rider.position.x, p.z - rider.position.z);
                    while (gate_view < std::size(views) && d <= views[gate_view].distance) {
                        const auto& view = views[gate_view++];
                        if (view.distance - d < 1.) save(view.name);
                    }
                } else if (trial.next_gate() == 2 && gate_view <= std::size(views)) {
                    gate_view = std::size(views) + 1;
                    save("07f-crossed");
                } else if (trial.next_gate() == 2 && gate_view == std::size(views) + 1) {
                    // The third-person camera is still behind the previous
                    // line when the rider passes it. Check again once clear.
                    const auto p = trial.active_route().gates[1].pos;
                    if (std::hypot(p.x - rider.position.x, p.z - rider.position.z) >= 9) {
                        ++gate_view;
                        save("07g-clear");
                    }
                }
            }
            if (trial.phase() != TrialPhase::Finished)
                return;
            driver.reset();
            check(trial.last_record() && trial.last_was_new_pb() &&
                      trial.last_record()->splits_ms.size() == trial.active_route().gates.size() &&
                      trial.last_record()->splits_ms.front() > 0 && trial.last_record()->parts == installed,
                  "splits and PB");
            save("08-finish");
            std::cout << "[PASS] Workshop finished " << trial.active_route().length_m << " m in "
                      << trial.last_finish_ms() << " ms, " << trial.next_gate() << " gates. Save root "
                      << trial.save_root() << "\n";
            break;
        case 32:
            tap(A::Retry);
            break;
        case 33:
            check(trial.phase() == TrialPhase::Countdown && trial.active_route().id == id && trial.next_gate() == 0 &&
                      trial.elapsed_ms() == 0 && trial.pb_record() && trial.active_parts() == installed,
                  "retry");
            key(SDL_SCANCODE_W, true);
            break;
        case 34:
            if (trial.phase() != TrialPhase::Racing || trial.elapsed_ms() < 950)
                return;
            check(trial.pb_record()->samples.size() > 2, "ghost samples");
            save("09-retry");
            break;
        case 35:
            key(SDL_SCANCODE_ESCAPE);
            break;
        case 36:
            tap(A::Leave);
            break;
        case 37:
            check(trial.phase() == TrialPhase::FreeRide, "leave race");
            key(SDL_SCANCODE_L);
            break;
        case 38:
            check(entries.at(cursor).route.id == id && entries[cursor].best_parts == installed, "PB listing");
            tap(A::Garage);
            break;
        case 39:
            check(garage.best == installed, "best loadout");
            tap(A::GarageCommand, G::stock);
            break;
        case 40:
            tap(A::GarageCommand, G::confirm);
            break;
        case 41:
            check(parts == BikeParts{}, "stock before best");
            tap(A::GarageCommand, G::personal_best);
            save("10-best");
            break;
        case 42:
            check(garage.pending == G::personal_best, "best preview");
            tap(A::GarageCommand, G::confirm);
            break;
        case 43:
            check(parts == installed, "best restored");
            key(SDL_SCANCODE_E);
            break;
        case 44:
            check(!garage.best && budget == BudgetClass::Cap700, "budget boards independent");
            key(SDL_SCANCODE_Q);
            break;
        case 45:
            check(garage.best == installed, "best restored after budget change");
            tap(A::Back);
            break;
        case 46:
            tap(A::RouteDelete);
            break;
        case 47:
            check(prep.deleting, "deletion confirmation");
            tap(A::Back);
            break;
        case 48:
            check(!prep.deleting && routes_open && entries.at(cursor).route.id == id, "deletion cancelled");
            tap(A::Direction);
            step=51;
            break;
        case 52:
            check(entries.at(cursor).route.reversed && !entries.at(cursor).pb_ms, "reverse PB isolated");
            tap(A::Direction);
            break;
        case 53:
            check(!entries.at(cursor).route.reversed && entries.at(cursor).pb_ms, "forward PB recovered");
            tap(A::Direction);
            break;
        case 54: tap(A::RouteCopy); break;
        case 55: tap(A::RoutePick,0); break;
        case 56:
            check(cursor==0,"select an unrelated course before importing");
            tap(A::RoutePaste);
            break;
        case 57:
            check(entries.at(cursor).route.id==id && entries.at(cursor).route.reversed &&
                  !entries.at(cursor).pb_ms && entries.size()==2u+official_count,"shared variant resolution");
            tap(A::Direction);
            break;
        case 58:
            check(entries.at(cursor).pb_ms.has_value(),"shared course replaced the existing PB");
            passed=true;
            break;
        case 50:
            check(cursor == 1 && entries.at(cursor).route.waypoints == std::vector<std::string>{sample.start, sample.end},
                  "restored route");
            tap(A::Select, cursor);
            break;
        case 51:
            check(trial.phase() == TrialPhase::Countdown && trial.pb_record() && trial.pb_record()->parts == parts &&
                      trial.pb_record()->route_id == trial.active_route().id &&
                      trial.pb_record()->campus == trial.active_route().campus &&
                      trial.pb_record()->samples.size() > 2 &&
                      trial.pb_record()->samples.front().t_ms == 0 &&
                      // Ghost times are stored in microseconds, split times in tenths of a microsecond.
                      std::abs(trial.pb_record()->samples.back().t_ms - trial.pb_record()->time_ms) <= .00055 &&
                      !trial.pb_record()->splits_ms.empty() &&
                      trial.pb_record()->splits_ms.size() == trial.active_route().gates.size() &&
                      trial.pb_record()->splits_ms.back() == trial.pb_record()->time_ms,
                  "PB reloaded");
            std::cout << "[PASS] Restored route, budget, loadout, PB and ghost in a fresh process\n";
            passed = true;
            break;
        }
        ++step;
    }
};
} // namespace forzero
