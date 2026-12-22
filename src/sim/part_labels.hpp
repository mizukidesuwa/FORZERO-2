#pragma once

#include "sim/bike_build.hpp"
#include <utility>

namespace forzero::part_labels {

inline const char *slot_name(bool bike, int i) {
    constexpr const char *labels[][5] = {{"轮胎", "传动", "悬挂", "制动", "增压"},
                                         {"轮胎", "传动", "制动", "车架", "冲刺"}};
    return labels[bike][i];
}

inline std::string part_name(VehicleId v, int slot, const std::string &key) {
    if (v==VehicleId::Trail) {
        if (key=="stock" && slot==1) return "原厂五速";
        if (key=="climb") return "攀爬短齿比";
        if (key=="speed") return "高速长齿比";
        if (key=="frontDisc") return "强力碟刹";
        if (key=="usedFrame") return "二手轻量车架";
    }
    if (key == "stock")
        return "原厂" + std::string(slot_name(v == VehicleId::Bike, slot));
    if (key == "rocket")
        return v == VehicleId::Bike ? "火箭助推" : "暴力解限控制器";
    if (key == "gravity")
        return v == VehicleId::Bike ? "反重力碳纤架" : "反重力车架";
    constexpr std::pair<const char *, const char *> labels[]{
        {"usedSlick", "二手光头胎"}, {"traction", "越野胎"},        {"race", "竞速胎"},
        {"glue", "超级胶水胎"},      {"short", "短链低齿比"},       {"long", "长齿比"},
        {"control", "渐进刹车"},     {"power", "强力刹车"},         {"usedFrame", "二手改装轻框"},
        {"agile", "轻量爬坡架"},     {"aero", "气动车架"},          {"burst", "爆发冲刺"},
        {"endurance", "耐力巡航"},   {"capacitor", "无限电容"},     {"mud", "泥地钉胎"},
        {"road", "公路半热熔"},
        {"stiff", "竞技硬避震"},     {"soft", "长行程越野避震"},
        {"linked", "联动制动"},      {"quickEngage", "快响应增压"}, {"longDrive", "长效高转"}};
    for (const auto &[id, name] : labels)
        if (key == id)
            return name;
    return part_display_name(v, slot, key);
}

} // namespace forzero::part_labels
