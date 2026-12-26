#pragma once
#include "render/hud_overlay.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <sstream>

namespace forzero {
// Translate physical inputs only while riding. Text entry, editors and menu navigation
// keep their native controls. Persist SDL IDs keyed by the original action, not by row.
struct RideBindings {
    static constexpr int kUnbound = -1; // SDL_GAMEPAD_BUTTON_INVALID
    static constexpr int music_toggle=SDL_SCANCODE_COUNT+1, music_next=music_toggle+1,
                         music_prev=music_toggle+2, music_mini=music_toggle+3;
    struct Entry {
        const char* title;
        int base;            // Canonical action ID for translate() and persisted keys.
        int fallback = base; // Default physical input (kUnbound = unbound by default).
        int key = fallback;
    };
    std::vector<Entry> keyboard{
        {"加速",SDL_SCANCODE_W},{"刹车",SDL_SCANCODE_S},{"向左",SDL_SCANCODE_A},{"向右",SDL_SCANCODE_D},
        {"视角",SDL_SCANCODE_V},{"复位或重试",SDL_SCANCODE_R},{"倒回",SDL_SCANCODE_Z},
        {"区间练习",SDL_SCANCODE_F3},{"仪表",SDL_SCANCODE_H},{"影子",SDL_SCANCODE_O},
        {"静音",SDL_SCANCODE_U},{"换车",SDL_SCANCODE_F1},
        {"音乐播放或暂停",music_toggle,kUnbound},{"下一首",music_next,kUnbound},
        {"上一首",music_prev,kUnbound},{"迷你播放器",music_mini,kUnbound}};
    std::vector<Entry> gamepad{
        {"复位或重试",SDL_GAMEPAD_BUTTON_NORTH},{"倒回",SDL_GAMEPAD_BUTTON_LEFT_STICK,SDL_GAMEPAD_BUTTON_WEST},
        {"区间练习",SDL_GAMEPAD_BUTTON_RIGHT_STICK,kUnbound},{"放置检查门",SDL_GAMEPAD_BUTTON_DPAD_UP},
        {"撤销检查门",SDL_GAMEPAD_BUTTON_DPAD_DOWN},{"驾驶模式",SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {"快速切换天气",SDL_GAMEPAD_BUTTON_DPAD_LEFT},
        {"音乐播放或暂停",music_toggle,kUnbound},{"下一首",music_next,kUnbound},
        {"上一首",music_prev,kUnbound},{"迷你播放器",music_mini,kUnbound}};
    bool pad=false;
    int waiting=-1;
    static bool supported(int key,bool controller) {
        if(controller) return key==SDL_GAMEPAD_BUTTON_WEST || key==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ||
            key==SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER || key==SDL_GAMEPAD_BUTTON_RIGHT_STICK ||
            key==SDL_GAMEPAD_BUTTON_LEFT_STICK;
        return (key>=SDL_SCANCODE_1 && key<=SDL_SCANCODE_0) ||
            (key>=SDL_SCANCODE_F5 && key<=SDL_SCANCODE_F10) ||
            key==SDL_SCANCODE_G || key==SDL_SCANCODE_X || key==SDL_SCANCODE_N || key==SDL_SCANCODE_T;
    }
    static int translate(const std::vector<Entry>& rows,int key) {
        if(key<0)return -1;
        bool moved=false;
        for(const auto& e:rows) {
            if(e.key==key)return e.base;
            if(e.base==key)moved=true;
        }
        return moved?-1:key;
    }
    static std::string name(int key,bool controller) {
        if(key==kUnbound)return "未绑定";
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
        if(key==kUnbound) {
            if(!controller && rows[row].fallback!=kUnbound)return false;
            rows[row].key=kUnbound;
            return true;
        }
        if(key!=rows[row].fallback && !supported(key,controller))return false;
        for(auto& e:rows) if(&e!=&rows[row] && e.key==key)return false;
        rows[row].key=key;
        return true;
    }
    bool reset(int row=-1) {
        auto& rows=pad?gamepad:keyboard;
        waiting=-1;
        if(row<0) {
            for(auto& e:rows)e.key=e.fallback;
            return true;
        }
        return row<int(rows.size()) && bind(pad,row,rows[row].fallback);
    }
    std::string save() const {
        std::ostringstream out;
        for(bool p:{false,true}) for(auto& e:p?gamepad:keyboard)
            if(e.key!=e.fallback) out<<int(p)<<' '<<e.base<<' '<<e.key<<' ';
        return out.str();
    }
    void load(const std::string& value) {
        std::istringstream in(value);
        int p,base,key;
        while(in>>p>>base>>key) {
            if(p!=0 && p!=1)continue;
            const bool controller=p!=0;
            auto& rows=controller?gamepad:keyboard;
            for(int i=0;i<int(rows.size());++i)if(rows[i].base==base) {
                // Older profiles could assign the new rewind button to any action.
                if(controller && key==SDL_GAMEPAD_BUTTON_WEST)
                    for(auto& e:rows)if(e.base!=base && e.fallback==key && e.key==key)e.key=kUnbound;
                bind(controller,i,key);
            }
        }
    }
    void decorate(HudState& h) const {
        if(h.menu.section==SettingsPage::Bindings) {
            using A=UiAction;
            h.input.binding_pad=pad;
            h.input.binding_rows.push_back({A::Device,"切换设备",pad?"手柄":"键盘"});
            int i=0;
            for(auto& e:pad?gamepad:keyboard) {
                if(i==waiting) h.input.waiting_for=e.title;
                h.input.binding_rows.push_back({A::Bind,e.title,i==waiting?"请按新键":name(e.key,pad)});
                ++i;
            }
            h.input.binding_rows.push_back({A::ResetBindings,"恢复默认",pad?"手柄":"键盘"});
            h.input.binding_rows.push_back({A::Back,"返回","Esc"});
        }
        for(const auto& e:keyboard)if(e.base<music_toggle && (e.base!=e.key || e.fallback!=e.base))
            h.input.key_names.emplace_back(name(e.base,false),name(e.key,false));
        for(const auto& e:gamepad)if(e.base<music_toggle && (e.base!=e.key || e.fallback!=e.base))
            h.input.key_names.emplace_back(name(e.base,true),name(e.key,true));
    }
};
}
