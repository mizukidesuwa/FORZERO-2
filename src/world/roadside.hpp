#pragma once

#include <span>
#include <string_view>

namespace forzero {

struct RoadsideLandmark {
    std::string_view id;
    std::string_view name;
    std::string_view district;
    double x, y, z;
};

// Coordinates are the original roadside entrances or course gates in metres.
// The returned views and their strings have static lifetime.
std::span<const RoadsideLandmark> roadside_landmarks(
    std::string_view map_id, std::string_view revision = {});

const RoadsideLandmark* nearest_roadside_landmark(
    std::span<const RoadsideLandmark> sites, double x, double z, double max_distance = 42.0);

} // namespace forzero
