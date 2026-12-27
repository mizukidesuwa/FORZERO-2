#pragma once

#include <string_view>

namespace forzero {

// Game content, never consumed by the terrain or motion solvers.
struct SprintGate { double x, z, heading; };
struct OfficialMap {
    std::string_view id, revision, title, label;
    std::string_view sprint_id, sprint_name;
    double half_width;
    SprintGate gates[4];
    std::string_view rolling_start{};
    double start_speed = 0;
    std::string_view music{}, ambient{};
    // A new file namespace protects earlier official scenes, recordings
    // and PBs when the same workshop edge IDs survive a terrain revision.
    std::string_view storage_key{};
    std::string_view previous_ghost_revision{};
    // Relative-height presentation samples inside the regraded area
    // cannot be projected onto the new terrain.
    struct { double west{},north{},east{},south{}; } changed_ground{};
};

inline constexpr OfficialMap official_maps[] = {
    {"tai-tam-tuk", "5", "HK Tai Tam Dam", "香港大潭水坝",
     "dam-sprint", "HK DAM SPRINT", 5.2, {
        {-65.03, 117.13, 0.0904},
        {-20.94, 125.09, 0.3434},
        { 24.92, 146.46, 0.4636},
        { 62.30, 183.11, 0.9000},
     }, "bend", 8.5, "reservoir", "ripples"},
    {"bloomsbury", "bloomsbury-p8", "London UCL", "伦敦布卢姆斯伯里",
     "ucl-quad-dash", "UCL QUAD DASH", 5.5, {
        { -40.00, -194.00, 2.6224},
        { -79.39, -171.49, 2.6224},
        {-123.45, -147.55, 2.6571},
        {-168.16, -118.59, 1.1278},
     }, {}, 0, {}, {}, "london@p08", "bloomsbury-p6", {287.5,87.5,362.5,162.5}},
    {"yuehai", "yuehai-p6", "SZU Yuehai", "深圳大学粤海校区",
     "wenshan-sprint", "WENSHAN SPRINT", 5.8, {
        {104.40, -0.20, 2.8548},
        { 60.72, 10.69, 2.9474},
        { 11.13, 20.44, 2.9474},
        {-42.77, 30.34, 2.9678},
     }},
    {"shunde", "2.6.6", "Shunde Shunfeng", "顺峰山公园",
     "qingyun-sprint", "QINGYUN SPRINT", 5.5, {
        {   0.00,   0.00, -3.1324},
        { -41.96,   9.99,  2.3839},
        { -75.11,  45.98,  2.6552},
        {-110.02,  80.60,  2.0998},
     }},
    {"shunde2", "2.6.6fork-b7", "Qiai Lake Ridge", "栖霭湖",
     "qiai-sprint", "QIAI LAKE SPRINT", 5.5, {
        {  0.03, -14.30, -3.1388},
        {-42.00,  -5.91,  1.9575},
        {-76.85,  27.61,  2.5797},
        {-90.82,  74.11,  1.5846},
     }},
    {"gdut", "gdut-1", "GDUT University Town", "广东工业大学",
     "gdut-sprint", "GDUT CAMPUS RUN", 5.8, {
        {381.60, 577.60, -1.5708},
        {381.60, 532.60, -1.5708},
        {381.60, 482.60, -1.5708},
        {381.60, 432.60, -1.5708},
     }},
    {"zzu", "zzu-1", "ZZU Main Campus", "郑州大学",
     "zzu-sprint", "ZZU CAMPUS RUN", 5.8, {
        {46.37, 987.06, -1.5416},
        {47.68, 942.08, -1.5416},
        {49.14, 892.10, -1.5416},
        {50.61, 842.12, -1.5416},
     }},
    {"whut", "whut-1", "WHUT Nanhu Campus", "武汉理工大学",
     "whut-sprint", "WHUT CAMPUS RUN", 5.8, {
        {-852.00,  79.37, 0.2018},
        {-807.91,  88.34, 0.1821},
        {-758.57,  96.42, 0.1614},
        {-709.22, 104.46, 0.1614},
     }},
};

inline const OfficialMap* official_map(std::string_view id) {
    for (const auto& map : official_maps) if (map.id == id) return &map;
    return nullptr;
}

inline const OfficialMap* official_map(std::string_view id, std::string_view revision) {
    const auto* map = official_map(id);
    return map && map->revision == revision ? map : nullptr;
}

} // namespace forzero
