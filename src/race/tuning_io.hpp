#pragma once
#include "core/json.hpp"
#include "sim/bike_build.hpp"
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
    }
    return t;
}
inline BudgetSummary build_cost(VehicleId v,const BikeParts& parts,BudgetClass budget,const DrivingTuning& t) {
    return v==VehicleId::Bike?summarize_build(parts,budget,t):summarize_budget(v,parts,budget);
}
}
