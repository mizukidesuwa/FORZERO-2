#include "core/json.hpp"
#include "world/map_traffic.hpp"
#include "world/map_limits.hpp"
#include "world/map_manager.hpp"
#include "world/traffic_flow.hpp"
#include <filesystem>
#include <set>

namespace forzero {
namespace {
using J=JsonValue;
using std::string;
void check(bool valid,const char* reason) {
    if (!valid) throw std::runtime_error(reason);
}
void fields(const J& value,std::initializer_list<const char*> keys) {
    check(value.as_object().size()==keys.size(),"交通字段数不符");
    for (auto key:keys) check(value.has(key),"交通字段不完整");
}
void same(const J& a,const J& b,std::initializer_list<const char*> keys) {
    for (auto key:keys)
        check(to_json_string(a.at(key))==to_json_string(b.at(key)),"交通声明与转换结果不一致");
}
const string& identifier(const J& row,const char* field) {
    const auto& id=row.at(field).as_string();
    check(!id.empty() && id.size()<=48 && id[0]>='a' && id[0]<='z' &&
          id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")==string::npos,"交通标识无效");
    return id;
}
// Stable vehicle IDs mapped to the built-in vehicles.fzms pack, never to
// indices or contact properties supplied by a map.
struct Preset {
    const char* name;
    double half_l,half_w,height,speed;
    int model,lod,pedal,signal;
};
#include "world/map_traffic_fleet.inc"
const Preset& preset(const string& kind) {
    for (auto& p:fleet) if (kind==p.name) return p;
    throw std::runtime_error("不支持的交通车型");
}
J body(const Preset& p) {
    return J::make_object({{"kind",J::make_string(p.name)},{"model",J::make_number(p.model)},
        {"lod",J::make_number(p.lod)},{"pedal",J::make_number(p.pedal)},{"signal",J::make_number(p.signal)},
        {"halfL",J::make_number(p.half_l)},{"halfW",J::make_number(p.half_w)},{"height",J::make_number(p.height)}});
}

std::shared_ptr<const TrafficPath> read_path(const J& path,const J& road,MapWorldQuery& world) {
    fields(path,{"road","surface","length","width","rows"});
    auto result=std::make_shared<TrafficPath>();
    auto& out=*result;
    out.width=path.at("width").as_number();
    out.length=path.at("length").as_number();
    check(out.length>=25 && out.length<=map_limits::road_meters && out.width>=1.5 && out.width<=12 &&
        out.width==road.at("halfWidth").as_number() && path.at("surface").as_string()==road.at("surface").as_string(),
        "交通道路长度、宽度或路面不符");
    const auto& rows=path.at("rows").as_array();
    const auto& points=road.at("points").as_array();
    // street() samples 24 intervals per span. Preserve the original order
    // and horizontal arc length even on a climb or reverse-only route.
    check(points.size()>=2 && points.size()<=map_limits::road_nodes && rows.size()==4*(1+24*(points.size()-1)),"交通路径采样数量不符");
    out.rows.reserve(rows.size()/4);
    for (size_t i=0;i<rows.size();i+=4) {
        double d=rows[i].as_number(),x=rows[i+1].as_number(),y=rows[i+2].as_number(),z=rows[i+3].as_number();
        check(d>=0 && d<=out.length && std::abs(x)<=map_limits::coordinate && std::abs(z)<=map_limits::coordinate && world.in_bounds(x,z)
            && std::abs(y-world.ride_elevation(x,z)-kRoadY)<.002,"交通路径越界或高度错误");
        if (!i) check(d==0,"交通路径起点弧长不为零");
        else {
            const auto& last=out.rows.back();
            const double step=d-last.distance;
            check(step>0 && std::abs(std::hypot(x-last.point.x,z-last.point.z)-step)<1e-5,"交通路径弧长不连续");
        }
        if (i%96==0) {
            const auto& node=points[i/96].as_array();
            check(node.size()==2 && std::hypot(node[0].as_number()-x,node[1].as_number()-z)<1e-5,"交通路径方向或道路不符");
        }
        out.rows.push_back({d,{x,y,z}});
    }
    check(out.rows.back().distance==out.length,"交通路径终点弧长不符");
    return result;
}

void validate_lane(const TrafficPath& path,double offset,double start,double end,bool works,MapWorldQuery& world) {
    for (double d=start;;d=std::min(end,d+.5)) {
        auto p=path.along(d),f=path.forward(d);
        double x=p.x-f.z*offset,z=p.z+f.x*offset;
        check(world.in_bounds(x,z) && !world.flyover_at(x,z) && !world.water_hazard_at(x,z,{}) &&
            !world.cliff_hazard_at(x,z,world.ride_elevation(x,z),{}),"交通路径跨层、越界或进入危险区域");
        if (works) check(world.safe_to_ride(x,z,true,false),"施工区域净空不足");
        if (d>=end) break;
    }
}
} // namespace

std::shared_ptr<const TrafficSystem> import_map_traffic(const J& raw,const J& canonical,const string& hash,
                                                        const J& details,MapWorldQuery& world) {
    const int version=canonical.at("schemaVersion").as_int();
    check(version>=1 && version<=3 && raw.at("schemaVersion").as_int()==version,"不支持的地图版本或转换降级");
    check(canonical.at("id").as_string()==world.campus() && canonical.at("mapRevision").as_string()==world.map_revision()
        && hash.size()==64 && hash.find_first_not_of("0123456789abcdef")==string::npos,"地图内容标识不一致");
    check(raw.has("traffic")==canonical.has("traffic") && raw.has("traffic")==details.has("traffic"),
        "缺少或多出交通转换数据，请更新地图工具");
    if (!raw.has("traffic")) return {};
    check(version==3,"交通声明需要地图版本 3");
    const auto& declared=canonical.at("traffic");
    const auto& data=details.at("traffic");
    fields(declared,{"leftHand","routes","works"});
    fields(data,{"schema","leftHand","routes","works","paths"});
    const bool left=declared.at("leftHand").as_bool();
    check(data.at("schema").as_int()==1 && data.at("leftHand").as_bool()==left,"不支持的交通版本或通行侧");
    const auto& paths=data.at("paths").as_array();
    const auto& routes=data.at("routes").as_array();
    const auto& works=data.at("works").as_array();
    const auto& roads=canonical.at("roads").as_array();
    check(routes.size()<=map_limits::traffic_routes && paths.size()==routes.size() &&
        roads.size()<=map_limits::roads && works.size()<=map_limits::traffic_works &&
        declared.at("routes").as_array().size()==routes.size() && declared.at("works").as_array().size()==works.size(),
        "交通路线或施工点数量错误");
    MapTraffic input;
    input.identity="ugc:1:"+hash;
    std::set<string> route_ids,road_ids,work_ids;
    double total=0;
    for (size_t i=0;i<routes.size();++i) {
        const auto& r=routes[i];
        fields(r,{"id","road","path","direction","vehicleKinds"});
        same(r,declared.at("routes").as_array()[i],{"id","road","direction","vehicleKinds"});
        const auto& id=identifier(r,"road");
        check(route_ids.insert(identifier(r,"id")).second && road_ids.insert(id).second &&
            r.at("path").as_int()==int(i) && paths[i].at("road").as_string()==id,"交通路线重复或道路引用错误");
        auto road=std::find_if(roads.begin(),roads.end(),[&](auto& v){return v.at("id").as_string()==id;});
        check(road!=roads.end(),"交通道路不存在");
        auto path=read_path(paths[i],*road,world);
        total+=path->length;
        check(total<=map_limits::road_meters+1e-5,"交通道路总长超限");
        const auto& dir=r.at("direction").as_string();
        check(dir=="forward" || dir=="reverse" || dir=="both","交通方向无效");
        const auto& kinds=r.at("vehicleKinds").as_array();
        check(!kinds.empty() && kinds.size()<=8,"车型数量无效");
        double lane=path->width*.45*(left?-1:1);
        validate_lane(*path,0,0,path->length,false,world);
        auto& group=input.groups.emplace_back();
        std::set<string> distinct;
        for (int sign:{1,-1}) {
            if ((sign==1 && dir=="reverse") || (sign==-1 && dir=="forward")) continue;
            validate_lane(*path,lane*sign,0,path->length,false,world);
            distinct.clear();
            for (auto& kind:kinds) {
                const auto& v=preset(kind.as_string());
                check(distinct.insert(v.name).second && std::abs(lane)>=v.half_w+.1,"车型重复或道路过窄");
                auto& a=group.emplace_back();
                a.path=path;
                a.kind=v.name;
                a.model=v.model; a.lod=v.lod; a.pedal=v.pedal;
                a.half_l=v.half_l; a.half_w=v.half_w; a.height=v.height;
                a.direction=sign; a.offset=lane*sign; a.speed=v.speed;
                a.fade=18; a.reentry=42; a.collision_opacity=.7;
            }
        }
    }
    J::Array sites;
    for (size_t i=0;i<works.size();++i) {
        const auto& w=works[i];
        fields(w,{"id","route","road","path","fraction","at","initialBarrierType","initialBarrierTypeId"});
        same(w,declared.at("works").as_array()[i],{"id","route","fraction","initialBarrierType"});
        const int index=w.at("path").as_int();
        check(work_ids.insert(identifier(w,"id")).second && size_t(index)<routes.size(),"施工点重复或路径不存在");
        const auto& r=routes[index];
        check(identifier(w,"route")==identifier(r,"id") && identifier(w,"road")==identifier(r,"road") &&
            r.at("direction").as_string()=="both","施工点必须绑定双向路线");
        const auto& path=*input.groups[index].front().path;
        const double fraction=w.at("fraction").as_number(),at=path.length*fraction;
        check(fraction>0 && fraction<1 && std::abs(at-w.at("at").as_number())<1e-5 &&
            at>=59 && path.length-at>=59 && path.width>=4.72,"施工位置或道路宽度不合法");
        const auto& type=w.at("initialBarrierType").as_string();
        const bool ballast=type=="ballast";
        check((ballast || type=="panel") && w.at("initialBarrierTypeId").as_int()==
              int(ballast?WorkType::Ballast:WorkType::Panel),"不支持的围挡预设");
        for (double lane:{0.,(path.width-1.12)*(left?-1:1),path.width*(left ? .5 : -.5)})
            validate_lane(path,lane,at-42,at+25,true,world);
        sites.push_back(J::make_object({{"via",w.at("id")},{"path",w.at("path")},{"fraction",w.at("fraction")},
            {"allow",J::make_array({J::make_string("works")})},{"ballast",J::make_bool(ballast)}}));
    }
    if (input.groups.empty()) return {};
    if (!sites.empty()) input.events=J::make_object({{"sites",J::make_array(std::move(sites))},
        {"gates",J::make_array()},{"cone",J::make_number(work_cone_model)},{"leftHand",J::make_bool(left)},
        {"bodies",J::make_array({body(preset("service"))})}});
    return std::make_shared<const TrafficSystem>(TrafficSystem::from_map(input));
}

TrafficSystem ride_traffic(const MapDescriptor& map,const MapWorldQuery& world,bool pack) {
    if (!pack) {
        if (map.traffic) throw std::runtime_error("缺少内置交通车辆资源，无法载入该作品");
        return {};
    }
    if (world.preview()) return map.traffic?*map.traffic:TrafficSystem{};
    TrafficSystem result;
    if (std::filesystem::is_regular_file("assets/traffic/"+world.campus()+".json"))
        result.load("assets/traffic",world.campus());
    return result;
}
} // namespace forzero
