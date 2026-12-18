#include "sim/bike_build.hpp"

#include <algorithm>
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

template <typename T, std::size_t N>
const T& find_def(const T (&table)[N], const std::string& key) {
    for (const auto& item : table) {
        if (key == item.key) return item;
    }
    return table[0];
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
    switch (slot_index) {
        case 0: return find_def(kTyres, key).price;
        case 1: return find_def(kGears, key).price;
        case 2: return find_def(kBrakes, key).price;
        case 3: return find_def(kFrames, key).price;
        default: return find_def(kSprints, key).price;
    }
}

std::string part_display_name(int slot_index, const std::string& key) {
    switch (slot_index) {
        case 0: return find_def(kTyres, key).name;
        case 1: return find_def(kGears, key).name;
        case 2: return find_def(kBrakes, key).name;
        case 3: return find_def(kFrames, key).name;
        default: return find_def(kSprints, key).name;
    }
}

std::vector<std::string> slot_option_keys(int slot_index) {
    std::vector<std::string> out;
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
    const auto all = slot_option_keys(slot_index);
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
    BikeParts clean;
    clean.tyres  = find_def(kTyres, parts.tyres).key;
    clean.gears  = find_def(kGears, parts.gears).key;
    clean.brakes = find_def(kBrakes, parts.brakes).key;
    clean.frame  = find_def(kFrames, parts.frame).key;
    clean.sprint = find_def(kSprints, parts.sprint).key;
    return clean;
}

BudgetSummary summarize_budget(const BikeParts& parts, BudgetClass cls) {
    const BikeParts clean = sanitize_bike_parts(parts);
    BudgetSummary out;
    out.total_price =
        part_price(0, clean.tyres) +
        part_price(1, clean.gears) +
        part_price(2, clean.brakes) +
        part_price(3, clean.frame) +
        part_price(4, clean.sprint);
    out.illegal = part_is_illegal(clean.tyres) ||
                  part_is_illegal(clean.frame) ||
                  part_is_illegal(clean.sprint);
    out.limit = budget_class_limit(cls);
    out.over = (out.limit >= 0 && out.total_price > out.limit) ? (out.total_price - out.limit) : 0;

    if (out.illegal && !budget_allows_illegal(cls)) {
        out.valid = false;
        out.violation = "ILLEGAL PART";
    } else if (out.over > 0) {
        out.valid = false;
        out.violation = "OVER BUDGET +Y" + std::to_string(out.over);
    }
    return out;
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

std::vector<BikePreset> bike_presets() {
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
           std::abs(gear_trim) < 1e-12;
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
    out.rolling *= (1.0 - 0.09 * p);
    out.road_speed *= (1.0 + 0.015 * p);
    out.rain_grip *= (1.0 - 0.05 * p);

    out.brake_power *= (1.0 + 0.08 * b);
    out.brake_turn_loss *= (1.0 + 0.18 * b);

    out.steer_scale *= (1.0 + 0.14 * s);
    out.high_steer_scale *= (1.0 + 0.10 * s);

    out.force *= (1.0 - 0.07 * g);
    out.road_speed *= (1.0 + 0.03 * g);
    out.sprint_speed *= (1.0 + 0.02 * g);
    return out;
}

BikeTuning build_tuned_bike(const BikeParts& parts, const DrivingTuning& tuning, double landing_stability_cap) {
    return apply_driving_tuning(build_bike(parts, landing_stability_cap), tuning);
}

std::vector<BikePaint> bike_paints() {
    return {
        {"classic",  "TEAL",     0.161f, 0.455f, 0.427f},
        {"shared",   "YELLOW",   0.910f, 0.678f, 0.145f},
        {"bay",      "BAY BLUE", 0.247f, 0.475f, 0.694f},
        {"red",      "CRIMSON",  0.725f, 0.333f, 0.267f},
        {"white",    "PEARL",    0.843f, 0.847f, 0.808f},
        {"amethyst", "AMETHYST", 0.494f, 0.298f, 0.722f},
        {"obsidian", "OBSIDIAN", 0.165f, 0.161f, 0.192f},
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
