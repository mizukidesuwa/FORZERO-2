#include "world/scenery.hpp"
#include "world/scenery_models.hpp"
#include "core/json.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <stdexcept>

namespace forzero {
namespace {
using J=JsonValue;
namespace fs=std::filesystem;
using Bytes=std::vector<std::uint8_t>;
constexpr std::size_t file_limit=24u*1024*1024;
constexpr std::size_t mesh_limit=32u*1024*1024;
constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string encode_binary(const Bytes& bytes) {
    std::string data;
    data.reserve(4*((bytes.size()+2)/3));
    for(std::size_t offset=0;offset<bytes.size();offset+=3) {
        auto shifted=[&](int n){return offset+n<bytes.size()?std::uint32_t(bytes[offset+n]):0u;};
        const auto bits=shifted(0)<<16 | shifted(1)<<8 | shifted(2);
        data+=alphabet[bits>>18];
        data+=alphabet[(bits>>12)&63];
        data+=offset+1<bytes.size()?alphabet[(bits>>6)&63]:'=';
        data+=offset+2<bytes.size()?alphabet[bits&63]:'=';
    }
    return data;
}
Bytes decode_binary(std::string_view text) {
    if(text.empty() || text.size()%4 || text.size()>4*((max_model_bytes+2)/3))
        throw std::runtime_error("模型内容长度不正确");
    Bytes bytes;
    bytes.reserve(text.size()/4*3);
    for(std::size_t i=0;i<text.size();i+=4) {
        std::uint32_t bits=0;
        int padding=0;
        for(int k=0;k<4;++k) {
            auto c=text[i+k];
            bits<<=6;
            if(c=='=' && k>=2 && i+4==text.size()) ++padding;
            else {
                auto index=alphabet.find(c);
                if(index==alphabet.npos || padding) throw std::runtime_error("模型编码损坏");
                bits|=std::uint32_t(index);
            }
        }
        for(int b=2;b>=padding;--b) bytes.push_back(std::uint8_t(bits>>(b*8)));
    }
    return bytes;
}

Bytes read_bytes(const fs::path& path,std::size_t limit) {
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(!input || input.tellg()<=0 || std::uint64_t(input.tellg())>limit)
        throw std::runtime_error("请检查文件是否存在及文件大小");
    Bytes out(std::size_t(input.tellg()));
    if(!input.seekg(0) || !input.read(reinterpret_cast<char*>(out.data()),out.size()))
        throw std::runtime_error("文件未能完整读取");
    return out;
}

std::size_t bytes_used(const ExternalModel& model) {
    std::size_t total=0;
    for(const auto& batch:model.submeshes) total+=batch.vertices.size()*sizeof(float)+batch.indices.size()*4;
    return total;
}

void add_model(Scenery& s,const std::string& key,Bytes bytes) {
    if(!key.starts_with("user-") || key.size()>24 || key.size()<=5 ||
        key.find_first_not_of("0123456789",5)!=std::string::npos || s.models.contains(key))
        throw std::runtime_error("模型标识不正确");
    std::size_t raw=bytes.size(),gpu=0;
    for(const auto& [_,m]:s.models) {
        raw+=m->bytes.size();
        gpu+=bytes_used(m->model);
    }
    if(raw>max_model_bytes) throw std::runtime_error("模型合计超过 16 MiB，请精简后重试");
    auto asset=std::make_shared<SceneModel>();
    asset->model=parse_glb_model(bytes,key);
    if(bytes_used(asset->model)+gpu>mesh_limit) throw std::runtime_error("模型几何超过 32 MiB");
    asset->bytes=std::move(bytes);
    s.models.emplace(key,std::move(asset));
}
} // namespace

bool SceneObstacle::contains(Vec3 p,double margin) const {
    if (p.y>top+margin) return false;
    const double dx=p.x-x,dz=p.z-z,c=std::cos(yaw),s=std::sin(yaw);
    return std::abs(dx*c+dz*s)<width*.5+margin && std::abs(dz*c-dx*s)<depth*.5+margin;
}
bool PreparedScene::blocks(Vec3 p) const {
    return std::any_of(obstacles.begin(),obstacles.end(),[&](auto& b){return b.contains(p);});
}
void PreparedScene::apply(MapWorldQuery& world) const {
    world.clear_dynamic_obstacles();
    for(const auto& b:obstacles) world.add_obstacle_footprint(b.x,b.z,b.width,b.depth,b.yaw,b.top);
}

std::string Scenery::label(const std::string& kind) {
    constexpr std::array names{"赛事拱门","路锥","公园长椅","松树","花箱","施工路障"};
    for(std::size_t i=0;i<catalog.size();++i) if(kind==catalog[i]) return names[i];
    return "自带模型";
}
int Scenery::next_id() const {
    int n=1;
    while(find(n)) ++n;
    return n;
}
const SceneItem* Scenery::find(int id) const {
    for(const auto& item:items) if(item.id==id) return &item;
    return nullptr;
}
std::string Scenery::import_model(const fs::path& path) {
    auto bytes=read_bytes(path,max_model_bytes);
    for(const auto& [key,m]:models) if(m->bytes==bytes) return key;
    int n=1;
    std::string key;
    do { key="user-"+std::to_string(n++); } while(models.contains(key));
    add_model(*this,key,std::move(bytes));
    return key;
}
void Scenery::compact() {
    std::erase_if(models,[&](const auto& pair){
        return std::none_of(items.begin(),items.end(),[&](auto& item){return item.kind==pair.first;});
    });
}

std::string Scenery::encode() const {
    auto dependencies=J::make_object();
    auto placed=J::make_array();
    for(const auto& item:items) {
        auto found=models.find(item.kind);
        if(found!=models.end() && !dependencies.has(item.kind))
            dependencies.set(item.kind,J::make_string(encode_binary(found->second->bytes)));
        placed.arr_val.push_back(J::make_object({
            {"id",J::make_number(item.id)},{"kind",J::make_string(item.kind)},
            {"x",J::make_number(item.x)},{"z",J::make_number(item.z)},
            {"yaw",J::make_number(item.yaw)},{"scale",J::make_number(item.scale)},{"solid",J::make_bool(item.solid)}}));
    }
    return to_json_string(J::make_object({{"format",J::make_string("forzero-scene-1")},
        {"map",J::make_string(campus)},{"revision",J::make_string(revision)},{"enabled",J::make_bool(enabled)},
        {"items",std::move(placed)},{"models",std::move(dependencies)}}));
}

Scenery Scenery::decode(std::string_view text) {
    if(text.size()>file_limit) throw std::runtime_error("场景文件超过 24 MiB");
    const auto root=parse_json(text);
    if(root.at("format").as_string()!="forzero-scene-1") throw std::runtime_error("请选择二代场景文件");
    Scenery out;
    out.campus=root.at("map").as_string();
    out.enabled=root.bool_or("enabled",true);
    out.revision=root.at("revision").as_string();
    const auto& objects=root.at("items").as_array();
    if(objects.size()>max_items) throw std::runtime_error("场景物件超过容量");
    for(const auto& o:objects)
        out.items.push_back({o.at("id").as_int(),o.at("kind").as_string(),
            o.at("x").as_number(),o.at("z").as_number(),o.number_or("yaw",0),
            o.number_or("scale",1),o.bool_or("solid",true)});
    if(const auto* data=root.find("models")) {
        if(data->as_object().size()>objects.size()) throw std::runtime_error("模型引用不完整");
        for(const auto& [id,value]:data->as_object()) add_model(out,id,decode_binary(value.as_string()));
        out.compact();
    }
    return out;
}
Scenery Scenery::read(const fs::path& path) {
    auto contents=read_bytes(path,file_limit);
    return decode({reinterpret_cast<const char*>(contents.data()),contents.size()});
}
void Scenery::save(const fs::path& path) const {
    if(!path.parent_path().empty()) fs::create_directories(path.parent_path());
    auto tmp=path;
    tmp+=".tmp";
    auto text=encode();
    std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
    out<<text<<'\n';
    out.close();
    if(!out) throw std::runtime_error("无法保存场景");
    fs::rename(tmp,path);
}

// Bake like materials into one submission. Editor changes rebuild the scene
// only on commit, never once per simulation step or pointer-motion event.
PreparedScene Scenery::prepare(MapWorldQuery& world) const {
    if(campus!=world.campus() || revision!=world.map_revision()) throw std::runtime_error("请切换到作品对应的地图和版本");
    if(items.size()>max_items) throw std::runtime_error("场景最多可放置 512 件物品");
    PreparedScene out;
    std::set<int> ids;
    std::size_t bytes=0;
    std::map<std::pair<float,float>,std::size_t> batches;
    for(const auto& item:items) {
        if(item.id<=0 || !ids.insert(item.id).second || !world.in_bounds(item.x,item.z) ||
            !std::isfinite(item.yaw) || !(item.scale>=.1 && item.scale<=10))
            throw std::runtime_error("物件编号、位置或比例不正确");
        const double ground=world.ride_elevation(item.x,item.z);
        const double c=std::cos(item.yaw),s=std::sin(item.yaw);
        auto point=[&](double x,double y,double z) {
            return Vec3{item.x+item.scale*(c*x+s*z),ground+item.scale*y,item.z+item.scale*(c*z-s*x)};
        };
        auto obstacle=[&](SceneObstacle b) {
            auto p=point(b.x,b.top,b.z);
            if(b.width*item.scale>128 || b.depth*item.scale>128 || b.top*item.scale>256)
                throw std::runtime_error("模型尺寸过大，请先调整单位");
            if(item.solid) out.obstacles.push_back({p.x,p.z,item.scale*b.width,item.scale*b.depth,-item.yaw,p.y});
        };
        const ExternalModel* model;
        if(const auto it=models.find(item.kind);it!=models.end()) {
            model=&it->second->model;
            obstacle({0,0,model->width(),model->depth(),0,model->height()});
        } else {
            if(std::find(catalog.begin(),catalog.end(),item.kind)==catalog.end())
                throw std::runtime_error("物件缺少模型");
            const auto& shape=scenery::built_in(item.kind);
            model=&shape.model;
            for(auto b:shape.blocks) obstacle(b);
        }
        bytes+=bytes_used(*model);
        if(bytes>mesh_limit) throw std::runtime_error("场景几何超过 32 MiB，请简化模型或减少副本");
        for(const auto& part:model->submeshes) {
            auto [it,added]=batches.emplace(std::make_pair(part.roughness,part.metallic),batches.size());
            if(added) {
                auto& m=out.model.submeshes.emplace_back();
                m.roughness=part.roughness;
                m.metallic=part.metallic;
                m.name="scenery-"+std::to_string(it->second);
            }
            auto& dst=out.model.submeshes.at(it->second);
            const auto offset=std::uint32_t(dst.vertices.size()/11);
            for(std::size_t i=0;i<part.vertices.size();i+=11) {
                auto* v=part.vertices.data()+i;
                auto p=point(v[0],v[1],v[2]);
                dst.vertices.insert(dst.vertices.end(),{float(p.x),float(p.y),float(p.z),
                    float(c*v[3]+s*v[5]),v[4],float(c*v[5]-s*v[3]),v[6],v[7],v[8],v[9],v[10]});
            }
            for(auto index:part.indices) dst.indices.push_back(offset+index);
            out.triangles+=part.indices.size()/3;
        }
    }
    return out;
}
} // namespace forzero
