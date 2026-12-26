#pragma once
#include "core/audio_settings.hpp"
#include "world/map_library.hpp"
#include <algorithm>
#include <array>
#include <future>

namespace forzero {
class SkinStudio;
struct WorkCollection {
    enum Kind { All, Map, Route, Scene, Story, Skin, Sound, Count };
    inline static constexpr std::array<const char*,Count> names{"全部类型","本机地图","自制路线","场景布置","剧情","骑手皮肤","自定义声音"};
    static constexpr int page_size=5;
    struct Entry {
        Kind type;
        std::string title, detail, key;
        std::vector<std::string> maps{};
        std::string problem{};
        int slot=-1, scope=0;
    };
    struct MapRef { std::string id,rev,label,target; };
    std::vector<Entry> items;
    std::vector<MapRef> maps;
    std::vector<int> visible;
    int kind=0,map=0,page=0;
    bool loading=false;
    std::string error;
    int pages() const {return std::max(1,(int(visible.size())+page_size-1)/page_size);}
    const Entry* at(int row) const {
        const int i=page*page_size+row;
        return row>=0 && row<page_size && i<int(visible.size()) ? &items[visible[i]] : nullptr;
    }
    void filter() {
        visible.clear();
        for(int i=0;i<int(items.size());++i) {
            const auto& e=items[i];
            if(kind && e.type!=kind) continue;
            if(map>0 && std::find(e.maps.begin(),e.maps.end(),maps[map-1].target)==e.maps.end()) continue;
            visible.push_back(i);
        }
        page=std::clamp(page,0,pages()-1);
    }
};

// Scan on request. The worker only sees immutable map references and copies of
// the active libraries. The game thread retains all mutations and navigation.
struct WorkShelf {
    WorkCollection view;
    std::future<WorkCollection> pending;
    void scan(const std::filesystem::path& root, const LocalMaps& local, bool maps_enabled,
              const SkinStudio& skins, const SoundSources& sources);
    bool poll();
};
} // namespace forzero
