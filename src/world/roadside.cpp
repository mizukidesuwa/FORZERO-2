#include "world/roadside.hpp"
#include "world/map_library.hpp"

namespace forzero {
namespace {

struct LandmarkMap {
    std::string_view id;
    std::string_view revision;
    std::span<const RoadsideLandmark> sites;
};

#include "world/roadside_landmarks.inc"

} // namespace

std::span<const RoadsideLandmark> roadside_landmarks(std::string_view map_id, std::string_view revision) {
    for (const auto& map : landmark_maps) {
        if (map.id == map_id && (revision.empty() || revision == map.revision)) return map.sites;
    }
    if(auto map=installed_map(map_id,revision)) return map->sites;
    return {};
}

const RoadsideLandmark* nearest_roadside_landmark(
    std::span<const RoadsideLandmark> sites, double x, double z, double max_distance) {
    // Preserve nearestCourierLandmark's strict boundary and first-site tie break.
    double best_sq = max_distance * max_distance;
    const RoadsideLandmark* best = nullptr;
    for (const auto& site : sites) {
        const double dx = site.x - x, dz = site.z - z;
        const double dist_sq = dx * dx + dz * dz;
        if (dist_sq < best_sq) {
            best_sq = dist_sq;
            best = &site;
        }
    }
    return best;
}

} // namespace forzero
