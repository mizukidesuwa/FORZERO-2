#pragma once

#include "core/json.hpp"
#include "race/journey_page.hpp"
#include "race/official_courses.hpp"
#include "sim/ride_sky.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace forzero {

// A local workshop entry retains its original forward, one-lap R1 code.
// An invitation or recording identifies the direction and laps actually ridden.
inline std::string route_variant_code(const CustomRoute& selected) {
    auto code=selected.route_code;
    if(!selected.official && code.find(".n.")!=std::string::npos) {
        constexpr std::string_view base=".forward.1.";
        const auto pos=code.find(base);
        if(pos!=std::string::npos)
            code.replace(pos,base.size(),std::string(selected.reversed?".reverse.":".forward.")+
                         std::to_string(selected.laps)+".");
    }
    return code;
}

bool career_route_available(const std::string& code, const std::string& campus, const std::string& revision);
std::optional<CustomRoute> resolve_career_route(const std::string& code, MapWorldQuery& world,
                                                const std::vector<OfficialCourse>& courses, std::string* layout=nullptr);

struct BudgetContext {
    MapWorldQuery& world;
    const std::vector<OfficialCourse>& courses;
    const CustomRoute* selected;
    VehicleId vehicle;
    BikeParts parts;
    bool rain;
    int traffic;
    DrivingTuning tuning{};
    RideSky sky{};
};

struct BudgetLaunch {
    CustomRoute route;
    VehicleId vehicle;
    BikeParts parts;
    bool rain;
    int traffic;
    BudgetClass budget;
    std::optional<DrivingTuning> tuning{};
};

struct BudgetComparison { BikeParts parts; DrivingTuning tuning; };
struct BudgetDocument {
    JsonValue data;
    std::string title, description;
    bool result=false;
};

class BudgetChallenges {
public:
    void load(const std::string& save_root);
    JourneyPage page(const BudgetContext& ctx) const;
    std::optional<BudgetLaunch> select(const std::string& id, const BudgetContext& ctx,
                                       const std::filesystem::path& selected_file={});
    const std::optional<BudgetDocument>& exchange() const { return exchange_; }
    bool back() {
        if (splits_) { splits_.reset(); return true; }
        if (!exchange_) return false;
        exchange_.reset();
        return true;
    }
    std::optional<BudgetComparison> comparison(const BudgetContext& ctx) const;
    // Use the selected ticket's frozen rules, or the next ticket's limit if none exists.
    double garage_limit() const; // -1 = unlimited. Imported caps can exceed INT_MAX.
    bool allows_entertainment() const;
    bool active() const { return !attempt_id_.empty(); }
    std::string finish(const RunRecord& run);
    // Restart the same frozen launch after a finish or during a run.
    bool activate_retry();
    void cancel();
    const std::string& course_id() const { return course_id_; }
    const std::string& traffic_suffix() const { return traffic_suffix_; }

private:
    std::filesystem::path directory_;
    JsonValue archive_;
    std::string notice_, participant_, selected_id_, attempt_id_, running_id_, course_id_, traffic_suffix_, compare_id_;
    std::optional<BudgetLaunch> launch_;
    std::optional<BudgetDocument> exchange_;
    std::optional<JourneyPage> splits_;
    std::optional<BudgetDocument> document(std::string_view kind) const;
    BudgetClass draft_budget_ = BudgetClass::Cap400;
    bool read_only_ = false;
    void persist(JsonValue next);
};

} // namespace forzero
