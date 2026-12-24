#pragma once

#include "race/route_store.hpp"

#include <string_view>

namespace forzero {

// Thin compatibility facade over RouteStore.
std::string share_route(const RouteLibraryEntry& entry);
RouteImport collect_route(std::string_view text, MapWorldQuery& world, const TimeTrialSession& trial,
                          const std::vector<OfficialCourse>& courses, const std::vector<RouteLibraryEntry>& library);

} // namespace forzero
