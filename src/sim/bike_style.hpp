#pragma once
#include "core/json.hpp"
#include "sim/params.hpp"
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
inline constexpr StyleMenu trail_styles[]{
    {"plate","号码板",4,{"ivory","black","lime","silver"},{"原厂象牙白","石墨黑","荧光黄","冷银"}},
    {"rim","轮圈与辐条",3,{"alloy","coal","gold"},{"原厂铝色","消光黑","香槟金"}},
    {"sidewall","胎壁",2,{"black","tan"},{"原厂黑","沙漠棕"}},
    {"fork","前叉外管",4,{"steel","gold","blue","coal"},{"拉丝钢","钛金","深海蓝","消光黑"}},
    {"seat","坐垫与握把",3,{"coal","brown","red"},{"深炭黑","复古棕","竞速红"}}
};
inline constexpr int trail_trim_color(int index) {
    return index==1?0x844e31:index==2?0xb12d25:0x37433c;
}
inline const StyleMenu* style_menu(VehicleId v) {return v==VehicleId::Trail?trail_styles:styles;}
inline BikeStyle read_style(const JsonValue& row,BikeStyle fallback={},VehicleId vehicle=VehicleId::Bike,const char* field="look") {
    const auto* menu=style_menu(vehicle);
    const auto* object=row.find(field);
    if (!object || !object->is_object()) return fallback;
    BikeStyle look{};
    for (int i=0;i<5;++i) {
        auto v=object->string_or(menu[i].key,"");
        for (int k=0;k<menu[i].count;++k) if (v==menu[i].values[k]) look[i]=k;
    }
    return look;
}
inline JsonValue write_style(const BikeStyle& look,VehicleId vehicle=VehicleId::Bike) {
    const auto* menu=style_menu(vehicle);
    auto out=JsonValue::make_object();
    for (int i=0;i<5;++i) {
        int k=look[i];
        out.set(menu[i].key,JsonValue::make_string(menu[i].values[k>=0 && k<menu[i].count?k:0]));
    }
    return out;
}
}
