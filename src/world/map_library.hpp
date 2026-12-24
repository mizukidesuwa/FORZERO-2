#pragma once
#include "world/map_manager.hpp"
#include "world/roadside.hpp"
#include "world/city_map.hpp"
#include "race/official_courses.hpp"
#include <filesystem>

namespace forzero {

struct LocalMap {
    MapDescriptor desc;
    std::string source,canonical,revision,hash;
    bool temporary=false;
    std::vector<OfficialCourse> courses;
    std::vector<RoadsideLandmark> sites;
    std::vector<CityLabel> labels;
    JsonValue details;
    std::filesystem::path directory;
    ~LocalMap();
};
using LocalEntry=std::shared_ptr<const LocalMap>;
using LocalMaps=std::vector<LocalEntry>;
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
    void load(bool defer_mesh=false);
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
    LocalEntry compile(std::string text,bool defer_mesh=false,bool temporary=false) const;
    void commit(LocalMaps next);
};
}
