#include "render/hud_canvas.hpp"
#include "app/ride_links.hpp"
#include "race/activities.hpp"

namespace forzero::hud {
namespace {
constexpr Color hidden{.39f,.57f,.77f,1}, known{.22f,.89f,.72f,1}, selected{1,.58f,.24f,1};
constexpr Color sea{.034f,.069f,.112f,1}, sheet{.041f,.071f,.098f,1};
const char* bearing(Vec3 forward) {
    constexpr const char* names[]{"东","东南","南","西南","西","西北","北","东北"};
    return names[(int(std::round(std::atan2(forward.z,forward.x)*8/kTau))+8)%8];
}
void compass(Canvas& c,CityMap::Point p,float dx,float dz,float r,Color color) {
    const float d=std::hypot(dx,dz);
    if(d<.001f) return;
    dx=dx*r/d; dz=dz*r/d;
    c.quad(c.point(p.x+dx,p.y+dz,color),c.point(p.x-dx*.7f-dz*.7f,p.y-dz*.7f+dx*.7f,color),
           c.point(p.x-dx*.32f,p.y-dz*.32f,color),c.point(p.x-dx*.7f+dz*.7f,p.y-dz*.7f-dx*.7f,color));
}
}

void draw_ride_links(Canvas& c,const HudState& s) {
    if(!s.events.links || !s.events.links->open) return;
    const auto& links=*s.events.links;
    if(c.buttons) c.buttons->clear();
    c.rect(0,0,c.w,c.h,{0,.016f,.033f,.62f});
    c.hit(Action::Back,0,0,0,c.w,c.h);
    const float w=std::min(c.w-30,504.f),x=(c.w-w)*.5f;
    const int start=links.page()*RideLinks::page_size;
    const int end=std::min(links.size(),start+RideLinks::page_size);
    const float h=116+(end-start)*77+(links.pages()>1?51:0),y=(c.h-h)*.5f;
    c.box(x,y,w,h,sheet,15);
    c.hit(Action::None,0,x,y,w,h);
    const auto* delivery=links.orders()?s.events.active:nullptr;
    c.text(x+20,y+30,15,delivery?"连续闪送":links.at_stop?"从这里出发":links.exploring?"路段玩法":"地点玩法",ice,Face::Bold);
    c.text(x+20,y+62,22,links.title,white,Face::Bold,0,w-126);
    race_button(c,Action::Back,0,x+w-92,y+17,74,44,"返回");
    for(int i=start;i<end;++i) {
        const auto& r=links.rows[i];
        const float line=y+79+(i-start)*77;
        const bool selected=i==links.cursor;
        const auto tone=selected?ice:white;
        const char* mode=r.kind==RideLinks::Trial?"计时":r.kind==RideLinks::Road?"探索":r.kind==RideLinks::Destination?"地点":"闪送";
        if(delivery && i<int(delivery->orders().size())) {
            const auto* site=delivery->orders()[i];
            mode=site==delivery->priority()?"优先":site==delivery->target()?"当前":"待送";
        }
        c.box(x+14,line,w-28,69,selected?garage_selected:garage_slate,9);
        c.text(x+30,line+29,16,mode,selected?ice:dim,Face::Bold);
        c.text(x+79,line+29,18,r.name,white,Face::Bold,0,w-132);
        c.text(x+79,line+53,14,r.note,dim,Face::Body,0,w-132);
        c.chevron(x+w-34,line+35,1,tone);
        c.hit(Action::PickRideLink,i,x+14,line,w-28,69);
    }
    if(links.pages()>1) {
        const float top=y+h-87;
        if(links.page()>0) race_button(c,Action::RideLinksPage,-1,x+14,top,84,44,"上一页");
        if(links.page()+1<links.pages()) race_button(c,Action::RideLinksPage,1,x+w-98,top,84,44,"下一页");
        c.text(c.w*.5f,top+28,15,fmt("第 %d 页，共 %d 页",links.page()+1,links.pages()),dim,Face::Body,.5f,w-208);
    }
    c.text(x+21,y+h-16,14,delivery ? (delivery->priority()?"再选优先订单可恢复自动指引，时限不变":
           s.input.touch_ui?"点选优先送达，顺路经过其他站也可交单":s.input.controller?"上下选择    A 优先送达    B 返回":"上下选择    Enter 优先送达    Esc 返回")
           :s.input.touch_ui?"点选查看详情，发车前还可调整":
           s.input.controller?"上下选择    A 查看    B 返回":"↑ ↓ 选择    Enter 查看    Esc 返回",dim,Face::Body,0,w-42);
}

void draw_exploration(Canvas& c,const HudState& s) {
    using A=Action;
    const auto& map=*s.events.city_map;
    const auto& data=*s.events.exploration;
    const auto& list=*s.events.survey;
    const auto v=map.canvas_view(c.w,c.h);
    const auto mid=v.mid();
    const bool wide=v.left>0, folded=!wide && map.folded;
    const float w=wide?v.left:c.w, x=18, inner=w-2*x;
    const int total=int(list.items.size());
    const bool ranked=list.filter==ExplorationMap::Nearby && list.by_road;
    const auto& sections=data.sections();
    auto pt=[&](Vec3 p){return v.pixel({float(p.x),float(p.z)});};
    auto guide=[&](CityMap::Point a,CityMap::Point b,float size,Color col) {
        chart_line(c,a.x,a.y,b.x,b.y,mid.x,mid.y,(c.w-v.left)/2,(v.bottom-v.top)/2,size,col);
    };
    auto trace=[&](int index,Color col,bool focus) {
        const auto& part=sections[index];
        const auto& g=part.gates;
        const float weight=focus ? 6.f : std::clamp(v.scale*2.4f,2.2f,4.3f);
        auto a=pt(g.front().pos);
        for(std::size_t i=1;i<g.size();++i) {
            const auto b=pt(g[i].pos);
            if(focus) guide(a,b,weight+4,ink);
            guide(a,b,weight,col);
            a=b;
        }
        const auto& gate=g[g.size()/2];
        const auto p=pt(gate.pos);
        if((focus || map.zoom>1.5f) && v.contains(p,10) && part.features.length*v.scale>(focus ? 22 : 62)) {
            c.disc(p.x,p.y,focus ? 10.f:7.f,sea);
            compass(c,p,float(gate.forward.x),float(gate.forward.z),focus ? 8.f:6.f,col);
        }
        if(focus) {
            const auto start=pt(g.front().pos);
            if(v.contains(start,10)) {
                c.disc(start.x,start.y,8,ink); c.disc(start.x,start.y,6,accent); c.disc(start.x,start.y,3,white);
                const float label=std::clamp(start.x-21,v.left+6,c.w-48);
                const float y=start.y-v.top<48 ? start.y+12 : start.y-36;
                c.box(label,y,42,23,ink); c.text(label+21,y+16,13,"入口",selected,Face::Bold,.5f);
            }
        }
    };
    // Unknown first, then discovered sections, then the active direction.
    // The full road underlay also remains visible for non-collectible roads.
    for(bool found:{false,true}) for(const auto& row:list.items)
        if(row.discovered==found && row.index!=list.choice()) trace(row.index,found?known:hidden,false);
    if(list.current()) trace(list.choice(),selected,true);
    const auto me=v.pixel(map.rider);
    if(v.contains(me,12)) {
        c.disc(me.x,me.y,12,sea);
        compass(c,me,float(std::cos(s.ride.heading)),float(std::sin(s.ride.heading)),10,white);
    }
    c.rect(0,0,c.w,v.top,sheet);
    c.rect(0,v.bottom,c.w,c.h-v.bottom,sheet);
    if(wide) c.rect(0,v.top,v.left,v.bottom-v.top,sheet);
    c.chevron(24,34,-1,ice);
    c.text(43,42,23,"探索",white,Face::Bold);
    c.hit(A::Back,0,0,5,100,57);
    c.text(110,41,17,s.ride.map_label,dim,Face::Bold,0,c.w-255);
    race_button(c,A::Explore,0,c.w-128,12,112,44,"导航地图",false,ice);
    for(int i=0;i<4;++i) {
        constexpr int cmd[]{CityMap::ZoomIn,CityMap::ZoomOut,CityMap::Locate,CityMap::Overview};
        constexpr const char* labels[]{"+","−","定位","全图"};
        race_button(c,A::CityMapCommand,cmd[i],c.w-65,v.top+10+51*i,52,44,labels[i]);
    }
    if (list.can_remember && list.current() && !folded) {
        const bool marked=list.choice()==list.remembered;
        const bool recall=!marked && list.remembered>=0;
        const float bx=v.left+12, by=v.top+10;
        race_button(c,A::ExploreRemember,0,bx,by,100,44,marked?"取消标记":recall?"改记这里":"记下入口",
                    false,marked?selected:ice);
        if (recall) race_button(c,A::ExploreRecall,0,bx+107,by,100,44,"查看标记",false,selected);
    }
    const float legend_x=v.left+12, legend_y=v.bottom-43;
    c.box(legend_x,legend_y,254,31,ink,6);
    for(int i=0;i<3;++i) {
        constexpr Color colors[]{hidden,known,selected};
        constexpr const char* names[]{"未发现","已发现","当前路段"};
        c.disc(legend_x+14+80*i,legend_y+15,4,colors[i]);
        c.text(legend_x+25+80*i,legend_y+20,14,names[i],white);
    }
    if(wide) {
        c.text(w+17,c.h-20,14,s.input.touch_ui ? "点选路段查看方向，双指缩放" :
            s.input.controller ? (s.events.links?"上下选路段    Y 筛选    A 玩法    Start 导航":"上下选路段    Y 筛选    A 定位    Start 导航") :
            (s.events.links?"上下选路段    Tab 筛选    J 玩法    N 导航":"上下选路段    Tab 筛选    Enter 定位    N 导航"),dim,Face::Body,0,c.w-w-32);
    }
    const float y=wide ? v.top+8 : v.bottom+5;
    c.text(x,y+29,19,total ? fmt("已发现 %d 段    共 %d 段",list.found,total) : "路段发现",white,Face::Bold,0,inner-115);
    if(total) {
        c.text(w-x-(wide?0:66),y+30,22,exploration_percent(list.found,total),ice,Face::Bold,1);
        c.box(x,y+43,inner,4,garage_slate,2);
        if(list.found) c.box(x,y+43,std::max(2.f,inner*list.found/total),4,ice,2);
    }
    if(!wide) race_button(c,A::ExploreFold,0,w-x-58,y,58,40,folded?"展开":"收起");
    if(folded) return;
    if(!total) {
        c.text(x,y+78,17,data.collection(*s.events.progress),warning,Face::Bold,0,inner);
        c.text(x,y+109,15,"仍可自由骑行和查看地图。",dim,Face::Body,0,inner);
        return;
    }
    const float tabs=y+(wide?92:58), stride=(inner+6)/4;
    const bool recording=s.events.record_roads;
    if(wide) c.text(x,y+74,15,recording?"单机骑行和比赛共用进度，方向分开记录":"可以查看已有记录，本次骑行不计发现",dim,Face::Body,0,inner);
    for(int i=0;i<4;++i) {
        constexpr const char* names[]{"附近","未发现","已发现","全部"};
        const bool active=i==list.filter;
        c.box(x+stride*i,tabs,stride-6,42,active?garage_selected:garage_slate);
        c.text(x+stride*(i+.5f)-3,tabs+27,15,names[i],active?ice:dim,Face::Bold,.5f,stride-10);
        c.hit(A::ExploreFilter,i,x+stride*i,tabs,stride-6,42);
    }
    if(!list.current()) {
        c.text(x,tabs+82,16,list.filter==ExplorationMap::Known ? (recording?"沿道路连续骑完一段，即可记录发现":"暂无已发现路段") :
            list.found==total ? "本图可发现的路段已全部骑过" : "附近没有未发现的路段",white,Face::Bold,0,inner);
        return;
    }
    const auto& cur=*list.current();
    const auto& part=sections[cur.index];
    const auto distance=cur.road_distance?
        fmt("直线 %.0f 米    沿路约 %.0f 米",cur.distance,*cur.road_distance):
        fmt("到入口直线 %.0f 米",cur.distance);
    const auto& start=part.gates.front();
    const auto count=int(list.matches.size());
    const float bottom=c.h-(wide?27:12), detail=bottom-(wide?180:139);
    auto step=[&](int dir,float pos,float top) {
        c.box(pos,top,45,44,garage_slate);
        c.chevron(pos+22,top+22,float(dir),ice);
        c.hit(A::ExploreStep,dir,pos,top,45,44);
    };
    if(wide) {
        const float top=tabs+62;
        const int n=std::max(1,int((detail-top-27)/52));
        const int first=std::clamp(list.cursor-n/2,0,std::max(0,count-n));
        c.text(x,top+7,14,ranked?"附近按沿路距离排列":"按直线距离排列",dim);
        c.text(w-x,top+7,14,fmt("第 %d 项，共 %d 项",list.cursor+1,count),dim,Face::Body,1);
        for(int i=first;i<std::min(count,first+n);++i) {
            const auto& row=list.items[list.matches[i]];
            const auto& road=sections[row.index];
            const float line=top+18+(i-first)*52;
            if(i==list.cursor) c.box(x,line,inner,48,garage_selected);
            c.disc(x+13,line+24,4,row.discovered?known:hidden);
            c.text(x+26,line+20,16,road.name,white,Face::Bold,0,inner-111);
            const bool marked=row.index==list.remembered;
            c.text(x+26,line+39,14,fmt("向%s    路段 %.0f 米%s",bearing(road.gates.front().forward),
                   road.features.length,marked?"    已标记":""),marked?selected:dim,Face::Body,0,inner-111);
            c.text(w-x-11,line+30,14,ranked?fmt("约 %.0f 米",*row.road_distance):fmt("%.0f 米",row.distance),i==list.cursor?ice:dim,Face::Body,1,73);
            c.hit(A::ExploreSelect,i,x,line,inner,48);
        }
        c.rect(x,detail-12,inner,1,hair);
    } else {
        c.text(x,tabs+67,14,fmt("第 %d 项，共 %d 项",list.cursor+1,count),dim);
        c.text(w-x,tabs+67,14,distance,ice,Face::Body,1,inner-112);
        if (detail-tabs>=102)
            c.text(x,tabs+91,14,!recording?"本次不记发现":ranked?"附近按沿路距离排列，方向分开记录":
                   "按直线距离排列，方向分开记录",dim,Face::Body,0,inner);
    }
    step(-1,x,detail); step(1,w-x-45,detail);
    c.text(w/2,detail+28,17,part.name,white,Face::Bold,.5f,inner-110);
    c.hit(A::ExploreSelect,list.cursor,x+48,detail,inner-96,44);
    c.text(x,detail+67,15,fmt("向%s    %.0f 米    平均坡度 %+.1f%%",bearing(start.forward),part.features.length,
            part.features.grade*100),dim,Face::Body,0,inner-65);
    c.text(w-x,detail+67,15,cur.discovered?"已发现":"未发现",cur.discovered?known:hidden,Face::Bold,1);
    if(wide) {
        c.text(x,detail+92,15,distance,ice,Face::Body,0,inner);
        c.text(x,detail+115,14,recording?"顺着箭头骑过入口，无需停车":"仅导航到入口，停稳后结束导航",dim,Face::Body,0,inner);
    }
    const float link=s.events.links?std::min(118.f,inner*.36f):0;
    if(link) race_button(c,A::ShowRideLinks,0,x,bottom-51,link-7,51,
        s.input.touch_ui?"路段玩法":s.input.controller?"A 玩法":"J 玩法",false,ice);
    race_button(c,A::ExploreGuide,0,x+link,bottom-51,inner-link,51,cur.distance<1 && recording?"沿箭头出发":"导航到入口",true);
}
} // namespace forzero::hud
