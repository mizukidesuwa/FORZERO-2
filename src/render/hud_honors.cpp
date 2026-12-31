#include "render/hud_canvas.hpp"
#include "app/honors.hpp"

namespace forzero::hud {
namespace {
using J=RideJournal;
constexpr Color brass{1,.8f,.41f,1}, silver{.68f,.79f,.91f,1}, violet{.76f,.64f,1,1};
constexpr Color enamel{.058f,.11f,.15f,1};
Color tone(int kind) {
    if(kind==J::Count) return ice;
    if(kind<=J::Author) return kind==J::Author?violet:brass;
    if(kind<=J::Delivery) return warning;
    return kind<J::Friends1?Color{.39f,.78f,1,1}:violet;
}
// Flat facets stay legible without bloom. Local maps use the compass die.
void badge(Canvas& c,float x,float y,float r,int kind,bool lit,std::string_view map) {
    const Color metal=lit?tone(kind):Color{.41f,.50f,.56f,1};
    const Color shadow=blend_tint(enamel,metal,.48f);
    const Color face=blend_tint(enamel,metal,lit?.23f:.07f);
    const Color mark=lit?white:blend_tint(silver,metal,.45f);
    const int sides=kind==J::Count?12:kind<=J::Author?8:kind<=J::Delivery?6:kind<J::Friends1?7:10;
    auto polar=[&](int i,float mul,Color col) {
        const float a=float(kTau*i/sides)-1.570796f;
        return c.point(x+std::cos(a)*mul*r,y+std::sin(a)*mul*r,col);
    };
    for(int i=0;i<sides;++i) {
        const auto tint=i%3==0 ? metal : i%3==1 ? shadow : blend_tint(metal,shadow,.4f);
        c.quad(polar(i,1,tint),polar(i+1,1,tint),polar(i+1,.81f,tint),polar(i,.81f,tint));
        c.verts.insert(c.verts.end(),{polar(i,.82f,face),polar(i+1,.82f,face),c.point(x,y,enamel)});
    }
    if(r<12) return;
    auto line=[&](float a,float b,float d,float e,float weight=1.7f) {
        const float s=r/16;
        c.stroke(x+a*s,y+b*s,x+d*s,y+e*s,std::max(1.15f,weight*s),mark);
    };
    auto facet=[&](float a,float b,float d,float e,float f,float g,Color col) {
        const float s=r/16;
        c.verts.insert(c.verts.end(),{c.point(x+a*s,y+b*s,col),c.point(x+d*s,y+e*s,col),c.point(x+f*s,y+g*s,col)});
    };
    if(kind==J::Count) {
        if(map=="tai-tam-tuk" || map=="shunde2") {
            line(-9,0,9,0); line(-6,-5,-6,5); line(6,-5,6,5);
            line(-6,-5,0,-1); line(0,-1,6,-5);
            for(int i=-1;i<2;++i) line(i*5.f-1,7,i*5.f+2,7,1.2f);
            if(map=="shunde2") c.disc(x,y-r*.4f,r*.13f,metal);
        } else if(map=="bloomsbury") {
            line(-4,7,-4,-4); line(4,7,4,-4); line(-6,7,6,7);
            facet(-6,-4,0,-10,6,-4,metal); c.disc(x,y,r*.15f,mark);
            line(-8,2,-8,6); line(8,2,8,6);
        } else if(map=="shunde") {
            facet(-10,5,-3,-7,4,5,metal); facet(-3,5,4,-3,11,5,mark);
            c.disc(x+r*.32f,y-r*.34f,r*.11f,mark);
        } else if(map=="yuehai") {
            for(float d:{-1.f,1.f}) { line(0,-3,9*d,-7); line(0,6,9*d,2); line(9*d,-7,9*d,2); }
            line(0,-3,0,6);
        } else if(map=="whut" || map=="zzu" || map=="gdut") {
            line(-9,6,9,6);
            for(int i=-1;i<=1;++i) line(i*6.f,4,i*6.f,-3);
            if(map=="whut") {line(-9,-4,9,-4);line(-4,-7,4,-7);}
            else if(map=="zzu") facet(-10,-3,0,-9,10,-3,metal);
            else {line(-9,-4,0,-8);line(0,-8,9,-4);line(0,-7,0,-1);}
        } else icon(c,Action::Explore,x,y,mark,r*.058f);
    } else if(kind==J::Finish) {
        line(-6,8,-6,-7);
        for(int i=0;i<4;++i)for(int k=0;k<3;++k) if((i+k)%2==0)
            c.rect(x+r*(-5+3*i)/16,y+r*(-7+3*k)/16,r*.19f,r*.19f,mark);
    } else if(kind<=J::Author) {
        icon(c,Action::Honors,x,y,mark,r*.054f);
        if(kind==J::Author) c.disc(x,y-r*.20f,r*.107f,metal);
    } else if(kind==J::Team || kind>=J::Friends1) {
        for(float d:{-1.f,1.f}) {
            c.disc(x+d*r*.27f,y-r*.22f,r*.16f,mark);
            line(d*8,5,d*5,1); line(d*5,1,d*2,5);
        }
        if(kind>=J::Friends1) { line(-3,8,3,8); line(0,6,0,9); }
    } else if(kind==J::Pursuit) {
        for(float d:{-4.f,3.f}) {line(d-3,-6,d+3,0,2.4f);line(d+3,0,d-3,6,2.4f);}
    } else if(kind==J::Delivery) {
        for(float d:{-1.f,1.f}) {line(0,-8,d*8,-4);line(0,0,d*8,-4);line(d*8,-4,d*8,4);line(d*8,4,0,8);}
        line(0,0,0,8);
    } else {
        facet(-7,1,3,-9,1,1,mark); facet(-3,-1,7,-1,-4,10,metal);
    }
    if(kind==J::Solo5 || kind==J::Solo20 || kind==J::Friends5 || kind==J::Gold || kind==J::Author) {
        const int n=kind==J::Solo20 || kind==J::Author?3:2;
        for(int i=0;i<n;++i) c.disc(x+r*.2f*(i-(n-1)*.5f),y+r*.78f,r*.072f,mark);
    }
}
std::string duration(double seconds) {
    const auto t=static_cast<long long>(seconds);
    return fmt("%02lld:%02lld:%02lld",t/3600,t/60%60,t%60);
}
void heading(Canvas& c,const HudState& s,std::string_view label) {
    c.rect(0,0,c.w,c.h,{.029f,.047f,.067f,.965f});
    c.gradient(0,0,c.w,108,{.096f,.16f,.185f,.91f},{.09f,.13f,.17f,0});
    c.chevron(27,37,-1,ice);
    c.text(48,45,24,label,white,Face::Bold);
    c.hit(Action::Back,0,0,3,152,65);
    const auto& journal=*s.menu.journal;
    if(journal.failed() || journal.protected_file())
        c.text(c.w/2,c.h-8,14,journal.failed()?"骑行记录未保存":"记录无法读取，原文件已保留",warning,Face::Bold,.5f);
}
}

void draw_honors(Canvas& c,const HudState& s) {
    const auto& wall=*s.menu.honors;
    const auto& journal=*s.menu.journal;
    const float edge=std::clamp(c.w*.028f,15.f,50.f);
    const bool wide=c.w>=810;
    heading(c,s,"成就");
    const int n=int(wall.badges.size());
    if(!n) return;
    const auto& item=wall.badges[wall.cursor];
    const auto unlocked=std::count_if(wall.badges.begin(),wall.badges.end(),[](const auto& b){return b.won;});
    c.text(120,44,16,fmt("已获 %d 枚",int(unlocked)),ice,Face::Bold);
    const float notice_w=wide?178.f:147.f;
    const float nx=c.w-edge-notice_w;
    c.box(nx,14,notice_w,44,garage_slate);
    c.disc(nx+19,36,5,journal.notices?ice:dim);
    c.text(nx+29,42,14,journal.notices?"发现与成就提示开":"发现与成就提示关",white,Face::Bold,0,wide?116:112);
    if(wide && !s.input.touch_ui) keycap(c,c.w-edge-10,36,s.input.controller?"Y":"H");
    c.hit(Action::HonorNotice,0,nx,14,notice_w,44);
    const int columns=Honors::columns(c.w),rows=Honors::rows(c.w,c.h),per=rows*columns;
    const int first=wall.cursor/per*per;
    const float body=80, bottom=c.h-26;
    const float panel_w=wide?std::min(468.f,c.w*.357f):c.w-2*edge;
    const float panel_x=wide?c.w-edge-panel_w:edge, panel_y=wide?body:bottom-218;
    const float gallery_w=wide?panel_x-edge-22:panel_w;
    const float pitch=(gallery_w+10)/columns, step=((wide?bottom:panel_y-10)-body-50)/rows;
    for(int i=first;i<std::min(first+per,n);++i) {
        const auto& b=wall.badges[i];
        const float x=edge+pitch*((i-first)%columns),y=body+step*((i-first)/columns);
        const float w=pitch-10,h=step-10, cx=x+w/2;
        const bool focus=i==wall.cursor;
        if(focus) c.box(x-2,y-2,w+4,h+4,accent,13);
        c.gradient(x,y,w,h,focus?Color{.14f,.22f,.24f,1}:Color{.11f,.155f,.184f,1},enamel,11);
        const float r=std::min((h-51)*.47f,w*.265f);
        badge(c,cx,y+(h-45)*.5f,r,b.kind,b.won,b.region);
        const auto status=b.won?"已获得":b.ratio>0?"进行中":"未获得";
        c.text(cx,y+h-28,wide?16:14,b.kind==J::Count?b.group:b.name,b.won?white:dim,Face::Bold,.5f,w-10);
        c.text(cx,y+h-9,13,status,b.won?ice:b.ratio>0?warning:dim,Face::Body,.5f,w-8);
        c.hit(Action::HonorSelect,i,x,y,w,h);
    }
    const float base=body+rows*step;
    for(int dir:{-1,1}) {
        const float x=dir<0?edge:edge+gallery_w-56;
        c.box(x,base,56,43,garage_slate);
        c.chevron(x+28,base+21,float(dir),ice);
        const int pages=(n+per-1)/per;
        const int at=((first/per+pages+dir)%pages)*per;
        c.hit(Action::HonorSelect,at,x,base,56,43);
    }
    c.text(edge+gallery_w/2,base+27,15,fmt("第 %d 页，共 %d 页",first/per+1,(n+per-1)/per),dim,Face::Body,.5f);
    const float mid=panel_x+panel_w/2, inner=panel_w-36;
    c.gradient(panel_x,panel_y,panel_w,bottom-panel_y,blend_tint(enamel,tone(item.kind),.15f),panel,14);
    const float gap=bottom-panel_y;
    const float r=wide?std::min(99.f,(gap-330)*.42f):33;
    const float bx=wide?mid:panel_x+54, by=panel_y+(wide?r+35:51);
    badge(c,bx,by,r,item.kind,item.won,item.region);
    const float line=wide ? by+r+37 : panel_y+30;
    const float tx=wide?mid:panel_x+104, max=wide?inner:panel_w-120;
    c.text(tx,line,15,item.group,ice,Face::Bold,wide?.5f:0,max);
    c.text(tx,line+(wide?39:29),wide?28:22,item.name,white,Face::Bold,wide?.5f:0,max);
    const auto status=item.won?(item.date.empty()?"历史记录":item.date+"  获得"):item.ratio>0?"进行中":"尚未获得";
    c.text(tx,line+(wide?68:53),15,status,item.won?brass:dim,Face::Body,wide?.5f:0,max);
    const float content=wide?bottom-177:panel_y+107;
    c.text(panel_x+18,content,16,item.condition,white,Face::Bold,0,inner);
    c.text(panel_x+18,content+25,15,item.progress,dim,Face::Body,0,inner);
    c.box(panel_x+18,content+37,inner,4,garage_slate,2);
    if(item.ratio>0) c.box(panel_x+18,content+37,std::max(2.f,inner*item.ratio),4,tone(item.kind),2);
    if(wide) c.text(mid,bottom-98,14,item.kind==J::Count?"自由骑行和单机竞速共用探索进度":
        item.kind>=J::Solo1?"不同地图、路线、方向、圈数和车型分别记录":"收藏纪念章，无需领取",dim,Face::Body,.5f,inner);
    const auto go=item.visit==Action::Explore?"查看探索地图":item.visit==Action::Maps?
        (item.target.empty()?"此修订未安装":"查看旅行目的地"):item.visit==Action::Routes?"前往赛事中心":
        item.visit==Action::Activities?(item.tab==0?"查看车队赛":item.tab==1?"查看影子追捕":"查看闪送"):
        item.visit==Action::Friends?"打开实时联机":"查看保速挑战";
    race_button(c,Action::HonorVisit,0,panel_x+18,bottom-(wide?74:58),inner,wide?54:46,go,
                item.visit!=Action::Maps || !item.target.empty());
}

void draw_badge_notice(Canvas& c,const HudState& s) {
    const auto& j=*s.menu.journal;
    const TouchDashboard f(c,s);
    const float y=s.input.touch_ui ? f.notice_y : c.h-102;
    const float width=std::min(s.input.touch_ui?f.notice_w:c.w-32,248.f), x=(c.w-width)*.5f;
    c.box(x,y,width,58,ink,13);
    badge(c,x+33,y+29,21,j.latest_kind,true,j.current.substr(0,j.current.find('@')));
    c.text(x+66,y+22,13,"新成就",ice,Face::Bold);
    c.text(x+66,y+46,18,j.latest,white,Face::Bold,0,width-74);
}

void draw_ride_log(Canvas& c,const HudState& s) {
    const auto& journal=*s.menu.journal;
    const auto& data=*s.menu.honors;
    heading(c,s,"骑行记录");
    const float w=std::min(c.w-30,978.f),x=(c.w-w)*.5f;
    const bool wide=w>720;
    const auto page=data.log_page;
    const float button=c.w-154;
    race_button(c,Action::LogPage,0,button,14,138,44,page?"统计概览":"地图足迹",false,ice);
    if(!s.input.touch_ui && c.w>=670) c.text(button-18,42,15,"左右翻页",dim,Face::Body,1);
    int medals=int(journal.earned.size()),works=0;
    for(const auto& [key,p]:journal.maps) {
        if(p.riding.meters>0 && p.local) ++works;
        if(p.stage) ++medals;
    }
    race_button(c,Action::Honors,0,x,c.h-84,w,54,fmt("查看成就    已获 %d 枚",medals),true);
    if(page) {
        c.text(x,103,18,"地图足迹",ice,Face::Bold);
        c.text(x+w,103,14,"按里程排序，修订分别记录",dim,Face::Body,1,w-96);
        if(data.footprints.empty()) {
            c.text(c.w*.5f,c.h*.45f,20,"还没有骑行足迹",white,Face::Bold,.5f);
            c.text(c.w*.5f,c.h*.45f+36,16,"实际骑行后，会在这里留下里程和移动时间。",dim,Face::Body,.5f,w);
            return;
        }
        const float pitch=std::min(101.f,(c.h-286)/Honors::per_log);
        for(int i=0;i<Honors::per_log;++i) {
            const int n=(page-1)*Honors::per_log+i;
            if(n>=int(data.footprints.size())) break;
            const float y=122+i*pitch,cy=y+(pitch-7)*.5f;
            const auto& key=data.footprints[n];
            const auto& map=journal.maps.at(key);
            c.box(x,y,w,pitch-7,key==journal.current?garage_selected:garage_slate,10);
            const auto kind=map.local?"玩家作品":"官方地图";
            c.text(x+14,cy-4,17,map.title,white,Face::Bold,0,w-140);
            c.text(x+w-14,cy-4,18,fmt("%.2f km",map.riding.meters*.001),ice,Face::Bold,1,115);
            const auto at=key.find('@');
            const auto revision=at==std::string::npos?std::string{}:"    "+key.substr(at+1,key.find('#')-at-1);
            const std::string label=map.next_road.empty()?"":"已标入口    ";
            c.text(x+14,cy+18,14,label+kind+(key==journal.current?"    当前地图":"")+revision,
                   label.empty()?dim:ice,Face::Body,0,w-136);
            c.text(x+w-14,cy+18,14,duration(map.riding.seconds),dim,Face::Body,1,109);
        }
        if(data.log_pages()>1) {
            if(page>1) race_button(c,Action::LogPage,-1,x,c.h-146,84,44,"上一页");
            if(page<data.log_pages()) race_button(c,Action::LogPage,1,x+w-84,c.h-146,84,44,"下一页");
            c.text(c.w*.5f,c.h-118,15,fmt("第 %d 页，共 %d 页",page,data.log_pages()),dim,Face::Bold,.5f);
        }
        return;
    }
    const auto total=J::sum(journal.lifetime),session=J::sum(journal.session);
    const float peak=wide?29:21, top=78;
    auto summary=[&](float left,float y,float width,const char* title,const J::Stats& stat) {
        c.gradient(left,y,width,wide?169:102,garage_selected,enamel,12);
        c.text(left+18,y+30,17,title,ice,Face::Bold);
        c.text(left+width-18,y+31,peak,fmt("%.2f km",stat.meters*.001),white,Face::Sport,1);
        const auto by=y+(wide?88:61);
        c.text(left+18,by,16,"移动时间  "+duration(stat.seconds),white,Face::Body);
        c.text(left+18,by+(wide?39:26),15,fmt("均速 %.1f      最高 %.1f km/h",stat.average(),stat.peak*3.6),dim);
    };
    const float span=wide?(w-14)/2:w;
    summary(x,top,span,"本次骑行",session);
    summary(wide?x+span+14:x,wide?top:top+111,span,"累计骑行",total);
    const float y=top+(wide?207:245);
    c.text(x,y,17,"按玩法累计",ice,Face::Bold);
    for(int i=0;i<3;++i) {
        const auto& v=journal.lifetime[i];
        const float row=y+34+i*35;
        constexpr const char* names[]{"自由骑行","比赛与活动","区间练习"};
        c.text(x,row,16,names[i],white,Face::Bold);
        c.text(x+w*.60f,row,16,fmt("%.2f km",v.meters*.001),white,Face::Body,1);
        c.text(x+w,row,16,duration(v.seconds),dim,Face::Body,1);
        c.rect(x,row+10,w,1,hair);
    }
    c.text(x,y+145,16,fmt("官方图足迹 %d    玩家作品足迹 %d",int(data.footprints.size())-works,works),ice,Face::Bold,0,w);
    c.text(x,y+174,15,"统计实际骑行，排除传送、乘车、回放和倒回重算。",dim,Face::Body,0,w);
    c.text(x,y+198,14,"从本版开始记录，旧档缺少的里程和时长不补算。",dim,Face::Body,0,w);
}
} // namespace forzero::hud
