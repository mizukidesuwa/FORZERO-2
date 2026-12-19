#include "app/garage.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace forzero;
namespace fs = std::filesystem;

namespace {
void check(bool ok, const std::string &label) {
    if (!ok)
        throw std::runtime_error(label);
}

void check_swaps(VehicleId v, BikeParts &parts, int depth, int &count) {
    if (depth < 5) {
        for (const auto &key : slot_option_keys(v, depth)) {
            parts.slot(depth) = key;
            check_swaps(v, parts, depth + 1, count);
        }
        return;
    }
    const auto all = summarize_budget(v, parts, BudgetClass::Party);
    check(all.valid, "Party must allow every part");
    check(summarize_budget(v, parts, BudgetClass::Open).valid == !all.illegal, "Open eligibility");
    for (auto budget : {BudgetClass::Cap400, BudgetClass::Cap700}) {
        const int cap = budget_class_limit(budget);
        check(summarize_budget(v, parts, budget).valid == (!all.illegal && all.total_price <= cap), "cap boundary");
        for (int keep = 0; keep < 5; ++keep) {
            ++count;
            const auto result = budget_swap(v, parts, keep, budget);
            if (all.illegal || all.total_price <= cap) {
                check(!result, "unexpected swap");
                continue;
            }
            check(result && result->slot(keep) == parts.slot(keep), "lost preview");
            const auto final = summarize_budget(v, *result, budget);
            check(final.valid, "invalid swap");
            int changes = 0;
            for (int i = 0; i < 5; ++i) {
                if (result->slot(i) == parts.slot(i))
                    continue;
                ++changes;
                check(result->slot(i) == "stock", "replacement other than stock");
            }
            // Independent search over combinations of the four unlocked slots.
            for (int mask = 0; mask < 16; ++mask) {
                int spent = part_price(v, keep, parts.slot(keep)), edits = 0, bit = 1;
                for (int i = 0; i < 5; ++i) {
                    if (i == keep)
                        continue;
                    if (mask & bit)
                        spent += part_price(v, i, parts.slot(i));
                    else if (parts.slot(i) != "stock")
                        ++edits;
                    bit *= 2;
                }
                check(spent > cap || edits > changes || (edits == changes && spent <= final.total_price),
                      "missed a better budget swap");
            }
        }
    }
}

void exercise(VehicleId v, PlayerProfile &p) {
    GarageState state;
    int row = 0;
    auto &installed = v == VehicleId::Bike ? p.parts : p.trail_parts;
    auto run = [&](int command, BudgetClass budget = BudgetClass::Open) {
        return state.command(command, v, row, installed, budget, p.paint_id, p);
    };
    for (int slot = 0; slot < 5; ++slot) {
        const auto keys = slot_option_keys(v, slot);
        run(GarageState::part + slot);
        int i = 0;
        for (const auto &key : keys) {
            const auto old = installed;
            check(!run(GarageState::option + i++).install && installed == old, "preview mutated build");
            check(state.preview(v, old, slot).slot(slot) == key, "preview key");
            const auto result = run(GarageState::confirm);
            check(bool(result.install) == !part_is_illegal(key), "ban check");
            if (result.install)
                installed = *result.install;
        }
    }
    run(GarageState::stock);
    installed = run(GarageState::confirm).install.value();
    check(installed == BikeParts{}, "restore stock");
    state.best = default_loadouts().slots(v)[0].parts;
    run(GarageState::personal_best);
    check(!run(GarageState::confirm, BudgetClass::Cap400).install, "over-budget PB");
    installed = run(GarageState::confirm).install.value();
    check(summarize_budget(v, installed, BudgetClass::Open).total_price == (v == VehicleId::Bike ? 1120 : 1010),
          "wrong vehicle used for PB price");
    run(GarageState::part);
    run(GarageState::option + 2);
    check(!run(GarageState::confirm, BudgetClass::Cap400).install, "over-budget installation");
    installed = run(GarageState::rebalance, BudgetClass::Cap400).install.value();
    check(installed.tyres == (v == VehicleId::Bike ? "traction" : "mud"), "rebalance preview");
    const auto captured = installed;
    for (int i = 0; i < 4; ++i) {
        auto &slot = p.loadouts.slots(v)[i];
        run(GarageState::loadout + i);
        run(GarageState::save);
        check(slot == default_loadouts().slots(v)[i], "save before confirmation");
        check(run(GarageState::confirm).save, "save");
        run(GarageState::rename);
        state.append("爬坡\n\u202e🚴");
        state.erase();
        state.append(std::to_string(i));
        check(run(GarageState::confirm).save && slot.name == "爬坡" + std::to_string(i), "rename");
        installed = {};
        if (v == VehicleId::Bike)
            p.paint_id = "classic";
        installed = run(GarageState::confirm, BudgetClass::Cap400).install.value();
        check(installed == captured && p.paint_id == "red", "restore parts and paint");
        if (i != 3)
            continue;
        run(GarageState::loadout + i);
        run(GarageState::restore);
        check(run(GarageState::confirm).save && slot == default_loadouts().slots(v)[i], "restore default slot");
    }
}
} // namespace

int main() try {
    RideFeedback feedback;
    Rider rider{};
    rider.position={1,0,0};
    rider.previous_rise=.04;
    rider.surface_kind="gravel";
    feedback.step({},rider,180);
    check(!feedback.advice(VehicleId::Bike,{},1001),"below both thresholds");
    const auto climb=feedback.advice(VehicleId::Bike,{},1000);
    check(climb && climb->part=="short" && climb->percent==18,"4 percent uphill, 18 percent of time");
    rider.hazard="water";
    feedback.step({},rider,20);
    check(feedback.climb==180 && feedback.gravel==200,"hazard excludes hill");
    auto trail=feedback.advice(VehicleId::Trail,{},1000);
    check(trail && trail->part=="mud" && trail->percent==20,"trail gravel");
    BikeParts installed;
    installed.tyres="mud";
    auto other=feedback.advice(VehicleId::Trail,installed,1000);
    check(other && other->part=="climb","second recommendation");
    GarageState style;
    PlayerProfile copy;
    auto paint=copy.paint_id;
    style.edit_style(GarageState::open_style,copy,paint);
    style.pending_paint="obsidian";
    style.edit_style(1,copy,paint);
    check(copy.look==BikeStyle{} && style.edit_style(GarageState::apply_style,copy,paint) &&
          paint=="classic" && copy.look[0]==1,"locked paint preview");
    style.awards.gold=6;
    check(style.awards.allowed("amethyst") && !style.awards.allowed("obsidian"),"six golds");
    style.awards.author=1;
    check(style.awards.allowed("obsidian"),"author medal");
    int row=1;
    style.rival=installed;
    style.command(GarageState::opponent,VehicleId::Trail,row,{},BudgetClass::Open,paint,copy);
    check(style.preview(VehicleId::Trail,{},0)==installed && copy.trail_parts==BikeParts{},"preview opponent");
    check(style.command(GarageState::confirm,VehicleId::Trail,row,{},BudgetClass::Open,paint,copy).install==installed,
          "confirm opponent build");
    PlayerProfile p;
    p.paint_id = "red";
    p.reverse=true;
    p.laps=3;
    p.traffic=3;
    p.traffic_hints=false;
    p.team_size=2;
    p.team_difficulty=3;
    p.team_wins["bloomsbury:test:r:2:bike:3"]=6;
    int count = 0;
    for (auto v : {VehicleId::Bike, VehicleId::Trail}) {
        BikeParts parts;
        check_swaps(v, parts, 0, count);
        exercise(v, p);
    }
    check(clean_loadout_name("123456789012345🚴忽略") == "123456789012345🚴", "name length");
    const auto path =
        fs::temp_directory_path() /
        ("forzero-garage-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    p.look={2,1,1,2,1};
    p.tuning={-.25,.25,0,.75,"race",.45,2.3968};
    p.trail_tuning={.25,-.50,.75,-.75};
    GarageState lab;
    int lab_row=1;
    auto command=[&](int code) {
        return lab.command(code,VehicleId::Bike,lab_row,p.parts,BudgetClass::Open,p.paint_id,p);
    };
    using G=GarageState;
    command(G::library_page);
    for(int i=0;i<6;i++) {
        p.tuning.front_brake_share=.35+i*.05;
        command(G::duplicate);
        check(lab.selected==i+4 && lab.selection(VehicleId::Bike).tuning==p.tuning, "save new bike");
    }
    command(G::previous_page);
    command(G::loadout+1);
    check(lab.selected==5,"select another page");
    command(G::remove);
    check(command(G::confirm).save && p.loadouts.bike.size()==9,"confirmed collection removal");
    command(G::cancel);
    command(G::part);
    command(G::option+2);
    command(G::part+1);
    command(G::option+1);
    const auto staged=lab.preview(VehicleId::Bike,p.parts,1);
    check(staged.tyres=="traction" && staged.gears=="short" && p.parts!=staged,"preview multiple parts");
    command(G::cancel);
    check(lab.preview(VehicleId::Bike,p.parts,1)==p.parts,"cancel staged build");
    check(save_player_profile(p, path.string()), "save profile");
    PlayerProfile loaded;
    check(load_player_profile(path.string(), loaded) && loaded.parts == p.parts && loaded.look==p.look &&
              loaded.tuning==p.tuning && loaded.trail_tuning==p.trail_tuning && loaded.team_wins==p.team_wins && loaded.team_size==2 && loaded.team_difficulty==3 &&
              loaded.reverse && loaded.laps==3 && loaded.traffic==3 && !loaded.traffic_hints &&
              loaded.trail_parts == p.trail_parts && loaded.paint_id == p.paint_id && loaded.loadouts == p.loadouts,
          "reload profile");
    std::ofstream(path) << R"({"paintId":"white","parts":{"tyres":"race"}})";
    check(load_player_profile(path.string(), loaded) && loaded.parts.tyres == "race" &&
              loaded.look==BikeStyle{} && loaded.loadouts == default_loadouts() && loaded.team_wins.empty() && loaded.team_size==3 && loaded.team_difficulty==0 &&
              !loaded.reverse && loaded.laps==1 && loaded.traffic==1 && loaded.traffic_hints,
          "legacy profile");
    std::ofstream(path) << R"({"tuning":{"gearTrim":0.25}})";
    check(load_player_profile(path.string(),loaded) && loaded.tuning.gear_trim==.25 &&
          loaded.trail_tuning==loaded.tuning,"legacy shared tuning");
    RunRecord rec;
    rec.parts=staged;
    rec.tuning=p.tuning;
    rec.campus="test";
    rec.route_id="test";
    rec.budget_class="open";
    rec.weather="day";
    rec.time_ms=5200;
    rec.samples={{0,0,0,0,0,0,0,0},{5200,5,0,0,0,0,0,0}};
    rec.splits_ms={5200};
    check(save_record_json(rec,path.string()),"write PB with setup");
    auto saved=load_record_json(path.string());
    check(saved && saved->tuning==rec.tuning && saved->parts==rec.parts,"PB setup");
    fs::remove(path);
    std::cout << "[PASS] Garage: " << count << " budget checks, preview, PB, 8 slots, profile reload\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << "[FAIL] Garage: " << e.what() << '\n';
    return 1;
}
