#pragma once

#include "render/gltf_loader.hpp"
#include "world/map_world_query.hpp"
#include <array>
#include <filesystem>
#include <map>
#include <memory>

namespace forzero {

// A scene supplements a specific revision of one map. The same editable
// document is used for local work, import, sharing and headless inspection.
struct SceneItem {
    int id=0;
    std::string kind;
    double x=0,z=0,yaw=0,scale=1;
    bool solid=true;
    bool operator==(const SceneItem&) const = default;
};

struct SceneObstacle {
    double x,z,width,depth,yaw,top;
    bool contains(Vec3 p,double margin=.5) const;
};

struct PreparedScene {
    ExternalModel model;
    std::vector<SceneObstacle> obstacles;
    std::size_t triangles=0;
    void apply(MapWorldQuery& world) const;
    bool blocks(Vec3 position) const;
};

struct SceneModel {
    std::vector<std::uint8_t> bytes;
    ExternalModel model;
};

struct Scenery {
    static constexpr std::array catalog{"arch","cone","bench","pine","planter","barrier"};
    static constexpr std::size_t max_items=4096;
    static constexpr std::size_t file_limit=48u*1024*1024;
    std::string campus,revision;
    bool enabled=true;
    std::vector<SceneItem> items;
    std::map<std::string,std::shared_ptr<const SceneModel>> models;

    Scenery()=default;
    explicit Scenery(const MapWorldQuery& world) : campus(world.campus()),revision(world.map_revision()) {}
    static std::string label(const std::string& kind);
    int next_id() const;
    const SceneItem* find(int id) const;
    std::string import_model(const std::filesystem::path& path);
    void compact();
    std::string encode() const;
    static Scenery decode(std::string_view text);
    static Scenery read(const std::filesystem::path& path);
    void save(const std::filesystem::path& path) const;
    PreparedScene prepare(MapWorldQuery& world) const;
};
} // namespace forzero
