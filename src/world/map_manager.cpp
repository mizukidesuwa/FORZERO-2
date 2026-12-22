#include "world/map_manager.hpp"
#include <chrono>
#include <filesystem>

#include <stdexcept>

namespace forzero {

std::vector<MapDescriptor> build_map_catalog() {
    return {
        {"tai-tam-tuk", "HK Tai Tam Dam", "assets/maps/tai-tam-tuk/scene.fzmesh", "assets/maps/tai-tam-tuk/world.fzwq"},
        {"bloomsbury", "London UCL", "assets/maps/bloomsbury/scene.fzmesh", "assets/maps/bloomsbury/world.fzwq"},
        {"yuehai", "SZU Yuehai", "assets/maps/yuehai/scene.fzmesh", "assets/maps/yuehai/world.fzwq"},
        {"shunde", "Shunde Shunfeng", "assets/maps/shunde/scene.fzmesh", "assets/maps/shunde/world.fzwq"},
        {"shunde2", "Qiai Lake Ridge", "assets/maps/shunde2/scene.fzmesh", "assets/maps/shunde2/world.fzwq"},
        {"gdut", "GDUT University Town", "assets/maps/gdut/scene.fzmesh", "assets/maps/gdut/world.fzwq"},
        {"zzu", "ZZU Main Campus", "assets/maps/zzu/scene.fzmesh", "assets/maps/zzu/world.fzwq"},
        {"whut", "WHUT Nanhu Campus", "assets/maps/whut/scene.fzmesh", "assets/maps/whut/world.fzwq"},
    };
}

const MapDescriptor* find_map_desc(const std::vector<MapDescriptor>& catalog, const std::string& id) {
    for (const auto& m : catalog) {
        if (m.id == id) return &m;
    }
    return nullptr;
}

bool MapDescriptor::available() const {
    std::error_code ec;
    return std::filesystem::is_regular_file(mesh_path, ec) && std::filesystem::is_regular_file(world_path, ec);
}

MapDescriptor select_start_map(const std::vector<MapDescriptor>& catalog, const std::string& requested,
                               const std::string& last_map, const std::string& mesh, const std::string& world) {
    // Only a remembered destination is optional. Never substitute another map
    // for an explicit request, or repair half a package from a baseline.
    if (requested.empty() && !last_map.empty() && mesh.empty() && world.empty()) {
        if (const auto* saved = find_map_desc(catalog, last_map); saved && saved->available()) return *saved;
    }
    const auto* selected = find_map_desc(catalog, requested.empty() ? "tai-tam-tuk" : requested);
    if (!selected) throw std::runtime_error("Unknown map id: " + requested);
    auto desc = *selected;
    if (!mesh.empty()) {
        desc.mesh_path = mesh;
        desc.explicit_mesh = true;
    }
    if (!world.empty()) desc.world_path = world;
    return desc;
}

std::unique_ptr<LoadedMapBundle> load_map_bundle(const MapDescriptor& desc, FlyoverClearance clearance,
                                                 const std::atomic<bool>* cancel) {
    namespace fs = std::filesystem;
    if (!desc.available())
        throw std::runtime_error("Incomplete map package " + desc.id + ": " + desc.mesh_path + ", " + desc.world_path);

    auto bundle = std::make_unique<LoadedMapBundle>();
    bundle->desc = desc;
    bundle->world = std::make_unique<MapWorldQuery>(desc.world_path, clearance, cancel,
                                                   &bundle->read_ms, &bundle->decode_ms);
    if (cancel && cancel->load(std::memory_order_relaxed)) return {};
    const auto& world = *bundle->world;
    if (world.campus() != desc.id || world.map_revision().empty())
        throw std::runtime_error("Map world mismatch: requested=" + desc.id + " world=" + world.campus());

    double read_ms = 0, decode_ms = 0;
    bundle->mesh = load_mesh_pack(desc.mesh_path, cancel, true, &read_ms, &decode_ms);
    if (cancel && cancel->load(std::memory_order_relaxed)) return {};
    bundle->read_ms += read_ms;
    bundle->decode_ms += decode_ms;
    const auto& mesh = bundle->mesh;
    // Only explicitly selected v1/v2 comparison meshes lack identity fields.
    if (mesh.version >= 3) {
        if (mesh.map_id != world.campus() || mesh.map_revision != world.map_revision())
            throw std::runtime_error("Map package mismatch: mesh=" + mesh.map_id + "@" + mesh.map_revision +
                                     " world=" + world.campus() + "@" + world.map_revision());
    } else if (!desc.explicit_mesh) {
        throw std::runtime_error("Missing map identity: " + desc.mesh_path);
    }

    const auto folder = fs::path(desc.mesh_path).parent_path();
    const auto signs = folder / "signs.fzsg";
    if (fs::is_regular_file(signs)) bundle->signs = load_sign_pack(signs.string());
    bundle->props = load_prop_pack((folder / "props.fzpr").string());
    return bundle;
}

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
            auto bundle = load_map_bundle(desc, clearance, token.get());
            if (!bundle) return;
            // The grid depends only on immutable world geometry, never SDL.
            const auto start=std::chrono::steady_clock::now();
            bundle->light=RadianceGrid::prepare(bundle->mesh,token.get());
            if(token->load(std::memory_order_relaxed)) return;
            bundle->decode_ms+=std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-start).count();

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
