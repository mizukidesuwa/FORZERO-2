#include "world/map_manager.hpp"
#include "render/baked_scene.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <cstring>

#include <stdexcept>

namespace forzero {
namespace {
#if defined(__ANDROID__)
// APKs ship only baked scenes. Older installs can leave loose sources behind.
constexpr bool check_loose_sources = false;
#else
constexpr bool check_loose_sources = true;
#endif

// Shipping builds contain only the bake. When an editable source is next to
// it, compare its stored checksum without streaming the scene a second time.
bool matches_source(const std::filesystem::path& path,const char* magic,std::uint32_t version,
                    std::size_t crc_offset,std::uint32_t expected) {
    if(!std::filesystem::is_regular_file(path)) return true;
    std::ifstream input(path,std::ios::binary);
    std::uint32_t header[2]{},crc{};
    return input.read(reinterpret_cast<char*>(header),sizeof(header)) &&
           !std::memcmp(header,magic,4) && header[1]==version &&
           input.seekg(crc_offset) && input.read(reinterpret_cast<char*>(&crc),4) && crc==expected;
}
} // namespace

std::vector<MapDescriptor> build_map_catalog() {
    std::vector<MapDescriptor> maps{
        {"tai-tam-tuk", "HK Tai Tam Dam", "assets/maps/tai-tam-tuk/scene.fzmesh", "assets/maps/tai-tam-tuk/world.fzwq"},
        {"bloomsbury", "London UCL", "assets/maps/bloomsbury/scene.fzmesh", "assets/maps/bloomsbury/world.fzwq"},
        {"yuehai", "SZU Yuehai", "assets/maps/yuehai/scene.fzmesh", "assets/maps/yuehai/world.fzwq"},
        {"shunde", "Shunde Shunfeng", "assets/maps/shunde/scene.fzmesh", "assets/maps/shunde/world.fzwq"},
        {"shunde2", "Qiai Lake Ridge", "assets/maps/shunde2/scene.fzmesh", "assets/maps/shunde2/world.fzwq"},
        {"gdut", "GDUT University Town", "assets/maps/gdut/scene.fzmesh", "assets/maps/gdut/world.fzwq"},
        {"zzu", "ZZU Main Campus", "assets/maps/zzu/scene.fzmesh", "assets/maps/zzu/world.fzwq"},
        {"whut", "WHUT Nanhu Campus", "assets/maps/whut/scene.fzmesh", "assets/maps/whut/world.fzwq"},
    };
    for (auto& m:maps) {
        const auto baked=std::filesystem::path(m.mesh_path).replace_extension(".fzmb");
        if (std::filesystem::is_regular_file(baked)) m.mesh_path=baked.generic_string();
    }
    return maps;
}

const MapDescriptor* find_map_desc(const std::vector<MapDescriptor>& catalog, const std::string& id) {
    for (const auto& m : catalog) {
        if (m.id == id) return &m;
    }
    return nullptr;
}

MapDescriptor preview_map(const std::string& folder) {
    const auto dir=std::filesystem::path(folder);
    return {"","",(dir/"scene.fzmesh").string(),(dir/"world.fzwq").string(),false,true};
}

bool MapDescriptor::available() const {
    if(resolve_local) return true;
    std::error_code ec;
    return (ensure_mesh || std::filesystem::is_regular_file(mesh_path, ec)) && std::filesystem::is_regular_file(world_path, ec);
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
    if(desc.resolve_local) {
        auto actual=desc.resolve_local();
        if(desc.explicit_mesh) {
            actual.mesh_path=desc.mesh_path;
            actual.explicit_mesh=true;
        }
        if(!desc.world_path.empty()) actual.world_path=desc.world_path;
        if(cancel && cancel->load(std::memory_order_relaxed)) return {};
        return load_map_bundle(actual,clearance,cancel);
    }
    if (!desc.available())
        throw std::runtime_error("Incomplete map package " + desc.id + ": " + desc.mesh_path + ", " + desc.world_path);

    if(desc.ensure_mesh) desc.ensure_mesh();
    auto bundle = std::make_unique<LoadedMapBundle>();
    bundle->desc = desc;
    bundle->world = std::make_unique<MapWorldQuery>(desc.world_path, clearance, cancel,
                                                   &bundle->read_ms, &bundle->decode_ms);
    if (cancel && cancel->load(std::memory_order_relaxed)) return {};
    const auto& world = *bundle->world;
    bundle->world_ms=bundle->read_ms+bundle->decode_ms;
    if (desc.preview != world.preview()) throw std::runtime_error("Expected a matching preview world and loader");
    if (desc.preview) {
        const auto installed=build_map_catalog();
        if (find_map_desc(installed,world.campus()))
            throw std::runtime_error("Reserved official map ID. Change id in your copy: "+world.campus());
        if(!desc.id.empty() && desc.id!=world.campus()+"@"+world.map_revision())
            throw std::runtime_error("Installed map identity mismatch");
        if(desc.id.empty()) bundle->desc.id=world.campus();
        bundle->desc.title=world.preview_name();
    }
    if ((!desc.preview && world.campus() != bundle->desc.id) || world.map_revision().empty())
        throw std::runtime_error("Map world mismatch: requested=" + desc.id + " world=" + world.campus());

    double read_ms = 0, decode_ms = 0;
    baked::Pairing pair{};
    if (fs::path(desc.mesh_path).extension()==".fzmb")
        bundle->mesh=baked::load(desc.mesh_path,bundle->light,bundle->signs,pair,cancel,read_ms,decode_ms,bundle->grid_ms);
    else
        bundle->mesh=load_mesh_pack(desc.mesh_path,cancel,true,&read_ms,&decode_ms);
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

    if (desc.preview) {
        if (desc.preview_crc && *desc.preview_crc!=world.crc32())
            throw std::runtime_error("地图缓存已过期，请重新载入原稿");
        if (mesh.version!=5 || mesh.preview_world_crc!=world.crc32() || !world.matches_bounds(mesh.bounds))
            throw std::runtime_error("Preview mesh/world mismatch: re-export both files together");
        for (const auto& spawn : world.spawns()) {
            if (!bundle->world->safe_to_ride(spawn.x,spawn.z,false,false) ||
                bundle->world->surface_kind_at(spawn.x,spawn.z,false,false)=="grass")
                throw std::runtime_error("Unsafe preview spawn: "+spawn.id);
        }
    } else if (mesh.version==5) throw std::runtime_error("Preview mesh requires --preview-map");

    const auto start=std::chrono::steady_clock::now();
    const auto folder = fs::path(desc.mesh_path).parent_path();
    const auto signs = folder / "signs.fzsg";
    if (!desc.preview && !mesh.baked && fs::is_regular_file(signs)) bundle->signs = load_sign_pack(signs.string());
    if (!desc.preview) bundle->props = load_prop_pack((folder / "props.fzpr").string());
    bundle->extras_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    if (mesh.baked) {
        // Explicit comparison worlds in JSON have no binary checksum.
        if ((world.binary() && pair.world!=world.crc32()) ||
            pair.props!=bundle->props.crc32 ||
            (check_loose_sources &&
             (!matches_source(folder/"scene.fzmesh","FZMS",4,136,mesh.crc32) ||
              !matches_source(signs,"FZSG",1,8,pair.signs))))
            throw std::runtime_error("Map package mismatch: stale baked scene "+desc.id);
    } else {
        const auto grid=std::chrono::steady_clock::now();
        bundle->light=RadianceGrid::prepare(mesh,cancel);
        bundle->grid_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-grid).count();
        bundle->decode_ms+=bundle->grid_ms;
    }
    if(cancel && cancel->load(std::memory_order_relaxed)) return {};
    return bundle;
}

void MapAsyncLoader::start(const MapDescriptor& desc, FlyoverClearance clearance,
                           std::unique_ptr<MapPreparation> preparation) {
    const bool staged = bool(preparation);
    load_.start(desc.id, staged,
        [desc, clearance, step=std::move(preparation)](const std::atomic_bool& cancel) mutable {
            auto bundle = load_map_bundle(desc, clearance, &cancel);
            if (bundle && step && !cancel.load(std::memory_order_relaxed)) {
                step->prepare(*bundle, cancel);
                bundle->preparation = std::move(step);
            }
            return bundle;
        });
}

AsyncLoadState MapAsyncLoader::advance() {
    return load_.advance([](LoadedMapBundle& map) { return map.preparation->advance(map); });
}

void MapAsyncLoader::retire_sources(LoadedMapBundle& bundle) {
    load_.retire(std::move(bundle.mesh), std::move(bundle.props), std::move(bundle.signs));
}

} // namespace forzero
