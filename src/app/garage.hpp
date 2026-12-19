#pragma once

#include "app/garage_models.hpp"
#include "app/garage_style.hpp"
#include "race/player_profile.hpp"

#include <optional>

namespace forzero {

struct GarageResult {
    std::optional<BikeParts> install;
    std::string toast;
    bool save = false;
};

// A preview never changes the equipped build. Only a validated GarageResult is
// handed to the live simulation and profile writer.
struct GarageState {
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
        part = 100,
        option = 110,
        loadout = 120
    };

    const GarageModels *models = nullptr;
    BikeStyle equipped_style{}, pending_style{};
    std::string pending_paint;
    PaintAwards awards;
    int style_row=0;
    bool styling=false;
    float angle=0;

    const SimParams *params = nullptr;
    const GarageLibrary *library = nullptr;
    std::optional<BikeParts> best, rival;
    bool in_library = false, naming = false;
    int selected = 0;
    int pending = -1;
    int preview_slot = -1;
    std::string preview_key, name;

    void reset() {
        styling=false;
        angle=0;
        in_library = naming = false;
        pending = preview_slot = -1;
        preview_key.clear();
        name.clear();
    }

    enum StyleAction { open_style=0, rotate_left=10, rotate_right, apply_style, cancel_style, color_start=20 };
    bool edit_style(int code,PlayerProfile& profile,std::string& paint) {
        if (code==open_style) {
            reset();
            styling=true;
            pending_style=profile.look;
            pending_paint=paint;
            style_row=0;
        } else if (!styling) return false;
        else if (code==apply_style) {
            profile.look=pending_style;
            if (awards.allowed(pending_paint)) paint=pending_paint;
            reset();
            return true;
        } else if (code==cancel_style) reset();
        else if (code==rotate_left || code==rotate_right) {
            angle=std::remainder(angle+(code==rotate_left?-.5235988f:.5235988f),6.2831853f);
        } else if (code>=color_start) {
            const auto colors=bike_paints();
            if (code-color_start<int(colors.size())) pending_paint=colors[code-color_start].id;
        } else if (std::abs(code)<=5) {
            style_row=std::abs(code)-1;
            auto& k=pending_style[style_row];
            const int n=styles[style_row].count;
            k=(k+n+(code<0?-1:1))%n;
        }
        return false;
    }

    void append(std::string_view input) {
        if (naming)
            name = clean_loadout_name(name + std::string(input));
    }
    void erase() {
        if (!naming || name.empty())
            return;
        size_t i = name.size() - 1;
        while (i && (name[i] & 192) == 128)
            --i;
        name.resize(i);
    }

    const GarageLoadout &selection(VehicleId vehicle) const {
        return (library ? *library : default_loadouts()).slots(vehicle)[selected];
    }
    BikeParts preview(VehicleId vehicle, const BikeParts &equipped, int slot) const {
        if (in_library)
            return selection(vehicle).parts;
        if (pending == stock)
            return {};
        if (pending==opponent && rival) return *rival;
        if (pending == personal_best && best)
            return *best;
        BikeParts result = equipped;
        if (slot >= 0 && slot < 5 && preview_slot == slot)
            result.slot(slot) = preview_key;
        return result;
    }

    GarageResult command(int code, VehicleId vehicle, int &row, const BikeParts &equipped, BudgetClass budget,
                         std::string &paint_id, PlayerProfile &profile) {
        library = &profile.loadouts;
        auto &slots = profile.loadouts.slots(vehicle);
        auto &chosen = slots[selected];
        if (naming) {
            if (code == cancel) {
                naming = false;
            } else if (code == confirm) {
                while (!name.empty() && name.back() == ' ')
                    name.pop_back();
                chosen.name = name.empty() ? default_loadouts().slots(vehicle)[selected].name : name;
                naming = false;
                return {{}, "已更新配装名称", true};
            }
            return {};
        }
        if (code == cancel || code == library_page) {
            const bool open = code == library_page && !in_library;
            reset();
            in_library = open;
            return {};
        }
        if (code >= part && code < part + 5) {
            reset();
            row = code - part + 1;
            return {};
        }
        if (code >= loadout && code < loadout + 4) {
            reset();
            in_library = true;
            selected = code - loadout;
            return {};
        }
        if (code==opponent && !rival) return {};
        if (code == personal_best || code == stock || code==opponent) {
            if (code == personal_best && !best)
                return {{}, "这条路线在本组还没有最佳成绩"};
            reset();
            pending = code;
            return {};
        }
        const int slot = row >= 1 && row <= 5 ? row - 1 : 0;
        if (in_library) {
            if (code == prev || code == next) {
                selected = (selected + (code == next ? 1 : 3)) % 4;
                pending = -1;
                return {};
            }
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
                    if (vehicle == VehicleId::Bike) {
                        chosen.paint_id = paint_id;
                        chosen.look = profile.look;
                    }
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
            } else
                return {};
            reset();
            row = slot + 1;
            preview_key = key;
            preview_slot = slot;
            return {};
        }
        if (code != confirm && code != rebalance)
            return {};
        auto candidate = preview(vehicle, equipped, slot);
        const auto summary = summarize_budget(vehicle, candidate, budget);
        if (!summary.valid) {
            if (summary.illegal)
                return {{}, "该配装仅限派对组"};
            if (code != rebalance)
                return {{}, "超出预算 " + std::to_string(summary.over) + " 元"};
            const auto revised = budget_swap(vehicle, candidate, in_library ? -1 : slot, budget);
            if (!revised)
                return {{}, "没有符合预算的换件方案"};
            candidate = *revised;
        }
        if (in_library && vehicle == VehicleId::Bike) {
            if (awards.allowed(chosen.paint_id)) paint_id = chosen.paint_id;
            profile.look = chosen.look;
        }
        reset();
        return {candidate, "已装上并保存", true};
    }
};
} // namespace forzero
