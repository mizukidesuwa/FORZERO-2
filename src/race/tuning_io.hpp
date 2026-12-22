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
        auto saved=JsonValue::make_object({
            {"items",std::move(items)},{"engaged",JsonValue::make_number(t.assembly->engaged)}});
        if(t.assembly->vehicle==VehicleId::Trail) {
            saved.set("vehicle",JsonValue::make_string("trail"));
            for(int i=0;i<2;++i) {
                const auto& trim=t.assembly->suspension[i];
                if(trim==SpringTrim{}) continue;
                saved.set(i?"shockTrim":"forkTrim",JsonValue::make_object({
                    {"stiffness",JsonValue::make_number(trim.stiffness)},{"damping",JsonValue::make_number(trim.damping)}}));
            }
        }
        out.set("assembly",std::move(saved));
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
    // Old profiles used one shared tuning field. Only the four trims carry
    // across vehicles. A motorcycle bill of materials is explicitly tagged.
    const auto* saved=value->find("assembly");
    const bool motor=saved && saved->is_object() && saved->string_or("vehicle","")=="trail";
    if (vehicle==VehicleId::Bike || motor) {
        const auto rear=value->string_or("rearTyre","");
        const auto keys=slot_option_keys(vehicle,0);
        if (std::find(keys.begin(),keys.end(),rear)!=keys.end()) t.rear_tyre=rear;
        const double share=value->number_or("frontBrakeShare",0.);
        if (share>=.3 && share<=.9) t.front_brake_share=share;
        const double ratio=value->number_or("driveRatio",0.);
        if (vehicle==VehicleId::Bike && ratio>=1.8832 && ratio<=2.3968) t.drive_ratio=ratio;
        if(saved) {
            if(!saved->is_object() || motor!=(vehicle==VehicleId::Trail)) return fallback;
            const auto* items=saved->find("items");
            if(!items || !items->is_array() || items->as_array().size()>8+max_sprockets) return fallback;
            auto teeth=[](double n){return n>=0 && n<=max_ring && n==std::floor(n)?int(n):-1;};
            BikeAssembly kit;
            kit.vehicle=vehicle;
            for(int i=0;i<2;++i) {
                const auto* trim=saved->find(i?"shockTrim":"forkTrim");
                if(!trim) continue;
                if(!motor || !trim->is_object()) return fallback;
                auto offset=[&](const char* name) {
                    double n=trim->number_or(name,100.);
                    return n>=-trail::trim_limit && n<=trail::trim_limit && n==std::floor(n)?int(n):100;
                };
                kit.suspension[i]={offset("stiffness"),offset("damping")};
            }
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
    if(t.assembly && t.assembly->vehicle!=v) return {0,-1,0,true,false,"WRONG VEHICLE"};
    return v==VehicleId::Bike || t.assembly?summarize_build(parts,budget,t):summarize_budget(v,parts,budget);
}
}
