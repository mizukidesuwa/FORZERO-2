#pragma once

#include "render/mesh_pack.hpp"
#include "render/radiance_grid.hpp"
#include "render/map_extras.hpp"
#include "world/map_world_query.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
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

enum class AsyncLoadState {
    Idle,
    Loading,
    Ready,
    Cancelled,
    Failed,
};

class MapAsyncLoader {
public:
    MapAsyncLoader() = default;
    ~MapAsyncLoader();

    MapAsyncLoader(const MapAsyncLoader&) = delete;
    MapAsyncLoader& operator=(const MapAsyncLoader&) = delete;

    void start(const MapDescriptor& desc, FlyoverClearance clearance = {},
               std::unique_ptr<MapPreparation> preparation = {});
    void cancel();
    void cancel_and_wait();

    AsyncLoadState advance();
    AsyncLoadState state() const;
    std::string target_id() const;
    std::string error() const;
    std::unique_ptr<LoadedMapBundle> take_ready();
    // Called by the owner after installing a completed upload. Release only
    // its CPU inputs here. The client still owns all rendering objects.
    void retire_sources(LoadedMapBundle& bundle);

private:
    mutable std::mutex mutex_;
    AsyncLoadState state_ = AsyncLoadState::Idle;
    std::string target_id_;
    std::string error_;
    std::unique_ptr<LoadedMapBundle> ready_;
    std::shared_ptr<std::atomic<bool>> cancel_token_;
    std::thread worker_;
    std::uint64_t generation_ = 0;

    void join_worker();
};

} // namespace forzero
