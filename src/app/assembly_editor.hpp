#pragma once
#include "sim/bike_assembly.hpp"
#include <array>
#include <string>

namespace forzero {
struct AssemblyEditor {
    enum {
        open=200, blank, save_copy, undo, redo, road, brakes, drive,
        ring_less, ring_more, toggle_ring, cog_less, cog_more, add_cog, remove_cog, toggle_chain,
        brake_less, brake_more, brake_auto, install, discard,
        cycle_back=240, cycle_next=250, detach=260, pick=270, end=290
    };
    static constexpr std::array<const char*,6> mounts{"frame","frontTyre","rearTyre","sprint","frontBrake","rearBrake"};
    static constexpr std::array<const char*,6> titles{"车架","前轮","后轮","冲刺","前刹","后刹"};
    int page=0,focus=0;
    std::vector<DrivingTuning> past,future;
    void clear() { past.clear();future.clear();focus=page=0; }
    static void remember(std::vector<DrivingTuning>& v,const DrivingTuning& t) {
        if(v.size()>=48)v.erase(v.begin());
        v.push_back(t);
    }
    static const BikeComponent* find(const BikeAssembly& kit,std::string_view mount) {
        for(const auto& i:kit.items) if(i.mount==mount) return &i;
        return nullptr;
    }
    int count() const { return page==0?4:page==1?3:4; }
    int control(int dir) const {
        if(page==0 || (page==1 && focus<2)) return (dir<0?cycle_back:cycle_next)+focus+(page==1?4:0);
        if(page==1) return dir<0?brake_less:brake_more;
        if(focus==0) return dir<0?ring_less:ring_more;
        if(focus==1) return toggle_chain;
        if(focus==2) return dir<0?cog_less:cog_more;
        return dir<0?remove_cog:add_cog;
    }
    std::string edit(int code,DrivingTuning& t) {
        if(code>=road && code<=drive) {page=code-road;focus=0;return {};}
        if(code==undo || code==redo) {
            auto& from=code==undo?past:future;
            if(from.empty())return {};
            remember(code==undo?future:past,t);
            t=from.back();from.pop_back();
            return {};
        }
        auto before=t;
        auto& kit=*t.assembly;
        auto& parts=kit.items;
        auto remove=[&](const auto& m){std::erase_if(parts,[&](const auto& i){return i.mount==m;});};
        if(code==blank) {
            kit={}; t.front_brake_share=0; page=0;focus=0;
        } else if(code>=cycle_back && code<detach+int(mounts.size())) {
            int idx=(code-cycle_back)%10;
            if(idx>=int(mounts.size()))return {};
            page=idx>=4?1:0;
            focus=idx%4;
            const auto mount=mounts[idx];
            const auto* item=find(kit,mount);
            const auto keys=slot_option_keys(component_slot(mount));
            const int n=int(keys.size());
            const int pos=item?int(std::find(keys.begin(),keys.end(),item->key)-keys.begin()):-1;
            remove(mount);
            if(code<detach) {
                int index=pos<0?0:(pos+n+(code<cycle_next?-1:1))%n;
                parts.push_back({mount,keys[index]});
            }
        } else if(code==toggle_chain) {
            if(find(kit,"chain")) remove("chain"); else parts.push_back({"chain","stock"});
        } else if(code==toggle_ring || code==ring_less || code==ring_more) {
            const auto* ring=find(kit,"ring");
            int teeth=ring?std::clamp(ring->teeth+(code==ring_less?-1:1),min_ring,max_ring):stock_ring;
            bool erase=ring && code==toggle_ring;
            remove("ring");
            if(!erase) parts.push_back({"ring","stock",teeth});
        } else if(code==brake_less || code==brake_more || code==brake_auto) {
            const int pct=t.front_brake_share>0 ? int(std::lround(t.front_brake_share*100)):55;
            t.front_brake_share=code==brake_auto?0:std::clamp(pct+(code==brake_less?-5:5),30,90)/100.;
        } else {
            const auto m=resolve_assembly(kit);
            auto used=[&](int teeth){return std::binary_search(m.cogs.begin(),m.cogs.end(),teeth);};
            if(code==add_cog) {
                if(m.cogs.size()>=max_sprockets)return "后轮已装满 12 片飞轮";
                for(int d=0;d<=max_cog-min_cog;++d) {
                    int candidate=stock_cog;
                    if(!m.cogs.empty()) {
                        if(!d)continue;
                        int start=m.cog+3;
                        candidate=min_cog+(start-min_cog+d-1)%(max_cog-min_cog+1);
                    }
                    if(!used(candidate)) {
                        parts.push_back({"cog","stock",candidate});
                        kit.engaged=candidate;
                        break;
                    }
                }
            } else if(code>=pick && code<pick+int(m.cogs.size())) {
                kit.engaged=m.cogs[code-pick];
            } else if(code==remove_cog) {
                std::erase_if(parts,[&](const auto& i){return i.mount=="cog" && i.teeth==m.cog;});
                kit.engaged=m.cogs.size()<2?0:m.cogs.front()==m.cog?m.cogs[1]:m.cogs.front();
            } else if((code==cog_less || code==cog_more) && m.cog) {
                int teeth=m.cog;
                do { teeth+=code==cog_less?-1:1; } while(used(teeth));
                if(teeth<min_cog || teeth>max_cog)return "已到可用齿数边界";
                for(auto& i:parts)if(i.mount=="cog" && i.teeth==kit.engaged)i.teeth=teeth;
                kit.engaged=teeth;
            }
        }
        if(!valid_assembly(kit)) { t=before;return "这组零件无法装配"; }
        project_assembly(t);
        if(t!=before) { remember(past,before);future.clear(); }
        return {};
    }
};
}
