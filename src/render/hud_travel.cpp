#include "render/hud_canvas.hpp"
#include <algorithm>
#include <cmath>

namespace forzero::hud {
namespace {
struct Destination {
    std::string_view key, mood, line;
};
constexpr Destination sites[]{
    {"tai-tam-tuk","水坝长弯    林荫盘山路","从坝顶望向海湾，沿山路练习连续弯。"},
    {"bloomsbury","街区路网    城市短程","穿过学院与红砖街角，在路口之间找近道。"},
    {"yuehai","校园绿道    林间短坡","从文山湖边出发，在楼群之间穿行。"},
    {"shunde","公园小径    爬坡与速降","骑过青云湖，循着塔影向山顶爬升。"},
    {"shunde2","环湖弯道    山脊起伏","沿湖岸热身，再到山脊试试下坡控速。"},
    {"gdut","校园长廊    宽阔直道","从工一出发，穿过连廊与成排的树影。"},
    {"zzu","湖畔林道    校园环线","沿眉湖骑行，拐进宿舍区和教学楼之间。"},
    {"whut","南湖街景    校园生活","骑过林荫大道，也可打开手机体验武理的一天。"}
};
void diagram(Canvas& c,const HudMapItem& item,float x,float y,float w,float h) {
    c.gradient(x,y,w,h,{.115f,.24f,.30f,1},ink);
    for(float xx=x+14;xx<x+w;xx+=31)
        for(float yy=y+12;yy<y+h;yy+=31) c.disc(xx,yy,1,{.46f,.66f,.8f,.25f});
    const auto& points=item.course;
    auto lo=points.front(),hi=lo;
    for(const auto& p:points) {
        lo.x=std::min(p.x,lo.x); hi.x=std::max(p.x,hi.x);
        lo.z=std::min(p.z,lo.z); hi.z=std::max(p.z,hi.z);
    }
    double scale=std::min(w*.76/std::max(1.,hi.x-lo.x),h*.78/std::max(1.,hi.z-lo.z));
    const auto X=[&](Vec3 p){return x+w*.5f+float((p.x-(lo.x+hi.x)*.5)*scale);};
    const auto Y=[&](Vec3 p){return y+h*.5f+float((p.z-(lo.z+hi.z)*.5)*scale);};
    auto last=points.front();
    for(const auto& p:points) {
        c.stroke(X(last),Y(last),X(p),Y(p),4,ice);
        last=p;
    }
    c.disc(X(last),Y(last),7,accent);
    c.disc(X(points.front()),Y(points.front()),6,white);
}
}

void draw_travel(Canvas& c,const HudState& s) {
    const auto items=s.menu.map_items;
    const int n=int(items.size()),cursor=std::clamp(s.menu.map_cursor,0,n-1);
    const auto& target=items[cursor];
    const auto it=std::find_if(std::begin(sites),std::end(sites),[&](const auto& p){return p.key==target.id;});
    const bool official=it!=std::end(sites), busy=s.ride.loading_map,wide=c.w>=810;
    const int page=cursor/8, pages=(n+7)/8;
    const float edge=wide?28:14, top=wide?82:67;
    const float list=wide?std::clamp(c.w*.38f,310.f,510.f):c.w;
    const float left=wide?list:0, width=c.w-left, py=wide?0:top;
    const float bottom=wide?c.h:c.h-76;
    const bool route=target.course.size()>=2;
    const float ph=wide?c.h:route?std::clamp(c.h-397.f,218.f,328.f):172.f;
    const float end=py+ph;
    const float inner=wide?std::min(width-82,564.f):width-2*edge;
    const float px=left+(width-inner)*.5f;
    c.rect(0,0,c.w,c.h,{.036f,.063f,.087f,1});
    c.gradient(left,py,width,ph,garage_slate,garage_worktop);
    const float title=wide?(route?end-275:ph*.5f-84):(route?end-96:py+60);
    if(route) {
        diagram(c,target,left,py,width,title-py-(wide?65:36));
    } else {
        c.text(px,title-(wide?58:34),wide?16:14,
               fmt("%02d    %s",cursor+1,target.active?"当前地图":"目的地"),dim,Face::Bold);
    }
    c.text(px,title,wide?39:25,target.label,white,Face::Bold,0,inner);
    const auto mood=official?it->mood:route?"本机地图    路线示意":"本机地图";
    const auto intro=official?it->line:"使用本机安装的作品，进度按修订分别记录。";
    c.text(px,title+(wide?41:28),wide?20:15,mood,ice,Face::Bold,0,inner);
    c.text(px,title+(wide?77:53),wide?17:15,intro,white,Face::Body,0,inner);
    if(wide) c.rect(px,title+104,inner,1,hair);
    c.text(px,title+(wide?141:79),wide?16:14,target.progress.empty()?"进入地图后可查看探索进度":target.progress,dim,Face::Body,0,inner);
    const float button_y=wide?title+173:bottom, bw=wide?std::min(282.f,inner):inner;
    const float bx=px;
    if(busy) {
        c.box(bx,button_y,bw,56,garage_selected,9);
        c.text(bx+bw*.5f,button_y+35,18,"正在加载地图",ice,Face::Bold,.5f,bw-24);
    } else {
        const auto label=target.active?"继续在这里骑行":!target.installed?"地图文件不完整":"前往这里";
        race_button(c,Action::Select,cursor,bx,button_y,bw,56,label,target.installed);
        if(!s.input.touch_ui && target.installed)
            keycap(c,bx+bw-13,button_y+28,s.input.controller?"A":"Enter",ink);
        if(wide && !target.active)
            c.text(bx,button_y+84,14,"切图后清空近期倒回与练习选段",dim,Face::Body,0,inner);
    }
    c.chevron(edge+7,35,-1,ice);
    c.text(edge+28,43,wide?25:22,busy?"取消加载":"切换地图",white,Face::Bold);
    c.hit(Action::Back,0,0,0,list,top-3);
    if(!s.input.touch_ui) keycap(c,list-edge,35,s.input.controller?"B":"Esc");
    else c.text(list-edge,41,14,busy?"留在原图":"返回",dim,Face::Bold,1);
    const float first=wide?top:end+9;
    const float footer=wide?c.h-64:bottom-54;
    const int cols=wide?1:2;
    const float pitch=(footer-first)/(8/cols), stride=(list-edge*2+8)/cols;
    for(int i=page*8;i<std::min(n,page*8+8);++i) {
        const auto& item=items[i];
        const float x=edge+stride*(i%cols),y=first+pitch*((i%8)/cols),w=stride-8,h=pitch-6,mid=y+h*.5f;
        const bool selected=i==cursor;
        if(selected) {
            c.box(x,y,w,h,garage_selected,9);
            c.box(x,y+7,4,h-14,ice,2);
        } else c.box(x,y,w,h,garage_slate,9);
        const float number=wide?50:32;
        c.text(x+(wide?15:9),mid+5,wide?15:12,fmt("%02d",i+1),selected?ice:dim,Face::Bold);
        c.text(x+number,mid+6,wide?18:15,item.label,selected?white:dim,Face::Bold,0,w-number-(item.active?26:10));
        if(item.active) c.disc(x+w-14,mid,4,ice);
        if(!busy) c.hit(Action::MapFocus,i,x,y,w,h);
    }
    if(busy) {
        c.text(list*.5f,footer+29,14,"取消后留在原图",dim,Face::Body,.5f,list-2*edge);
    } else if(pages>1) {
        for(int i=0;i<2;++i) {
            const float x=i?list-edge-60:edge;
            c.box(x,footer+2,60,44,garage_slate);
            c.chevron(x+30,footer+24,i?1.f:-1.f,ice);
            c.hit(Action::MapPage,i,x,footer+2,60,44);
        }
        const bool warn=!target.active && !wide;
        c.text(list/2,footer+(warn?19:30),15,fmt("第 %d 页，共 %d 页",page+1,pages),dim,Face::Bold,.5f,list-edge*2-140);
        if(warn) c.text(list/2,footer+39,14,"切图清空倒回与选段",dim,Face::Body,.5f,list-edge*2-140);
    } else {
        const auto note=!wide && !target.active?"切图后清空近期倒回和练习选段":
            s.input.touch_ui?"轻触选择地图，确认后才前往":s.input.controller?"上下选择    A 确认":"上下选择    双击或按回车确认";
        c.text(list*.5f,footer+29,14,note,dim,Face::Body,.5f,list-2*edge);
    }
}
} // namespace forzero::hud
