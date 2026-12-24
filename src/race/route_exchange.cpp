#include "race/route_exchange.hpp"

namespace forzero {

std::string share_route(const RouteLibraryEntry& entry) {
    return RouteStore::share_route(entry);
}

RouteImport collect_route(std::string_view text, MapWorldQuery& world, const TimeTrialSession& trial,
                          const std::vector<OfficialCourse>& courses, const std::vector<RouteLibraryEntry>& library) {
    return RouteStore(trial.save_root()).collect_route(text, world, courses, library);
}

} // namespace forzero
