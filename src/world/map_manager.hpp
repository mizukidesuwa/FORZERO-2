#pragma once

#include "render/mesh_pack.hpp"
#include "render/map_extras.hpp"
#include "world/map_world_query.hpp"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace forzero {

struct MapDescriptor {
    std::string id;
    std::string title;
    std::string mesh_path;
    std::string world_path;
};

struct LoadedMapBundle {
    MapDescriptor desc;
    std::unique_ptr<MapWorldQuery> world;
    MeshPack mesh;
    SignPack signs;
    PropPack props;
    double read_ms = 0.0;
    double decode_ms = 0.0;
};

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

    void start(const MapDescriptor& desc, FlyoverClearance clearance = {});
    void cancel();
    void cancel_and_wait();

    AsyncLoadState state() const;
    std::string target_id() const;
    std::string error() const;
    std::unique_ptr<LoadedMapBundle> take_ready();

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
