#pragma once
#include "core/json.hpp"
#include <array>
#include <string_view>

namespace forzero {
// Keep save data as the same named choices as ride/vehicles.js.
using BikeStyle = std::array<int,5>;
struct StyleMenu {
    const char* key;
    const char* title;
    int count;
    const char* values[4];
    const char* names[4];
};
inline constexpr StyleMenu styles[]{
    {"category","车身",4,{"campus","road","climb","gravel"},{"校园通勤","气动公路","轻量爬坡","砾石越野"}},
    {"rim","轮组",3,{"auto","spokes","deep"},{"随车身","经典辐条","深框碳刀"}},
    {"sidewall","胎壁",2,{"black","tan"},{"经典全黑","复古黄边"}},
    {"accessory","配饰",4,{"none","bottle","basket","computer"},{"无配饰","车架水壶","校园前篮","码表支架"}},
    {"trim","把带与坐垫",3,{"coal","brown","orange"},{"深炭黑","复古棕","亮橙"}}
};
inline BikeStyle read_style(const JsonValue& row,BikeStyle fallback={}) {
    const auto* object=row.find("look");
    if (!object || !object->is_object()) return fallback;
    BikeStyle look{};
    for (int i=0;i<5;++i) {
        auto v=object->string_or(styles[i].key,"");
        for (int k=0;k<styles[i].count;++k) if (v==styles[i].values[k]) look[i]=k;
    }
    return look;
}
inline JsonValue write_style(const BikeStyle& look) {
    auto out=JsonValue::make_object();
    for (int i=0;i<5;++i) {
        int k=look[i];
        out.set(styles[i].key,JsonValue::make_string(styles[i].values[k>=0 && k<styles[i].count?k:0]));
    }
    return out;
}
}
