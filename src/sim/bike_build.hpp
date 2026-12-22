#pragma once

#include "sim/params.hpp"

#include <optional>
#include <string>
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

enum class BudgetClass { Cap400, Cap700, Open, Party };

std::string budget_class_name(BudgetClass cls);
std::string budget_class_label(BudgetClass cls);
BudgetClass parse_budget_class(const std::string& s);
int budget_class_limit(BudgetClass cls); // -1 = unlimited
bool budget_allows_illegal(BudgetClass cls);

struct BudgetSummary {
    int total_price = 0;
    int limit = -1;
    int over = 0;
    bool illegal = false;
    bool valid = true;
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
    int teeth=0;
    bool operator==(const BikeComponent&) const = default;
};
// Percent offsets from the fitted spring. Zero leaves the part unchanged.
struct SpringTrim {
    int stiffness=0,damping=0;
    bool operator==(const SpringTrim&) const = default;
};
struct BikeAssembly {
    std::vector<BikeComponent> items;
    // Bicycle sprocket teeth. For a trail gearbox 0 selects automatic,
    // 1..5 select manual and the gear to start in. Live shifts belong to Rider.
    int engaged=0;
    VehicleId vehicle=VehicleId::Bike;
    std::array<SpringTrim,2> suspension{}; // trail front fork, rear shock
    bool operator==(const BikeAssembly&) const = default;
};

struct DrivingTuning {
    double tyre_pressure = 0.0;  // [-1, +1]
    double brake_bias = 0.0;     // [-1, +1]
    double steer_response = 0.0; // [-1, +1]
    double gear_trim = 0.0;      // [-1, +1]
    std::string rear_tyre = ""; // Empty follows BikeParts::tyres.
    double front_brake_share = 0.0; // Zero keeps v8, otherwise [0.3, 0.9].
    double drive_ratio = 0.0; // Zero uses the fitted gear set.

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

const char* slot_label(int slot_index);
const char* slot_label(VehicleId vehicle, int slot_index);
int part_price(int slot_index, const std::string& key);
int part_price(VehicleId vehicle, int slot_index, const std::string& key);
std::string part_display_name(int slot_index, const std::string& key);
std::string part_display_name(VehicleId vehicle, int slot_index, const std::string& key);
bool part_is_illegal(const std::string& key);
std::vector<std::string> slot_option_keys(int slot_index);
std::vector<std::string> slot_option_keys(VehicleId vehicle, int slot_index);
std::string cycle_part_option(int slot_index, const std::string& current, int dir, bool allow_illegal);
std::string cycle_part_option(VehicleId vehicle, int slot_index, const std::string& current, int dir, bool allow_illegal);

BikeParts sanitize_bike_parts(const BikeParts& parts);
BikeParts sanitize_parts(VehicleId vehicle, const BikeParts& parts);
BudgetSummary summarize_budget(const BikeParts& parts, BudgetClass cls);
BudgetSummary summarize_budget(VehicleId vehicle, const BikeParts& parts, BudgetClass cls);
BudgetSummary summarize_build(const BikeParts& parts, BudgetClass cls, const DrivingTuning& tuning);
double fitted_drive_ratio(const BikeParts& parts);
std::optional<BikeParts> budget_swap(VehicleId vehicle, const BikeParts& parts, int keep, BudgetClass cls,const DrivingTuning& tuning = {});
BikeTuning build_bike(const BikeParts& parts, double landing_stability_cap = 0.3);
BikeTuning build_vehicle_tuning(VehicleId vehicle, const BikeParts& parts, double landing_stability_cap = 0.3);
BikeTuning apply_driving_tuning(const BikeTuning& base, const DrivingTuning& tuning);
BikeTuning build_tuned_bike(const BikeParts& parts, const DrivingTuning& tuning, double landing_stability_cap = 0.3);
BikeTuning build_tuned_vehicle(VehicleId vehicle, const BikeParts& parts, const DrivingTuning& tuning, double landing_stability_cap = 0.3);
std::vector<BikePreset> bike_presets();
std::vector<BikePreset> vehicle_presets(VehicleId vehicle);
std::vector<TuningPreset> tuning_presets();
std::string detect_tuning_preset_label(const DrivingTuning& tuning);
const char* tuning_param_label(int index);

std::vector<BikePaint> bike_paints();
BikePaint find_bike_paint(const std::string& id);
inline BikePaint vehicle_paint(VehicleId v,const std::string& id) {
    auto paint=find_bike_paint(id);
    if(v==VehicleId::Trail && paint.id=="classic") return {"classic","原厂橙",207.f/255,98.f/255,58.f/255};
    return paint;
}
std::string cycle_bike_paint(const std::string& current_id, int dir);

} // namespace forzero
