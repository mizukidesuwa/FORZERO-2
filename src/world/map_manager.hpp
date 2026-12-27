#pragma once

#include "core/staged_load.hpp"
#include "render/mesh_pack.hpp"
#include "render/radiance_grid.hpp"
#include "render/map_extras.hpp"
#include "world/map_world_query.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace forzero {

struct MapDescriptor {
    std::string id;
    std::string title;
    std::string mesh_path;
    std::string world_path;
    bool explicit_mesh = false;
    bool preview = false;
    std::function<void()> ensure_mesh{};
    std::shared_ptr<const class TrafficSystem> traffic{};
    std::optional<std::uint32_t> preview_crc{};
    // Resolve a library index row inside the same worker as the actual trip.
    std::function<MapDescriptor()> resolve_local{};
    std::string music{},ambient{};

    bool available() const;
};

std::vector<MapDescriptor> build_map_catalog();
MapDescriptor preview_map(const std::string& folder);
const MapDescriptor* find_map_desc(const std::vector<MapDescriptor>& catalog, const std::string& id);
MapDescriptor select_start_map(const std::vector<MapDescriptor>& catalog, const std::string& requested,
                               const std::string& last_map, const std::string& mesh, const std::string& world);

struct LoadedMapBundle;
// The client can extend one load with worker-owned data. It is published
// under the same generation check as the map, or destroyed on cancellation.
struct MapPreparation {
    virtual ~MapPreparation()=default;
    virtual void prepare(LoadedMapBundle& bundle,const std::atomic_bool& cancel)=0;
    // Main-thread work, once per frame after the worker has handed off.
    virtual bool advance(LoadedMapBundle& bundle)=0;
};

struct LoadedMapBundle {
    MapDescriptor desc;
    std::unique_ptr<MapWorldQuery> world;
    MeshPack mesh;
    RadianceGrid light;
    SignPack signs;
    PropPack props;
    double read_ms = 0.0;
    double decode_ms = 0.0;
    double world_ms = 0, extras_ms = 0, grid_ms = 0;
    std::unique_ptr<MapPreparation> preparation;
};

// The initial load and async swaps validate the same pair before any GPU upload.
std::unique_ptr<LoadedMapBundle> load_map_bundle(const MapDescriptor& desc, FlyoverClearance clearance,
                                                 const std::atomic<bool>* cancel = nullptr);

class MapAsyncLoader {
public:
    void start(const MapDescriptor& desc, FlyoverClearance clearance = {},
               std::unique_ptr<MapPreparation> preparation = {});
    void cancel() { load_.cancel(); }
    void cancel_and_wait() { load_.cancel_and_wait(); }
    AsyncLoadState advance();
    AsyncLoadState state() const { return load_.state(); }
    auto diagnostics() const { return load_.diagnostics(); }
    std::string target_id() const { return diagnostics().target; }
    std::string error() const { return diagnostics().error; }
    std::unique_ptr<LoadedMapBundle> take_ready() { return load_.take_ready(); }
    void retire_sources(LoadedMapBundle& bundle);

private:
    StagedLoad<LoadedMapBundle> load_;
};

} // namespace forzero
