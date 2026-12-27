#pragma once
#include "core/json.hpp"
#include "world/map_manager.hpp"
#include "world/roadside.hpp"
#include "world/city_map.hpp"
#include "race/official_courses.hpp"
#include <filesystem>

namespace forzero {

struct DeferredMap;
struct LocalMap {
    MapDescriptor desc;
    std::string source,canonical,revision,hash;
    bool temporary=false;
    int schema=0;
    std::vector<OfficialCourse> courses;
    std::vector<RoadsideLandmark> sites;
    std::vector<CityLabel> labels;
    JsonValue details;
    std::filesystem::path directory;
    // Index-only records own neither a converter nor a world. Compiled entries
    // have no deferred state and retain the existing, immutable riding data.
    std::shared_ptr<DeferredMap> deferred;
    std::string source_key;
    ~LocalMap();
};
using LocalEntry=std::shared_ptr<const LocalMap>;
using LocalMaps=std::vector<LocalEntry>;
LocalEntry resolve_local_map(const LocalEntry& entry);
LocalEntry indexed_map(std::string_view id,std::string_view revision);
const CustomRoute* local_preview(const LocalEntry& entry);
int local_site_count(const LocalEntry& entry);
LocalEntry installed_map(std::string_view id,std::string_view revision);
std::string local_stem(const std::string& id,const std::string& revision);
std::string map_stem(const std::string& id,const std::string& revision);
std::string destination(const MapWorldQuery& world);
std::string destination(const std::string& id,const std::string& revision);

// Restoring a profile validates dependencies against that profile alone.
struct MapValidationScope {
    explicit MapValidationScope(const LocalMaps& maps);
    ~MapValidationScope();
private:
    const LocalMaps* previous;
};

class MapLibrary {
public:
    explicit MapLibrary(std::filesystem::path root):root_(std::move(root)) {}
    void load(bool defer_mesh=false,bool migrate=true);
    static std::vector<std::filesystem::path> source_paths(std::string_view index);
    std::string_view snapshot() const {return snapshot_;}
    void verify_sources(bool rebuild=true) const;
    // Call once the previous ride's borrowed landmark views have been retired.
    void release_inactive(std::string_view destination) const;
    std::string original(const LocalEntry& entry) const;
    LocalEntry prepare(const std::filesystem::path& file) const;
    // Validate a room transfer in a worker. Never commit it to maps.json.
    LocalEntry receive(std::string text) const;
    bool install(LocalEntry map);
    void erase(const LocalEntry& map);
    void publish(std::vector<MapDescriptor>& catalog,LocalEntry riding={},LocalEntry pending={}) const;
    const LocalMaps& maps() const {return maps_;}
    std::string editor(const LocalEntry& map) const;
private:
    std::filesystem::path root_;
    std::string snapshot_;
    LocalMaps maps_;
    bool deferred_=false;
    LocalEntry indexed_entry(const JsonValue& row,const std::vector<MapDescriptor>& catalog) const;
    LocalEntry compile(std::string text,bool defer_mesh=false,bool temporary=false) const;
    void commit(LocalMaps next,bool migrating=false);
};
}
