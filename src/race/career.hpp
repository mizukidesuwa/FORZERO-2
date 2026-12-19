#pragma once

#include "core/json.hpp"
#include "race/journey_page.hpp"
#include "race/official_courses.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace forzero {

bool career_route_available(const std::string& code, const std::string& campus, const std::string& revision);
std::optional<CustomRoute> resolve_career_route(const std::string& code, MapWorldQuery& world,
                                                const std::vector<OfficialCourse>& courses);

struct BudgetContext {
    MapWorldQuery& world;
    const std::vector<OfficialCourse>& courses;
    const CustomRoute* selected;
    VehicleId vehicle;
    BikeParts parts;
    bool rain;
    int traffic;
};

struct BudgetLaunch {
    CustomRoute route;
    VehicleId vehicle;
    BikeParts parts;
    bool rain;
    int traffic;
    BudgetClass budget;
};

class BudgetChallenges {
public:
    void load(const std::string& save_root);
    JourneyPage page(const BudgetContext& ctx) const;
    std::optional<BudgetLaunch> select(const std::string& id, const BudgetContext& ctx);
    std::optional<BikeParts> comparison(const BudgetContext& ctx) const;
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
    int limit_ = 400;
    bool read_only_ = false;
    void persist(JsonValue next);
};

} // namespace forzero
