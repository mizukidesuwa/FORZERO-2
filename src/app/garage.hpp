#pragma once

#include "app/garage_models.hpp"
#include "app/garage_style.hpp"
#include "race/player_profile.hpp"
#include "race/tuning_io.hpp"
#include "sim/bike_bench.hpp"
#include "sim/bike_build.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace forzero {

struct GarageResult {
    std::optional<BikeParts> install;
    std::string toast;
    bool save = false;
    std::optional<DrivingTuning> tuning{};
};

// Single unified history stack for GarageState: installed build history
// (staged == false) persists across reset(), while live draft and assembly
// edits (staged == true) are discarded on reset().
struct GarageHistory {
    struct Entry {
        GarageLoadout state;
        bool staged = false;
    };
    static constexpr std::size_t kMaxInstalled = 40;
    static constexpr std::size_t kMaxStaged = 48;

    std::vector<Entry> undo_stack;
    std::vector<Entry> redo_stack;

    static void push_lane(std::vector<Entry>& stack, const GarageLoadout& item, bool staged, std::size_t cap) {
        std::size_t count = 0;
        for (const auto& e : stack) {
            if (e.staged == staged) ++count;
        }
        if (count >= cap) {
            auto it = std::find_if(stack.begin(), stack.end(), [staged](const Entry& e) { return e.staged == staged; });
            if (it != stack.end()) stack.erase(it);
        }
        stack.push_back({item, staged});
    }
    static bool empty_lane(const std::vector<Entry>& stack, bool staged) {
        return std::none_of(stack.begin(), stack.end(), [staged](const Entry& e) { return e.staged == staged; });
    }
    static void clear_lane(std::vector<Entry>& stack, bool staged) {
        std::erase_if(stack, [staged](const Entry& e) { return e.staged == staged; });
    }
    static const GarageLoadout* peek_lane(const std::vector<Entry>& stack, bool staged) {
        for (auto it = stack.end(); it != stack.begin();) {
            --it;
            if (it->staged == staged) return &it->state;
        }
        return nullptr;
    }
    static std::optional<GarageLoadout> pop_lane(std::vector<Entry>& stack, bool staged) {
        for (auto it = stack.end(); it != stack.begin();) {
            --it;
            if (it->staged == staged) {
                auto out = std::move(it->state);
                stack.erase(it);
                return out;
            }
        }
        return std::nullopt;
    }

    void push_staged(const GarageLoadout& item) {
        push_lane(undo_stack, item, true, kMaxStaged);
        clear_lane(redo_stack, true);
    }
    void push_installed(const GarageLoadout& item) {
        clear_staged();
        clear_lane(redo_stack, false);
        push_lane(undo_stack, item, false, kMaxInstalled);
    }
    void clear_staged() {
        clear_lane(undo_stack, true);
        clear_lane(redo_stack, true);
    }
    void clear_installed() {
        clear_lane(undo_stack, false);
        clear_lane(redo_stack, false);
    }
    bool has_staged() const {
        return !empty_lane(undo_stack, true) || !empty_lane(redo_stack, true);
    }
    bool can_undo(bool staged) const { return !empty_lane(undo_stack, staged); }
    bool can_redo(bool staged) const { return !empty_lane(redo_stack, staged); }
    const GarageLoadout* peek_undo(bool staged) const { return peek_lane(undo_stack, staged); }
    const GarageLoadout* peek_redo(bool staged) const { return peek_lane(redo_stack, staged); }
    std::optional<GarageLoadout> pop_undo(bool staged) { return pop_lane(undo_stack, staged); }
    std::optional<GarageLoadout> pop_redo(bool staged) { return pop_lane(redo_stack, staged); }
    void push_undo_entry(const GarageLoadout& item, bool staged) {
        push_lane(undo_stack, item, staged, staged ? kMaxStaged : kMaxInstalled);
    }
    void push_redo_entry(const GarageLoadout& item, bool staged) {
        push_lane(redo_stack, item, staged, staged ? kMaxStaged : kMaxInstalled);
    }
};

// Transitional non-owning view over a lane of GarageHistory, kept for Wave-1
// external callers (app_main.cpp, bike_workbench.inl, assembly_panel.inl).
struct GarageHistoryView {
    GarageHistory* owner = nullptr;
    bool is_redo = false;
    bool is_staged = false;

    GarageHistoryView() = default;
    GarageHistoryView(GarageHistory* h, bool redo, bool staged) : owner(h), is_redo(redo), is_staged(staged) {}
    GarageHistoryView(const GarageHistoryView&) = default;
    GarageHistoryView& operator=(const GarageHistoryView&) = default;

    bool empty() const {
        if (!owner) return true;
        return GarageHistory::empty_lane(is_redo ? owner->redo_stack : owner->undo_stack, is_staged);
    }
    void clear() {
        if (!owner) return;
        GarageHistory::clear_lane(is_redo ? owner->redo_stack : owner->undo_stack, is_staged);
    }
    void push(const GarageLoadout& item) {
        if (!owner) return;
        auto& stack = is_redo ? owner->redo_stack : owner->undo_stack;
        GarageHistory::push_lane(stack, item, is_staged, is_staged ? GarageHistory::kMaxStaged : GarageHistory::kMaxInstalled);
    }
};

// Transitional view of the assembly-editor cursor and constants kept for
// Wave-1 external callers (app_main.cpp, render/*.inl, verify_*.hpp).
// All editing logic and history storage live in GarageState.
struct AssemblyEditor {
    enum {
        open = 200, blank, save_copy, undo, redo, road, brakes, drive,
        ring_less, ring_more, toggle_ring, cog_less, cog_more, add_cog, remove_cog, toggle_chain,
        brake_less, brake_more, brake_auto, install, discard,
        cycle_back = 240, cycle_next = 250, detach = 260, pick = 270,
        trail_page = 300, trail_focus = 310, trail_back = 330, trail_next = 350, trail_detach = 370,
        mode_less = 390, mode_more, automatic, tooth_less, tooth_more, tooth_reset,
        select_gear = 400, spring_less = 410, spring_more = 420, spring_reset = 430, end = 440
    };
    static constexpr int trail_pages = 5;
    static constexpr std::array<const char*, 6> mounts{"frame", "frontTyre", "rearTyre", "sprint", "frontBrake", "rearBrake"};
    static constexpr std::array<const char*, 6> titles{"车架", "前轮", "后轮", "冲刺", "前刹", "后刹"};
    // Index ranges match the three hardware tabs. Ratios are stored as
    // deviations from the gearbox, so restoring stock has no extra cost.
    static constexpr std::array<const char*, 12> motor_mounts{
        "chassis", "frontTyre", "rearTyre", "fork", "shock", "engine", "boost", "gearbox", "chain", "final", "frontBrake", "rearBrake"};
    static constexpr std::array<const char*, 12> motor_titles{
        "车架", "前轮", "后轮", "前叉", "后减震", "引擎", "增压", "变速箱", "链条", "终传", "前刹", "后刹"};

    int page = 0, focus = 0, gear = 0;
    GarageHistoryView past, future;

    void clear() {
        past.clear();
        future.clear();
        gear = focus = page = 0;
    }
    static const BikeComponent* find(const BikeAssembly& kit, std::string_view mount) {
        return find_component(kit, mount);
    }
    int count(bool motor = false) const {
        if (motor) return page < 2 ? 5 : page == 4 ? 4 : 3;
        return page == 0 ? 4 : page == 1 ? 3 : 4;
    }
    int motor_control(int dir) const {
        if (page == 4) return (dir == 0 ? spring_reset : dir < 0 ? spring_less : spring_more) + focus;
        if (page == 2) {
            if (focus == 0) return dir < 0 ? mode_less : mode_more;
            if (focus == 1) return select_gear + (gear + dir + 5) % 5;
            return dir < 0 ? tooth_less : tooth_more;
        }
        if (page == 3 && focus == 2) return dir < 0 ? brake_less : brake_more;
        const int i = std::min(page, 2) * 5 + focus;
        return (dir == 0 ? trail_detach : dir < 0 ? trail_back : trail_next) + i;
    }
    void focus_motor(int i) {
        page = i < 10 ? i / 5 : 3;
        focus = i % 5;
    }
    int control(int dir) const {
        if (page == 0 || (page == 1 && focus < 2)) return (dir < 0 ? cycle_back : cycle_next) + focus + (page == 1 ? 4 : 0);
        if (page == 1) return dir < 0 ? brake_less : brake_more;
        if (focus == 0) return dir < 0 ? ring_less : ring_more;
        if (focus == 1) return toggle_chain;
        if (focus == 2) return dir < 0 ? cog_less : cog_more;
        return dir < 0 ? remove_cog : add_cog;
    }
};

// Inspection changes only the projection of the current preview. In particular,
// tapping a label here must not reset a staged part or a library selection.
struct GarageView {
    enum Control { Open, Drag, Left, Right, Smaller, Larger, Reset, Labels, Show, Pan, Part };
    bool open = false, pure = false, names = true, pan = false, moved = false;
    float zoom = 1, x = 0, y = 0, last_x = 0, last_y = 0;
    int focus = -1;

    void apply(int command, float& angle) {
        if (command >= Part && command < Part + 5) focus = command - Part;
        else if (command == Left || command == Right)
            angle = std::remainder(angle + (command == Left ? -.392699f : .392699f), 6.2831853f);
        else if (command == Smaller || command == Larger)
            zoom = std::clamp(zoom * (command == Smaller ? .8f : 1.25f), .64f, 2.5f);
        else if (command == Reset) { angle = x = y = 0; zoom = 1; pan = false; }
        else if (command == Labels) names = !names;
        else if (command == Pan) pan = !pan;
        else if (command == Show || (command == Drag && !moved && pure)) pure = !pure;
    }

    void drag(float u, float v, bool press, float& angle) {
        if (press) { last_x = u; last_y = v; moved = false; return; }
        const float dx = u - last_x, dy = v - last_y;
        if (!moved && std::abs(dx) + std::abs(dy) < .008f) return;
        moved = true;
        if (pan) {
            x = std::clamp(x + dx, -.45f, .45f);
            y = std::clamp(y + dy, -.4f, .4f);
        } else angle = std::remainder(angle + dx * 6.2831853f, 6.2831853f);
        last_x = u;
        last_y = v;
    }
};

struct GarageStateData {
    const GarageModels* models = nullptr;
    BikeStyle equipped_style{}, pending_style{};
    std::string pending_paint;
    PaintAwards awards;
    int style_row = 0;
    bool styling = false;
    float angle = 0;
    GarageView view;

    const SimParams* params = nullptr;
    const GarageLibrary* library = nullptr;
    std::optional<BikeParts> best, rival;
    DrivingTuning rival_tuning{};
    bool in_library = false, naming = false;
    int selected = 0;
    std::optional<DrivingTuning> draft, best_tuning;
    std::optional<BikeParts> assembly;
    std::optional<BikeBenchResult> baseline, tested, original;
    bool can_test = false, repeat = false, detail = false, show_bench = false;
    std::string_view test_reason;
    std::optional<GarageLoadout> donor;
    GarageHistory history;
    // A result preview uses the fitted bike. Leave an unrelated saved draft
    // alone for this visit, even when the suggestion is discarded or installed.
    bool keep_saved_draft = false;
    int pending = -1;
    int preview_slot = -1;
    std::string preview_key, name;
};

// A preview never changes the equipped build. Only a validated GarageResult is
// handed to the live simulation and profile writer.
struct GarageState : GarageStateData {
    enum Command {
        prev,
        next,
        confirm,
        cancel,
        library_page,
        stock,
        personal_best,
        opponent,
        rebalance,
        save,
        rename,
        restore,
        duplicate, remove, previous_page, next_page,
        rear_prev, rear_next, front_less, front_more, gear_less, gear_more, reset_setup,
        test_section, spin_left, spin_right, undo_setup, redo_setup, details, copy_setup, paste_setup, toggle_bench,
        part = 100,
        option = 110,
        loadout = 120,
        // Unified assembly-editor commands (formerly split in AssemblyEditor).
        asm_open = 200, asm_blank, asm_save_copy, asm_undo, asm_redo, asm_road, asm_brakes, asm_drive,
        asm_ring_less, asm_ring_more, asm_toggle_ring, asm_cog_less, asm_cog_more, asm_add_cog, asm_remove_cog, asm_toggle_chain,
        asm_brake_less, asm_brake_more, asm_brake_auto, asm_install, asm_discard,
        asm_cycle_back = 240, asm_cycle_next = 250, asm_detach = 260, asm_pick = 270,
        asm_trail_page = 300, asm_trail_focus = 310, asm_trail_back = 330, asm_trail_next = 350, asm_trail_detach = 370,
        asm_mode_less = 390, asm_mode_more, asm_automatic, asm_tooth_less, asm_tooth_more, asm_tooth_reset,
        asm_select_gear = 400, asm_spring_less = 410, asm_spring_more = 420, asm_spring_reset = 430, asm_end = 440
    };

    static constexpr int trail_pages = AssemblyEditor::trail_pages;
    static constexpr auto bike_mounts = AssemblyEditor::mounts;
    static constexpr auto bike_mount_titles = AssemblyEditor::titles;
    static constexpr auto trail_mounts = AssemblyEditor::motor_mounts;
    static constexpr auto trail_mount_titles = AssemblyEditor::motor_titles;

    // Transitional views bound to GarageStateData::history.
    AssemblyEditor editor{0, 0, 0, {&history, false, true}, {&history, true, true}};
    GarageHistoryView undo{&history, false, false};
    GarageHistoryView redo{&history, true, false};
    GarageHistoryView staged_undo{&history, false, true};
    GarageHistoryView staged_redo{&history, true, true};

    GarageState() = default;
    GarageState(const GarageState& other) : GarageStateData(other) {
        editor.page = other.editor.page;
        editor.focus = other.editor.focus;
        editor.gear = other.editor.gear;
        rebind_history_views();
    }
    GarageState(GarageState&& other) noexcept : GarageStateData(std::move(other)) {
        editor.page = other.editor.page;
        editor.focus = other.editor.focus;
        editor.gear = other.editor.gear;
        rebind_history_views();
    }
    GarageState& operator=(const GarageState& other) {
        if (this != &other) {
            GarageStateData::operator=(other);
            editor.page = other.editor.page;
            editor.focus = other.editor.focus;
            editor.gear = other.editor.gear;
            rebind_history_views();
        }
        return *this;
    }
    GarageState& operator=(GarageState&& other) noexcept {
        if (this != &other) {
            GarageStateData::operator=(std::move(other));
            editor.page = other.editor.page;
            editor.focus = other.editor.focus;
            editor.gear = other.editor.gear;
            rebind_history_views();
        }
        return *this;
    }

    void rebind_history_views() {
        undo = {&history, false, false};
        redo = {&history, true, false};
        staged_undo = {&history, false, true};
        staged_redo = {&history, true, true};
        editor.past = {&history, false, true};
        editor.future = {&history, true, true};
    }

    // Clean read accessors for HUD rendering and input wiring.
    int editor_page() const { return editor.page; }
    int editor_focus() const { return editor.focus; }
    int editor_gear() const { return editor.gear; }
    int editor_row_count(bool motor = false) const { return editor.count(motor); }
    void step_editor_focus(bool motor, int dir) {
        const int n = editor.count(motor);
        editor.focus = (editor.focus + n + dir) % n;
    }
    int editor_control_command(bool motor, int dir) const {
        return motor ? editor.motor_control(dir) : editor.control(dir);
    }
    int editor_delete_command(bool motor) const {
        if (motor) {
            if (editor.page == 2) return editor.focus == 0 ? asm_automatic : asm_tooth_reset;
            if (editor.page == 3 && editor.focus == 2) return asm_brake_auto;
            return editor.motor_control(0);
        }
        if (editor.page == 0 || (editor.page == 1 && editor.focus < 2)) {
            return asm_detach + (editor.page ? 4 : 0) + editor.focus;
        }
        return -1;
    }

    bool editing(const DrivingTuning& active) const {
        return !in_library && pending < 0 && !styling && (draft ? draft->assembly.has_value() : active.assembly.has_value());
    }
    bool has_staged_history() const { return history.has_staged(); }
    bool can_undo(const DrivingTuning& active) const {
        const bool staged_mode = (editing(active) && draft.has_value()) || history.has_staged();
        return history.can_undo(staged_mode);
    }
    bool can_redo(const DrivingTuning& active) const {
        const bool staged_mode = (editing(active) && draft.has_value()) || history.has_staged();
        return history.can_redo(staged_mode);
    }
    void record_installed(const GarageLoadout& item) { history.push_installed(item); }
    void clear_history() { history.clear_installed(); }

    // Transitional helper for Wave-1 app_main.cpp callsite.
    static void remember(GarageHistoryView& view, const GarageLoadout& item) { view.push(item); }

    const GarageLoadout* preview_style(VehicleId v) const {
        if (in_library) return &selection(v);
        return donor && pending < 0 ? &*donor : nullptr;
    }
    bool save_draft(PlayerProfile& profile, VehicleId v, const BikeParts& installed, const DrivingTuning& current) const {
        if (keep_saved_draft || in_library || pending >= 0 || styling) return false;
        auto& saved = profile.draft_for(v);
        std::optional<GarageLoadout> next;
        if ((assembly && *assembly != installed) || (draft && *draft != current) ||
            (donor && (donor->paint_id != profile.paint_for(v) || donor->look != profile.look_for(v)))) {
            next = GarageLoadout{"预选", assembly.value_or(installed), donor ? donor->paint_id : profile.paint_for(v),
                                 donor ? donor->look : profile.look_for(v), draft.value_or(current)};
        }
        if (next == saved) return false;
        saved = std::move(next);
        return true;
    }
    void resume_draft(PlayerProfile& profile, VehicleId v) {
        keep_saved_draft = false;
        if (const auto& item = profile.draft_for(v)) {
            assembly = item->parts;
            draft = item->tuning;
            if (item->paint_id != profile.paint_for(v) || item->look != profile.look_for(v)) donor = *item;
        }
    }
    DrivingTuning candidate_tuning(VehicleId v, const DrivingTuning& active) const {
        if (in_library) return selection(v).tuning;
        if (pending == personal_best) return best_tuning.value_or(DrivingTuning{});
        if (pending == opponent) return rival_tuning;
        if (pending == stock) return {};
        return draft.value_or(active);
    }
    static bool mechanics(int code) { return code >= rear_prev && code <= reset_setup; }
    static void adjust(DrivingTuning& t, const BikeParts& parts, int code, BudgetClass budget) {
        const int dir = (code == rear_prev || code == front_less || code == gear_less) ? -1 : 1;
        if (code == rear_prev || code == rear_next) {
            auto keys = slot_option_keys(VehicleId::Bike, 0);
            if (!budget_allows_illegal(budget)) {
                std::erase_if(keys, [](const auto& key) { return part_is_illegal(key); });
            }
            keys.insert(keys.begin(), "");
            auto i = std::find(keys.begin(), keys.end(), t.rear_tyre);
            const int n = int(keys.size());
            t.rear_tyre = keys[(int(i - keys.begin()) + n + dir) % n];
        } else if (code == front_less || code == front_more) {
            const int pct = t.front_brake_share == 0 ? (dir > 0 ? 60 : 50) : int(std::lround(t.front_brake_share * 100)) + dir * 5;
            t.front_brake_share = pct < 30 || pct > 90 ? 0. : pct / 100.;
        } else if (code == gear_less || code == gear_more) {
            const double ratio = t.drive_ratio > 0 ? t.drive_ratio : fitted_drive_ratio(parts);
            t.drive_ratio = std::clamp(std::round((ratio + dir * .04) * 100) / 100, 1.8832, 2.3968);
        } else if (code == reset_setup) {
            t.rear_tyre.clear();
            t.front_brake_share = t.drive_ratio = 0;
        }
    }
    int page_first() const { return selected / 4 * 4; }

    void reset() {
        styling = false;
        editor.page = editor.focus = editor.gear = 0;
        history.clear_staged();
        donor.reset();
        draft.reset();
        assembly.reset();
        angle = 0;
        view = {};
        in_library = naming = false;
        pending = preview_slot = -1;
        preview_key.clear();
        name.clear();
    }

    void stage_advice(const BuildAdvice& tip, int& row, const BikeParts& equipped, const DrivingTuning& current) {
        keep_saved_draft = draft && (assembly != tip.parts || *draft != tip.tuning);
        reset();
        row = tip.slot + 1;
        assembly = tip.parts;
        history.push_staged({"", equipped, "", {}, current});
        if (tip.tuning.assembly) {
            draft = tip.tuning;
            if (tip.tuning.assembly->vehicle == VehicleId::Trail) {
                editor.focus_motor(tip.slot == 0 ? 1 : 7);
            } else {
                editor.page = tip.slot == 0 ? 0 : 2;
                editor.focus = tip.slot == 0 ? 1 : 0;
            }
        }
    }

    enum StyleAction { open_style = 0, rotate_left = 10, rotate_right, apply_style, cancel_style, color_start = 20 };
    bool edit_style(int code, PlayerProfile& profile, std::string& paint, VehicleId vehicle = VehicleId::Bike) {
        if (code == open_style) {
            if (naming) return false;
            const auto* source = preview_style(vehicle);
            styling = true;
            pending_style = source ? source->look : profile.look_for(vehicle);
            pending_paint = source ? source->paint_id : paint;
            style_row = 0;
        } else if (!styling) {
            return false;
        } else if (code == apply_style) {
            profile.look_for(vehicle) = pending_style;
            if (awards.allowed(pending_paint)) paint = pending_paint;
            donor.reset();
            in_library = false;
            pending = -1;
            styling = false;
            return true;
        } else if (code == cancel_style) {
            styling = false;
        } else if (code == rotate_left || code == rotate_right) {
            angle = std::remainder(angle + (code == rotate_left ? -.5235988f : .5235988f), 6.2831853f);
        } else if (code >= color_start) {
            const auto colors = bike_paints();
            if (code - color_start < int(colors.size())) pending_paint = colors[code - color_start].id;
        } else if (std::abs(code) <= 5) {
            style_row = std::abs(code) - 1;
            auto& k = pending_style[style_row];
            const int n = style_menu(vehicle)[style_row].count;
            k = (k + n + (code < 0 ? -1 : 1)) % n;
        }
        return false;
    }

    void append(std::string_view input) {
        if (naming) name = clean_loadout_name(name + std::string(input));
    }
    void erase() {
        if (!naming || name.empty()) return;
        size_t i = name.size() - 1;
        while (i && (name[i] & 192) == 128) --i;
        name.resize(i);
    }

    GarageResult collect(std::string_view data, VehicleId vehicle, PlayerProfile& profile) {
        if (!in_library || naming) return {};
        auto shared = read_shared_loadout(data);
        if (!shared) return {{}, "没有读到有效的配装，请复制完整内容"};
        if (shared->vehicle != vehicle) {
            return {{}, vehicle == VehicleId::Bike ? "这是摩托车配装，请先切换车型" : "这是自行车配装，请先切换车型"};
        }
        library = &profile.loadouts;
        auto& slots = profile.loadouts.slots(vehicle);
        pending = -1;
        if (const auto it = std::find(slots.begin(), slots.end(), shared->build); it != slots.end()) {
            selected = int(it - slots.begin());
            return {{}, "配装库已有这套车，已选中"};
        }
        auto saved_name = shared->build.name;
        slots.push_back(std::move(shared->build));
        selected = int(slots.size()) - 1;
        return {{}, "已收藏  " + saved_name, true};
    }

    const GarageLoadout& selection(VehicleId vehicle) const {
        return (library ? *library : default_loadouts()).slots(vehicle)[selected];
    }
    BikeParts preview(VehicleId vehicle, const BikeParts& equipped, int slot) const {
        if (in_library) return selection(vehicle).parts;
        if (pending == stock) return {};
        if (pending == opponent && rival) return *rival;
        if (pending == personal_best && best) return *best;
        BikeParts result = assembly.value_or(equipped);
        if (slot >= 0 && slot < 5 && preview_slot == slot) result.slot(slot) = preview_key;
        return result;
    }

    GarageResult command(int code, VehicleId vehicle, int& row, const BikeParts& equipped, BudgetClass budget,
                         std::string& paint_id, PlayerProfile& profile, int room_cap = -1) {
        library = &profile.loadouts;
        auto& slots = profile.loadouts.slots(vehicle);
        if (selected < 0 || selected >= int(slots.size())) selected = 0;
        auto& chosen = slots[selected];
        const auto& current = vehicle == VehicleId::Bike ? profile.tuning : profile.trail_tuning;
        auto snapshot = [&]() {
            GarageLoadout item{"", equipped};
            item.tuning = current;
            item.paint_id = paint_id;
            item.look = profile.look_for(vehicle);
            return item;
        };
        auto staged = [&]() {
            auto item = snapshot();
            item.parts = assembly.value_or(equipped);
            item.tuning = draft.value_or(current);
            return item;
        };
        if (code == spin_left || code == spin_right) {
            angle = std::remainder(angle + (code == spin_left ? -.392699f : .392699f), 6.2831853f);
            return {};
        }
        if (code == toggle_bench) { show_bench = !show_bench; detail = false; return {}; }
        if (code == details) { detail = !detail; return {}; }

        // Route both quick-garage and assembly-editor undo/redo through one handler.
        if (!naming && (code == asm_undo || code == asm_redo)) {
            if (!editing(current)) return {};
            code = (code == asm_undo) ? undo_setup : redo_setup;
        }
        if (code == undo_setup || code == redo_setup) {
            const bool is_undo = (code == undo_setup);
            const bool staged_mode = (editing(current) && draft.has_value()) || history.has_staged();
            if (staged_mode) {
                auto restored = is_undo ? history.pop_undo(true) : history.pop_redo(true);
                if (!restored) return {};
                if (is_undo) history.push_redo_entry(staged(), true);
                else history.push_undo_entry(staged(), true);
                draft = restored->tuning;
                assembly = draft->assembly ? project_assembly(*draft) : restored->parts;
                preview_slot = pending = -1;
                preview_key.clear();
                return {};
            }
            const auto* next_item = is_undo ? history.peek_undo(false) : history.peek_redo(false);
            if (!next_item) return {};
            if (!summarize_build(vehicle, next_item->parts, budget, next_item->tuning).valid) {
                return {{}, "请先切换到合适的预算"};
            }
            auto item = *(is_undo ? history.pop_undo(false) : history.pop_redo(false));
            if (is_undo) history.push_redo_entry(snapshot(), false);
            else history.push_undo_entry(snapshot(), false);
            paint_id = item.paint_id;
            profile.look_for(vehicle) = item.look;
            reset();
            return {item.parts, is_undo ? "已撤销改装" : "已重做改装", true, item.tuning};
        }

        if (!naming && code >= asm_open && code < asm_end) {
            if (code == asm_discard) { reset(); return {}; }
            auto t = candidate_tuning(vehicle, current);
            if (code == asm_open) {
                auto p = preview(vehicle, equipped, row - 1);
                std::optional<GarageLoadout> copy;
                if (in_library) copy = chosen;
                reset();
                donor = copy;
                if (!t.assembly) t.assembly = split_vehicle_assembly(vehicle, p, t);
                assembly = canonicalize_build(vehicle, p, t);
                draft = t;
                return {};
            }
            if (!editing(current) || !t.assembly) return {};
            if (code == asm_save_copy) {
                auto item = donor.value_or(snapshot());
                item.parts = canonicalize_build(vehicle, item.parts, t);
                item.tuning = t;
                item.name = (is_rideable(t) ? "组装车 " : "草稿 ") + std::to_string(slots.size() - 3);
                slots.push_back(item);
                selected = int(slots.size()) - 1;
                return {{}, "已另存到配装库", true};
            }
            if (code != asm_install) {
                const auto before_state = staged();
                const auto before_tuning = t;
                auto message = edit_assembly(code, t);
                if (!draft && t == current) return {{}, message};
                if (t != before_tuning) {
                    auto prev_item = before_state;
                    prev_item.tuning = before_tuning;
                    history.push_staged(prev_item);
                }
                assembly = canonicalize_build(vehicle, equipped, t);
                draft = t;
                return {{}, message};
            }
            code = confirm;
        }

        if (editing(current) &&
            (mechanics(code) || code == prev || code == next || (code >= part && code < loadout))) {
            return {};
        }
        if (mechanics(code) && vehicle == VehicleId::Bike && !in_library && pending < 0) {
            history.push_staged(staged());
            auto t = draft.value_or(current);
            adjust(t, preview(vehicle, equipped, row - 1), code, budget);
            draft = t;
            return {};
        }
        if (naming) {
            if (code == cancel) {
                naming = false;
            } else if (code == confirm) {
                while (!name.empty() && name.back() == ' ') name.pop_back();
                if (!name.empty()) chosen.name = name;
                naming = false;
                return {{}, "已更新配装名称", true};
            }
            return {};
        }
        if (code == cancel || code == library_page) {
            const bool open = code == library_page && !in_library;
            if (!draft || !draft->assembly) reset();
            pending = -1;
            in_library = open;
            return {};
        }
        if (code >= part && code < part + 5) {
            if (in_library || pending >= 0) reset();
            // Party-only items can be inspected but cannot stick to a legal draft.
            if (assembly && !budget_allows_illegal(budget)) {
                for (int i = 0; i < 5; ++i) {
                    if (part_is_illegal(assembly->slot(i))) assembly->slot(i) = equipped.slot(i);
                }
                preview_slot = -1;
                preview_key.clear();
            }
            row = code - part + 1;
            return {};
        }
        if (code >= loadout && code < loadout + 4) {
            if (!draft || !draft->assembly) reset();
            pending = -1;
            in_library = true;
            selected = std::min(int(slots.size()) - 1, page_first() + code - loadout);
            return {};
        }
        if (code == opponent && !rival) return {};
        if (code == personal_best || code == stock || code == opponent) {
            if (code == personal_best && !best) return {{}, "这条路线在本组还没有最佳成绩"};
            if (!draft || !draft->assembly) reset();
            in_library = false;
            pending = code;
            return {};
        }
        const int slot = row >= 1 && row <= 5 ? row - 1 : 0;
        if (in_library) {
            if (code == prev || code == next) {
                const int n = int(slots.size());
                selected = (selected + (code == next ? 1 : n - 1)) % n;
                pending = -1;
                return {};
            }
            if (code == previous_page || code == next_page) {
                selected = std::clamp(page_first() + (code == next_page ? 4 : -4), 0, int(slots.size()) - 1);
                pending = -1;
                return {};
            }
            if (code == duplicate) {
                auto copy = snapshot();
                copy.name = (vehicle == VehicleId::Bike ? "我的自行车 " : "我的摩托车 ") + std::to_string(slots.size() - 3);
                slots.push_back(copy);
                selected = int(slots.size()) - 1;
                pending = -1;
                return {{}, "已将当前整车另存为新方案", true};
            }
            if (code == remove && selected >= 4) { pending = remove; return {}; }
            if (code == confirm && pending == remove && selected >= 4) {
                slots.erase(slots.begin() + selected);
                selected = std::min(selected, int(slots.size()) - 1);
                pending = -1;
                return {{}, "已移除收藏", true};
            }
            if (code == restore && selected >= 4) return {};
            if (code == save || code == restore || code == rename) {
                pending = code == rename ? -1 : code;
                if (code == rename) {
                    naming = true;
                    name.clear();
                }
                return {};
            }
            if (code == confirm && (pending == save || pending == restore)) {
                const bool overwrite = pending == save;
                if (overwrite) {
                    chosen.parts = equipped;
                    chosen.tuning = current;
                    chosen.paint_id = paint_id;
                    chosen.look = profile.look_for(vehicle);
                } else {
                    chosen = default_loadouts().slots(vehicle)[selected];
                }
                pending = -1;
                return {{}, overwrite ? "已保存当前整车" : "已恢复默认配装", true};
            }
        } else if (code == prev || code == next || (code >= option && code < option + 10)) {
            const auto keys = slot_option_keys(vehicle, slot);
            std::string key;
            if (code == prev || code == next) {
                key = cycle_part_option(vehicle, slot, preview(vehicle, equipped, slot).slot(slot),
                                        code == next ? 1 : -1, budget_allows_illegal(budget));
            } else if (code - option < int(keys.size())) {
                key = keys[code - option];
            } else {
                return {};
            }
            history.push_staged(staged());
            if (!assembly) assembly = equipped;
            assembly->slot(slot) = key;
            pending = -1;
            row = slot + 1;
            preview_key = key;
            preview_slot = slot;
            return {};
        }
        if (code != confirm && code != rebalance) return {};
        auto candidate = preview(vehicle, equipped, slot);
        auto setup = candidate_tuning(vehicle, current);
        if (setup.assembly) {
            if (vehicle != setup.assembly->vehicle || !valid_assembly(*setup.assembly) || !is_rideable(setup)) {
                return {{}, vehicle == VehicleId::Trail ? "请补齐车架、双轮、前叉和后减震" : "还需要车架、前轮和后轮才能上路"};
            }
            candidate = canonicalize_build(vehicle, candidate, setup);
        }
        const auto summary = summarize_build(vehicle, candidate, budget, setup);
        if (!summary.valid) {
            if (summary.illegal) return {{}, "该配装仅限派对组"};
            if (code != rebalance || setup.assembly) return {{}, "超出预算 " + std::to_string(summary.over) + " 元"};
            const auto revised = budget_swap(vehicle, candidate, in_library || pending >= 0 ? -1 : slot, budget, setup);
            if (!revised || !summarize_build(vehicle, *revised, budget, setup).valid) {
                return {{}, "没有符合预算的换件方案"};
            }
            candidate = *revised;
        }
        if (room_cap >= 0 && setup.assembly && summary.total_price > room_cap) {
            return {{}, "超出房间预算 " + std::to_string(summary.total_price - room_cap) + " 元"};
        }
        history.push_installed(snapshot());
        if (const auto* style = preview_style(vehicle)) {
            if (awards.allowed(style->paint_id)) paint_id = style->paint_id;
            profile.look_for(vehicle) = style->look;
        }
        reset();
        return {candidate, "已装上并保存", true, setup};
    }

private:
    std::string edit_trail_assembly(int code, BikeAssembly& kit) {
        if (code >= asm_trail_focus && code < asm_trail_focus + 12) {
            editor.focus_motor(code - asm_trail_focus);
            return {};
        }
        if (code >= asm_trail_page && code < asm_trail_page + trail_pages) {
            editor.page = code - asm_trail_page;
            editor.focus = 0;
            return {};
        }
        if (code >= asm_select_gear && code < asm_select_gear + 5) {
            editor.gear = code - asm_select_gear;
            editor.focus = 1;
            return {};
        }
        auto& items = kit.items;
        auto remove_mount = [&](std::string_view mount) {
            std::erase_if(items, [&](const auto& i) { return i.mount == mount; });
        };
        if (code >= asm_spring_less && code < asm_spring_reset + 4) {
            const int index = (code - asm_spring_less) % 10;
            if (index >= 4) return {};
            editor.page = 4;
            editor.focus = index;
            if (!find_component(kit, index < 2 ? "fork" : "shock")) return index < 2 ? "请先装上前叉" : "请先装上后减震";
            auto& trim = kit.suspension[index / 2];
            int& value = index % 2 ? trim.damping : trim.stiffness;
            const int next = code >= asm_spring_reset ? 0 : value + (code < asm_spring_more ? -trail::trim_step : trail::trim_step);
            if (!trail::valid_trim(next)) return "已到这项的调节边界";
            value = next;
            return {};
        }
        if (code >= asm_mode_less && code <= asm_tooth_reset) {
            if (!find_component(kit, "gearbox")) return "请先到动力页装上变速箱";
            if (code <= asm_automatic) {
                editor.focus = 0;
                kit.engaged = code == asm_automatic ? 0 : (kit.engaged + (code == asm_mode_less ? 5 : 1)) % 6;
                return {};
            }
            editor.focus = 2;
            const auto mount = trail::gear_mount[editor.gear];
            const int stock_t = trail::stock_teeth[editor.gear];
            const auto* part = find_component(kit, mount);
            const int n = code == asm_tooth_reset ? stock_t : (part ? part->teeth : stock_t) + (code == asm_tooth_less ? -1 : 1);
            if (std::abs(n - stock_t) > stock_t / 5) return "已到此挡齿数边界";
            remove_mount(mount);
            if (n != stock_t) items.push_back({mount, "stock", n});
            return {};
        }
        if (code < asm_trail_back || code >= asm_trail_detach + 12) return {};
        const int i = (code - asm_trail_back) % 20;
        if (i >= int(trail_mounts.size())) return {};
        editor.focus_motor(i);
        const auto mount = trail_mounts[i];
        if (code >= asm_trail_detach) {
            remove_mount(mount);
            if (i == 3 || i == 4) kit.suspension[i - 3] = {};
            if (i == 7) {
                kit.engaged = 0;
                std::erase_if(items, [](const auto& part) { return trail::gear_index(part.mount) >= 0; });
            }
            return {};
        }
        const int dir = code < asm_trail_next ? -1 : 1;
        auto it = std::find_if(items.begin(), items.end(), [&](const auto& part) { return part.mount == mount; });
        if (it == items.end()) {
            items.push_back({mount, "stock", i == 9 ? trail::stock_final : 0});
        } else if (i == 8) {
            remove_mount(mount);
        } else if (i == 9) {
            it->teeth = std::clamp(it->teeth + dir, trail::min_final, trail::max_final);
        } else {
            const auto keys = trail::options(mount);
            const int pos = int(std::find(keys.begin(), keys.end(), it->key) - keys.begin());
            const int n = int(keys.size());
            if (n) it->key = keys[(pos + n + dir) % n];
        }
        return {};
    }

    std::string edit_assembly(int code, DrivingTuning& t) {
        if (!t.assembly) return {};
        const bool motor = t.assembly->vehicle == VehicleId::Trail;
        if (!motor && code >= asm_road && code <= asm_drive) {
            editor.page = code - asm_road;
            editor.focus = 0;
            return {};
        }
        auto before = t;
        auto& kit = *t.assembly;
        auto& parts = kit.items;
        auto remove_mount = [&](const auto& m) {
            std::erase_if(parts, [&](const auto& i) { return i.mount == m; });
        };
        if (code == asm_blank) {
            kit.items.clear();
            kit.engaged = 0;
            kit.suspension = {};
            t.front_brake_share = 0;
            editor.page = editor.focus = editor.gear = 0;
        } else if (motor && code != asm_brake_less && code != asm_brake_more && code != asm_brake_auto) {
            const auto message = edit_trail_assembly(code, kit);
            if (!message.empty()) return message;
        } else if (code >= asm_cycle_back && code < asm_detach + int(bike_mounts.size())) {
            const int idx = (code - asm_cycle_back) % 10;
            if (idx >= int(bike_mounts.size())) return {};
            editor.page = idx >= 4 ? 1 : 0;
            editor.focus = idx % 4;
            const auto mount = bike_mounts[idx];
            const auto* item = find_component(kit, mount);
            const auto keys = slot_option_keys(VehicleId::Bike, component_slot(mount));
            const int n = int(keys.size());
            const int pos = item ? int(std::find(keys.begin(), keys.end(), item->key) - keys.begin()) : -1;
            remove_mount(mount);
            if (code < asm_detach) {
                const int index = pos < 0 ? 0 : (pos + n + (code < asm_cycle_next ? -1 : 1)) % n;
                parts.push_back({mount, keys[index]});
            }
        } else if (code == asm_toggle_chain) {
            if (find_component(kit, "chain")) remove_mount("chain");
            else parts.push_back({"chain", "stock"});
        } else if (code == asm_toggle_ring || code == asm_ring_less || code == asm_ring_more) {
            const auto* ring = find_component(kit, "ring");
            const int teeth = ring ? std::clamp(ring->teeth + (code == asm_ring_less ? -1 : 1), min_ring, max_ring) : stock_ring;
            const bool erase_ring = ring && code == asm_toggle_ring;
            remove_mount("ring");
            if (!erase_ring) parts.push_back({"ring", "stock", teeth});
        } else if (code == asm_brake_less || code == asm_brake_more || code == asm_brake_auto) {
            const int pct = t.front_brake_share > 0 ? int(std::lround(t.front_brake_share * 100)) : 55;
            t.front_brake_share = code == asm_brake_auto ? 0 : std::clamp(pct + (code == asm_brake_less ? -5 : 5), 30, 90) / 100.;
        } else {
            const auto m = resolve_assembly(kit);
            auto used = [&](int teeth) { return std::binary_search(m.cogs.begin(), m.cogs.end(), teeth); };
            if (code == asm_add_cog) {
                if (m.cogs.size() >= max_sprockets) return "后轮已装满 12 片飞轮";
                for (int d = 0; d <= max_cog - min_cog; ++d) {
                    int candidate = stock_cog;
                    if (!m.cogs.empty()) {
                        if (!d) continue;
                        const int start = m.cog + 3;
                        candidate = min_cog + (start - min_cog + d - 1) % (max_cog - min_cog + 1);
                    }
                    if (!used(candidate)) {
                        parts.push_back({"cog", "stock", candidate});
                        kit.engaged = candidate;
                        break;
                    }
                }
            } else if (code >= asm_pick && code < asm_pick + int(m.cogs.size())) {
                kit.engaged = m.cogs[code - asm_pick];
            } else if (code == asm_remove_cog) {
                std::erase_if(parts, [&](const auto& i) { return i.mount == "cog" && i.teeth == m.cog; });
                kit.engaged = m.cogs.size() < 2 ? 0 : m.cogs.front() == m.cog ? m.cogs[1] : m.cogs.front();
            } else if ((code == asm_cog_less || code == asm_cog_more) && m.cog) {
                int teeth = m.cog;
                do { teeth += code == asm_cog_less ? -1 : 1; } while (used(teeth));
                if (teeth < min_cog || teeth > max_cog) return "已到可用齿数边界";
                for (auto& i : parts) {
                    if (i.mount == "cog" && i.teeth == kit.engaged) i.teeth = teeth;
                }
                kit.engaged = teeth;
            }
        }
        if (!valid_assembly(kit)) {
            t = before;
            return motor ? "相邻挡的齿数须逐挡递减" : "这组零件无法装配";
        }
        project_assembly(t);
        return {};
    }
};

} // namespace forzero
