#pragma once

#include "app/garage_models.hpp"
#include "app/assembly_editor.hpp"
#include "app/garage_style.hpp"
#include "race/player_profile.hpp"
#include "race/tuning_io.hpp"
#include "sim/bike_bench.hpp"

#include <optional>

namespace forzero {

struct GarageResult {
    std::optional<BikeParts> install;
    std::string toast;
    bool save = false;
    std::optional<DrivingTuning> tuning{};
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
        duplicate, remove, previous_page, next_page,
        rear_prev, rear_next, front_less, front_more, gear_less, gear_more, reset_setup,
        test_section, spin_left, spin_right, undo_setup, redo_setup, details, copy_setup, paste_setup, toggle_bench,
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
    DrivingTuning rival_tuning{};
    bool in_library = false, naming = false;
    int selected = 0;
    std::optional<DrivingTuning> draft, best_tuning;
    std::optional<BikeParts> assembly;
    std::optional<BikeBenchResult> baseline, tested, original;
    bool can_test=false, repeat=false, detail=false, show_bench=false;
    AssemblyEditor editor;
    std::optional<GarageLoadout> donor;
    bool editing(const DrivingTuning& active) const {
        return !in_library && pending<0 && !styling && (draft?draft->assembly.has_value():active.assembly.has_value());
    }
    std::vector<GarageLoadout> undo, redo;
    std::vector<GarageLoadout> staged_undo, staged_redo;
    // A result preview uses the fitted bike. Leave an unrelated saved draft
    // alone for this visit, even when the suggestion is discarded or installed.
    bool keep_saved_draft=false;
    const GarageLoadout* preview_style(VehicleId v) const {
        if (in_library) return &selection(v);
        return donor && pending<0 ? &*donor : nullptr;
    }
    bool save_draft(PlayerProfile& profile,VehicleId v,const BikeParts& installed,const DrivingTuning& current) const {
        if (keep_saved_draft || in_library || pending>=0 || styling) return false;
        auto& saved=profile.draft_for(v);
        std::optional<GarageLoadout> next;
        if ((assembly && *assembly!=installed) || (draft && *draft!=current) ||
            (donor && (donor->paint_id!=profile.paint_for(v) || donor->look!=profile.look_for(v))))
            next=GarageLoadout{"预选",assembly.value_or(installed),donor?donor->paint_id:profile.paint_for(v),
                               donor?donor->look:profile.look_for(v),draft.value_or(current)};
        if (next==saved) return false;
        saved=std::move(next);
        return true;
    }
    void resume_draft(PlayerProfile& profile,VehicleId v) {
        keep_saved_draft=false;
        if (const auto& item=profile.draft_for(v)) {
            assembly=item->parts;
            draft=item->tuning;
            if (item->paint_id!=profile.paint_for(v) || item->look!=profile.look_for(v)) donor=*item;
        }
    }
    DrivingTuning candidate_tuning(VehicleId v,const DrivingTuning& active) const {
        if (in_library) return selection(v).tuning;
        if (pending==personal_best) return best_tuning.value_or(DrivingTuning{});
        if (pending==opponent) return rival_tuning;
        if (pending==stock) return {};
        return draft.value_or(active);
    }
    static bool mechanics(int code) { return code>=rear_prev && code<=reset_setup; }
    static void adjust(DrivingTuning& t,const BikeParts& parts,int code,BudgetClass budget) {
        const int dir=(code==rear_prev || code==front_less || code==gear_less)?-1:1;
        if (code==rear_prev || code==rear_next) {
            auto keys=slot_option_keys(0);
            if (!budget_allows_illegal(budget))
                std::erase_if(keys,[](const auto& key){return part_is_illegal(key);});
            keys.insert(keys.begin(),"");
            auto i=std::find(keys.begin(),keys.end(),t.rear_tyre);
            const int n=int(keys.size());
            t.rear_tyre=keys[(int(i-keys.begin())+n+dir)%n];
        } else if (code==front_less || code==front_more) {
            const int pct=t.front_brake_share==0 ? (dir>0?60:50) : int(std::lround(t.front_brake_share*100))+dir*5;
            t.front_brake_share=pct<30 || pct>90 ? 0. : pct/100.;
        } else if (code==gear_less || code==gear_more) {
            const double ratio=t.drive_ratio>0?t.drive_ratio:fitted_drive_ratio(parts);
            t.drive_ratio=std::clamp(std::round((ratio+dir*.04)*100)/100,1.8832,2.3968);
        } else if (code==reset_setup) {
            t.rear_tyre.clear(); t.front_brake_share=t.drive_ratio=0;
        }
    }
    int page_first() const { return selected/4*4; }
    void clear_history() { undo.clear(); redo.clear(); }
    static void remember(std::vector<GarageLoadout>& history,const GarageLoadout& item) {
        if (history.size()==40) history.erase(history.begin());
        history.push_back(item);
    }
    int pending = -1;
    int preview_slot = -1;
    std::string preview_key, name;

    void reset() {
        styling=false;
        editor.clear();
        staged_undo.clear(); staged_redo.clear();
        donor.reset();
        draft.reset();
        assembly.reset();
        angle=0;
        in_library = naming = false;
        pending = preview_slot = -1;
        preview_key.clear();
        name.clear();
    }

    void stage_advice(const BuildAdvice& tip,int& row,const BikeParts& equipped,const DrivingTuning& current) {
        keep_saved_draft=draft && (assembly!=tip.parts || *draft!=tip.tuning);
        reset();
        row=tip.slot+1;
        assembly=tip.parts;
        if (tip.tuning.assembly) {
            draft=tip.tuning;
            AssemblyEditor::remember(editor.past,current);
            if(tip.tuning.assembly->vehicle==VehicleId::Trail) editor.focus_motor(tip.slot==0?1:7);
            else {
                editor.page=tip.slot==0 ? 0 : 2;
                editor.focus=tip.slot==0 ? 1 : 0;
            }
        } else {
            remember(staged_undo,{"",equipped,"",{},current});
        }
    }

    enum StyleAction { open_style=0, rotate_left=10, rotate_right, apply_style, cancel_style, color_start=20 };
    bool edit_style(int code,PlayerProfile& profile,std::string& paint,VehicleId vehicle=VehicleId::Bike) {
        if (code==open_style) {
            if(naming) return false;
            const auto* source=preview_style(vehicle);
            styling=true;
            pending_style=source?source->look:profile.look_for(vehicle);
            pending_paint=source?source->paint_id:paint;
            style_row=0;
        } else if (!styling) return false;
        else if (code==apply_style) {
            profile.look_for(vehicle)=pending_style;
            if (awards.allowed(pending_paint)) paint=pending_paint;
            donor.reset();
            in_library=false;
            pending=-1;
            styling=false;
            return true;
        } else if (code==cancel_style) styling=false;
        else if (code==rotate_left || code==rotate_right) {
            angle=std::remainder(angle+(code==rotate_left?-.5235988f:.5235988f),6.2831853f);
        } else if (code>=color_start) {
            const auto colors=bike_paints();
            if (code-color_start<int(colors.size())) pending_paint=colors[code-color_start].id;
        } else if (std::abs(code)<=5) {
            style_row=std::abs(code)-1;
            auto& k=pending_style[style_row];
            const int n=style_menu(vehicle)[style_row].count;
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

    GarageResult collect(std::string_view data,VehicleId vehicle,PlayerProfile& profile) {
        if(!in_library || naming) return {};
        auto shared=read_shared_loadout(data);
        if(!shared) return {{},"没有读到有效的配装，请复制完整内容"};
        if(shared->vehicle!=vehicle) return {{},vehicle==VehicleId::Bike?
            "这是摩托车配装，请先切换车型":"这是自行车配装，请先切换车型"};
        library=&profile.loadouts;
        auto& slots=profile.loadouts.slots(vehicle);
        pending=-1;
        if(const auto it=std::find(slots.begin(),slots.end(),shared->build);it!=slots.end()) {
            selected=int(it-slots.begin());
            return {{},"配装库已有这套车，已选中"};
        }
        auto name=shared->build.name;
        slots.push_back(std::move(shared->build));
        selected=int(slots.size())-1;
        return {{},"已收藏  "+name,true};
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
        BikeParts result = assembly.value_or(equipped);
        if (slot >= 0 && slot < 5 && preview_slot == slot)
            result.slot(slot) = preview_key;
        return result;
    }

    GarageResult command(int code, VehicleId vehicle, int &row, const BikeParts &equipped, BudgetClass budget,
                         std::string &paint_id, PlayerProfile &profile,int room_cap=-1) {
        library = &profile.loadouts;
        auto &slots = profile.loadouts.slots(vehicle);
        if (selected<0 || selected>=int(slots.size())) selected=0;
        auto &chosen = slots[selected];
        const auto& current=vehicle==VehicleId::Bike?profile.tuning:profile.trail_tuning;
        auto snapshot=[&](){
            GarageLoadout item{"",equipped};
            item.tuning=current;
            item.paint_id=paint_id; item.look=profile.look_for(vehicle);
            return item;
        };
        if (code==spin_left || code==spin_right) {
            angle=std::remainder(angle+(code==spin_left?-.392699f:.392699f),6.2831853f);
            return {};
        }
        if (code==toggle_bench) { show_bench=!show_bench; detail=false; return {}; }
        if (code==details) { detail=!detail; return {}; }
        using E=AssemblyEditor;
        // Once installed, the same buttons walk the whole-build history.
        // A live draft always owns undo/redo, even at its oldest edit.
        if(editing(current) && !draft) {
            if(code==E::undo) code=undo_setup;
            if(code==E::redo) code=redo_setup;
        }
        if(!naming && code>=E::open && code<E::end) {
            if(code==E::discard) {reset();return {};}
            auto t=candidate_tuning(vehicle,current);
            if(code==E::open) {
                auto p=preview(vehicle,equipped,row-1);
                std::optional<GarageLoadout> copy;
                if(in_library) copy=chosen;
                reset();
                donor=copy;
                if(!t.assembly) t.assembly=vehicle==VehicleId::Trail?trail::split(p):split_bike(p,t);
                assembly=project_assembly(t);
                draft=t;
                return {};
            }
            if(!editing(current) || !t.assembly) return {};
            if(code==E::save_copy) {
                auto item=donor.value_or(snapshot());
                item.parts=project_assembly(t);
                item.tuning=t;
                item.name=(resolve_assembly(*t.assembly).rideable?"组装车 ":"草稿 ")+std::to_string(slots.size()-3);
                slots.push_back(item);
                selected=int(slots.size())-1;
                return {{},"已另存到配装库",true};
            }
            if(code!=E::install) {
                auto message=editor.edit(code,t);
                if(!draft && t==current) return {{},message};
                assembly=project_assembly(t);
                draft=t;
                return {{},message};
            }
            code=confirm;
        }
        if(editing(current) &&
           (mechanics(code) || code==prev || code==next || (code>=part && code<loadout))) return {};
        auto staged=[&](){
            auto item=snapshot();
            item.parts=assembly.value_or(equipped);
            item.tuning=draft.value_or(current);
            return item;
        };
        auto before_edit=[&]() {
            remember(staged_undo,staged());
            staged_redo.clear();
        };
        if (mechanics(code) && vehicle==VehicleId::Bike && !in_library && pending<0) {
            before_edit();
            auto t=draft.value_or(current);
            adjust(t,preview(vehicle,equipped,row-1),code,budget);
            draft=t;
            return {};
        }
        if (code==undo_setup || code==redo_setup) {
            auto& edits=code==undo_setup?staged_undo:staged_redo;
            if (!edits.empty()) {
                remember(code==undo_setup?staged_redo:staged_undo,staged());
                assembly=edits.back().parts;
                draft=edits.back().tuning;
                edits.pop_back();
                preview_slot=pending=-1;
                preview_key.clear();
                return {};
            }
            if (!staged_undo.empty() || !staged_redo.empty()) return {};
            auto& from=code==undo_setup?undo:redo;
            auto& to=code==undo_setup?redo:undo;
            if(from.empty()) return {};
            auto item=from.back();
            if(!build_cost(vehicle,item.parts,budget,item.tuning).valid) return {{},"请先切换到合适的预算"};
            from.pop_back(); remember(to,snapshot());
            paint_id=item.paint_id; profile.look_for(vehicle)=item.look;
            reset();
            return {item.parts,code==undo_setup?"已撤销改装":"已重做改装",true,item.tuning};
        }
        if (naming) {
            if (code == cancel) {
                naming = false;
            } else if (code == confirm) {
                while (!name.empty() && name.back() == ' ')
                    name.pop_back();
                if (!name.empty()) chosen.name=name;
                naming = false;
                return {{}, "已更新配装名称", true};
            }
            return {};
        }
        if (code == cancel || code == library_page) {
            const bool open = code == library_page && !in_library;
            if (!draft || !draft->assembly) reset();
            pending=-1;
            in_library = open;
            return {};
        }
        if (code >= part && code < part + 5) {
            if (in_library || pending>=0) reset();
            // Party-only items can be inspected but cannot stick to a legal draft.
            if (assembly && !budget_allows_illegal(budget)) {
                for (int i=0;i<5;++i)
                    if (part_is_illegal(assembly->slot(i))) assembly->slot(i)=equipped.slot(i);
                preview_slot=-1;
                preview_key.clear();
            }
            row = code - part + 1;
            return {};
        }
        if (code >= loadout && code < loadout + 4) {
            if (!draft || !draft->assembly) reset();
            pending=-1;
            in_library = true;
            selected = std::min(int(slots.size())-1,page_first()+code-loadout);
            return {};
        }
        if (code==opponent && !rival) return {};
        if (code == personal_best || code == stock || code==opponent) {
            if (code == personal_best && !best)
                return {{}, "这条路线在本组还没有最佳成绩"};
            if(!draft || !draft->assembly) reset();
            in_library=false;
            pending = code;
            return {};
        }
        const int slot = row >= 1 && row <= 5 ? row - 1 : 0;
        if (in_library) {
            if (code == prev || code == next) {
                const int n=int(slots.size());
                selected = (selected + (code == next ? 1 : n-1)) % n;
                pending = -1;
                return {};
            }
            if (code==previous_page || code==next_page) {
                selected=std::clamp(page_first()+(code==next_page?4:-4),0,int(slots.size())-1);
                pending=-1;
                return {};
            }
            if (code==duplicate) {
                auto copy=snapshot();
                copy.name=(vehicle==VehicleId::Bike?"我的自行车 ":"我的摩托车 ")+std::to_string(slots.size()-3);
                slots.push_back(copy);
                selected=int(slots.size())-1;
                pending=-1;
                return {{},"已将当前整车另存为新方案",true};
            }
            if (code==remove && selected>=4) { pending=remove; return {}; }
            if (code==confirm && pending==remove && selected>=4) {
                slots.erase(slots.begin()+selected);
                selected=std::min(selected,int(slots.size())-1);
                pending=-1;
                return {{},"已移除收藏",true};
            }
            if (code==restore && selected>=4) return {};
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
                    chosen.paint_id=paint_id;
                    chosen.look=profile.look_for(vehicle);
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
            before_edit();
            if (!assembly) assembly=equipped;
            assembly->slot(slot)=key;
            pending=-1;
            row = slot + 1;
            preview_key = key;
            preview_slot = slot;
            return {};
        }
        if (code != confirm && code != rebalance)
            return {};
        auto candidate = preview(vehicle, equipped, slot);
        auto setup=candidate_tuning(vehicle,current);
        if(setup.assembly) {
            if(vehicle!=setup.assembly->vehicle || !valid_assembly(*setup.assembly) || !resolve_assembly(*setup.assembly).rideable)
                return {{},vehicle==VehicleId::Trail?"请补齐车架、双轮、前叉和后减震":"还需要车架、前轮和后轮才能上路"};
            candidate=project_assembly(setup);
        }
        const auto summary = build_cost(vehicle,candidate,budget,setup);
        if (!summary.valid) {
            if (summary.illegal)
                return {{}, "该配装仅限派对组"};
            if (code != rebalance || setup.assembly)
                return {{}, "超出预算 " + std::to_string(summary.over) + " 元"};
            const auto revised = budget_swap(vehicle, candidate, in_library || pending>=0 ? -1 : slot, budget,setup);
            if (!revised || !build_cost(vehicle,*revised,budget,setup).valid)
                return {{}, "没有符合预算的换件方案"};
            candidate = *revised;
        }
        if(room_cap>=0 && setup.assembly && summary.total_price>room_cap)
            return {{},"超出房间预算 "+std::to_string(summary.total_price-room_cap)+" 元"};
        remember(undo,snapshot()); redo.clear();
        if (const auto* style=preview_style(vehicle)) {
            if (awards.allowed(style->paint_id)) paint_id = style->paint_id;
            profile.look_for(vehicle) = style->look;
        }
        reset();
        return {candidate, "已装上并保存", true, setup};
    }
};
} // namespace forzero
