#pragma once

#include "sim/params.hpp"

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

const char* slot_label(int slot_index);
int part_price(int slot_index, const std::string& key);
std::string part_display_name(int slot_index, const std::string& key);
bool part_is_illegal(const std::string& key);
std::vector<std::string> slot_option_keys(int slot_index);
std::string cycle_part_option(int slot_index, const std::string& current, int dir, bool allow_illegal);

BikeParts sanitize_bike_parts(const BikeParts& parts);
BudgetSummary summarize_budget(const BikeParts& parts, BudgetClass cls);
BikeTuning build_bike(const BikeParts& parts, double landing_stability_cap = 0.3);
std::vector<BikePreset> bike_presets();

} // namespace forzero
