#include "world/map_library.hpp"
#include "world/official_maps.hpp"
#include "world/map_limits.hpp"
#include "core/crc32.hpp"
#include "world/map_import.hpp"
#include "world/map_traffic.hpp"
#include "race/rivals.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <set>
#include <stdexcept>

namespace forzero {
struct DeferredMap {
    std::mutex mutex;
    std::once_flag preview_once;
    std::function<LocalEntry()> build;
    LocalEntry ready;
    int site_count=0;
    bool wide=false;
    std::string path,gates;
    std::unique_ptr<CustomRoute> preview;
};
namespace {
namespace fs=std::filesystem;
using std::string;
using J=JsonValue;
constexpr auto filename="maps.json";
constexpr auto source_dir="map-sources";
constexpr auto hex_digits="0123456789abcdef";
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
    return fs::exists(fs::symlink_status(path))?read(path,map_limits::index_bytes):string{};
}
J parse_index(std::string_view text) {
    // The index is flat, including v1 (one escaped string per original).
    // Bound structural tokens before allocating a JSON node per element.
    require(text.size()<=map_limits::index_bytes,"地图库索引过大");
    size_t remaining=16*map_limits::revisions+4;
    bool quoted=false,escaped=false;
    for(char c:text) {
        if(escaped) {escaped=false;continue;}
        if(quoted && c=='\\') {escaped=true;continue;}
        if(c=='"') {quoted=!quoted;continue;}
        if(!quoted && (c==',' || c=='{' || c=='['))
            require(remaining--!=0,"地图库索引结构超限");
    }
    return parse_json(text);
}
void check_limits(size_t count,size_t& total,size_t size) {
    require(count<map_limits::revisions,"地图库修订数量已达上限");
    require(size && size<=map_limits::source_bytes,"地图原稿为空或超出容量限制");
    total+=size;
    require(total<=map_limits::library_bytes,"地图库原稿总量已达上限");
}
string hex_code(std::uint32_t value,int width) {
    string out(width,'0');
    while(width) {out[--width]=hex_digits[value&15];value>>=4;}
    return out;
}
std::uint32_t read_hex(std::string_view text) {
    std::uint32_t value=0;
    for(char c:text) {
        auto digit=std::string_view(hex_digits).find(c);
        require(digit!=string::npos,"地图索引编码无效");
        value=value*16+std::uint32_t(digit);
    }
    return value;
}
// Files are immutable. A key collision must compare the bytes, never replace.
string key_of(const string& text) {
    return hex_code(std::uint32_t(text.size()),8)+hex_code(crc32_bytes(text.data(),text.size()),8);
}
size_t source_size(std::string_view key) {
    require(key.size()==16,"地图索引文件名无效");
    read_hex(key.substr(8));
    return read_hex(key.substr(0,8));
}
fs::path source_path(const string& key) {
    source_size(key);
    return fs::path(source_dir)/(key+".json");
}
void verify_file(const fs::path& root,const string& key) {
    auto path=root/source_path(key);
    require(fs::is_directory(fs::symlink_status(path.parent_path())) &&
            fs::is_regular_file(fs::symlink_status(path)) && fs::file_size(path)==source_size(key),
            "地图原稿缺失或长度不符，请从备份恢复");
}
string read_source(const fs::path& root,const string& key) {
    verify_file(root,key);
    auto text=read(root/source_path(key),map_limits::source_bytes);
    require(key_of(text)==key,"地图原稿校验失败，请从备份恢复");
    return text;
}
// A thumbnail only, never used for the simulation. Each pair uses 10 hex
// digits. Existing rows use 10 cm units. Outlying routes use 20 cm units.
void append_point(string& text,Vec3 p,bool wide) {
    for(double value:{p.x,p.z})
        text+=hex_code(std::uint32_t(std::clamp(std::round(value*(wide?5:10))+524288.,0.,1048575.)),5);
}
Vec3 point(std::string_view data,bool wide) {
    auto coord=[wide](auto s){return (double(read_hex(s))-524288.)*(wide?.2:.1);};
    return {coord(data.substr(0,5)),kRoadY,coord(data.substr(5,5))};
}
J index_row(const LocalMap& entry) {
    string path,gates;
    bool wide=entry.deferred && entry.deferred->wide;
    if(entry.deferred) {
        path=entry.deferred->path;
        gates=entry.deferred->gates;
    } else if(!entry.courses.empty()) {
        const auto& route=entry.courses.front().route;
        const auto& line=route.preview;
        auto far=[](Vec3 p){return std::max(std::abs(p.x),std::abs(p.z))>52428.;};
        wide=std::any_of(line.begin(),line.end(),far) ||
             std::any_of(route.gates.begin(),route.gates.end(),[&](const auto& g){return far(g.pos);});
        for(size_t i=0;i<line.size();i+=1+line.size()/360) append_point(path,line[i],wide);
        if(!line.empty()) append_point(path,line.back(),wide);
        for(auto& g:route.gates) append_point(gates,g.pos,wide);
    }
    return J::make_object({{"key",J::make_string(entry.source_key)},{"id",J::make_string(entry.desc.id)},
        {"title",J::make_string(entry.desc.title)},{"hash",J::make_string(entry.hash)},
        {"schema",J::make_number(entry.schema)},{"sites",J::make_number(entry.deferred?entry.deferred->site_count:entry.sites.size())},
        {"wide",J::make_bool(wide)},{"path",J::make_string(std::move(path))},{"gates",J::make_string(std::move(gates))}});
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

LocalEntry resolve_local_map(const LocalEntry& entry) {
    if(!entry || !entry->deferred) return entry;
    auto& data=*entry->deferred;
    std::lock_guard lock(data.mutex);
    if(!data.ready) data.ready=data.build();
    return data.ready;
}
int local_site_count(const LocalEntry& entry) {
    return entry->deferred?entry->deferred->site_count:int(entry->sites.size());
}
const CustomRoute* local_preview(const LocalEntry& entry) {
    if(!entry->deferred) return entry->courses.empty()?nullptr:&entry->courses.front().route;
    auto& data=*entry->deferred;
    std::call_once(data.preview_once,[&] {
        if(data.path.empty()) return;
        auto route=std::make_unique<CustomRoute>();
        for(std::string_view s=data.path;!s.empty();s.remove_prefix(10)) route->preview.push_back(point(s,data.wide));
        for(std::string_view s=data.gates;!s.empty();s.remove_prefix(10)) route->gates.emplace_back().pos=point(s,data.wide);
        data.preview=std::move(route);
    });
    return data.preview.get();
}
LocalEntry indexed_map(std::string_view id,std::string_view revision) {
    if(revision.empty()) return {};
    std::lock_guard lock(active_mutex);
    for(auto& e:validating?*validating:active)
        if(e->revision==revision && e->desc.id.size()==id.size()+1+revision.size() &&
            e->desc.id.starts_with(id)) return e;
    return {};
}
LocalEntry installed_map(std::string_view id,std::string_view revision) {
    // Never hold the global catalog lock across conversion or callbacks.
    return resolve_local_map(indexed_map(id,revision));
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
    if(const auto* map=official_map(id,rev); map && !map->storage_key.empty()) return local_stem(id,rev);
    return indexed_map(id,rev)?local_stem(id,rev):id;
}
string destination(const string& id,const string& rev) {
    return indexed_map(id,rev)?id+"@"+rev:id;
}
string destination(const MapWorldQuery& w) {return destination(w.campus(),w.map_revision());}

LocalMap::~LocalMap() {
    if(directory.empty()) return;
    std::error_code ec;
    for(auto file:{"scene.fzmesh","world.fzwq","scene.fztr","building"}) fs::remove(directory/file,ec);
    fs::remove(directory,ec);
}

LocalEntry MapLibrary::compile(string text,bool defer_mesh,bool temporary) const {
    if(text.starts_with("\xef\xbb\xbf")) text.erase(0,3);
    require(text.size()<=map_limits::source_bytes,"地图原稿超出容量限制");
    auto map=std::make_shared<LocalMap>();
    auto parent=root_/".map-cache";
    fs::create_directories(parent);
    require(fs::is_directory(fs::symlink_status(parent)),"地图目录无效");
    auto dir=parent/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    require(fs::create_directory(dir),"无法创建地图缓存");
    map->directory=dir;
    // Validate untrusted map structure under the converter's resource limits
    // before expanding caller-supplied arrays into a native JSON tree.
    auto data=compile_map(text,dir,defer_mesh?MapOutput::World:MapOutput::Both);
    auto raw=parse_json(text);
    // The renderer validates identity, version and payload against the actual
    // mesh when lighting is enabled. Never accept a path from the source.
    if(const auto* cache=raw.find("lightingTransfer")) {
        const std::string_view hex=cache->as_string();
        require(!hex.empty() && hex.size()<=map_limits::source_bytes && !(hex.size()%2),"地图光照编码无效");
        string bytes(hex.size()/2,'\0');
        for(size_t i=0;i<bytes.size();++i) bytes[i]=char(read_hex(hex.substr(2*i,2)));
        std::ofstream file(dir/"scene.fztr",std::ios::binary);
        file.write(bytes.data(),bytes.size());
        file.close();
        require(bool(file),"无法写入地图光照缓存");
    }
    auto id=raw.at("id").as_string();
    require(!find_map_desc(build_map_catalog(),id),"内置地图 ID 已保留，请修改副本 ID");
    require(!id.empty(),"缺少地图 ID");
    map->desc=preview_map(dir.string());
    auto query=defer_mesh?std::make_unique<MapWorldQuery>(map->desc.world_path):
        std::move(load_map_bundle(map->desc,{})->world);
    auto& world=*query;
    require(id==world.campus() && raw.at("mapRevision").as_string()==world.map_revision(),"地图标识不一致");
    const auto normalized=parse_json(data.canonical);
    if(const auto* audio=normalized.find("audio")) {
        map->desc.music=audio->string_or("music","");
        map->desc.ambient=audio->string_or("ambient","");
    }
    map->schema=normalized.at("schemaVersion").as_int();
    map->desc.preview_crc=world.crc32();
    try {
        map->desc.traffic=import_map_traffic(raw,normalized,data.hash,data.details,world);
    } catch (const std::exception& e) {
        throw std::runtime_error(string("地图交通校验失败：")+e.what());
    }
    if (data.details.has("traffic")) data.details.set("traffic",J{});
    map->source_key=key_of(text);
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
            std::call_once(*once,[&]{
                compile_map(entry->source,entry->directory,MapOutput::Mesh,entry->hash);
            });
        };
    }
    read_courses(*map,world);
    map->details.set("courses",J{});
    for(auto& s:map->sites) map->labels.push_back({CityLabel::Landmark,s.id,s.name,s.x,s.z,s.y,7.8});
    return map;
}

LocalEntry MapLibrary::receive(string text) const {
    require(text.size()<=map_limits::transfer_bytes,"房间地图超过容量限制");
    auto entry=compile(std::move(text),false,true);
    require(entry->canonical==entry->source,"房间地图必须使用规范化原稿");
    for (auto& local:maps_) if(local->desc.id==entry->desc.id)
        require(resolve_local_map(local)->canonical==entry->canonical,"房间地图与本机同修订内容不同");
    return entry;
}
LocalEntry MapLibrary::prepare(const fs::path& file) const {
    return compile(read(file,map_limits::source_bytes+3));
}
std::vector<fs::path> MapLibrary::source_paths(std::string_view index) {
    std::vector<fs::path> paths;
    if(index.empty()) return paths;
    auto json=parse_index(index);
    if(json.at("version").as_int()==1) return paths;
    require(json.at("version").as_int()==2,"无法读取新版地图库");
    size_t total=0;
    std::set<string> seen;
    for(auto& row:json.at("maps").as_array()) {
        auto& key=row.at("key").as_string();
        check_limits(paths.size(),total,source_size(key));
        require(seen.insert(key).second,"地图库原稿重复");
        paths.push_back(source_path(key));
    }
    return paths;
}

string MapLibrary::original(const LocalEntry& entry) const {
    return entry->deferred?read_source(root_,entry->source_key):entry->source;
}

void MapLibrary::verify_sources(bool rebuild) const {
    // Archives are untrusted. Rebuild one entry at a time and release it
    // before checking the next, even if an earlier trip populated the cache.
    const bool indexed=!snapshot_.empty() && parse_index(snapshot_).at("version").as_int()==2;
    for(auto& map:maps_) {
        if(map->deferred) {
            if(rebuild) map->deferred->build();
            else read_source(root_,map->source_key);
        }
        else if(indexed)
            require(read_source(root_,map->source_key)==map->source,"地图原稿已变化");
    }
}

void MapLibrary::release_inactive(std::string_view destination) const {
    for(auto& map:maps_) {
        if(!map->deferred || map->desc.id==destination) continue;
        auto& data=*map->deferred;
        LocalEntry retire;
        std::unique_lock lock(data.mutex,std::try_to_lock);
        if(lock && data.ready.use_count()==1) retire=std::move(data.ready);
    }
}

LocalEntry MapLibrary::indexed_entry(const J& row,const std::vector<MapDescriptor>& catalog) const {
    auto map=std::make_shared<LocalMap>();
    map->source_key=row.at("key").as_string();
    map->desc.id=row.at("id").as_string();
    const auto split=map->desc.id.find('@');
    require(split>=1 && split<=48,"地图库地图标识无效");
    auto id=map->desc.id.substr(0,split);
    map->revision=map->desc.id.substr(split+1);
    require(id.front()>='a' && id.front()<='z' &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")==string::npos &&
        !find_map_desc(catalog,id) && !map->revision.empty() && map->revision.size()<=64 &&
        map->revision.find_first_of("._-")!=0 &&
        map->revision.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-")==string::npos,
        "地图库修订无效");
    map->desc.title=row.at("title").as_string();
    map->desc.preview=true;
    map->hash=row.at("hash").as_string();
    map->schema=row.at("schema").as_int();
    auto data=std::make_shared<DeferredMap>();
    map->deferred=data;
    data->site_count=row.at("sites").as_int();
    data->wide=row.bool_or("wide",false);
    data->path=row.at("path").as_string();
    data->gates=row.at("gates").as_string();
    const auto hex=[](const string& s){return s.find_first_not_of(hex_digits)==string::npos;};
    require(map->desc.title.size()<=1024 && map->hash.size()==64 && hex(map->hash) &&
        map->schema>=1 && map->schema<=3 && data->site_count>=0 && size_t(data->site_count)<=map_limits::courier_sites &&
        data->path.size()<=3610 && data->path.size()%10==0 && hex(data->path) &&
        data->gates.size()<=map_limits::gates*10 && data->gates.size()%10==0 && hex(data->gates),"地图库预览信息无效");
    auto weak=std::weak_ptr<const LocalMap>(map);
    data->build=[root=root_,weak] {
        auto entry=weak.lock();
        require(bool(entry),"地图已移除");
        auto ready=MapLibrary(root).compile(read_source(root,entry->source_key),true);
        require(ready->source_key==entry->source_key && ready->desc.id==entry->desc.id &&
            ready->hash==entry->hash && ready->schema==entry->schema &&
            ready->desc.title==entry->desc.title && local_site_count(ready)==local_site_count(entry),
            "地图原稿与索引不匹配");
        return ready;
    };
    map->desc.resolve_local=[weak]{
        auto entry=weak.lock();
        require(bool(entry),"地图已移除");
        auto ready=resolve_local_map(entry);
        auto desc=ready->desc;
        // A copied descriptor may outlive a catalog refresh while the
        // async loader still reads its mesh and world.
        desc.ensure_mesh=[ready]{if(ready->desc.ensure_mesh) ready->desc.ensure_mesh();};
        return desc;
    };
    return map;
}

void MapLibrary::load(bool defer_mesh,bool migrate) {
    auto snapshot=latest(root_);
    LocalMaps result;
    bool legacy=false;
    if(!snapshot.empty() || fs::exists(root_/filename)) {
        auto json=parse_index(snapshot);
        auto version=json.at("version").as_int();
        require(version==1 || version==2,"无法读取新版地图库");
        legacy=version==1;
        const auto catalog=build_map_catalog();
        std::set<string> ids,keys;
        size_t total=0;
        for(auto& row:json.at("maps").as_array()) {
            if(legacy) {
                check_limits(result.size(),total,row.as_string().size());
                require(result.size()<16 && row.as_string().size()<=240000 && total<=1500000,"旧版地图库超出格式限制");
                auto map=compile(row.as_string(),defer_mesh);
                require(ids.insert(map->desc.id).second,"地图库修订重复");
                result.push_back(map);
                continue;
            }
            auto map=indexed_entry(row,catalog);
            check_limits(result.size(),total,source_size(map->source_key));
            require(keys.insert(map->source_key).second,"地图库原稿重复");
            require(ids.insert(map->desc.id).second,"地图库修订重复");
            verify_file(root_,map->source_key);
            if(defer_mesh) result.push_back(map);
            else {
                auto loaded=resolve_local_map(map);
                loaded->desc.ensure_mesh();
                result.push_back(loaded);
            }
        }
    }
    if(legacy && migrate) {
        MapLibrary candidate(root_);
        candidate.snapshot_=std::move(snapshot);
        candidate.deferred_=defer_mesh;
        candidate.commit(std::move(result),true);
        *this=std::move(candidate);
        return;
    }
    deferred_=defer_mesh;
    maps_=std::move(result);
    snapshot_=std::move(snapshot);
}

void MapLibrary::commit(LocalMaps next,bool migrating) {
    J::Array entries;
    LocalMaps published;
    const auto catalog=build_map_catalog();
    std::set<string> current,kept;
    for(auto& row:maps_) current.insert(row->source_key);
    size_t total=0;
    for(auto& row:next) {
        check_limits(entries.size(),total,source_size(row->source_key));
        require(kept.insert(row->source_key).second,"地图原稿索引冲突");
        entries.push_back(index_row(*row));
        if(deferred_ && !row->deferred) {
            // Reuse the validation result on the first trip, but let the same
            // cache policy retire new imports and maps reopened from disk.
            auto indexed=indexed_entry(entries.back(),catalog);
            indexed->deferred->ready=row;
            published.push_back(std::move(indexed));
        } else published.push_back(row);
    }
    auto bytes=to_json_string(J::make_object({{"version",J::make_number(2)},{"maps",J::make_array(std::move(entries))}}));
    require(bytes.size()<=map_limits::index_bytes,"地图库索引过大");
    // Only one writer. Publish immutable sources before the index and retire
    // removed files only after a successful index replacement.
    const auto lock=root_/".map-write";
    require(fs::create_directory(lock),"地图库正被占用，请稍后再试");
    const auto tmp=lock/"next";
    struct Cleanup {
        fs::path tmp;
        ~Cleanup(){std::error_code ec;fs::remove(tmp,ec);fs::remove(tmp.parent_path(),ec);}
    } cleanup{tmp};
    require(latest(root_)==snapshot_,"地图库已变化，重启后再试");
    auto write=[&](const string& contents,const fs::path& target) {
        std::ofstream out(tmp,std::ios::binary);
        out.write(contents.data(),contents.size());
        out.close();
        require(bool(out),"保存失败，原地图库已保留");
        fs::rename(tmp,target);
    };
    if(migrating) {
        auto backup=root_/"maps-v1.json";
        if(fs::exists(fs::symlink_status(backup)))
            require(read(backup,map_limits::index_bytes)==snapshot_,"旧地图留档已存在且不同，请先另存");
        else write(snapshot_,backup);
    }
    fs::create_directories(root_/source_dir);
    require(fs::is_directory(fs::symlink_status(root_/source_dir)),"地图原稿目录无效");
    for(auto& row:next) {
        auto& key=row->source_key;
        if(current.contains(key)) {verify_file(root_,key);continue;}
        auto file=root_/source_path(key);
        require(key_of(row->source)==key,"新地图原稿未就绪");
        if(fs::exists(fs::symlink_status(file)))
            require(read_source(root_,key)==row->source,"地图原稿文件冲突");
        else write(row->source,file);
    }
    for(auto& row:maps_) if(!kept.contains(row->source_key))
        read_source(root_,row->source_key); // Do not discard a user-edited file.
    write(bytes,root_/filename);
    snapshot_=std::move(bytes);
    maps_=std::move(published);
    for(auto& key:current) if(!kept.contains(key)) {
        std::error_code ec;
        fs::remove(root_/source_path(key),ec);
    }
}
bool MapLibrary::install(LocalEntry map) {
    require(map && !map->temporary,"请使用原稿安装地图");
    map=resolve_local_map(map);
    for(auto& row:maps_) if(row->desc.id==map->desc.id) {
        require(resolve_local_map(row)->canonical==map->canonical,"同修订内容冲突，请另存新修订");
        require(latest(root_)==snapshot_,"地图库已变化，重启后再试");
        return false;
    }
    const auto id=map->desc.id.substr(0,map->desc.id.find('@'));
    if(auto riding=installed_map(id,map->revision); riding && riding->directory.parent_path().parent_path()==root_) {
        require(riding->canonical==map->canonical,"仍在骑行此修订，请先切换地图");
        if(!riding->temporary) map=riding;
    }
    auto next=maps_;
    next.push_back(map);
    commit(std::move(next));
    return true;
}
void MapLibrary::erase(const LocalEntry& map) {
    auto next=maps_;
    require(std::erase_if(next,[&](const LocalEntry& row) {
        return row==map || (map && !map->deferred && row->deferred &&
            row->desc.id==map->desc.id && resolve_local_map(row)==map);
    })==1,"该地图已移除");
    commit(std::move(next));
}
void MapLibrary::publish(std::vector<MapDescriptor>& catalog,LocalEntry riding,LocalEntry pending) const {
    auto live=maps_;
    catalog=build_map_catalog();
    for(auto& e:live) catalog.push_back(e->desc);
    if(riding && std::none_of(live.begin(),live.end(),[&](auto& e){return e->desc.id==riding->desc.id;}))
        live.push_back(riding);
    if(pending && pending->temporary && pending!=riding) live.push_back(pending);
    std::lock_guard lock(active_mutex);
    active.swap(live);
}
string MapLibrary::editor(const LocalEntry& map) const {
    if(!map) return map_editor_html({});
    auto data=parse_json(original(map));
    std::erase_if(data.obj_val,[](const auto& row){return row.first=="lightingTransfer";});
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
