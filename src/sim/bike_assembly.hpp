#pragma once
#include "sim/trail_assembly.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace forzero {
inline constexpr int stock_ring=45,stock_cog=21;
inline constexpr int min_ring=24,max_ring=56,min_cog=11,max_cog=36,max_sprockets=12;
struct AssemblyResult {
    BikeParts parts;
    std::string front_brake,rear_brake,rear_tyre;
    bool chain=false,sprint=false,frame=false,front_wheel=false,rear_wheel=false,rideable=false;
    int ring=0,cog=0,price=0;
    bool illegal=false;
    double ratio=0;
    std::vector<int> cogs;
    trail::Equipment motor;
};
inline int component_slot(std::string_view mount) {
    if (mount=="frontTyre" || mount=="rearTyre") return 0;
    if (mount=="frontBrake" || mount=="rearBrake") return 2;
    if (mount=="frame") return 3;
    if (mount=="sprint") return 4;
    return -1;
}
inline int component_price(const BikeComponent& item) {
    const int slot=component_slot(item.mount);
    if(slot>=0) {
        const int price=part_price(slot,item.key);
        return slot==0 || slot==2 ? (price+1)/2 : price;
    }
    // A custom transmission is priced from the existing short/long gear sets.
    if(item.mount=="ring" && item.teeth!=stock_ring) return part_price(1,item.teeth<stock_ring?"short":"long")/2;
    if(item.mount=="cog" && item.teeth!=stock_cog) return part_price(1,item.teeth>stock_cog?"short":"long")/2;
    return 0;
}
inline bool valid_assembly(const BikeAssembly& kit) {
    if(kit.vehicle==VehicleId::Trail) return trail::valid(kit);
    if(kit.vehicle!=VehicleId::Bike || kit.items.size()>8+max_sprockets || kit.suspension[0]!=SpringTrim{} || kit.suspension[1]!=SpringTrim{}) return false;
    int n=0;
    bool found=false;
    for(const auto& item:kit.items) {
        const auto& m=item.mount;
        int slot=component_slot(m);
        if(slot>=0) {
            const auto keys=slot_option_keys(slot);
            if(item.teeth!=0 || std::find(keys.begin(),keys.end(),item.key)==keys.end()) return false;
        } else if(m=="cog") {
            if(item.teeth<min_cog || item.teeth>max_cog || ++n>max_sprockets) return false;
            found|=item.teeth==kit.engaged;
        } else if(m=="ring") {
            if(item.teeth<min_ring || item.teeth>max_ring) return false;
        } else if(m!="chain" || item.teeth!=0) return false;
        if(slot<0 && item.key!="stock") return false;
        for(const auto& other:kit.items) {
            if(&other==&item) break;
            if(m==other.mount && (m!="cog" || item.teeth==other.teeth)) return false;
        }
    }
    return n?found:kit.engaged==0;
}
inline AssemblyResult resolve_trail(const BikeAssembly& kit) {
    AssemblyResult m;
    auto& motor=m.motor;
    for (const auto& i:kit.items) {
        if(i.mount=="chassis") {m.frame=true;motor.chassis=i.key;}
        else if(i.mount=="frontTyre") {m.front_wheel=true;m.parts.tyres=i.key;}
        else if(i.mount=="rearTyre") {m.rear_wheel=true;m.rear_tyre=i.key;}
        else if(i.mount=="frontBrake") m.front_brake=i.key;
        else if(i.mount=="rearBrake") m.rear_brake=i.key;
        else if(i.mount=="fork") motor.fork=i.key;
        else if(i.mount=="shock") motor.shock=i.key;
        else if(i.mount=="engine") motor.engine=i.key;
        else if(i.mount=="gearbox") motor.gearbox=m.parts.gears=i.key;
        else if(i.mount=="chain") m.chain=true;
        else if(i.mount=="final") motor.final_teeth=i.teeth;
        else if(i.mount=="boost") {m.sprint=true;m.parts.slot(4)=i.key;}
        else if(int g=trail::gear_index(i.mount);g>=0) motor.teeth[g]=i.teeth;
        m.price+=trail::price(i);
        m.illegal|=part_is_illegal(i.key);
    }
    if(!motor.fork.empty()) m.parts.slot(2)=motor.fork;
    if(!motor.chassis.empty() && motor.chassis!="stock") m.parts.slot(2)=motor.chassis;
    if(!m.front_brake.empty()) m.parts.slot(3)=m.front_brake;
    else if(!m.rear_brake.empty()) m.parts.slot(3)=m.rear_brake;
    m.chain=m.chain && !motor.engine.empty() && !motor.gearbox.empty() && motor.final_teeth;
    m.rideable=m.frame && m.front_wheel && m.rear_wheel && !motor.fork.empty() && !motor.shock.empty();
    return m;
}
inline AssemblyResult resolve_assembly(const BikeAssembly& kit) {
    if(kit.vehicle==VehicleId::Trail) return resolve_trail(kit);
    AssemblyResult m;
    for(const auto& i:kit.items) {
        if(i.mount=="frame") {m.frame=true;m.parts.frame=i.key;}
        if(i.mount=="frontTyre") {m.front_wheel=true;m.parts.tyres=i.key;}
        if(i.mount=="rearTyre") {m.rear_wheel=true;m.rear_tyre=i.key;}
        if(i.mount=="frontBrake") m.front_brake=i.key;
        if(i.mount=="rearBrake") m.rear_brake=i.key;
        if(i.mount=="chain") m.chain=true;
        if(i.mount=="ring") m.ring=i.teeth;
        if(i.mount=="cog") m.cogs.push_back(i.teeth);
        if(i.mount=="sprint") {m.sprint=true;m.parts.sprint=i.key;}
        m.price+=component_price(i);
        m.illegal|=part_is_illegal(i.key);
    }
    std::sort(m.cogs.begin(),m.cogs.end());
    if(!m.cogs.empty()) m.cog=std::binary_search(m.cogs.begin(),m.cogs.end(),kit.engaged)?kit.engaged:m.cogs.front();
    if(m.ring && m.cog) m.ratio=double(m.ring)/m.cog;
    if(!m.front_brake.empty()) m.parts.brakes=m.front_brake;
    else if(!m.rear_brake.empty()) m.parts.brakes=m.rear_brake;
    m.chain=m.chain && m.ratio>0;
    m.rideable=m.frame && m.front_wheel && m.rear_wheel;
    return m;
}
inline int ring_for_ratio(double ratio,int cog) {
    return std::clamp(int(std::lround(cog*ratio)),min_ring,max_ring);
}
inline BikeAssembly split_bike(const BikeParts& p,const DrivingTuning& t) {
    if(t.assembly) return *t.assembly;
    const double ratio=t.drive_ratio>0?t.drive_ratio:fitted_drive_ratio(p);
    const int ring=ring_for_ratio(ratio,stock_cog);
    return {{{"frame",p.frame},{"frontTyre",p.tyres},{"rearTyre",t.rear_tyre.empty()?p.tyres:t.rear_tyre},
        {"frontBrake",p.brakes},{"rearBrake",p.brakes},{"chain","stock"},{"ring","stock",ring},
        {"cog","stock",stock_cog},{"sprint",p.sprint}},stock_cog};
}
inline BikeParts project_assembly(DrivingTuning& t) {
    const auto m=resolve_assembly(*t.assembly);
    t.rear_tyre=m.rear_tyre;
    t.drive_ratio=0;
    return m.parts;
}
}
