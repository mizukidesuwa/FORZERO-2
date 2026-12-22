#pragma once

#include "sim/bike_build.hpp"
#include <algorithm>
#include <array>
#include <string_view>

namespace forzero::trail {

// Each factory gear is the reference for its own shaft. Changing the driven
// gear or the final sprocket scales the stock reduction, preserving stock RPM.
constexpr std::array<int,5> stock_teeth{46,26,18,14,12};
constexpr std::array<const char*,5> gear_mount{"gear1","gear2","gear3","gear4","gear5"};
constexpr int stock_final=45, min_final=36, max_final=54, gear_price=20, final_price=40;

constexpr int trim_step=5, trim_limit=20;
inline bool valid_trim(int value) {
    return value>=-trim_limit && value<=trim_limit && value%trim_step==0;
}

struct Engine {
    const char* key;
    const char* name;
    int price;
    double low_torque, high_torque, speed;
};
constexpr Engine engines[]{
    {"stock","原厂均衡",0,1,1,1},
    {"torque","低转扭矩",180,1.20,.94,.96},
    {"rev","高转动力",240,.90,1.14,1.06},
};
inline const Engine& engine(std::string_view id) {
    for (auto& e:engines) if (e.key==id) return e;
    return engines[0];
}

struct Equipment {
    std::string chassis, fork, shock, engine, gearbox;
    int final_teeth=0;
    std::array<int,5> teeth=stock_teeth;
    double reduction(int gear) const {
        return double(teeth[gear])/stock_teeth[gear] * (double(final_teeth)/stock_final);
    }
};

inline int gear_index(std::string_view mount) {
    for(int i=0;i<5;++i) if(mount==gear_mount[i]) return i;
    return -1;
}
inline int slot(std::string_view mount) {
    if (mount=="frontTyre" || mount=="rearTyre") return 0;
    if (mount=="gearbox") return 1;
    if (mount=="chassis" || mount=="fork" || mount=="shock") return 2;
    if (mount=="frontBrake" || mount=="rearBrake") return 3;
    if (mount=="boost") return 4;
    return -1;
}
inline std::vector<std::string> options(std::string_view mount) {
    if (mount=="chassis") return {"stock","usedFrame","gravity"};
    if (mount=="fork" || mount=="shock") return {"stock","soft","stiff"};
    if (mount=="engine") {
        std::vector<std::string> keys;
        for (auto& e:engines) keys.emplace_back(e.key);
        return keys;
    }
    const int s=slot(mount);
    if (s>=0) return slot_option_keys(VehicleId::Trail,s);
    if (mount=="chain") return {"stock"};
    return {};
}
inline int price(const BikeComponent& item) {
    if(item.mount=="engine") return engine(item.key).price;
    if(item.mount=="final") return item.teeth==stock_final?0:final_price;
    const int g=gear_index(item.mount);
    if(g>=0) return item.teeth==stock_teeth[g]?0:gear_price;
    const int s=slot(item.mount);
    if(s<0) return 0;
    const int cost=part_price(VehicleId::Trail,s,item.key);
    return s==0 || s==3 || item.mount=="fork" || item.mount=="shock" ? cost/2 : cost;
}

inline bool valid(const BikeAssembly& kit) {
    if(kit.vehicle!=VehicleId::Trail || kit.items.size()>17 || kit.engaged<0 || kit.engaged>5) return false;
    bool gearbox=false,custom=false;
    auto teeth=stock_teeth;
    for(auto it=kit.items.begin();it!=kit.items.end();++it) {
        const auto& [mount,key,n]=*it;
        if (std::any_of(kit.items.begin(),it,[&](const auto& part){return part.mount==mount;})) return false;
        const int g=gear_index(mount);
        if (g>=0) {
            if(key!="stock" || n<1 || n>56 || n==stock_teeth[g] || std::abs(n-stock_teeth[g])>stock_teeth[g]/5) return false;
            teeth[g]=n;
            custom=true;
        } else if(mount=="final") {
            if(key!="stock" || n<min_final || n>max_final) return false;
        } else {
            if(n!=0) return false;
            const auto keys=options(mount);
            if(std::find(keys.begin(),keys.end(),key)==keys.end()) return false;
            gearbox|=mount=="gearbox";
        }
    }
    if(!gearbox && (custom || kit.engaged)) return false;
    for(int i=0;i<2;++i) {
        const auto& trim=kit.suspension[i];
        if(!valid_trim(trim.stiffness) || !valid_trim(trim.damping)) return false;
        if(trim!=SpringTrim{} && std::none_of(kit.items.begin(),kit.items.end(),[i](const auto& part) {
            return part.mount==(i?"shock":"fork");
        })) return false;
    }
    for(int g=1;g<5;++g) if(teeth[g]>=teeth[g-1]) return false;
    return true;
}

inline BikeAssembly split(const BikeParts& p) {
    const auto& suspension=p.slot(2);
    const bool spring=suspension=="soft" || suspension=="stiff";
    const auto& rate=spring?suspension:"stock";
    return {{{"chassis",spring?"stock":suspension},{"frontTyre",p.tyres},{"rearTyre",p.tyres},
        {"frontBrake",p.slot(3)},{"rearBrake",p.slot(3)},{"fork",rate},{"shock",rate},
        {"engine","stock"},{"gearbox",p.gears},{"chain","stock"},{"final","stock",stock_final},
        {"boost",p.slot(4)}},0,VehicleId::Trail};
}

} // namespace forzero::trail
