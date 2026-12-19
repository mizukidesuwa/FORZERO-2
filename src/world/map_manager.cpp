#include "world/map_manager.hpp"
#include <filesystem>

#include <stdexcept>

namespace forzero {

MapAsyncLoader::~MapAsyncLoader() {
    cancel_and_wait();
}

void MapAsyncLoader::join_worker() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void MapAsyncLoader::cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (cancel_token_) {
        cancel_token_->store(true, std::memory_order_relaxed);
    }
    ++generation_;
    ready_.reset();
    if (state_ == AsyncLoadState::Loading || state_ == AsyncLoadState::Ready) {
        state_ = AsyncLoadState::Cancelled;
    }
}

void MapAsyncLoader::cancel_and_wait() {
    cancel();
    join_worker();
}

void MapAsyncLoader::start(const MapDescriptor& desc, FlyoverClearance clearance) {
    cancel_and_wait();

    std::shared_ptr<std::atomic<bool>> token = std::make_shared<std::atomic<bool>>(false);
    std::uint64_t gen = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        cancel_token_ = token;
        gen = ++generation_;
        target_id_ = desc.id;
        error_.clear();
        ready_.reset();
        state_ = AsyncLoadState::Loading;
    }

    worker_ = std::thread([this, desc, clearance, token, gen]() {
        try {
            double world_read_ms = 0.0, world_decode_ms = 0.0;
            auto world = std::make_unique<MapWorldQuery>(
                desc.world_path, clearance, token.get(), &world_read_ms, &world_decode_ms);

            if (token->load(std::memory_order_relaxed)) {
                return;
            }

            double mesh_read_ms = 0.0, mesh_decode_ms = 0.0;
            MeshPack mesh = load_mesh_pack(
                desc.mesh_path, token.get(), /*build_chunks=*/true, &mesh_read_ms, &mesh_decode_ms);

            if (token->load(std::memory_order_relaxed)) {
                return;
            }

            if (mesh.version >= 3 && !mesh.map_id.empty() && mesh.map_id != world->campus()) {
                throw std::runtime_error(
                    "Map package id mismatch: mesh=" + mesh.map_id + " world=" + world->campus());
            }

            auto bundle = std::make_unique<LoadedMapBundle>();
            bundle->desc = desc;
            bundle->world = std::move(world);
            bundle->mesh = std::move(mesh);
            const auto file=std::filesystem::path(desc.mesh_path).parent_path()/"signs.fzsg";
            if (std::filesystem::is_regular_file(file)) bundle->signs=load_sign_pack(file.string());
            bundle->props = load_prop_pack((file.parent_path() / "props.fzpr").string());
            bundle->read_ms = world_read_ms + mesh_read_ms;
            bundle->decode_ms = world_decode_ms + mesh_decode_ms;

            std::lock_guard<std::mutex> lock(mutex_);
            if (gen == generation_ && !token->load(std::memory_order_relaxed)) {
                ready_ = std::move(bundle);
                state_ = AsyncLoadState::Ready;
            }
        } catch (const std::exception& e) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (gen == generation_ && !token->load(std::memory_order_relaxed)) {
                error_ = e.what();
                ready_.reset();
                state_ = AsyncLoadState::Failed;
            }
        }
    });
}

AsyncLoadState MapAsyncLoader::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

std::string MapAsyncLoader::target_id() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return target_id_;
}

std::string MapAsyncLoader::error() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return error_;
}

std::unique_ptr<LoadedMapBundle> MapAsyncLoader::take_ready() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != AsyncLoadState::Ready || !ready_) return nullptr;
    auto out = std::move(ready_);
    state_ = AsyncLoadState::Idle;
    return out;
}

} // namespace forzero
