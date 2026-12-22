#include "world/map_manager.hpp"
#include "core/json.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace forzero;
namespace fs = std::filesystem;
namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void reject(const MapDescriptor& desc, const std::string& error) {
    std::string reason;
    try { load_map_bundle(desc, {}); }
    catch (const std::runtime_error& e) { reason=e.what(); }
    if (!reason.starts_with(error))
        throw std::runtime_error("Expected "+error+" for "+desc.id+", got "+(reason.empty()?"success":reason));
    MapAsyncLoader loader;
    loader.start(desc);
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while (loader.state()==AsyncLoadState::Loading && std::chrono::steady_clock::now()<end)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    check(loader.state()==AsyncLoadState::Failed && loader.error()==reason && !loader.take_ready(),
          "async validation differed from startup");
}
} // namespace

int main() try {
    auto maps=build_map_catalog();
    check(maps.size()==8,"incomplete catalog");
    for (const auto& map:maps) {
        const auto saved=select_start_map(maps,"",map.id,"","");
        check(saved.id==map.id && saved.available(),"failed to restore last map");
        const auto loaded=load_map_bundle(saved,{});
        check(loaded->mesh.map_id==map.id && loaded->world->campus()==map.id &&
              loaded->world->map_revision()==loaded->mesh.map_revision,"mismatched map");
    }
    const auto dam=select_start_map(maps,"tai-tam-tuk","whut","","");
    check(dam.id=="tai-tam-tuk","explicit map superseded by save");
    check(select_start_map(maps,"","obsolete","","").id==dam.id,"missing last map");
    bool unknown=false;
    try { select_start_map(maps,"obsolete","whut",dam.mesh_path,dam.world_path); }
    catch (const std::runtime_error& e) { unknown=std::string(e.what()).starts_with("Unknown map id"); }
    check(unknown,"unknown explicit map accepted");
    const auto london=select_start_map(maps,"bloomsbury","","","");
    reject(select_start_map(maps,dam.id,"",london.mesh_path,""),"Map package mismatch");
    reject(select_start_map(maps,dam.id,"","",london.world_path),"Map world mismatch");
    reject(select_start_map(maps,dam.id,"",london.mesh_path,london.world_path),"Map world mismatch");
    for (auto& map:maps) if (map.id==london.id) {
        map.world_path.clear();
        check(select_start_map(maps,"",london.id,"","").id==dam.id,"incomplete saved map");
        reject(select_start_map(maps,london.id,"","",""),"Incomplete map package");
        map=london;
        map.mesh_path.clear();
        reject(select_start_map(maps,london.id,"","",""),"Incomplete map package");
    }
    const auto legacy=select_start_map(maps,"","whut","","baselines/hk-dam-r5/world-tai-tam-tuk-r5.json");
    check(load_map_bundle(legacy,{})->world->campus()==dam.id,"explicit comparison world");
    // Give a temporary JSON world a different revision without corrupting a binary package.
    auto world=parse_json_file(legacy.world_path);
    world.set("mapRevision",JsonValue::make_string("other"));
    const auto path=fs::temp_directory_path()/("fz-revision-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".json");
    check(!fs::exists(path),"world scratch");
    try {
        std::ofstream(path)<<to_json_string(world);
        reject(select_start_map(maps,dam.id,"","",path.string()),"Map package mismatch");
    } catch (...) { fs::remove(path); throw; }
    fs::remove(path);
    std::cout<<"[PASS] Eight map pairs, startup and switch errors, remembered map, legacy comparison\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
