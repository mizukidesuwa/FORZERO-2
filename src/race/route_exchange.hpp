#pragma once
#include "race/official_courses.hpp"
#include "race/time_trial.hpp"

#include <string_view>

namespace forzero {

// The receiver rebuilds an R1 network route from its installed roads. Manual
// gates transfer poses only. Asset paths, file names and PBs never travel.
std::string share_route(const RouteLibraryEntry& entry);

struct RouteImport {
    std::string selected;
    bool reverse=false;
    int laps=1;
    std::string message;
};
RouteImport collect_route(std::string_view text,MapWorldQuery& world,const TimeTrialSession& trial,
                          const std::vector<OfficialCourse>& courses,const std::vector<RouteLibraryEntry>& library);
} // namespace forzero
