#pragma once
#include "core/json.hpp"
#include "world/traffic.hpp"

namespace forzero {
class MapWorldQuery;
struct MapDescriptor;

// Conversion-only templates, built from engine presets. The installed
// descriptor owns an immutable, unstarted scene. Each ride gets its own clocks.
struct MapTraffic {
    std::string identity;
    std::vector<std::vector<TrafficActor>> groups;
    JsonValue events;
};
std::shared_ptr<const TrafficSystem> import_map_traffic(const JsonValue& original,const JsonValue& canonical,
    const std::string& hash,const JsonValue& details,MapWorldQuery& world);
TrafficSystem ride_traffic(const MapDescriptor& map,const MapWorldQuery& world,bool pack);
} // namespace forzero
