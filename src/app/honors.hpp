#pragma once
#include "race/ride_journal.hpp"
#include "world/map_library.hpp"
#include "app/ride_setup.hpp"
#include "render/hud_overlay.hpp"

namespace forzero {

struct Honors {
    using J=RideJournal;
    struct Badge {
        int kind=J::Count;
        std::string name,group,condition,progress,date,region,target;
        UiAction visit=UiAction::Explore;
        int tab=0;
        bool won=false;
        float ratio=0;
    };
    std::vector<Badge> badges;
    int cursor=0;
    bool from_stats=false;
    static constexpr int per_log=5;
    int log_page=0;
    std::vector<std::string> footprints;
    void open_log(const RideJournal& journal) {
        log_page=0;
        footprints.clear();
        for(const auto& [key,place]:journal.maps)
            if(place.riding.meters>0 || !place.next_road.empty()) footprints.push_back(key);
        std::stable_sort(footprints.begin(),footprints.end(),[&](const auto& a,const auto& b) {
            return journal.maps.at(a).riding.meters>journal.maps.at(b).riding.meters;
        });
    }
    int log_pages() const {return std::max(1,(int(footprints.size())+per_log-1)/per_log);}
    static int columns(float w) {return w>=1100 ? 4 : w>=810 ? 3 : w>=590 ? 4 : 3;}
    static int rows(float w,float h) {return w>=810 ? std::clamp(int((h-156)/136),3,5) : std::clamp(int((h-337)/113),2,4);}
    void move(int dir) {
        const int n=int(badges.size());
        if(n) cursor=(cursor+n+dir%n)%n;
    }
    void build(const RideJournal& journal,const ActivityProgress& p,const std::vector<MapDescriptor>& catalog) {
        using A=UiAction;
        badges.clear();
        auto place=[&](std::string key,const J::Place& m,std::string id,bool current) {
            auto& b=badges.emplace_back();
            b.region=m.local?"local":key.substr(0,key.find('@'));
            b.group=m.title;
            b.target=id;
            b.won=m.stage>0;
            b.name=J::titles[std::max(0,m.stage-1)];
            b.date=m.date;
            b.visit=current ? A::Explore : A::Maps;
            b.ratio=m.total>0 ? float(m.found)/m.total : 0;
            b.progress=m.total ? "发现 "+std::to_string(m.found)+" 段，共 "+std::to_string(m.total)+" 段    "+
                exploration_percent(m.found,m.total) : (current?"本图暂无可统计的路段":"进入地图后查看路段");
            constexpr int goals[]{0,25,50,90};
            b.condition=!m.stage ? "沿箭头连续骑完本图任一路段" :
                m.stage<4 ? std::string("发现 ")+std::to_string(goals[m.stage])+"% 升为「"+J::titles[m.stage]+"」" :
                "已达到第四阶段，继续探索可查看完整进度";
            if(id.empty() && !current) b.condition="历史地图或修订，荣誉仍然保留";
        };
        if(auto it=journal.maps.find(journal.current);it!=journal.maps.end()) place(it->first,it->second,"",true);
        const auto solo=J::speed_count(p,false), shared=J::speed_count(p,true);
        for(int i=0;i<J::Count;++i) {
            auto& b=badges.emplace_back();
            const auto& rule=J::rules[i];
            b.kind=i; b.name=rule.name; b.condition=rule.text;
            if(auto it=journal.earned.find(rule.id);it!=journal.earned.end()) { b.won=true; b.date=it->second; }
            const auto value=i>=J::Friends1 ? shared : i>=J::Solo1 ? solo : int(b.won);
            b.progress=i>=J::Solo1 ? "达成 "+std::to_string(value)+" 种组合" : b.won?"已达成":"尚未达成";
            b.ratio=b.won?1.f:std::min(1.f,float(value)/rule.goal);
            b.group=i<=J::Author?"个人计时":i<=J::Delivery?"骑行活动":i<J::Friends1?"单人保速":"好友保速";
            b.visit=i<=J::Author?A::Routes:i<=J::Delivery?A::Activities:i<J::Friends1?A::SpeedChallenge:A::Friends;
            if(i>=J::Team && i<=J::Delivery) b.tab=i-J::Team;
            if(i>=J::Solo1) {
                const int works=J::speed_count(p,i>=J::Friends1,1);
                b.progress+="    官方图 "+std::to_string(value-works)+"    作品 "+std::to_string(works);
            }
        }
        // Installed revisions of player maps have independent package hashes.
        // Retired maps are shown separately and cannot open a newer revision.
        std::set<std::string> included{journal.current};
        for(const auto& map:catalog) {
            const auto key=exploration_identity(map);
            if(journal.maps.contains(key)) {
                if(included.insert(key).second) place(key,journal.maps.at(key),map.id,false);
            } else {
                J::Place empty;
                empty.local=map.preview;
                empty.title=map.preview?map.title:short_map_label(map.id);
                place(map.id,empty,map.id,false);
            }
        }
        for(const auto& [id,m]:journal.maps)
            if(m.stage && !included.contains(id)) place(id,m,"",false);
        cursor=std::clamp(cursor,0,int(badges.size())-1);
    }
};
}
