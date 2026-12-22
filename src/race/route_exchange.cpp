#include "race/route_exchange.hpp"

#include "core/json.hpp"
#include "race/career.hpp"
#include "race/player_profile.hpp"
#include "world/map_world_query.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>

namespace forzero {
namespace {
using J=JsonValue;
constexpr std::size_t max_shared_text=512*1024;

RouteImport fail(std::string message) {
    return {"",false,1,std::move(message)};
}
RouteImport select(const CustomRoute& route) {
    return {route.id,route.reversed,route.laps,"已找到路线，确认方向和圈数后出发"};
}

bool same_gates(const CustomRoute& a,const CustomRoute& b) {
    if(a.starts_before_gate || b.starts_before_gate || a.gates.size()!=b.gates.size()) return false;
    // Native route files round each coordinate and normal to six decimals.
    for(std::size_t i=0;i<a.gates.size();++i) {
        const auto& x=a.gates[i];
        const auto& y=b.gates[i];
        if(std::hypot(x.pos.x-y.pos.x,x.pos.y-y.pos.y,x.pos.z-y.pos.z)>2.e-6 ||
           std::hypot(x.forward.x-y.forward.x,x.forward.z-y.forward.z)>2.e-6) return false;
    }
    return true;
}

std::optional<CustomRoute> manual_course(const J& input,MapWorldQuery& world) {
    const auto& points=input.at("gates").as_array();
    if(points.size()<2) return {};
    CustomRoute result;
    result.campus=world.campus();
    result.map_revision=world.map_revision();
    result.name=clean_loadout_name(input.at("name").as_string());
    if(result.name.empty()) result.name="好友实骑路线";
    for(const auto& item:points) {
        const auto& values=item.as_array();
        if(values.size()!=4) return {};
        const Vec3 pos{values[0].as_number(),values[1].as_number(),values[2].as_number()};
        const double heading=values[3].as_number();
        if(!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z) ||
           !std::isfinite(heading) || !world.in_bounds(pos.x,pos.z)) return {};
        const auto bridge=world.flyover_at(pos.x,pos.z);
        const auto ground=world.ride_elevation(pos.x,pos.z);
        // Keep the original deck of a bridge crossing. A ground gate is
        // distinct from the elevated gate sharing its XZ coordinates.
        if(std::abs(pos.y-ground)>3 && (!bridge || std::abs(pos.y-*bridge)>3)) return {};
        if(result.gates.empty()) {
            if(!world.safe_to_ride(pos.x,pos.z,false,true)) return {};
            result.start_pos=pos;
            result.start_heading=heading;
        } else {
            const auto last=result.gates.back().pos;
            const double distance=std::hypot(pos.x-last.x,pos.z-last.z);
            if(distance<.01) return {};
            result.length_m+=distance;
        }
        result.gates.push_back(make_gate_from_pose(pos,heading));
        result.preview.push_back(pos);
    }
    return result;
}

bool store_new(const TimeTrialSession& trial,const CustomRoute& route) {
    namespace fs=std::filesystem;
    const fs::path path=trial.route_path_for(route);
    if(fs::exists(path)) return false;
    const fs::path temporary=path.string()+".new";
    std::error_code error;
    if(save_route_json(route,temporary.string())) {
        fs::rename(temporary,path,error);
        if(!error) return true;
    }
    fs::remove(temporary,error);
    return false;
}
} // namespace

std::string share_route(const RouteLibraryEntry& entry) {
    const auto& route=entry.route;
    if(!route.route_code.empty()) return route_variant_code(route);
    J out=J::make_object({{"schema",J::make_string("forzero-gates-v1")},
        {"campus",J::make_string(route.campus)},{"mapRevision",J::make_string(route.map_revision)}});
    if(entry.builtin) out.set("starter",J::make_string(route.id));
    else {
        J gates=J::make_array();
        for(const auto& g:route.gates) {
            gates.arr_val.push_back(J::make_array({J::make_number(g.pos.x),J::make_number(g.pos.y),
                J::make_number(g.pos.z),J::make_number(std::atan2(g.forward.z,g.forward.x))}));
        }
        out.set("name",J::make_string(route.name));
        out.set("gates",std::move(gates));
    }
    auto data=to_json_string(out);
    return data.size()>max_shared_text?std::string{}:data;
}

RouteImport collect_route(std::string_view text,MapWorldQuery& world,const TimeTrialSession& trial,
                          const std::vector<OfficialCourse>& courses,const std::vector<RouteLibraryEntry>& library) {
    constexpr auto white=" \r\n\t";
    const auto start=text.find_first_not_of(white);
    if(start==text.npos || text.size()>max_shared_text) return fail("请先复制一条完整路线");
    text=text.substr(start,text.find_last_not_of(white)-start+1);
    CustomRoute route;
    bool reverse=false;
    int laps=1;
    try {
        if(text.starts_with("R1.")) {
            if(!text.starts_with("R1."+world.campus()+".")) return fail("请先切换到路线所在地图");
            for(const auto& c:courses) if(c.route.route_code==text) return select(c.route);
            if(text.size()>12288) return fail("路线码超出路网长度限制");
            auto resolved=resolve_career_route(std::string(text),world,courses);
            if(!resolved || resolved->waypoints.empty() || route_variant_code(*resolved)!=text)
                return fail("无法还原这条路线，请核对地图版本和路线码");
            reverse=resolved->reversed;
            laps=resolved->laps;
            for(const auto& entry:library) {
                const auto& base=entry.route;
                if(!entry.builtin && base.route_code==resolved->route_code)
                    return {base.id,reverse,laps,"已选中配套的本地路线"};
            }
            // Save one forward lap. Requested direction and laps belong to
            // the current selection and are re-applied by RacePrep.
            if(reverse || laps!=1) resolved=resolve_career_route(resolved->route_code,world,courses);
            if(!resolved || resolved->official || resolved->waypoints.empty()) return fail("缺少正向路网");
            route=std::move(*resolved);
            route.name="好友路线 "+std::to_string(1+std::count_if(library.begin(),library.end(),
                [](const auto& entry) {return entry.route.name.starts_with("好友路线 ");}));
        } else {
            auto input=parse_json(text);
            if(input.at("schema").as_string()!="forzero-gates-v1") return fail("请复制路线码或实骑路线");
            if(input.at("campus").as_string()!=world.campus()) return fail("请先切换到路线所在地图");
            if(input.at("mapRevision").as_string()!=world.map_revision()) return fail("路线所属地图版本不同");
            if(auto* starter=input.find("starter")) {
                for(const auto& entry:library)
                    if(entry.builtin && entry.route.id==starter->as_string()) return select(entry.route);
                return fail("本图没有这条内置路线");
            }
            auto manual=manual_course(input,world);
            if(!manual) return fail("检查门无效，已保留原来的路线");
            for(const auto& entry:library)
                if(!entry.builtin && same_gates(*manual,entry.route)) return select(entry.route);
            route=std::move(*manual);
        }
    } catch(const std::exception&) {
        return fail("没有读到完整的路线");
    }
    const auto now=std::chrono::system_clock::now().time_since_epoch();
    route.id="shared-"+std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(now).count());
    try {
        if(store_new(trial,route)) return {route.id,reverse,laps,"已收藏  "+route.name};
    } catch(const std::filesystem::filesystem_error&) {}
    return fail("未能写入路线库，请检查设备存储");
}
} // namespace forzero
