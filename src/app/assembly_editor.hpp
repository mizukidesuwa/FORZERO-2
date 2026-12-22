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
        cycle_back=240, cycle_next=250, detach=260, pick=270,
        trail_page=300, trail_focus=310, trail_back=330, trail_next=350, trail_detach=370,
        mode_less=390, mode_more, automatic, tooth_less, tooth_more, tooth_reset,
        select_gear=400, spring_less=410, spring_more=420, spring_reset=430, end=440
    };
    static constexpr int trail_pages=5;
    static constexpr std::array<const char*,6> mounts{"frame","frontTyre","rearTyre","sprint","frontBrake","rearBrake"};
    static constexpr std::array<const char*,6> titles{"车架","前轮","后轮","冲刺","前刹","后刹"};
    // Index ranges match the three hardware tabs. Ratios are stored as
    // deviations from the gearbox, so restoring stock has no extra cost.
    static constexpr std::array<const char*,12> motor_mounts{
        "chassis","frontTyre","rearTyre","fork","shock","engine","boost","gearbox","chain","final","frontBrake","rearBrake"};
    static constexpr std::array<const char*,12> motor_titles{
        "车架","前轮","后轮","前叉","后减震","引擎","增压","变速箱","链条","终传","前刹","后刹"};
    int page=0,focus=0,gear=0;
    std::vector<DrivingTuning> past,future;
    void clear() { past.clear();future.clear();gear=focus=page=0; }
    static void remember(std::vector<DrivingTuning>& v,const DrivingTuning& t) {
        if(v.size()>=48)v.erase(v.begin());
        v.push_back(t);
    }
    static const BikeComponent* find(const BikeAssembly& kit,std::string_view mount) {
        for(const auto& i:kit.items) if(i.mount==mount) return &i;
        return nullptr;
    }
    int count(bool motor=false) const {
        if(motor) return page<2?5:page==4?4:3;
        return page==0?4:page==1?3:4;
    }
    int motor_control(int dir) const {
        if(page==4) return (dir==0?spring_reset:dir<0?spring_less:spring_more)+focus;
        if(page==2) {
            if(focus==0) return dir<0?mode_less:mode_more;
            if(focus==1) return select_gear+(gear+dir+5)%5;
            return dir<0?tooth_less:tooth_more;
        }
        if(page==3 && focus==2) return dir<0?brake_less:brake_more;
        const int i=std::min(page,2)*5+focus;
        return (dir==0?trail_detach:dir<0?trail_back:trail_next)+i;
    }
    void focus_motor(int i) {
        page=i<10?i/5:3;
        focus=i%5;
    }

    std::string edit_motor(int code,BikeAssembly& kit) {
        if(code>=trail_focus && code<trail_focus+12) {focus_motor(code-trail_focus);return {};}
        if(code>=trail_page && code<trail_page+trail_pages) {page=code-trail_page;focus=0;return {};}
        if(code>=select_gear && code<select_gear+5) {gear=code-select_gear;focus=1;return {};}
        auto& items=kit.items;
        auto remove=[&](std::string_view mount) {
            std::erase_if(items,[&](const auto& i){return i.mount==mount;});
        };
        if(code>=spring_less && code<spring_reset+4) {
            const int index=(code-spring_less)%10;
            if(index>=4) return {};
            page=4;
            focus=index;
            if(!find(kit,index<2?"fork":"shock")) return index<2?"请先装上前叉":"请先装上后减震";
            auto& trim=kit.suspension[index/2];
            int& value=index%2?trim.damping:trim.stiffness;
            const int next=code>=spring_reset?0:value+(code<spring_more?-trail::trim_step:trail::trim_step);
            if(!trail::valid_trim(next)) return "已到这项的调节边界";
            value=next;
            return {};
        }
        if(code>=mode_less && code<=tooth_reset) {
            if(!find(kit,"gearbox")) return "请先到动力页装上变速箱";
            if(code<=automatic) {
                focus=0;
                kit.engaged=code==automatic?0:(kit.engaged+(code==mode_less?5:1))%6;
                return {};
            }
            focus=2;
            const auto mount=trail::gear_mount[gear];
            const int stock=trail::stock_teeth[gear];
            const auto* part=find(kit,mount);
            const int n=code==tooth_reset?stock:(part?part->teeth:stock)+(code==tooth_less?-1:1);
            if(std::abs(n-stock)>stock/5) return "已到此挡齿数边界";
            remove(mount);
            if(n!=stock) items.push_back({mount,"stock",n});
            return {};
        }
        if(code<trail_back || code>=trail_detach+12) return {};
        const int i=(code-trail_back)%20;
        if(i>=int(motor_mounts.size())) return {};
        focus_motor(i);
        const auto mount=motor_mounts[i];
        if(code>=trail_detach) {
            remove(mount);
            if(i==3 || i==4) kit.suspension[i-3]={};
            if(i==7) {
                kit.engaged=0;
                std::erase_if(items,[](const auto& part){return trail::gear_index(part.mount)>=0;});
            }
            return {};
        }
        const int dir=code<trail_next?-1:1;
        auto it=std::find_if(items.begin(),items.end(),[&](const auto& part){return part.mount==mount;});
        if(it==items.end()) items.push_back({mount,"stock",i==9?trail::stock_final:0});
        else if(i==8) remove(mount);
        else if(i==9) it->teeth=std::clamp(it->teeth+dir,trail::min_final,trail::max_final);
        else {
            const auto keys=trail::options(mount);
            const int pos=int(std::find(keys.begin(),keys.end(),it->key)-keys.begin());
            const int n=int(keys.size());
            if(n) it->key=keys[(pos+n+dir)%n];
        }
        return {};
    }
    int control(int dir) const {
        if(page==0 || (page==1 && focus<2)) return (dir<0?cycle_back:cycle_next)+focus+(page==1?4:0);
        if(page==1) return dir<0?brake_less:brake_more;
        if(focus==0) return dir<0?ring_less:ring_more;
        if(focus==1) return toggle_chain;
        if(focus==2) return dir<0?cog_less:cog_more;
        return dir<0?remove_cog:add_cog;
    }
    std::string edit(int code,DrivingTuning& t) {
        if(!t.assembly) return {};
        const bool motor=t.assembly->vehicle==VehicleId::Trail;
        if(!motor && code>=road && code<=drive) {page=code-road;focus=0;return {};}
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
            kit.items.clear();kit.engaged=0;kit.suspension={};t.front_brake_share=0;page=focus=gear=0;
        } else if(motor && code!=brake_less && code!=brake_more && code!=brake_auto) {
            const auto message=edit_motor(code,kit);
            if(!message.empty()) return message;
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
        if(!valid_assembly(kit)) { t=before;return motor?"相邻挡的齿数须逐挡递减":"这组零件无法装配"; }
        project_assembly(t);
        if(t!=before) { remember(past,before);future.clear(); }
        return {};
    }
};
}
