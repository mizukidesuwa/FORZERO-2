#include "world/map_library.hpp"
#include "world/map_import.hpp"
#include "race/rivals.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <stdexcept>

namespace forzero {
namespace {
namespace fs=std::filesystem;
using std::string;
using J=JsonValue;
constexpr auto filename="maps.json";
constexpr size_t max_library=1500000,max_maps=16,max_file=240000;
std::mutex active_mutex;
LocalMaps active;
thread_local const LocalMaps* validating=nullptr;

void require(bool ok,const char* reason) {
    if(!ok) throw std::runtime_error(reason);
}
string read(const fs::path& p,size_t max) {
    require(fs::is_regular_file(fs::symlink_status(p)),"地图文件不存在");
    const auto size=fs::file_size(p);
    require(size<=max,"地图文件过大");
    string text(size,'\0');
    std::ifstream in(p,std::ios::binary);
    require(in.read(text.data(),text.size()) && in.peek()==EOF,"地图文件读取失败");
    return text;
}
string latest(const fs::path& root) {
    auto path=root/filename;
    return fs::exists(path)?read(path,10*max_library):string{};
}
void check_limits(const LocalMaps& entries,const string& text) {
    require(entries.size()<max_maps,"最多保留 16 个地图修订");
    require(text.size()<=max_file,"单图最多 240000 字节");
    size_t bytes=text.size();
    for(auto& e:entries) bytes+=e->source.size();
    require(bytes<=max_library,"地图库超过 1500000 字节");
}
void read_courses(LocalMap& map,MapWorldQuery& world) {
    for(auto& base:map.details.at("courses").as_array()) {
        const auto& gates=base.at("gates").as_array();
        const auto& id=base.at("id").as_string();
        for(auto& site:map.details.at("sites").as_array()) {
            if(site.at("courseId").as_string()!=id) continue;
            auto& gate=gates.at(site.at("gateIndex").as_int());
            double x=gate.at("x").as_number(),z=gate.at("z").as_number();
            map.sites.push_back({site.at("id").as_string(),site.at("name").as_string(),
                site.at("district").as_string(),x,world.ride_elevation(x,z)+kRoadY,z});
        }
        bool reversible=base.at("reverse").as_bool();
        for(int rev=0;rev<=int(reversible);++rev) {
            OfficialCourse course{{},id,bool(rev),false,reversible,1,{},{}};
            auto& route=course.route;
            route.campus=world.campus();
            route.map_revision=world.map_revision();
            const string direction=rev?"reverse":"forward";
            route.id="official-"+route.campus+"-"+id+"-"+direction+"-1";
            route.route_code="R1."+route.campus+".f."+id+"."+direction+".1";
            route.name=base.at("name").as_string()+(rev?" 反向":"");
            route.official=route.starts_before_gate=true;
            route.reversed=rev;
            route.length_m=base.at("length").as_number();
            route.package_deck=base.at("deck").as_bool();
            for(auto& sample:base.at("path").as_array()) {
                auto& row=sample.as_array();
                route.preview.push_back({row[0].as_number(),kRoadY,row[1].as_number()});
                route.package_distances.push_back(rev?route.length_m-row[2].as_number():row[2].as_number());
            }
            if(rev) {
                std::reverse(route.preview.begin(),route.preview.end());
                std::reverse(route.package_distances.begin(),route.package_distances.end());
            }
            for(size_t i=0;i<gates.size();++i) {
                const auto& g=gates[rev?gates.size()-1-i:i];
                double x=g.at("x").as_number(),z=g.at("z").as_number(),sign=rev?-1:1;
                double fx=sign*g.at("fx").as_number(),fz=sign*g.at("fz").as_number();
                double d=g.at("distance").as_number();
                route.package_gates.push_back(rev?route.length_m-d:d);
                route.gates.push_back({{x,world.ride_elevation(x,z)+kRoadY,z},{fx,0,fz},{-fz,0,fx},
                    g.at("half").as_number(),g.at("rise").as_number()});
                route.gates.back().sample_cross_slope(world);
                route.gate_names.push_back(g.at("name").as_string());
            }
            const auto& first=route.gates.front();
            auto& start=route.start_pos;
            start={first.pos.x-first.forward.x*5.2,kRoadY,first.pos.z-first.forward.z*5.2};
            start.y+=world.ride_elevation(start.x,start.z);
            if(route.package_deck) {
                if(auto deck=world.course_deck_at(start.x,start.z,first.forward))
                    start.y=std::max(start.y,*deck+kRoadY-kCityAsphalt);
            }
            auto targets=[&](VehicleId vehicle) {
                const auto run=package_benchmark(route,world,vehicle);
                if(!run) return MedalTargets{};
                auto at=[&](double factor){return std::round(run->time_ms*factor/10)*10;};
                bool bike=vehicle==VehicleId::Bike;
                return MedalTargets{run->time_ms,at(.90),at(bike?.93:.985),at(bike?1.04:1.12),
                    at(bike?1.22:1.30),run->splits_ms,!rev};
            };
            course.bike=targets(VehicleId::Bike);
            course.trail=targets(VehicleId::Trail);
            route.start_heading=std::atan2(first.forward.z,first.forward.x);
            map.courses.push_back(std::move(course));
        }
    }
}
} // namespace

MapValidationScope::MapValidationScope(const LocalMaps& maps):previous(validating){validating=&maps;}
MapValidationScope::~MapValidationScope(){validating=previous;}

LocalEntry installed_map(std::string_view id,std::string_view revision) {
    if(revision.empty()) return {};
    std::lock_guard lock(active_mutex);
    for(auto& e:validating?*validating:active)
        if(e->revision==revision && e->desc.id.size()==id.size()+1+revision.size() &&
            e->desc.id.starts_with(id)) return e;
    return {};
}
// Use an ASCII-only filename even when revisions differ just by case or contain "..".
string local_stem(const string& id,const string& rev) {
    string key=id+"@";
    constexpr char hex[]="0123456789abcdef";
    for(unsigned char b:rev) {
        key+=hex[b>>4];
        key+=hex[b&15];
    }
    return key;
}
string map_stem(const string& id,const string& rev) {
    return installed_map(id,rev)?local_stem(id,rev):id;
}
string destination(const string& id,const string& rev) {
    return installed_map(id,rev)?id+"@"+rev:id;
}
string destination(const MapWorldQuery& w) {return destination(w.campus(),w.map_revision());}

LocalMap::~LocalMap() {
    if(directory.empty()) return;
    std::error_code ec;
    for(auto file:{"scene.fzmesh","world.fzwq","building"}) fs::remove(directory/file,ec);
    fs::remove(directory,ec);
}

LocalEntry MapLibrary::compile(string text,bool defer_mesh,bool temporary) const {
    if(text.starts_with("\xef\xbb\xbf")) text.erase(0,3);
    auto raw=parse_json(text);
    auto id=raw.at("id").as_string();
    require(!find_map_desc(build_map_catalog(),id),"内置地图 ID 已保留，请修改副本 ID");
    require(!id.empty(),"缺少地图 ID");
    auto map=std::make_shared<LocalMap>();
    auto parent=root_/".map-cache";
    fs::create_directories(parent);
    require(fs::is_directory(fs::symlink_status(parent)),"地图目录无效");
    auto dir=parent/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    require(fs::create_directory(dir),"无法创建地图缓存");
    map->directory=dir;
    auto data=compile_map(text,dir,defer_mesh?MapOutput::World:MapOutput::Both);
    map->desc=preview_map(dir.string());
    auto query=defer_mesh?std::make_unique<MapWorldQuery>(map->desc.world_path):
        std::move(load_map_bundle(map->desc,{})->world);
    auto& world=*query;
    require(id==world.campus() && raw.at("mapRevision").as_string()==world.map_revision(),"地图标识不一致");
    map->source=std::move(text);
    map->canonical=std::move(data.canonical);
    map->hash=std::move(data.hash);
    map->temporary=temporary;
    // Only site names need backing storage after conversion.
    map->details=std::move(data.details);
    map->revision=world.map_revision();
    map->desc.id=id+"@"+map->revision;
    map->desc.title=world.preview_name()+"  修订 "+map->revision;
    if(defer_mesh) {
        // Reopening a library needs physics and courses for story references.
        // Build large visual meshes only on the first actual trip per session.
        map->desc.ensure_mesh=[weak=std::weak_ptr<LocalMap>(map),once=std::make_shared<std::once_flag>()]{
            auto entry=weak.lock();
            require(bool(entry),"地图已移除");
            std::call_once(*once,[&]{compile_map(entry->source,entry->directory,MapOutput::Mesh);});
        };
    }
    read_courses(*map,world);
    map->details.set("courses",J{});
    for(auto& s:map->sites) map->labels.push_back({CityLabel::Landmark,s.id,s.name,s.x,s.z,s.y,7.8});
    return map;
}

LocalEntry MapLibrary::receive(string text) const {
    require(text.size()<=max_file,"房间地图超过容量限制");
    return compile(std::move(text),false,true);
}
LocalEntry MapLibrary::prepare(const fs::path& file) const {
    return compile(read(file,max_file+3));
}
void MapLibrary::load(bool defer_mesh) {
    auto snapshot=latest(root_);
    LocalMaps result;
    if(!snapshot.empty() || fs::exists(root_/filename)) {
        auto json=parse_json(snapshot);
        require(json.at("version").as_number()==1,"无法读取新版地图库");
        for(auto& row:json.at("maps").as_array()) {
            check_limits(result,row.as_string());
            auto map=compile(row.as_string(),defer_mesh);
            for(auto& existing:result) require(existing->desc.id!=map->desc.id,"地图库修订重复");
            result.push_back(map);
        }
    }
    maps_=std::move(result);
    snapshot_=std::move(snapshot);
}

void MapLibrary::commit(LocalMaps next) {
    J::Array entries;
    for(auto& row:next) entries.push_back(J::make_string(row->source));
    auto bytes=to_json_string(J::make_object({{"version",J::make_number(1)},{"maps",J::make_array(std::move(entries))}}));
    // Only one writer, and never overwrite a snapshot read before someone else's edit.
    const auto lock=root_/".map-write";
    require(fs::create_directory(lock),"地图库正被占用，请稍后再试");
    const auto tmp=lock/"next";
    struct Cleanup {
        fs::path tmp;
        ~Cleanup(){std::error_code ec;fs::remove(tmp,ec);fs::remove(tmp.parent_path(),ec);}
    } cleanup{tmp};
    require(latest(root_)==snapshot_,"地图库已变化，重启后再试");
    std::ofstream out(tmp,std::ios::binary);
    out.write(bytes.data(),bytes.size());
    out.close();
    require(bool(out),"保存失败，原地图库已保留");
    fs::rename(tmp,root_/filename);
    snapshot_=std::move(bytes);
    maps_=std::move(next);
}
bool MapLibrary::install(LocalEntry map) {
    require(map && !map->temporary,"请使用原稿安装地图");
    for(auto& row:maps_) if(row->desc.id==map->desc.id) {
        require(row->canonical==map->canonical,"同修订内容冲突，请另存新修订");
        require(latest(root_)==snapshot_,"地图库已变化，重启后再试");
        return false;
    }
    const auto id=map->desc.id.substr(0,map->desc.id.find('@'));
    if(auto riding=installed_map(id,map->revision); riding && riding->directory.parent_path().parent_path()==root_) {
        require(riding->canonical==map->canonical,"仍在骑行此修订，请先切换地图");
        if(!riding->temporary) map=riding;
    }
    check_limits(maps_,map->source);
    auto next=maps_;
    next.push_back(map);
    commit(std::move(next));
    return true;
}
void MapLibrary::erase(const LocalEntry& map) {
    auto next=maps_;
    require(std::erase(next,map)==1,"该地图已移除");
    commit(std::move(next));
}
void MapLibrary::publish(std::vector<MapDescriptor>& catalog,LocalEntry riding,LocalEntry pending) const {
    auto live=maps_;
    catalog=build_map_catalog();
    for(auto& e:live) catalog.push_back(e->desc);
    if(riding && std::find(live.begin(),live.end(),riding)==live.end()) live.push_back(riding);
    if(pending && pending->temporary && pending!=riding) live.push_back(pending);
    std::lock_guard lock(active_mutex);
    active.swap(live);
}
string MapLibrary::editor(const LocalEntry& map) const {
    if(!map) return map_editor_html({});
    auto data=parse_json(map->source);
    const auto prefix=data.at("id").as_string()+"@";
    for(int i=2;;++i) {
        auto rev=map->revision.substr(0,57)+"-"+std::to_string(i);
        if(std::none_of(maps_.begin(),maps_.end(),[&](auto& row){return row->desc.id==prefix+rev;})) {
            data.set("mapRevision",J::make_string(rev));
            return map_editor_html(to_json_string(data));
        }
    }
}
} // namespace forzero
