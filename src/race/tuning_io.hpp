#pragma once
#include "core/json.hpp"
#include "sim/bike_assembly.hpp"
#include <algorithm>

namespace forzero {
inline JsonValue write_tuning(const DrivingTuning& t) {
    auto out=JsonValue::make_object();
    auto number=[&](const char* name,double x) { out.set(name, JsonValue::make_number(x)); };
    number("tyrePressure",t.tyre_pressure);
    number("brakeBias",t.brake_bias);
    number("steerResponse",t.steer_response);
    number("gearTrim",t.gear_trim);
    out.set("rearTyre",JsonValue::make_string(t.rear_tyre));
    number("frontBrakeShare",t.front_brake_share);
    number("driveRatio",t.drive_ratio);
    if(t.assembly) {
        auto items=JsonValue::make_array();
        for(const auto& i:t.assembly->items) {
            items.arr_val.push_back(JsonValue::make_object({
                {"mount",JsonValue::make_string(i.mount)},{"id",JsonValue::make_string(i.key)},
                {"teeth",JsonValue::make_number(i.teeth)}}));
        }
        out.set("assembly",JsonValue::make_object({
            {"items",std::move(items)},{"engaged",JsonValue::make_number(t.assembly->engaged)}}));
    }
    return out;
}
inline DrivingTuning read_tuning(const JsonValue& obj, VehicleId vehicle,
                                 const char* field="tuning", DrivingTuning fallback={}) {
    const auto* value=obj.find(field);
    if (!value || !value->is_object()) return fallback;
    auto normalized=[&](const char* name) { return std::clamp(value->number_or(name,0.),-1.,1.); };
    DrivingTuning t{normalized("tyrePressure"),normalized("brakeBias"),
                    normalized("steerResponse"),normalized("gearTrim")};
    if (vehicle==VehicleId::Bike) {
        const auto rear=value->string_or("rearTyre","");
        const auto keys=slot_option_keys(0);
        if (std::find(keys.begin(),keys.end(),rear)!=keys.end()) t.rear_tyre=rear;
        const double share=value->number_or("frontBrakeShare",0.);
        if (share>=.3 && share<=.9) t.front_brake_share=share;
        const double ratio=value->number_or("driveRatio",0.);
        if (ratio>=1.8832 && ratio<=2.3968) t.drive_ratio=ratio;
        if(const auto* saved=value->find("assembly")) {
            if(!saved->is_object()) return fallback;
            const auto* items=saved->find("items");
            if(!items || !items->is_array() || items->as_array().size()>8+max_sprockets) return fallback;
            auto teeth=[](double n){return n>=0 && n<=max_ring && n==std::floor(n)?int(n):-1;};
            BikeAssembly kit;
            kit.engaged=teeth(saved->number_or("engaged",-1));
            for(const auto& value:items->as_array()) {
                if(!value.is_object()) return fallback;
                kit.items.push_back({value.string_or("mount",""),value.string_or("id",""),
                                     teeth(value.number_or("teeth",-1))});
            }
            if(!valid_assembly(kit)) return fallback;
            t.assembly=std::move(kit);
            project_assembly(t);
        }
    }
    return t;
}
inline BudgetSummary build_cost(VehicleId v,const BikeParts& parts,BudgetClass budget,const DrivingTuning& t) {
    return v==VehicleId::Bike?summarize_build(parts,budget,t):summarize_budget(v,parts,budget);
}
}
