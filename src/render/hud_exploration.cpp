#include "render/hud_canvas.hpp"
#include "app/exploration_map.hpp"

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
            s.input.controller ? "上下选路段    Y 筛选    A 定位    Start 导航" :
            "上下选路段    Tab 筛选    Enter 定位    N 导航",dim,Face::Body,0,c.w-w-32);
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
    if(wide) c.text(x,y+74,15,"自由骑行沿路通过，正反方向分开记录",dim,Face::Body,0,inner);
    for(int i=0;i<4;++i) {
        constexpr const char* names[]{"附近","未发现","已发现","全部"};
        const bool active=i==list.filter;
        c.box(x+stride*i,tabs,stride-6,42,active?garage_selected:garage_slate);
        c.text(x+stride*(i+.5f)-3,tabs+27,15,names[i],active?ice:dim,Face::Bold,.5f,stride-10);
        c.hit(A::ExploreFilter,i,x+stride*i,tabs,stride-6,42);
    }
    if(!list.current()) {
        c.text(x,tabs+82,16,list.filter==ExplorationMap::Known ? "沿道路连续骑完一段，即可记录发现" :
            list.found==total ? "本图可发现的路段已全部骑过" : "附近没有未发现的路段",white,Face::Bold,0,inner);
        return;
    }
    const auto& cur=*list.current();
    const auto& part=sections[cur.index];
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
        c.text(x,top+7,14,list.filter==ExplorationMap::Nearby?"推荐入口":"按入口距离排列",dim);
        c.text(w-x,top+7,14,fmt("第 %d 项，共 %d 项",list.cursor+1,count),dim,Face::Body,1);
        for(int i=first;i<std::min(count,first+n);++i) {
            const auto& row=list.items[list.matches[i]];
            const auto& road=sections[row.index];
            const float line=top+18+(i-first)*52;
            if(i==list.cursor) c.box(x,line,inner,48,garage_selected);
            c.disc(x+13,line+24,4,row.discovered?known:hidden);
            c.text(x+26,line+30,16,road.name,white,Face::Bold,0,inner-111);
            c.text(w-x-11,line+30,14,fmt("%.0f 米",row.distance),i==list.cursor?ice:dim,Face::Body,1,73);
            c.hit(A::ExploreSelect,i,x,line,inner,48);
        }
        c.rect(x,detail-12,inner,1,hair);
    } else {
        c.text(x,tabs+67,14,fmt("第 %d 项，共 %d 项",list.cursor+1,count),dim);
        c.text(w-x,tabs+67,14,"沿路骑完，方向分开记录",dim,Face::Body,1,inner-133);
    }
    step(-1,x,detail); step(1,w-x-45,detail);
    c.text(w/2,detail+28,17,part.name,white,Face::Bold,.5f,inner-110);
    c.hit(A::ExploreSelect,list.cursor,x+48,detail,inner-96,44);
    c.text(x,detail+67,15,fmt("向%s    %.0f 米    平均坡度 %+.1f%%",bearing(start.forward),part.features.length,
            part.features.grade*100),dim,Face::Body,0,inner-65);
    c.text(w-x,detail+67,15,cur.discovered?"已发现":"未发现",cur.discovered?known:hidden,Face::Bold,1);
    if(wide) c.text(x,detail+101,15,"到入口后，顺着箭头骑完整段才算发现",dim,Face::Body,0,inner);
    race_button(c,A::ExploreGuide,0,x,bottom-51,inner,51,cur.distance<1?"沿箭头出发":fmt("导航到入口    %.0f 米",cur.distance),true);
}
} // namespace forzero::hud
