#include "render/hud_canvas.hpp"
#include "app/work_collection.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace forzero::hud {
namespace {
using std::string;

// Draw the illustrations in a common 204 x 106 coordinate system.
// The same artwork fits a three-column desktop and two-column handset.
void illustration(Canvas& c, int kind, float x, float y, float w, float h) {
    constexpr Color shadow{.018f,.052f,.095f,.27f}, gold{1,.77f,.35f,1}, cream{1,.94f,.77f,1};
    constexpr Color dark{.09f,.17f,.21f,1}, mint{.56f,.92f,.77f,1}, deep{.105f,.44f,.42f,1};
    constexpr Color top[]={{.15f,.36f,.54f,1},{.14f,.38f,.39f,1},{.55f,.30f,.28f,1},
                           {.32f,.25f,.47f,1},{.18f,.35f,.47f,1},{.18f,.27f,.42f,1},
                            {.10f,.31f,.36f,1},{.24f,.22f,.48f,1},{.13f,.27f,.44f,1},
                            {.12f,.30f,.31f,1},{.51f,.25f,.17f,1},{.46f,.23f,.21f,1}};
    constexpr Color base[]={{.71f,.62f,.48f,1},{.19f,.57f,.53f,1},{.88f,.54f,.35f,1},
                            {.62f,.36f,.48f,1},{.28f,.53f,.64f,1},{.16f,.43f,.55f,1},
                            {.16f,.54f,.47f,1},{.54f,.40f,.63f,1},{.28f,.56f,.68f,1},
                            {.14f,.52f,.54f,1},{.83f,.45f,.23f,1},{.84f,.55f,.32f,1}};
    c.gradient(x,y,w,h,top[kind],base[kind],10);
    const float k=std::min(w/204,h/106);
    x+=(w-204*k)*.5f;
    y+=(h-106*k)*.5f;
    auto dot=[&](float u,float v,float r,Color z){c.disc(x+k*u,y+k*v,r*k,z);};
    auto box=[&](float u,float v,float a,float b,Color z,float r=0){
        c.box(x+k*u,y+k*v,a*k,b*k,z,r*k);
    };
    auto line=[&](float u,float v,float a,float b,float d,Color z){
        c.stroke(x+k*u,y+k*v,x+k*a,y+k*b,d*k,z);
    };
    auto quad=[&](float a,float b,float d,float e,float f,float g,float i,float j,Color z){
        auto p=[&](float u,float v){return c.point(x+k*u,y+k*v,z);};
        c.quad(p(a,b),p(d,e),p(f,g),p(i,j));
    };
    auto hill=[&](float a,float b,float l,float t,Color z) {
        quad(a-l,b,a,b-t,a+l,b,a,b,z);
    };
    auto star=[&](float a,float b,float r) {
        quad(a-r,b,a,b-1,a+r,b,a,b+1,cream);
        quad(a,b-r,a+1,b,a,b+r,a-1,b,cream);
    };
    if(kind==0) {
        dot(148,31,19,gold);
        box(32,26,43,3,{1,.95f,.8f,.5f},1.5f);
        box(23,33,28,2,{1,.95f,.8f,.4f},1);
        hill(75,65,68,37,{.22f,.43f,.50f,1});
        hill(142,65,59,25,{.16f,.37f,.44f,1});
        hill(42,65,39,19,deep);
        quad(30,98,93,60,132,60,177,98,dark);
        quad(43,98,101,60,104,60,56,98,cream);
        quad(151,98,124,60,127,60,163,98,cream);
        line(109,75,106,82,2.5f,gold);line(103,89,100,98,4,gold);
        constexpr Color blue{.09f,.43f,.82f,1};
        for (float a : {64.f, 137.f}) {
            box(a,28,11,52,dark);box(a,34,8,43,blue);
            box(a,45,8,16,white);box(a,62,8,4,gold);
            box(a-3,76,17,6,dark,2);
        }
        box(61,19,90,17,dark,3);box(65,21,82,2,gold,1);
        for(int i=0;i<16;++i) box(66+5*i,24+(i%2)*5,5,5,white);
    } else if(kind==1) {
        for(int j=0;j<4;++j) {
            line(14+j*25,55+j*10,117+j*25,13+j*10,1,hair);
            line(14+j*25,55-j*10,117+j*25,97-j*10,1,hair);
        }
        quad(24,63,102,32,181,63,102,97,shadow);
        quad(23,53,101,85,101,93,23,61,dark);
        quad(101,85,180,53,180,61,101,93,deep);
        quad(23,53,101,21,180,53,101,85,mint);
        quad(70,33,85,28,160,61,146,67,{.20f,.62f,.73f,1});
        line(61,67,143,36,7,cream);line(50,44,127,73,6,cream);
        hill(62,52,21,24,deep);hill(51,54,13,13,{.12f,.31f,.34f,1});
        hill(61,36,7,8,white);
        dot(121,52,6,shadow);
        quad(108,32,134,32,121,52,121,52,blue);
        dot(121,29,14,blue);dot(121,28,7,cream);
        star(152,21,6);
    } else if(kind==2) {
        dot(64,36,20,{1,.78f,.48f,.68f});
        quad(21,78,95,51,186,77,111,99,shadow);
        quad(22,71,95,45,185,70,111,94,dark);
        for(int i=0;i<2;++i) {
            const float a=55+27*i,b=67-7*i;
            box(a-2,b-21,4,24,gold);
            hill(a,b-9,17,26,deep);hill(a,b-21,14,25,mint);
        }
        quad(102,50,129,39,158,50,130,62,cream);
        quad(102,50,130,62,130,88,102,75,accent);
        quad(130,62,158,50,158,75,130,88,blue);
        line(113,45,142,57,4,gold);line(142,57,142,70,4,gold);
        line(129,36,129,13,3,white);hill(129,19,6,9,white);
        line(162,48,180,41,3,ice);line(172,39,180,41,3,ice);line(176,48,180,41,3,ice);
    } else if(kind==3) {
        quad(37,41,101,45,101,93,37,85,dark);
        quad(101,45,163,41,163,85,101,93,dark);
        quad(40,35,101,43,101,87,40,78,cream);
        quad(101,43,159,35,159,78,101,87,white);
        for(int i=0;i<4;++i) {
            line(50,45+i*8,91-(i==3?19:0),51+i*8,2,{.57f,.42f,.40f,1});
            line(110,51+i*8,149,46+i*8,2,{.4f,.41f,.55f,1});
        }
        line(133,71,169,27,8,accent);line(130,75,136,66,5,dark);line(166,30,171,24,8,cream);
        box(65,11,58,28,deep,9);quad(80,33,95,35,80,47,80,47,deep);
        for(int i=0;i<3;++i) dot(82+12*i,25,3,mint);
        star(42,20,7);star(178,61,4);
    } else if(kind==4) {
        dot(102,53,45,{.49f,.79f,.86f,.43f});
        // Rider jersey on a hanger with contrasting sleeve and zipper.
        dot(102,16,6,cream);dot(102,16,3,top[4]);line(102,22,102,28,3,cream);
        quad(67,35,89,24,116,24,138,35,dark);
        quad(69,34,88,41,74,66,50,55,gold);
        quad(135,34,153,55,130,66,117,41,gold);
        quad(76,32,90,25,114,25,128,32,cream);
        box(76,32,52,56,cream,3);
        box(76,55,52,30,deep);box(76,51,52,5,accent);
        box(76,79,52,3,mint);
        box(89,24,26,9,dark,4);box(101,32,2,55,dark);
        dot(116,43,6,accent);star(116,43,4);
        star(36,36,6);star(164,74,8);star(157,22,4);
    } else if(kind==6) {
        // Select a stretch between two gates.
        hill(122,79,80,51,deep);hill(65,78,61,38,mint);
        for(auto col:{dark,cream}) {
            const float width=col.r==dark.r?15:4;
            line(28,81,84,54,width,col);line(84,54,118,66,width,col);line(118,66,173,37,width,col);
        }
        for(int i=0;i<2;++i) {
            const float a=i?151:51,b=i?49:70;
            dot(a,b,7,dark);dot(a,b,4,gold);
            line(a,b-3,a,b-32,3,white);
            quad(a+2,b-32,a+23,b-25,a+2,b-17,a+2,b-17,i?accent:gold);
        }
    } else if(kind==7) {
        for(int i=0;i<4;++i) box(16+6*(i%2),28+i*16,164-i*9,3,hair,1);
        dot(102,56,43,shadow);dot(102,51,41,cream);dot(102,51,36,dark);
        for(int i=0;i<12;++i) {
            float a=i*.523599f;
            line(102+29*std::cos(a),51+29*std::sin(a),102+32*std::cos(a),51+32*std::sin(a),2,ice);
        }
        for(float a:{80.f,101.f}) quad(a,51,a+20,37,a+20,65,a,51,gold);
        star(155,26,8);star(43,77,5);
    } else if(kind==8) {
        box(36,18,132,78,shadow,8);box(36,12,132,78,dark,8);
        box(42,18,120,54,{.24f,.48f,.62f,1},4);dot(135,34,11,gold);
        hill(79,72,36,42,deep);hill(130,72,32,23,mint);
        quad(76,72,104,51,112,51,140,72,dark);
        box(45,79,114,3,cream,1);box(45,79,47,3,accent,1);dot(92,80,4,accent);
        dot(102,45,20,ink);quad(96,34,113,45,96,56,96,34,white);
        star(24,35,5);star(181,70,7);
    } else if(kind==9) {
        for(int i=-1;i<=1;++i) line(102,30,102+i*54,64,3,mint);
        for(int i=-1;i<=1;++i) {
            const float a=102+i*54,b=i?64:31;
            dot(a,b+4,24,shadow);dot(a,b,23,i?cream:gold);dot(a,b,19,dark);
            dot(a,b-5,6,white);box(a-10,b+3,20,9,ice,4);
        }
        star(154,21,7);star(54,29,5);
    } else if(kind==10) {
        box(54,21,96,75,shadow,6);box(54,15,96,75,dark,6);box(59,20,86,65,cream,3);
        box(81,11,42,14,deep,4);dot(102,12,6,ice);dot(102,12,3,deep);
        for(int i=0;i<3;++i) {
            box(68,35+i*16,9,9,deep,2);box(82,38+i*16,38-6*i,3,dark,1);
        }
        dot(141,67,23,gold);dot(141,67,19,dark);
        line(141,67,141,54,3,white);line(141,67,152,73,3,ice);star(38,41,6);
    } else if(kind==11) {
        box(47,33,110,58,cream,4);box(56,47,49,35,deep,3);box(111,47,36,44,dark,2);
        box(119,56,20,15,ice,2);box(50,14,104,8,dark,3);
        for(int i=0;i<8;++i) {
            const float a=42+i*15;
            const auto col=i%2?accent:cream;
            quad(a,37,a+8-i*2,20,a+21-i*2,20,a+15,37,col);dot(a+7.5f,37,7.5f,col);
        }
        line(67,71,78,58,3,mint);line(76,71,87,58,3,mint);star(175,67,6);
    } else {
        for(int i=0;i<31;++i) {
            const float t=3+std::abs(std::sin(i*.7f)*std::cos(i*.2f))*17;
            box(11+6*i,56-t,3,2*t,{.46f,.88f,.88f,.43f},1.5f);
        }
        auto band=[&](float radius,float thickness,Color color) {
            for(int i=0;i<32;++i) {
                const float a=i*3.14159f/32,b=(i+1)*3.14159f/32;
                line(102+radius*std::cos(a),54-radius*std::sin(a),
                     102+radius*std::cos(b),54-radius*std::sin(b),thickness,color);
            }
        };
        band(40,9,dark);band(41,4,cream);
        for(int i=0;i<2;++i) {
            box(56+i*70,49,22,35,accent,9);
            box(71+i*55,46,8,41,dark,4);
            box(60+i*80,55,4,17,gold,2);
        }
        dot(102,58,16,dark);quad(98,50,110,58,98,66,98,66,ice);
    }
}

void workshop_header(Canvas& c,const HudState& s, float x,float y,float w,const string& title,int back) {
    c.chevron(x+9,y+29,-1,s.menu.focus==back?accent:ice);
    c.text(x+30,y+38,25,title,white,Face::Bold);
    c.hit(Action::Back,back,x-5,y,160,58);
    c.rect(x,y+60,w,1,hair);
}

void my_works(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows) {
    const auto& v=*s.menu.works;
    const int n=int(rows.size()),focus=s.menu.focus;
    const bool wide=c.w>c.h*1.18f;
    const float scale=std::max((wide?834.f:449.f)/c.w,(wide?605.f:742.f)/c.h);
    c.w*=scale;c.h*=scale;
    const float w=std::min(c.w-46,wide?998.f:598.f),x=(c.w-w)/2;
    const float h=std::min(c.h-22,775.f),y=(c.h-h)/2;
    const float r=x+w;
    c.rect(0,0,c.w,c.h,{.01f,.024f,.04f,.78f});
    c.box(x-14,y-4,w+28,h+8,panel,15);
    workshop_header(c,s,x,y,w,"我的作品",n-1);
    c.text(r-81,y+37,15,fmt("共 %d 项",int(v.visible.size())),dim,Face::Body,1);
    c.box(r-70,y+7,70,45,focus==n-2?garage_selected:garage_slate,8);
    c.text(r-35,y+36,16,"刷新",focus==n-2?accent:ice,Face::Bold,.5f);
    c.hit(Action::WorkRefresh,n-2,r-70,y+7,70,45);
    const float split=wide?w*.32f:w*.43f;
    auto filter=[&](int i,float a,float b,float width,const string& label) {
        c.box(a,b,width,49,i==focus?garage_selected:garage_slate,8);
        const auto col=i==focus?accent:ice;
        c.chevron(a+19,b+24,-1,col);
        c.text(a+width*.5f,b+31,17,label,white,Face::Bold,.5f,width-64);
        c.chevron(a+width-19,b+24,1,col);
        if(v.loading) c.box(a,b,width,49,{.04f,.08f,.10f,.58f},8);
        else c.hit(rows[i].action,i,a,b,width,49);
    };
    const float top=y+75,bottom=y+h-76;
    filter(0,x,top,split,rows[0].name);
    filter(1,wide?x:x+split+9,wide?top+57:top,wide?split:w-split-9,rows[1].name);
    const float l=wide?x+split+22:x,rw=r-l,t=wide?top:top+64;
    const float pitch=std::min(98.f,(bottom-t)/WorkCollection::page_size);
    if(wide) {
        illustration(c,v.kind?v.kind==1?1:v.kind==2?0:v.kind-1:1,x,top+127,split,std::min(186.f,bottom-top-196));
        c.text(x,bottom-36,15,"只列出当前档案里的本机作品。",white,Face::Body,0,split);
        c.text(x,bottom-10,14,"切换筛选不会移动或删除原件。",dim,Face::Body,0,split);
    }
    if(v.loading || v.visible.empty()) {
        const float mid=(t+bottom)*.5f;
        c.text(l+rw*.5f,mid-8,22,v.loading?"正在读取本机作品":"没有符合条件的作品",white,Face::Bold,.5f,rw);
        c.text(l+rw*.5f,mid+25,16,v.loading?"可以先返回，读取会在后台继续":"切换筛选，或回工坊创作与导入",dim,Face::Body,.5f,rw);
    } else for(int i=0;v.at(i);++i) {
        const auto& item=*v.at(i);
        const bool on=focus==i+2,warning_row=!item.problem.empty();
        const float b=t+i*pitch,mid=b+(pitch-7)*.5f;
        c.box(l,b,rw,pitch-7,on?garage_selected:garage_slate,9);
        if(on) c.rect(l,b+11,3,pitch-29,accent);
        const float name=wide?l+106:l+14;
        c.text(wide?l+13:r-17,mid-6,15,WorkCollection::names[item.type],warning_row?warning:ice,Face::Bold,wide?0:1);
        c.text(name,mid-5,18,rows[i+2].name,white,Face::Bold,0,rw-(wide?149:112));
        c.text(name,mid+18,15,rows[i+2].detail,warning_row?warning:dim,Face::Body,0,rw-(wide?150:32));
        if(wide) c.chevron(r-19,mid,1,on?accent:dim);
        c.hit(Action::WorkOpen,i+2,l,b,rw,pitch-7);
    }
    if(!v.loading && v.pages()>1) {
        const float page_width=v.error.empty()?rw:std::min(rw*.42f,166.f);
        filter(n-3,r-page_width,bottom+13,page_width,v.error.empty()?fmt("第 %d 页，共 %d 页",v.page+1,v.pages()):fmt("%d/%d",v.page+1,v.pages()));
        if(!v.error.empty()) c.text(l,bottom+43,14,v.error,warning,Face::Bold,0,rw-page_width-9);
    }
    else c.text(l,bottom+39,15,!v.error.empty()?v.error:"选择作品进入管理页，跨图时先预览目的地",
                v.error.empty()?dim:warning,Face::Body,0,rw);
}

void map_shelf(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows) {
    const auto& m=s.menu;
    const bool wide=c.w>1.24f*c.h;
    const float scale=wide?std::max(906.f/c.w,586.f/c.h):std::max(430.f/c.w,865.f/c.h);
    c.w*=scale;c.h*=scale;
    const float w=std::min(c.w-46,wide?1040.f:560.f),x=(c.w-w)/2;
    const float h=std::min(c.h-24,wide?694.f:936.f),y=(c.h-h)/2,top=y+78;
    const float lw=wide?w*.475f:w,ah=wide?h-300:192,l=wide?x+lw+25:x;
    const float right=x+w,rw=right-l,ry=wide?top:top+ah+160;
    c.rect(0,0,c.w,c.h,{.008f,.017f,.032f,.8f});
    c.box(x-13,y-4,w+26,h+8,panel,16);
    const int n=int(rows.size())-1;
    workshop_header(c,s,x,y,w,"本机地图",n);
    c.text(right,y+38,16,m.transfer_busy?"正在处理文件":m.local_count,ice,Face::Bold,1,w-173);
    if(const auto* route=m.local_preview) {
        c.gradient(x,top,lw,ah,{.103f,.234f,.29f,1},garage_slate,10);
        for(float u=x+13;u<x+lw-10;u+=24)
            for(float v=top+12;v<top+ah-10;v+=24) c.disc(u,v,1,hair);
        CoursePlot plot(*route,x+32,top+25,lw-64,ah-75);
        plot.trace(c,7,ink,2);
        plot.trace(c,3.5f,ice);
        for(size_t i=0;i<route->gates.size();++i) {
            const auto& p=route->gates[i].pos;
            c.disc(plot.px(p),plot.py(p),i?4:6,i?white:accent);
        }
        c.text(x+13,top+ah-15,16,m.local_name,white,Face::Bold,0,lw-158);
        c.text(x+lw-13,top+ah-15,14,fmt("%d 道门    %d 处地标",int(route->gates.size()),m.local_sites),ice,Face::Body,1,139);
    } else illustration(c,1,x,top,lw,ah);
    const float b=top+ah+26,dy=wide?30:24;
    c.text(x,b,16,m.local_name.empty()?"从空白地图开始，或安装已有作品":m.local_version,ice,Face::Bold,0,lw);
    const char* steps[]={"导出离线 HTML 编辑器，新建或编辑副本。",
        "在桌面浏览器中打开 HTML，完成后导出 JSON。",
        "回到这里安装 JSON，选择修订再前往。"};
    for(int i=0;i<3;++i) {
        const float row=b+(i+1)*dy;
        c.disc(x+10,row-5,10,garage_selected);
        c.text(x+10,row,14,std::to_string(i+1),ice,Face::Bold,.5f);
        c.text(x+29,row,15,steps[i],white,Face::Body,0,lw-29);
    }
    c.text(x,b+4*dy+3,14,"编辑副本不改原稿。场景需在布置页单独导出。",dim,Face::Body,0,lw);
    const float pitch=std::min(66.f,(y+h-56-ry)/n);
    for(int i=0;i<n;++i) {
        const auto& row=rows[i];
        const float t=ry+pitch*i,mid=t+pitch*.5f-3;
        const bool on=m.focus==i,erase=row.action==Action::MapDelete,cycle=row.action==Action::MapCycle;
        c.box(l,t,rw,pitch-6,on?garage_selected:garage_slate,9);
        if(on) c.rect(l,t+9,3,pitch-24,accent);
        c.text(l+14,mid+6,17,row.name,erase?warning:white,Face::Bold,0,rw*.49f);
        c.text(right-(cycle?41:15),mid+6,15,row.detail,on?ice:dim,Face::Body,1,rw*.45f);
        if(cycle) {
            c.chevron(l+rw*.32f,mid,-1,ice);
            c.chevron(right-18,mid,1,ice);
        }
        c.hit(row.action,i,l,t,rw,pitch-5);
    }
    if(n==2) c.text(l,ry+pitch*2+24,16,"安装后可预览路线、骑行、编辑副本和导出原稿。",dim,Face::Body,0,rw);
    if(m.local_delete) c.text(x,y+h-20,16,"将删除 "+m.local_name+" 的此修订，骑行纪录保留",warning,Face::Bold,0,w);
}
}

void draw_work_art(Canvas& c,int kind,float x,float y,float w,float h) {
    illustration(c,kind,x,y,w,h);
}

void draw_creation(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows) {
    if(s.menu.section==SettingsPage::Works) return my_works(c,s,rows);
    if(s.menu.section==SettingsPage::Library) return map_shelf(c,s,rows);
    const bool home=s.menu.section==SettingsPage::Create;
    const bool wide=c.w>1.24f*c.h;
    const int cols=wide?3:2;
    const float scale=wide?std::max(890.f/c.w,556.f/c.h):std::max(426.f/c.w,764.f/c.h);
    c.w*=scale;c.h*=scale;
    const float w=std::min(c.w-42,wide?1110.f:620.f),x=(c.w-w)/2;
    const float h=std::min(c.h-20,wide?682.f:875.f), y=(c.h-h)/2;
    c.rect(0,0,c.w,c.h,{.008f,.022f,.038f,.81f});
    c.box(x-14,y-4,w+28,h+8,panel,15);
    workshop_header(c,s,x,y,w,home?"创作工坊":"路线创作",home?7:3);
    if(home) {
        const float stride=(w+12)/cols, step=(h-106)/(6/cols);
        const float cw=stride-12,ch=step-12,ah=ch-(wide?74:68);
        c.box(x+w-133,y+6,133,45,s.menu.focus==6?accent:garage_selected,8);
        c.text(x+w-66,y+35,18,"我的作品",s.menu.focus==6?ink:ice,Face::Bold,.5f);
        c.hit(Action::Works,6,x+w-133,y+6,133,45);
        for(int i=0;i<6;++i) {
            const bool on=s.menu.focus==i;
            const float a=x+i%cols*stride,b=y+77+i/cols*step;
            c.box(a,b,cw,ch,on?garage_selected:garage_slate,11);
            illustration(c,i,a+4,b+4,cw-8,ah);
            if(on) c.box(a,b+ah+14,4,ch-ah-24,accent,2);
            c.text(a+14,b+ah+32,wide?21:19,rows[i].name,white,Face::Bold,0,cw-42);
            c.text(a+14,b+ch-13,wide?16:14,rows[i].detail,on?ice:dim,Face::Body,0,cw-22);
            c.chevron(a+cw-17,b+ah+25,1,on?accent:ice);
            c.hit(rows[i].action,i,a,b,cw,ch);
        }
        c.text(x,y+h-11,15,"作品保存在本机，导出后可自行分享",dim,Face::Body,0,w);
    } else {
        const float art=wide?w*.41f:w, top=y+79, ah=wide?h-143:std::min(h*.29f,220.f);
        illustration(c,0,x,top,art,ah);
        const float l=wide?x+art+22:x,rw=x+w-l,ry=wide?top:top+ah+12;
        const float step=(y+h-59-ry)/3;
        const char* hints[]={"至少设两道门，间隔 10 米以上。可仅保存或保存并挑战。",
            s.race.workshop_available?"沿路网选点，保存后回到路线列表，可稍后再挑战。":"当前地图没有绘制路网，仍可在实骑中设门。",
            "查看本图路线。编辑绘制路线的副本时，原作和纪录都会保留。"};
        for(int i=0;i<3;++i) {
            const auto b=ry+step*i;
            const bool on=s.menu.focus==i, able=i!=1 || s.race.workshop_available;
            c.box(l,b,rw,step-9,on?garage_selected:garage_slate,10);
            if(on) c.rect(l,b+12,4,step-33,accent);
            c.text(l+16,b+30,20,rows[i].name,able?white:dim,Face::Bold);
            if(!i && !s.input.touch_ui && !s.input.controller) keycap(c,l+rw-18,b+23,s.shortcut("C"));
            else if(able) c.chevron(l+rw-23,b+23,1,ice);
            else c.text(l+rw-15,b+29,15,"不可用",warning,Face::Bold,1);
            std::string_view text=hints[i];
            float line=b+57;
            while(!text.empty()) {
                auto first=text;
                float width=0;
                while(!text.empty() && width<rw-51) width+=ride_advance(next_character(text),Face::Body)*16;
                c.text(l+16,line,16,first.substr(0,first.size()-text.size()),dim,Face::Body,0,rw-30);
                line+=21;
            }
            c.hit(rows[i].action,i,l,b,rw,step-9);
        }
        if(s.ride.toast_text.empty()) c.text(x,y+h-22,15,"实骑设门沿用当前方向，第一道门是起点。",dim,Face::Body,0,w);
    }
}
} // namespace forzero::hud
