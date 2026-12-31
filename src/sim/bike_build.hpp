#pragma once

#include "sim/params.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace forzero {

struct BikeParts {
    std::string tyres = "stock";
    std::string gears = "stock";
    std::string brakes = "stock";
    std::string frame = "stock";
    std::string sprint = "stock";

    const std::string& slot(int index) const;
    std::string& slot(int index);
    bool operator==(const BikeParts& other) const = default;
};

// Party survives only as the identity of previously recorded runs and tickets.
enum class BudgetClass { Cap400, Cap700, Open, Party };

constexpr BudgetClass solo_budget_class(BudgetClass cls) {
    return cls == BudgetClass::Party ? BudgetClass::Open : cls;
}
BudgetClass cycle_budget_class(BudgetClass cls, int direction);
std::string budget_class_name(BudgetClass cls);
std::string budget_class_label(BudgetClass cls);
BudgetClass parse_budget_class(const std::string& s);
int budget_class_limit(BudgetClass cls); // -1 = unlimited

struct BudgetSummary {
    int total_price = 0;
    int limit = -1;
    int over = 0;
    bool illegal = false; // Entertainment parts exclude ranked runs independently of price.
    bool valid = true;    // Matching vehicle and within the requested price cap.
    std::string violation;
};

struct BikePreset {
    std::string id;
    std::string name;
    BikeParts parts;
};

struct BikePaint {
    std::string id;
    std::string name;
    float r = 0.161f;
    float g = 0.455f;
    float b = 0.427f;
};

// The old five identifiers are a projection for legacy consumers only.
// Hardware in a custom build is a variable-length bill of materials.
struct BikeComponent {
    std::string mount, key;
    int teeth = 0;
    bool operator==(const BikeComponent&) const = default;
};

// Percent offsets from the fitted spring. Zero leaves the part unchanged.
struct SpringTrim {
    int stiffness = 0, damping = 0;
    bool operator==(const SpringTrim&) const = default;
};

struct BikeAssembly {
    std::vector<BikeComponent> items;
    // Bicycle sprocket teeth. For a trail gearbox 0 selects automatic,
    // 1..5 select manual and the gear to start in. Live shifts belong to Rider.
    int engaged = 0;
    VehicleId vehicle = VehicleId::Bike;
    std::array<SpringTrim, 2> suspension{}; // trail front fork, rear shock
    bool operator==(const BikeAssembly&) const = default;
};

struct DrivingTuning {
    double tyre_pressure = 0.0;  // [-1, +1]
    double brake_bias = 0.0;     // [-1, +1]
    double steer_response = 0.0; // [-1, +1]
    double gear_trim = 0.0;      // [-1, +1]
    std::string rear_tyre = "";  // Empty follows BikeParts::tyres.
    double front_brake_share = 0.0; // Zero keeps v8, otherwise [0.3, 0.9].
    double drive_ratio = 0.0;    // Zero uses the fitted gear set.

    std::optional<BikeAssembly> assembly{};

    double& param(int index);
    double param(int index) const;
    bool is_neutral() const;
    bool operator==(const DrivingTuning& other) const = default;
};

struct TuningPreset {
    std::string id;
    std::string name;
    DrivingTuning tuning;
};

// Vehicle-aware catalogue, pricing, and physics evaluation surface.
const char* slot_label(VehicleId vehicle, int slot_index);
int part_price(VehicleId vehicle, int slot_index, const std::string& key);
std::string part_display_name(VehicleId vehicle, int slot_index, const std::string& key);
bool part_is_illegal(const std::string& key);
std::vector<std::string> slot_option_keys(VehicleId vehicle, int slot_index);
std::string cycle_part_option(VehicleId vehicle, int slot_index, const std::string& current, int dir, bool allow_illegal);

BikeParts sanitize_parts(VehicleId vehicle, const BikeParts& parts);
BudgetSummary summarize_budget(VehicleId vehicle, const BikeParts& parts, BudgetClass cls);
BudgetSummary summarize_build(VehicleId vehicle, const BikeParts& parts, BudgetClass cls, const DrivingTuning& tuning = {});
double fitted_drive_ratio(const BikeParts& parts);
std::optional<BikeParts> budget_swap(VehicleId vehicle, const BikeParts& parts, int keep, BudgetClass cls,
                                     const DrivingTuning& tuning = {});
BikeTuning build_vehicle_tuning(VehicleId vehicle, const BikeParts& parts, double landing_stability_cap = 0.3);
BikeTuning apply_driving_tuning(const BikeTuning& base, const DrivingTuning& tuning);
BikeTuning build_tuned_vehicle(VehicleId vehicle, const BikeParts& parts, const DrivingTuning& tuning,
                               double landing_stability_cap = 0.3);
std::vector<BikePreset> vehicle_presets(VehicleId vehicle);
std::vector<TuningPreset> tuning_presets();
std::string detect_tuning_preset_label(const DrivingTuning& tuning);
const char* tuning_param_label(int index);

std::vector<BikePaint> bike_paints();
BikePaint find_bike_paint(const std::string& id);
inline BikePaint vehicle_paint(VehicleId v, const std::string& id) {
    auto paint = find_bike_paint(id);
    if (v == VehicleId::Trail && paint.id == "classic") return {"classic", "原厂橙", 207.f / 255, 98.f / 255, 58.f / 255};
    return paint;
}
std::string cycle_bike_paint(const std::string& current_id, int dir);

// Trail motorcycle assembly catalogue and rules (consolidated from trail_assembly.hpp).
namespace trail {

// Each factory gear is the reference for its own shaft. Changing the driven
// gear or the final sprocket scales the stock reduction, preserving stock RPM.
inline constexpr std::array<int, 5> stock_teeth{46, 26, 18, 14, 12};
inline constexpr std::array<const char*, 5> gear_mount{"gear1", "gear2", "gear3", "gear4", "gear5"};
inline constexpr int stock_final = 45, min_final = 36, max_final = 54, gear_price = 20, final_price = 40;

inline constexpr int trim_step = 5, trim_limit = 20;
inline bool valid_trim(int value) {
    return value >= -trim_limit && value <= trim_limit && value % trim_step == 0;
}

struct Engine {
    const char* key;
    const char* name;
    int price;
    double low_torque, high_torque, speed;
};

inline constexpr Engine engines[]{
    {"stock", "原厂均衡", 0, 1, 1, 1},
    {"torque", "低转扭矩", 180, 1.20, .94, .96},
    {"rev", "高转动力", 240, .90, 1.14, 1.06},
};

const Engine& engine(std::string_view id);

struct Equipment {
    std::string chassis, fork, shock, engine, gearbox;
    int final_teeth = 0;
    std::array<int, 5> teeth = stock_teeth;
    double reduction(int gear) const {
        return double(teeth[gear]) / stock_teeth[gear] * (double(final_teeth) / stock_final);
    }
};

int gear_index(std::string_view mount);
int slot(std::string_view mount);
std::vector<std::string> options(std::string_view mount);
int price(const BikeComponent& item);
bool valid(const BikeAssembly& kit);
BikeAssembly split(const BikeParts& p);

} // namespace trail

// Custom hardware assembly resolution, validation, and canonical projection (consolidated from bike_assembly.hpp).
inline constexpr int stock_ring = 45, stock_cog = 21;
inline constexpr int min_ring = 24, max_ring = 56, min_cog = 11, max_cog = 36, max_sprockets = 12;

struct AssemblyResult {
    BikeParts parts;
    std::string front_brake, rear_brake, rear_tyre;
    bool chain = false, sprint = false, frame = false, front_wheel = false, rear_wheel = false, rideable = false;
    int ring = 0, cog = 0, price = 0;
    bool illegal = false;
    double ratio = 0;
    std::vector<int> cogs;
    trail::Equipment motor;
};

int component_slot(std::string_view mount);
int component_price(const BikeComponent& item);
const BikeComponent* find_component(const BikeAssembly& kit, std::string_view mount);
bool valid_assembly(const BikeAssembly& kit);
AssemblyResult resolve_trail(const BikeAssembly& kit);
AssemblyResult resolve_assembly(const BikeAssembly& kit);
int ring_for_ratio(double ratio, int cog);
BikeAssembly split_bike(const BikeParts& p, const DrivingTuning& t);
BikeAssembly split_vehicle_assembly(VehicleId vehicle, const BikeParts& p, const DrivingTuning& t = {});
BikeParts project_assembly(DrivingTuning& t);

// Canonical build validation & projection helpers shared by garage, online, and race layers.
bool is_rideable(const DrivingTuning& tuning);
BikeParts canonicalize_build(VehicleId vehicle, const BikeParts& parts, DrivingTuning& tuning);
bool validate_build_projection(VehicleId vehicle, const BikeParts& parts, const DrivingTuning& tuning);
bool build_within_limits(VehicleId vehicle, const BikeParts& parts, const DrivingTuning& tuning,
                         int price_limit, bool allow_illegal, BudgetSummary* out_summary = nullptr);

} // namespace forzero
