#pragma once
#include "render/hud_overlay.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <sstream>

namespace forzero {
// Translate physical inputs only while riding. Text entry, editors and menu navigation
// keep their native controls. Persist SDL IDs keyed by the original action, not by row.
struct RideBindings {
    struct Entry {const char* title; int base; int key=base;};
    std::vector<Entry> keyboard{
        {"加速",SDL_SCANCODE_W},{"刹车",SDL_SCANCODE_S},{"向左",SDL_SCANCODE_A},{"向右",SDL_SCANCODE_D},
        {"视角",SDL_SCANCODE_V},{"复位或重试",SDL_SCANCODE_R},{"倒回",SDL_SCANCODE_Z},
        {"区间练习",SDL_SCANCODE_F3},{"仪表",SDL_SCANCODE_H},{"影子",SDL_SCANCODE_O},
        {"静音",SDL_SCANCODE_U},{"换车",SDL_SCANCODE_F1}};
    std::vector<Entry> gamepad{
        {"复位或重试",SDL_GAMEPAD_BUTTON_NORTH},{"倒回",SDL_GAMEPAD_BUTTON_LEFT_STICK},
        {"区间练习",SDL_GAMEPAD_BUTTON_RIGHT_STICK},{"放置检查门",SDL_GAMEPAD_BUTTON_DPAD_UP},
        {"撤销检查门",SDL_GAMEPAD_BUTTON_DPAD_DOWN},{"驾驶模式",SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {"快速切换天气",SDL_GAMEPAD_BUTTON_DPAD_LEFT}};
    bool pad=false;
    int waiting=-1;
    static bool supported(int key,bool controller) {
        if(controller) return key==SDL_GAMEPAD_BUTTON_WEST || key==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ||
            key==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
        return (key>=SDL_SCANCODE_1 && key<=SDL_SCANCODE_0) ||
            (key>=SDL_SCANCODE_F5 && key<=SDL_SCANCODE_F10) ||
            key==SDL_SCANCODE_G || key==SDL_SCANCODE_X || key==SDL_SCANCODE_N || key==SDL_SCANCODE_T;
    }
    static int translate(const std::vector<Entry>& rows,int key) {
        bool moved=false;
        for(const auto& e:rows) {
            if(e.key==key)return e.base;
            if(e.base==key)moved=true;
        }
        return moved?-1:key;
    }
    static std::string name(int key,bool controller) {
        if(!controller)return SDL_GetScancodeName(SDL_Scancode(key));
        switch(key) {
        case SDL_GAMEPAD_BUTTON_LEFT_STICK:return "按左摇杆";
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK:return "按右摇杆";
        case SDL_GAMEPAD_BUTTON_WEST:return "左面键";
        case SDL_GAMEPAD_BUTTON_NORTH:return "上面键";
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:return "左肩键";
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:return "右肩键";
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:return "方向键左";
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:return "方向键右";
        case SDL_GAMEPAD_BUTTON_DPAD_UP:return "方向键上";
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:return "方向键下";
        default:return "未绑定";
        }
    }
    bool bind(bool controller,int row,int key) {
        auto& rows=controller?gamepad:keyboard;
        if(row<0 || row>=int(rows.size()))return false;
        // Other default keys remain reserved so individual reset can never collide.
        if(key!=rows[row].base && !supported(key,controller))return false;
        for(auto& e:rows) if(&e!=&rows[row] && e.key==key)return false;
        rows[row].key=key;
        return true;
    }
    void reset(int row=-1) {
        auto& rows=pad?gamepad:keyboard;
        for(int i=0;i<int(rows.size());++i)if(row<0||row==i)rows[i].key=rows[i].base;
        waiting=-1;
    }
    std::string save() const {
        std::ostringstream out;
        for(bool p:{false,true}) for(auto& e:p?gamepad:keyboard)
            if(e.key!=e.base) out<<int(p)<<' '<<e.base<<' '<<e.key<<' ';
        return out.str();
    }
    void load(const std::string& value) {
        std::istringstream in(value);
        int p,base,key;
        while(in>>p>>base>>key) {
            auto& rows=p?gamepad:keyboard;
            for(int i=0;i<int(rows.size());++i)if(rows[i].base==base)bind(p,i,key);
        }
    }
    void decorate(HudState& h) const {
        if(h.section==SettingsPage::Bindings) {
            using A=UiAction;
            h.binding_rows.push_back({A::Device,"输入设备",pad?"手柄  ›":"键盘  ›"});
            int i=0;
            for(auto& e:pad?gamepad:keyboard) {
                h.binding_rows.push_back({A::Bind,e.title,i==waiting?"请按新键":name(e.key,pad)});
                ++i;
            }
            h.binding_rows.push_back({A::ResetBindings,"恢复默认",pad?"手柄":"键盘"});
            h.binding_rows.push_back({A::Back,"返回","Esc"});
        }
        for(const auto& e:keyboard)if(e.base!=e.key)
            h.key_names.emplace_back(name(e.base,false),name(e.key,false));
        for(const auto& e:gamepad)if(e.base!=e.key)
            h.key_names.emplace_back(name(e.base,true),name(e.key,true));
    }
};
}
