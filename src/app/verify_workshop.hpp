#pragma once
#include "app/verify_ride_ui.hpp"
#include "app/garage.hpp"
#include "app/race_prep.hpp"
#include <iostream>

namespace forzero {

// All changes to the game's state come through SDL. Use a real straight section
// of Bedford Place so a held throttle can finish without a test steering model.
struct WorkshopCheck : RideUiCheck {
    int step = 0;
    BikeParts installed;
    std::string id;
    bool reopen = false;
    static constexpr auto from = "560.1,361.3", to = "669.2,512.6";
    static constexpr auto name = "贝德福德短程";
    static constexpr auto build_name = "伦敦计时";
    static void type(const char *text) {
        SDL_Event e{};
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
        switch (step) {
        case 0:
            key(SDL_SCANCODE_L);
            break;
        case 1:
            check(routes_open && prep.available, "library");
            if (reopen) {
                check(entries.size() == 2u+official_count && entries.at(1).route.name == name && entries.at(1).pb_ms.has_value() &&
                          entries.at(1).best_parts == parts && budget == BudgetClass::Cap400 &&
                          parts != BikeParts{} && garage.library->bike[0].name == build_name &&
                          garage.library->bike[0].parts == parts,
                      "restored profile and record");
                check(cursor==1, "last selected course restored");
                tap(A::RoutePick, 1);
                step = 49;
            } else
                tap(A::OpenEditor);
            save("01-editor");
            break;
        case 2: {
            check(prep.editing, "editor open");
            const auto &e = *prep.editor;
            auto point = e.view(w, h).project({614.65f, 436.95f});
            SDL_Event ev{};
            ev.type = SDL_EVENT_MOUSE_WHEEL;
            ev.wheel.y = 7.5f;
            ev.wheel.mouse_x = point.x * w;
            ev.wheel.mouse_y = point.y * h;
            push(ev);
            break;
        }
        case 3:
            select_node(from);
            break;
        case 4:
            check(prep.editor->waypoints.size() == 1, "first junction");
            select_node(to);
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
            tap(A::EditorCommand, E::Save);
            break;
        case 8:
            check(routes_open && !prep.editing && cursor == 1 && entries.size() == 2u+official_count, "save and return");
            check(entries[1].route.waypoints == std::vector<std::string>{from, to} &&
                      !entries[1].route.preview.empty(),
                  "stored route");
            id = entries[1].route.id;
            tap(A::RouteRename);
            break;
        case 9:
            type(name);
            key(SDL_SCANCODE_RETURN);
            save("03-preview");
            break;
        case 10:
            check(entries.at(cursor).route.name == name, "rename");
            tap(A::OpenEditor, 1);
            break;
        case 11:
            check(prep.editor->ready() && prep.editor->route.code == entries.at(cursor).route.route_code, "re-edit");
            tap(A::Back);
            break;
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
            type(build_name);
            key(SDL_SCANCODE_RETURN);
            save("05-loadouts");
            break;
        case 22:
            check(garage.library->bike[0].name == build_name && garage.library->bike[0].parts == installed,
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
            break;
        case 30:
            check(trial.active_vehicle() == VehicleId::Bike && parts == installed && budget == BudgetClass::Cap400,
                  "race lock");
            if (trial.phase() != TrialPhase::Racing || trial.elapsed_ms() < 900)
                return;
            save("07-ride");
            break;
        case 31:
            if (trial.phase() != TrialPhase::Finished)
                return;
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
            passed=true;
            break;
        case 50:
            check(cursor == 1 && entries.at(cursor).route.waypoints.size() == 2, "restored route");
            tap(A::Select, cursor);
            break;
        case 51:
            check(trial.phase() == TrialPhase::Countdown && trial.pb_record() && trial.pb_record()->parts == parts,
                  "PB reloaded");
            std::cout << "[PASS] Restored route, budget, loadout, PB and ghost in a fresh process\n";
            passed = true;
            break;
        }
        ++step;
    }
};
} // namespace forzero
