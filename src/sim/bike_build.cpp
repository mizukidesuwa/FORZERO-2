#include "sim/bike_build.hpp"
#include "sim/bike_assembly.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace forzero {

namespace {

constexpr double kBaseRoadSpeed = 11.85;
constexpr double kBaseSprintSpeed = 15.35;
constexpr double kBaseGrassSpeed = 7.15;
constexpr double kBaseRoadGrip = 11.15;
constexpr double kBaseGrassGrip = 6.62;
constexpr double kGlueGrassRatio = 0.88;

struct TyreDef {
    const char* key;
    const char* name;
    int price;
    double road;
    double gravel_ratio;
    double grass;
    double grip;
    double loose;
    double drag;
    double grass_drag;
    double grass_slowdown;
    double wet_mitigate;
    double rain_grip;
    double puddle_mitigate;
    double landing_stability;
    double offroad_recovery_scale;
};

struct GearDef {
    const char* key;
    const char* name;
    int price;
    double force;
    double high_force;
    double top;
    double uphill_loss_scale;
};

struct BrakeDef {
    const char* key;
    const char* name;
    int price;
    double power;
    double turn_loss;
    double wet_brake_mitigate;
};

struct FrameDef {
    const char* key;
    const char* name;
    int price;
    double top;
    double sprint_top;
    double force;
    double grip;
    double steer;
    double drag;
    double uphill_loss_scale;
};

struct SprintDef {
    const char* key;
    const char* name;
    int price;
    double force;
    double top;
    double drain;
    double recover;
};

constexpr TyreDef kTyres[] = {
    {"stock",     "STOCK",     0,   1.000, 0.87, 1.00, 1.00, 1.00, 1.00, 1.82, 4.25, 0.00, 1.00, 0.00, 0.00, 1.00},
    {"usedSlick", "USED SLK",  60,  1.015, 0.68, 0.76, 0.89, 0.64, 0.96, 2.35, 5.60, 0.00, 0.58, 0.00, 0.00, 1.00},
    {"traction",  "TRACTION",  180, 0.990, 0.94, 1.22, 0.97, 1.16, 1.03, 1.38, 3.00, 0.55, 1.00, 0.55, 0.12, 1.25},
    {"race",      "RACE",      280, 1.029, 0.79, 0.91, 0.93, 0.88, 0.93, 2.02, 4.85, 0.00, 1.00, 0.00, 0.00, 1.00},
    {"glue",      "GLUE*",     380, 1.000, 0.87, 1.00, 2.80, 4.90, 0.97, 1.22, 3.75, 0.00, 1.00, 0.00, 0.00, 1.00},
};

constexpr GearDef kGears[] = {
    {"stock", "STOCK", 0,   1.00, 1.00, 1.000, 1.00},
    {"short", "SHORT", 140, 1.29, 1.05, 0.995, 0.22},
    {"long",  "LONG",  220, 0.83, 0.98, 1.055, 1.00},
};

constexpr BrakeDef kBrakes[] = {
    {"stock",   "STOCK",   0,   1.00, 0.145, 0.00},
    {"control", "CONTROL", 160, 0.88, 0.073, 0.55},
    {"power",   "POWER",   210, 1.13, 0.228, 0.00},
};

constexpr FrameDef kFrames[] = {
    {"stock",     "STOCK",     0,   1.00, 1.00, 1.00, 1.00, 1.00, 1.00, 1.00},
    {"usedFrame", "USED FRM",  80,  0.99, 1.00, 1.06, 0.96, 1.06, 1.05, 1.00},
    {"agile",     "AGILE",     280, 0.99, 0.99, 1.09, 1.03, 1.15, 1.04, 0.67},
    {"aero",      "AERO",      360, 1.02, 1.05, 0.97, 0.95, 0.88, 0.91, 1.00},
    {"gravity",   "GRAVITY*",  400, 1.15, 1.21, 1.36, 1.00, 1.06, 0.84, 1.00},
};

constexpr SprintDef kSprints[] = {
    {"stock",     "STOCK",     0,   1.00, 1.000, 1.00, 1.00},
    {"endurance", "ENDURANCE", 200, 0.90, 0.975, 0.72, 1.22},
    {"burst",     "BURST",     260, 1.20, 1.070, 1.15, 0.96},
    {"capacitor", "CAPACIT*",  360, 1.12, 1.080, 0.82, 3.00},
    {"rocket",    "ROCKET*",   400, 1.65, 1.240, 2.00, 1.00},
};

struct TrailPartDef {
    const char* key;
    const char* name;
    int price;
    double road_speed = 1.0;
    double grass_speed = 1.0;
    double force = 1.0;
    double high_force = 1.0;
    double uphill_loss_scale = 1.0;
    double road_grip = 1.0;
    double grass_grip = 1.0;
    double gravel_grip = 1.0;
    double gravel_ratio = 0.0; // 0 = unset
    double rolling = 1.0;
    double grass_slowdown = 1.0;
    double brake_power = 1.0;
    double brake_turn_loss = 1.0;
    double steer_scale = 1.0;
    double wet_mitigate = 0.0;
    double wet_brake_mitigate = 0.0;
    double rain_grip = 1.0;
    double puddle_mitigate = 0.0;
    double landing_stability = 0.0;
    double offroad_recovery_scale = 1.0;
    double skill_mid_force = 1.0;
    double skill_drain = 1.0;
    double skill_recovery = 1.0;
    double skill_slip_scale = 1.0;
};

constexpr TrailPartDef kTrailTyres[] = {
    {"stock",     "STOCK",     0},
    {"usedSlick", "USED SLK",  60,  1.015, 0.78, 1.0, 1.0, 1.0, 0.94, 0.64, 0.73, 0.00, 0.94, 1.25, 1.0, 1.0, 1.0, 0.00, 0.0, 0.58, 0.00, 0.00, 1.00},
    {"mud",       "MUD KNOB",  180, 0.990, 1.12, 1.0, 1.0, 1.0, 0.97, 1.16, 1.16, 0.94, 1.03, 1.00, 1.0, 1.0, 1.0, 0.55, 0.0, 1.00, 0.55, 0.12, 1.25},
    {"road",      "SEMI SLK",  220, 1.000, 0.85, 1.0, 1.0, 1.0, 1.10, 0.84, 0.87, 0.00, 0.92, 1.12, 1.0, 1.0, 1.0, 0.00, 0.0, 1.00, 0.00, 0.00, 1.00},
    {"glue",      "GLUE*",     380, 1.000, 1.00, 1.0, 1.0, 1.0, 2.80, 3.40, 1.80, 0.00, 1.00, 1.00, 1.0, 1.0, 1.0, 0.00, 0.0, 1.00, 0.00, 0.00, 1.00},
};

constexpr TrailPartDef kTrailGears[] = {
    {"stock",     "STOCK",     0},
    {"climb",     "CLIMB",     160, 0.995,      1.0, 1.22, 1.08, 0.20},
    {"speed",     "SPEED",     220, 83.0/76.0,  1.0, 0.90, 1.18, 1.00},
    {"capacitor", "CAPACIT*",  360},
    {"rocket",    "ROCKET*",   400},
};

constexpr TrailPartDef kTrailSuspension[] = {
    {"stock",     "STOCK",     0},
    {"usedFrame", "USED FRM",  80,  1.0, 1.0, 1.08, 1.0, 1.0, 0.96, 1.00, 1.00, 0.0, 1.0, 1.00, 1.00, 1.00, 1.05, 0.00, 0.0, 1.0, 0.0, 0.00, 1.0},
    {"soft",      "SOFT LONG", 210, 1.0, 1.0, 1.00, 1.0, 1.0, 1.00, 1.10, 1.06, 0.0, 1.0, 0.80, 1.00, 0.85, 0.92, 0.35, 0.0, 1.0, 0.0, 0.22, 1.0},
    {"stiff",     "STIFF",     230, 1.0, 1.0, 1.00, 1.0, 1.0, 1.00, 0.90, 0.94, 0.0, 1.0, 1.25, 1.12, 1.00, 1.10, 0.00, 0.0, 1.0, 0.0, 0.00, 1.0},
    {"gravity",   "GRAVITY*",  400, 1.0, 1.0, 1.27, 1.0, 1.0, 1.00, 1.00, 1.00, 0.0, 1.0, 1.00, 1.00, 1.00, 1.00, 0.00, 0.0, 1.0, 0.0, 0.00, 1.0},
};

constexpr TrailPartDef kTrailBrakes[] = {
    {"stock",     "STOCK",     0},
    {"frontDisc", "FRNT DISC", 160, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.0, 1.0, 1.0, 1.07, 1.28, 1.0, 0.0, 0.00},
    {"linked",    "LINKED",    220, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.0, 1.0, 1.0, 0.94, 0.72, 1.0, 0.0, 0.25},
};

constexpr TrailPartDef kTrailTraction[] = {
    {"stock",       "STOCK",     0},
    {"quickEngage", "QUICK ENG", 180, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.0, 0.0, 1.0, 0.0, 0.0, 1.0, 1.07, 1.18, 1.15, 1.08},
    {"longDrive",   "LONG DRV",  240, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0.0, 0.0, 1.0, 0.0, 0.0, 1.0, 0.96, 0.84, 0.95, 0.82},
};

const TrailPartDef& find_trail_def(int slot_index, const std::string& key) {
    auto lookup = [&key](const auto& table) -> const TrailPartDef& {
        for (const auto& item : table) {
            if (key == item.key) return item;
        }
        return table[0];
    };
    switch (slot_index) {
        case 0: return lookup(kTrailTyres);
        case 1: return lookup(kTrailGears);
        case 2: return lookup(kTrailSuspension);
        case 3: return lookup(kTrailBrakes);
        default: return lookup(kTrailTraction);
    }
}

template <typename T, std::size_t N>
const T& find_def(const T (&table)[N], const std::string& key) {
    for (const auto& item : table) {
        if (key == item.key) return item;
    }
    return table[0];
}

bool separate_rear(const std::string& front, const std::string& rear) {
    return !rear.empty() && rear != front && rear == find_def(kTyres, rear).key;
}

} // namespace

const std::string& BikeParts::slot(int index) const {
    switch (index) {
        case 0: return tyres;
        case 1: return gears;
        case 2: return brakes;
        case 3: return frame;
        default: return sprint;
    }
}

std::string& BikeParts::slot(int index) {
    switch (index) {
        case 0: return tyres;
        case 1: return gears;
        case 2: return brakes;
        case 3: return frame;
        default: return sprint;
    }
}

std::string budget_class_name(BudgetClass cls) {
    switch (cls) {
        case BudgetClass::Cap400: return "400";
        case BudgetClass::Cap700: return "700";
        case BudgetClass::Party:  return "party";
        default: return "open";
    }
}

std::string budget_class_label(BudgetClass cls) {
    switch (cls) {
        case BudgetClass::Cap400: return "CAP 400";
        case BudgetClass::Cap700: return "CAP 700";
        case BudgetClass::Party:  return "PARTY";
        default: return "OPEN";
    }
}

BudgetClass parse_budget_class(const std::string& s) {
    if (s == "400") return BudgetClass::Cap400;
    if (s == "700") return BudgetClass::Cap700;
    if (s == "party") return BudgetClass::Party;
    return BudgetClass::Open;
}

int budget_class_limit(BudgetClass cls) {
    switch (cls) {
        case BudgetClass::Cap400: return 400;
        case BudgetClass::Cap700: return 700;
        default: return -1;
    }
}

bool budget_allows_illegal(BudgetClass cls) {
    return cls == BudgetClass::Party;
}

const char* slot_label(int slot_index) {
    return slot_label(VehicleId::Bike, slot_index);
}

const char* slot_label(VehicleId vehicle, int slot_index) {
    if (vehicle == VehicleId::Trail) {
        switch (slot_index) {
            case 0: return "TYRES";
            case 1: return "GEARS";
            case 2: return "SUSP";
            case 3: return "BRAKES";
            default: return "BOOST";
        }
    }
    switch (slot_index) {
        case 0: return "TYRES";
        case 1: return "GEARS";
        case 2: return "BRAKES";
        case 3: return "FRAME";
        default: return "SPRINT";
    }
}

bool part_is_illegal(const std::string& key) {
    return key == "rocket" || key == "glue" || key == "gravity" || key == "capacitor";
}

int part_price(int slot_index, const std::string& key) {
    return part_price(VehicleId::Bike, slot_index, key);
}

int part_price(VehicleId vehicle, int slot_index, const std::string& key) {
    if (vehicle == VehicleId::Trail) {
        return find_trail_def(slot_index, key).price;
    }
    switch (slot_index) {
        case 0: return find_def(kTyres, key).price;
        case 1: return find_def(kGears, key).price;
        case 2: return find_def(kBrakes, key).price;
        case 3: return find_def(kFrames, key).price;
        default: return find_def(kSprints, key).price;
    }
}

std::string part_display_name(int slot_index, const std::string& key) {
    return part_display_name(VehicleId::Bike, slot_index, key);
}

std::string part_display_name(VehicleId vehicle, int slot_index, const std::string& key) {
    if (vehicle == VehicleId::Trail) {
        return find_trail_def(slot_index, key).name;
    }
    switch (slot_index) {
        case 0: return find_def(kTyres, key).name;
        case 1: return find_def(kGears, key).name;
        case 2: return find_def(kBrakes, key).name;
        case 3: return find_def(kFrames, key).name;
        default: return find_def(kSprints, key).name;
    }
}

std::vector<std::string> slot_option_keys(int slot_index) {
    return slot_option_keys(VehicleId::Bike, slot_index);
}

std::vector<std::string> slot_option_keys(VehicleId vehicle, int slot_index) {
    std::vector<std::string> out;
    if (vehicle == VehicleId::Trail) {
        switch (slot_index) {
            case 0: for (const auto& d : kTrailTyres) out.emplace_back(d.key); break;
            case 1: for (const auto& d : kTrailGears) out.emplace_back(d.key); break;
            case 2: for (const auto& d : kTrailSuspension) out.emplace_back(d.key); break;
            case 3: for (const auto& d : kTrailBrakes) out.emplace_back(d.key); break;
            default: for (const auto& d : kTrailTraction) out.emplace_back(d.key); break;
        }
        return out;
    }
    switch (slot_index) {
        case 0: for (const auto& d : kTyres) out.emplace_back(d.key); break;
        case 1: for (const auto& d : kGears) out.emplace_back(d.key); break;
        case 2: for (const auto& d : kBrakes) out.emplace_back(d.key); break;
        case 3: for (const auto& d : kFrames) out.emplace_back(d.key); break;
        default: for (const auto& d : kSprints) out.emplace_back(d.key); break;
    }
    return out;
}

std::string cycle_part_option(int slot_index, const std::string& current, int dir, bool allow_illegal) {
    return cycle_part_option(VehicleId::Bike, slot_index, current, dir, allow_illegal);
}

std::string cycle_part_option(VehicleId vehicle, int slot_index, const std::string& current, int dir, bool allow_illegal) {
    const auto all = slot_option_keys(vehicle, slot_index);
    std::vector<std::string> keys;
    for (const auto& k : all) {
        if (allow_illegal || !part_is_illegal(k)) keys.push_back(k);
    }
    if (keys.empty()) return "stock";
    int idx = 0;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (keys[i] == current) {
            idx = static_cast<int>(i);
            break;
        }
    }
    const int n = static_cast<int>(keys.size());
    idx = (idx + dir % n + n) % n;
    return keys[static_cast<std::size_t>(idx)];
}

BikeParts sanitize_bike_parts(const BikeParts& parts) {
    return sanitize_parts(VehicleId::Bike, parts);
}

BikeParts sanitize_parts(VehicleId vehicle, const BikeParts& parts) {
    BikeParts clean;
    if (vehicle == VehicleId::Trail) {
        for (int i = 0; i < 5; ++i) {
            clean.slot(i) = find_trail_def(i, parts.slot(i)).key;
        }
        return clean;
    }
    clean.tyres  = find_def(kTyres, parts.tyres).key;
    clean.gears  = find_def(kGears, parts.gears).key;
    clean.brakes = find_def(kBrakes, parts.brakes).key;
    clean.frame  = find_def(kFrames, parts.frame).key;
    clean.sprint = find_def(kSprints, parts.sprint).key;
    return clean;
}

BudgetSummary summarize_budget(const BikeParts& parts, BudgetClass cls) {
    return summarize_budget(VehicleId::Bike, parts, cls);
}

static BudgetSummary check_budget(BudgetSummary out, BudgetClass cls) {
    out.limit = budget_class_limit(cls);
    out.over = out.limit >= 0 ? std::max(0, out.total_price - out.limit) : 0;
    if (out.illegal && !budget_allows_illegal(cls)) {
        out.valid = false;
        out.violation = "ILLEGAL PART";
    } else if (out.over > 0) {
        out.valid = false;
        out.violation = "OVER BUDGET +Y" + std::to_string(out.over);
    }
    return out;
}

static BudgetSummary price_build(VehicleId vehicle, const BikeParts& parts, BudgetClass cls, const std::string& rear) {
    const BikeParts clean = sanitize_parts(vehicle, parts);
    BudgetSummary out;
    out.total_price = 0;
    out.illegal = false;
    for (int i = 0; i < 5; ++i) {
        const auto& k = clean.slot(i);
        int price = part_price(vehicle, i, k);
        if (i == 0 && separate_rear(k, rear)) {
            const auto& tyre = find_def(kTyres, rear);
            price = (price + tyre.price + 1) / 2;
            if (part_is_illegal(tyre.key)) out.illegal = true;
        }
        out.total_price += price;
        if (part_is_illegal(k)) out.illegal = true;
    }
    return check_budget(out, cls);
}

BudgetSummary summarize_budget(VehicleId vehicle, const BikeParts& parts, BudgetClass cls) {
    return price_build(vehicle, parts, cls, {});
}

BudgetSummary summarize_build(const BikeParts& parts, BudgetClass cls, const DrivingTuning& tuning) {
    if (tuning.assembly) {
        const auto m = resolve_assembly(*tuning.assembly);
        BudgetSummary out;
        out.total_price = m.price;
        out.illegal = m.illegal;
        return check_budget(out, cls);
    }
    return price_build(VehicleId::Bike, parts, cls, tuning.rear_tyre);
}

double fitted_drive_ratio(const BikeParts& parts) {
    // Store the four-decimal ratio exactly as shown, including the endpoints.
    return std::round(kWheelTeethRatio * gear_ratio_scale(parts.gears) * 10000.0) / 10000.0;
}

// FORZERO-6 src/ride/budget.js. Preserve the preview, then minimize replacements,
// then minimize the cost sacrificed. Slot order breaks any remaining tie.
std::optional<BikeParts> budget_swap(VehicleId vehicle, const BikeParts& parts, int keep, BudgetClass cls,const DrivingTuning& tuning) {
    if (tuning.assembly) return std::nullopt;
    const auto summary = vehicle==VehicleId::Bike?summarize_build(parts,cls,tuning):summarize_budget(vehicle,parts,cls);
    if (summary.illegal || !summary.over) return std::nullopt;
    std::optional<BikeParts> best;
    int fewest = 6, highest = -1;
    for (unsigned mask = 1; mask < 32; ++mask) {
        if (keep >= 0 && keep < 5 && (mask & (1u << keep))) continue;
        const int count = std::popcount(mask);
        if (count > fewest) continue;
        int total = summary.total_price;
        for (int i = 0; i < 5; ++i)
            if (mask & (1u << i)) total -= part_price(vehicle, i, parts.slot(i));
        if (vehicle==VehicleId::Bike && (mask&1u) && !tuning.rear_tyre.empty()) {
            auto reverted=parts;
            reverted.tyres="stock";
            total+=part_price(0,parts.tyres)+summarize_build(reverted,cls,tuning).total_price-summary.total_price;
        }
        if (total > summary.limit || (count == fewest && total <= highest)) continue;
        fewest = count;
        highest = total;
        best = parts;
        for (int i = 0; i < 5; ++i)
            if (mask & (1u << i)) best->slot(i) = "stock";
    }
    return best;
}

BikeTuning build_bike(const BikeParts& parts, double landing_stability_cap) {
    const auto& t = find_def(kTyres, parts.tyres);
    const auto& g = find_def(kGears, parts.gears);
    const auto& b = find_def(kBrakes, parts.brakes);
    const auto& f = find_def(kFrames, parts.frame);
    const auto& s = find_def(kSprints, parts.sprint);

    const bool magic_grip = (std::string(t.key) == "glue");
    const bool rocket_boost = (std::string(s.key) == "rocket");
    const bool magic_gravity = (std::string(f.key) == "gravity");
    const bool magic_energy = (std::string(s.key) == "capacitor");
    const bool side_wind = (std::string(f.key) == "usedFrame");
    const bool illegal = magic_grip || rocket_boost || magic_gravity || magic_energy;

    const double road_speed = kBaseRoadSpeed * t.road * g.top * f.top;

    BikeTuning out;
    out.tyres = t.key;
    out.gears = g.key;
    out.brakes = b.key;
    out.frame = f.key;
    out.sprint = s.key;
    out.tyre_road_scale = t.road;
    out.road_speed = road_speed;
    out.uphill_loss_scale = g.uphill_loss_scale * f.uphill_loss_scale;
    out.sprint_speed = kBaseSprintSpeed * t.road * g.top * f.sprint_top * s.top;
    out.grass_speed = magic_grip ? (road_speed * kGlueGrassRatio) : (kBaseGrassSpeed * t.grass);
    out.force = g.force * f.force;
    out.high_force = g.high_force;
    out.road_grip = kBaseRoadGrip * t.grip * f.grip;
    out.high_road_grip_scale = 1.0;
    out.grass_grip = kBaseGrassGrip * t.loose;
    out.corner_pace = std::sqrt(t.grip * f.grip);
    out.rolling = t.drag * f.drag;
    out.grass_rolling = t.grass_drag;
    out.grass_slowdown = t.grass_slowdown;
    out.brake_power = b.power;
    out.brake_turn_loss = b.turn_loss;
    out.steer_scale = f.steer;
    out.high_steer_scale = f.steer;
    out.sprint_force = s.force;
    out.sprint_drain = s.drain;
    out.sprint_recover = s.recover;
    out.wet_mitigate = t.wet_mitigate;
    out.wet_brake_mitigate = b.wet_brake_mitigate;
    out.rain_grip = t.rain_grip;
    out.gravel_ratio = t.gravel_ratio;
    out.puddle_mitigate = t.puddle_mitigate;
    out.landing_stability = std::min(landing_stability_cap, t.landing_stability);
    out.offroad_recovery_scale = t.offroad_recovery_scale;
    out.illegal = illegal;
    out.magic_grip = magic_grip;
    out.rocket_boost = rocket_boost;
    out.magic_gravity = magic_gravity;
    out.magic_energy = magic_energy;
    out.side_wind = side_wind;
    return out;
}

BikeTuning build_vehicle_tuning(VehicleId vehicle, const BikeParts& parts, double landing_stability_cap) {
    if (vehicle != VehicleId::Trail) {
        return build_bike(parts, landing_stability_cap);
    }

    constexpr double kBaseRoadSpeed = 76.0 / 3.6;
    constexpr double kBaseGrassSpeed = 46.0 / 3.6;
    constexpr double kBaseForce = 1.46;
    constexpr double kBaseRoadGrip = 13.65;
    constexpr double kBaseGrassGrip = 9.80;
    constexpr double kBaseRolling = 1.02;
    constexpr double kBaseGrassRolling = 1.42;
    constexpr double kBaseGrassSlowdown = 3.05;
    constexpr double kBaseBrakeTurnLoss = 0.145;

    constexpr double kGravelRatio = 0.87;
    constexpr double kGravelGripBlend = 0.42;
    constexpr double kGravelRollingBlend = 0.24;
    constexpr double kGravelForce = 5.05;
    constexpr double kGravelSlowdown = 1.55;
    constexpr double kGravelBrake = 0.92;

    const BikeParts clean = sanitize_parts(VehicleId::Trail, parts);
    double road_speed = kBaseRoadSpeed;
    double grass_speed = kBaseGrassSpeed;
    double force = kBaseForce;
    double high_force = kBaseForce;
    double road_grip = kBaseRoadGrip;
    double grass_grip = kBaseGrassGrip;
    double rolling = kBaseRolling;
    double gravel_grip_scale = 1.0;
    double grass_rolling = kBaseGrassRolling;
    double grass_slowdown = kBaseGrassSlowdown;
    double brake_power = 1.0;
    double brake_turn_loss = kBaseBrakeTurnLoss;
    double steer_scale = 1.0;
    double high_steer_scale = 1.0;
    double wet_mitigate = 0.0;
    double wet_brake_mitigate = 0.0;
    double rain_grip = 1.0;
    double uphill_loss_scale = 1.0;
    bool has_gravel_ratio = false;
    double gravel_ratio = 0.0;
    double tyre_road_scale = 1.0;
    double puddle_mitigate = 0.0;
    double landing_stability = 0.0;
    double offroad_recovery_scale = 1.0;
    SkillTuning skill_tuning;

    bool magic_grip = false;
    bool rocket_boost = false;
    bool magic_gravity = false;
    bool magic_energy = false;
    bool side_wind = false;
    bool illegal = false;

    for (int slot = 0; slot < 5; ++slot) {
        const auto& m = find_trail_def(slot, clean.slot(slot));
        const std::string key = m.key;
        if (part_is_illegal(key)) illegal = true;
        if (key == "glue") magic_grip = true;
        if (key == "rocket") rocket_boost = true;
        if (key == "gravity") magic_gravity = true;
        if (key == "capacitor") magic_energy = true;
        if (key == "usedFrame") side_wind = true;

        road_speed *= m.road_speed;
        if (slot == 0) tyre_road_scale *= m.road_speed;
        grass_speed *= m.grass_speed;
        force *= m.force;
        high_force *= m.high_force;
        uphill_loss_scale *= m.uphill_loss_scale;
        road_grip *= m.road_grip;
        grass_grip *= m.grass_grip;
        gravel_grip_scale *= m.gravel_grip;
        if (m.gravel_ratio > 0.0) {
            gravel_ratio = has_gravel_ratio ? std::max(gravel_ratio, m.gravel_ratio) : m.gravel_ratio;
            has_gravel_ratio = true;
        }
        rolling *= m.rolling;
        grass_slowdown *= m.grass_slowdown;
        brake_power *= m.brake_power;
        brake_turn_loss *= m.brake_turn_loss;
        steer_scale *= m.steer_scale;
        high_steer_scale *= m.steer_scale;
        if (slot == 4) {
            skill_tuning.mid_force = m.skill_mid_force;
            skill_tuning.drain = m.skill_drain;
            skill_tuning.recovery = m.skill_recovery;
            skill_tuning.slip_scale = m.skill_slip_scale;
        }
        if (m.wet_mitigate > 0.0) wet_mitigate = std::max(wet_mitigate, m.wet_mitigate);
        if (m.wet_brake_mitigate > 0.0) wet_brake_mitigate = std::max(wet_brake_mitigate, m.wet_brake_mitigate);
        if (m.puddle_mitigate > 0.0) puddle_mitigate = std::max(puddle_mitigate, m.puddle_mitigate);
        if (m.landing_stability > 0.0) {
            landing_stability = std::min(landing_stability_cap, landing_stability + m.landing_stability);
        }
        if (m.offroad_recovery_scale != 1.0) {
            offroad_recovery_scale = std::max(offroad_recovery_scale, m.offroad_recovery_scale);
        }
        rain_grip *= m.rain_grip;
    }

    if (magic_grip) grass_speed = road_speed * kGlueGrassRatio;
    const double nominal_road_speed = road_speed / (tyre_road_scale != 0.0 ? tyre_road_scale : 1.0);
    const double base_gravel_grip = kBaseGrassGrip + (kBaseRoadGrip - kBaseGrassGrip) * kGravelGripBlend;
    const double final_gravel_ratio = has_gravel_ratio ? gravel_ratio : kGravelRatio;

    BikeTuning out;
    out.tyres = clean.slot(0);
    out.gears = clean.slot(1);
    out.suspension_part = clean.slot(2);
    out.brakes = clean.slot(3);
    out.traction_part = clean.slot(4);
    out.frame = "stock";
    out.sprint = "stock";
    out.tyre_road_scale = tyre_road_scale;
    out.road_speed = road_speed;
    out.sprint_speed = road_speed + 6.0 / 3.6; // Display only; physics uses flat_limit + boost_bonus
    out.grass_speed = grass_speed;
    out.gravel_speed = magic_grip ? road_speed : std::min(road_speed, nominal_road_speed * final_gravel_ratio);
    out.force = force;
    out.high_force = high_force;
    out.uphill_loss_scale = uphill_loss_scale;
    out.road_grip = road_grip;
    out.high_road_grip_scale = 1.0;
    out.grass_grip = grass_grip;
    out.gravel_grip = std::min(road_grip * 1.05, base_gravel_grip * gravel_grip_scale);
    out.rolling = rolling;
    out.grass_rolling = grass_rolling;
    out.gravel_rolling = rolling + (grass_rolling - rolling) * kGravelRollingBlend;
    out.grass_slowdown = grass_slowdown;
    out.gravel_force = kGravelForce;
    out.gravel_slowdown = kGravelSlowdown;
    out.gravel_brake = kGravelBrake;
    out.brake_power = brake_power;
    out.brake_turn_loss = brake_turn_loss;
    out.steer_scale = steer_scale;
    out.high_steer_scale = high_steer_scale;
    out.sprint_force = 1.0;
    out.sprint_drain = 1.0;
    out.sprint_recover = 1.0;
    out.wet_mitigate = wet_mitigate;
    out.wet_brake_mitigate = wet_brake_mitigate;
    out.rain_grip = rain_grip;
    out.gravel_ratio = final_gravel_ratio;
    out.puddle_mitigate = puddle_mitigate;
    out.landing_stability = landing_stability;
    out.offroad_recovery_scale = offroad_recovery_scale;
    out.skill_tuning = skill_tuning;
    out.corner_pace = std::sqrt(road_grip / kBaseRoadGrip);
    out.illegal = illegal;
    out.magic_grip = magic_grip;
    out.rocket_boost = rocket_boost;
    out.magic_gravity = magic_gravity;
    out.magic_energy = magic_energy;
    out.side_wind = side_wind;
    return out;
}

std::vector<BikePreset> bike_presets() {
    return vehicle_presets(VehicleId::Bike);
}

std::vector<BikePreset> vehicle_presets(VehicleId vehicle) {
    if (vehicle == VehicleId::Trail) {
        return {
            {"stock",   "TRAIL STOCK", {"stock", "stock", "stock", "stock",     "stock"}},
            {"climb",   "CLIMB 400",   {"stock", "climb", "stock", "stock",     "longDrive"}},
            {"cap700",  "CAP700 650",  {"road",  "speed", "soft",  "stock",     "stock"}},
            {"offroad", "OFFROAD",     {"mud",   "climb", "soft",  "linked",    "longDrive"}},
            {"circuit", "CIRCUIT",     {"road",  "speed", "stiff", "frontDisc", "quickEngage"}},
        };
    }
    return {
        {"campus",    "CAMPUS STOCK", {"stock",    "stock", "stock",   "stock",     "stock"}},
        {"budget400", "BUDGET 400",   {"traction", "short", "stock",   "usedFrame", "stock"}},
        {"gravel",    "GRAVEL 680",   {"traction", "short", "control", "stock",     "endurance"}},
        {"climb",     "CLIMB 890",    {"stock",    "short", "power",   "agile",     "burst"}},
        {"aero",      "AERO 1120",    {"race",     "long",  "stock",   "aero",      "burst"}},
    };
}

double& DrivingTuning::param(int index) {
    switch (index) {
        case 0: return tyre_pressure;
        case 1: return brake_bias;
        case 2: return steer_response;
        default: return gear_trim;
    }
}

double DrivingTuning::param(int index) const {
    switch (index) {
        case 0: return tyre_pressure;
        case 1: return brake_bias;
        case 2: return steer_response;
        default: return gear_trim;
    }
}

bool DrivingTuning::is_neutral() const {
    return std::abs(tyre_pressure) < 1e-12 &&
           std::abs(brake_bias) < 1e-12 &&
           std::abs(steer_response) < 1e-12 &&
           std::abs(gear_trim) < 1e-12 &&
           rear_tyre.empty() && front_brake_share == 0.0 && drive_ratio == 0.0 && !assembly;
}

const char* tuning_param_label(int index) {
    switch (index) {
        case 0: return "TYRE PRESS";
        case 1: return "BRAKE BIAS";
        case 2: return "STEER RESP";
        default: return "GEAR TRIM";
    }
}

std::vector<TuningPreset> tuning_presets() {
    return {
        {"balanced", "BALANCED",  { 0.00,  0.00,  0.00,  0.00}},
        {"rain",     "RAIN SAFE", {-0.75, -0.50, -0.25, -0.25}},
        {"tech",     "TECHNICAL", {-0.50,  0.25,  0.75, -0.75}},
        {"speed",    "SPEED",     { 0.75,  0.25, -0.25,  0.75}},
    };
}

std::string detect_tuning_preset_label(const DrivingTuning& tuning) {
    if (tuning.assembly || !tuning.rear_tyre.empty() || tuning.front_brake_share != 0.0 || tuning.drive_ratio != 0.0) return "CUSTOM";
    for (const auto& tp : tuning_presets()) {
        if (std::abs(tp.tuning.tyre_pressure - tuning.tyre_pressure) < 1e-3 &&
            std::abs(tp.tuning.brake_bias - tuning.brake_bias) < 1e-3 &&
            std::abs(tp.tuning.steer_response - tuning.steer_response) < 1e-3 &&
            std::abs(tp.tuning.gear_trim - tuning.gear_trim) < 1e-3) {
            return tp.name;
        }
    }
    return "CUSTOM";
}

BikeTuning apply_driving_tuning(const BikeTuning& base, const DrivingTuning& tuning) {
    if (tuning.is_neutral()) return base;
    const double p = std::clamp(tuning.tyre_pressure, -1.0, 1.0);
    const double b = std::clamp(tuning.brake_bias, -1.0, 1.0);
    const double s = std::clamp(tuning.steer_response, -1.0, 1.0);
    const double g = std::clamp(tuning.gear_trim, -1.0, 1.0);

    BikeTuning out = base;
    out.road_grip *= (1.0 - 0.06 * p);
    out.grass_grip *= (1.0 - 0.08 * p);
    out.gravel_grip *= (1.0 - 0.07 * p);
    out.rolling *= (1.0 - 0.09 * p);
    out.road_speed *= (1.0 + 0.015 * p);
    out.gravel_speed *= (1.0 + 0.015 * p);
    out.rain_grip *= (1.0 - 0.05 * p);

    const double brake_scale = 1.0 + 0.08 * b;
    out.brake_power *= brake_scale;
    if (out.independent_brakes) {
        out.independent_brakes->front.power *= brake_scale;
        out.independent_brakes->rear.power *= brake_scale;
    }
    out.brake_turn_loss *= (1.0 + 0.18 * b);

    out.steer_scale *= (1.0 + 0.14 * s);
    out.high_steer_scale *= (1.0 + 0.10 * s);

    out.force *= (1.0 - 0.07 * g);
    out.road_speed *= (1.0 + 0.03 * g);
    out.gravel_speed *= (1.0 + 0.03 * g);
    out.sprint_speed *= (1.0 + 0.02 * g);
    return out;
}

static void fit_components(BikeTuning& bike, const AssemblyResult& m) {
    bike.illegal = m.illegal;
    bike.drive_enabled = m.rideable && m.chain;
    bike.sprint_enabled = bike.drive_enabled && m.sprint;
    if (!bike.drive_enabled) bike.force = bike.high_force = 0;
    if (!bike.sprint_enabled) {
        bike.sprint_force = 0;
        bike.rocket_boost = bike.magic_energy = false;
    }
    // A matching pair follows v8, including its standard-mode brake assist.
    if (!m.front_brake.empty() && m.front_brake == m.rear_brake) return;
    auto axle = [](const std::string& key) -> AxleBrake {
        if (key.empty()) return {};
        const auto& brake = find_def(kBrakes, key);
        return {brake.power, brake.wet_brake_mitigate};
    };
    bike.independent_brakes = IndependentBrakes{axle(m.front_brake), axle(m.rear_brake)};
    if (!bike.has_brakes()) {
        bike.brake_power = bike.brake_turn_loss = 0;
        bike.brakes.clear();
    }
}

BikeTuning build_tuned_bike(const BikeParts& legacy, const DrivingTuning& tuning, double landing_stability_cap) {
    std::optional<AssemblyResult> assembly;
    if (tuning.assembly) assembly = resolve_assembly(*tuning.assembly);
    const auto& parts = assembly ? assembly->parts : legacy;
    const auto& rear_tyre = assembly ? assembly->rear_tyre : tuning.rear_tyre;
    auto bike = build_bike(parts, landing_stability_cap);
    if (assembly) fit_components(bike, *assembly);
    bike = apply_driving_tuning(bike, tuning);
    if (separate_rear(bike.tyres, rear_tyre)) {
        BikeParts rear_parts = parts;
        rear_parts.tyres = rear_tyre;
        const auto rear = apply_driving_tuning(build_bike(rear_parts, landing_stability_cap), tuning);
        // Steering uses the front contact. Drive limits follow the driven wheel.
        // Both tyres contribute to rolling resistance and landing recovery.
        bike.rear_tyre = rear;
        bike.tyre_road_scale = rear.tyre_road_scale;
        bike.road_speed = rear.road_speed;
        bike.sprint_speed = rear.sprint_speed;
        bike.grass_speed = rear.grass_speed;
        bike.gravel_ratio = rear.gravel_ratio;
        bike.rolling = (bike.rolling + rear.rolling) * 0.5;
        bike.grass_rolling = (bike.grass_rolling + rear.grass_rolling) * 0.5;
        bike.grass_slowdown = (bike.grass_slowdown + rear.grass_slowdown) * 0.5;
        bike.landing_stability = (bike.landing_stability + rear.landing_stability) * 0.5;
        bike.offroad_recovery_scale = (bike.offroad_recovery_scale + rear.offroad_recovery_scale) * 0.5;
        bike.illegal = bike.illegal || rear.illegal;
    }
    if (std::isfinite(tuning.front_brake_share) && tuning.front_brake_share > 0.0)
        bike.front_brake_share = std::clamp(tuning.front_brake_share, 0.3, 0.9);
    if (assembly && (assembly->front_brake.empty() || assembly->rear_brake.empty()))
        bike.front_brake_share = assembly->front_brake.empty() ? 0.0 : 1.0;
    const double ratio = assembly ? assembly->ratio : tuning.drive_ratio;
    if (std::isfinite(ratio) && ratio > 0.0) {
        const double fitted = fitted_drive_ratio(parts);
        const double selected = assembly ? ratio : std::clamp(ratio, fitted_drive_ratio({.gears = "short"}),
                                                              fitted_drive_ratio({.gears = "long"}));
        // Leaving an explicitly selected stock ratio on the v8 path keeps
        // the original floating-point order in the cadence calculation.
        if (!assembly && selected == fitted) return bike;
        bike.drive_ratio = selected;
        const double leverage = fitted / selected;
        bike.force *= leverage;
        bike.high_force *= leverage;
    }
    return bike;
}

static BikeTuning build_trail_assembly(const DrivingTuning& tuning,double cap) {
    const auto& kit=*tuning.assembly;
    const auto m=resolve_trail(kit);
    const auto& motor=m.motor;
    // Evaluate each contact with the same catalogue as the quick-install
    // garage. A matching set must preserve the original multiplication order.
    auto build_axle=[&](bool front) {
        BikeParts p=m.parts;
        if(!front) p.tyres=m.rear_tyre;
        const auto& spring=front?motor.fork:motor.shock;
        const bool frame=motor.chassis=="usedFrame" || motor.chassis=="gravity";
        p.slot(2)=frame && spring=="stock"?motor.chassis:spring;
        p.slot(3)=front?m.front_brake:m.rear_brake;
        auto axle=build_vehicle_tuning(VehicleId::Trail,p,cap);
        if(frame && spring!="stock") {
            const auto& def=find_trail_def(2,motor.chassis);
            axle.force*=def.force;
            axle.road_grip*=def.road_grip;
            axle.steer_scale*=def.steer_scale;
            axle.high_steer_scale*=def.steer_scale;
            axle.corner_pace*=std::sqrt(def.road_grip);
            axle.side_wind=motor.chassis=="usedFrame";
            axle.magic_gravity=motor.chassis=="gravity";
        }
        return apply_driving_tuning(axle,tuning);
    };
    auto out=build_axle(true);
    const auto rear=build_axle(false);
    out.illegal=m.illegal;
    out.drive_enabled=m.rideable && m.chain;
    out.sprint_enabled=out.drive_enabled && m.sprint;
    if(!out.drive_enabled) out.force=out.high_force=0;
    if(!out.sprint_enabled) {
        out.rocket_boost=out.magic_energy=false;
        out.traction_part.clear();
    }
    if(m.rear_tyre!=m.parts.tyres || motor.fork!=motor.shock) {
        out.rear_tyre=rear;
        out.tyre_road_scale=rear.tyre_road_scale;
        out.road_speed=rear.road_speed;
        out.sprint_speed=rear.sprint_speed;
        out.grass_speed=rear.grass_speed;
        out.gravel_speed=rear.gravel_speed;
        out.gravel_ratio=rear.gravel_ratio;
        out.rolling=(out.rolling+rear.rolling)*.5;
        out.gravel_rolling=(out.gravel_rolling+rear.gravel_rolling)*.5;
        out.grass_slowdown=(out.grass_slowdown+rear.grass_slowdown)*.5;
        out.landing_stability=(out.landing_stability+rear.landing_stability)*.5;
        out.offroad_recovery_scale=(out.offroad_recovery_scale+rear.offroad_recovery_scale)*.5;
    }
    for(int i=0;i<2;++i) {
        // The integrator uses omega squared as the spring coefficient.
        const auto& trim=kit.suspension[i];
        out.trail.suspension[i]={std::sqrt(1+trim.stiffness*.01),1+trim.damping*.01};
    }
    if(motor.fork!=motor.shock)
        out.trail.rear_spring=motor.shock=="soft"?TrailDrive::Soft:motor.shock=="stiff"?TrailDrive::Stiff:TrailDrive::Stock;
    if(tuning.front_brake_share>0) out.front_brake_share=std::clamp(tuning.front_brake_share,.3,.9);
    if(m.front_brake.empty() || m.front_brake!=m.rear_brake || motor.fork!=motor.shock) {
        auto brake=[](const BikeTuning& axle,const std::string& id) {
            return id.empty()?AxleBrake{}:AxleBrake{axle.brake_power,axle.wet_brake_mitigate};
        };
        out.independent_brakes=IndependentBrakes{brake(out,m.front_brake),brake(rear,m.rear_brake)};
        if(m.front_brake.empty() || m.rear_brake.empty()) out.front_brake_share=m.front_brake.empty()?0:1;
        const double share=out.front_brake_share>0 || m.front_brake.empty()?out.front_brake_share:.5;
        out.brake_turn_loss=mix(rear.brake_turn_loss,out.brake_turn_loss,share);
        out.brake_power=mix(out.independent_brakes->rear.power,out.independent_brakes->front.power,share);
        if(!out.has_brakes()) {out.brakes.clear();out.brake_turn_loss=0;}
    }
    if(out.drive_enabled) {
        auto& drive=out.trail;
        const auto& engine=trail::engine(motor.engine);
        drive.low_torque=engine.low_torque;
        drive.high_torque=engine.high_torque;
        drive.manual_start=kit.engaged;
        for(int g=0;g<5;++g) {
            drive.reduction[g]=motor.reduction(g);
            drive.custom_ratios|=drive.reduction[g]!=1;
        }
        // Long gearing trades wheel torque for road speed. Keep the engine's
        // upper speed envelope even with extreme fifth + final combinations.
        const double speed=engine.speed*std::clamp(1/drive.reduction.back(),.75,1.12);
        if(speed!=1) {
            out.road_speed*=speed;
            out.sprint_speed=out.road_speed+6./3.6;
            out.gravel_speed*=speed;
            out.grass_speed*=speed;
        }
    }
    return out;
}

BikeTuning build_tuned_vehicle(VehicleId vehicle, const BikeParts& parts, const DrivingTuning& tuning, double landing_stability_cap) {
    if (vehicle == VehicleId::Bike) return build_tuned_bike(parts, tuning, landing_stability_cap);
    if (tuning.assembly && tuning.assembly->vehicle==VehicleId::Trail)
        return build_trail_assembly(tuning,landing_stability_cap);
    return apply_driving_tuning(build_vehicle_tuning(vehicle, parts, landing_stability_cap), tuning);
}

std::vector<BikePaint> bike_paints() {
    return {
        {"classic",  "荔园青",    0.161f, 0.455f, 0.427f},
        {"shared",   "共享单车黄", 0.910f, 0.678f, 0.145f},
        {"bay",      "海湾蓝",    0.247f, 0.475f, 0.694f},
        {"red",      "赤霞红",    0.725f, 0.333f, 0.267f},
        {"white",    "云白",      0.843f, 0.847f, 0.808f},
        {"amethyst", "紫水晶",    0.494f, 0.298f, 0.722f},
        {"obsidian", "暗曜金",    0.165f, 0.161f, 0.192f},
    };
}

BikePaint find_bike_paint(const std::string& id) {
    const auto paints = bike_paints();
    for (const auto& p : paints) {
        if (p.id == id) return p;
    }
    return paints.front();
}

std::string cycle_bike_paint(const std::string& current_id, int dir) {
    const auto paints = bike_paints();
    if (paints.empty()) return "classic";
    int idx = 0;
    for (std::size_t i = 0; i < paints.size(); ++i) {
        if (paints[i].id == current_id) {
            idx = static_cast<int>(i);
            break;
        }
    }
    const int n = static_cast<int>(paints.size());
    idx = (idx + dir % n + n) % n;
    return paints[static_cast<std::size_t>(idx)].id;
}

} // namespace forzero
