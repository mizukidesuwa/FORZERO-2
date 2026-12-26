#include "render/hud_canvas.hpp"
#include <algorithm>
#include <array>

namespace forzero {
namespace {
using A=UiAction;
struct Chapter {
    std::string_view name,title,button;
    A target;
    int image;
    std::array<std::string_view,3> steps;
};
// The button and input handler consult this one table. No link starts a
// race, loads a map, connects to a room or replaces an active loadout.
constexpr Chapter guide[]{
    {"基础操作","第一次上路","操控与驾驶",A::Controls,0,
        {"下坡前先减速，入弯后慢慢松刹，出弯再加速。","倒车先停稳，松开刹车再长按。","操控页能改驾驶模式、按键、转向侧和控件尺寸。"}},
    {"地图旅行","从看地图到出发","选择地图",A::Maps,1,
        {"打开大地图，选中地点，设为目的地开始导航。","切换地图时先看实景或路网，确认前不会离开。","切图会清空近期倒回和练习选段，加载时可取消。"}},
    {"探索成就","顺着道路收集足迹","打开探索",A::Explore,4,
        {"自由骑行时沿同一方向连续骑过路段即可发现。","正反向分开记录，筛选未发现路段后可导航到入口。","从主菜单或手机进入成就，查看徽章和解锁条件。"}},
    {"赛事活动","从热身到挑战","赛事中心",A::Routes,16,
        {"选路线、方向、圈数和配装，确认后再发车。","骑行活动提供车队赛、影子追捕、闪送和保速。","保速从首门算起，低于目标仍计时，可完赛再试。"}},
    {"车库改装","先看差值，再试骑","进入车库",A::Garage,20,
        {"切换车型，预选配件看差值，确认装上才换实车。","骑过一段路后可用相同选段试骑，对比前后成绩。","调校会立即生效。想保留当前配装，先另存一份。"}},
    {"友人对战","一起骑或交换挑战单","友人对战",A::Community,6,
        {"局域网建房先选择网卡，访客粘贴邀请并预览。","房主要在好友加入前决定单场保速，改后重发邀请。","预算挑战可离线自赛，导出挑战单或本单成绩。"}},
    {"创作工坊","做一条自己的赛道","创作工坊",A::Create,17,
        {"进入路线创作，选实骑设门，或在有路网的地图绘制。","实骑时相邻两道门至少相隔 10 米，可只保存不发车。","在我的作品按类型和地图查找，再进入对应管理页。"}},
    {"练习回放","重练刚骑过的弯","练习与回放",A::RideTools,3,
        {"先自由骑一段路，打开区间练习，拖动两端选段。","预览后开练，短暂回放后接管。练习不计正式成绩。","结束练习回到选段前。回放目录可查看已保存的骑行。"}},
    {"骑行环境","从清晨骑到深夜","骑行环境",A::Environment,7,
        {"拖动时间轴预览，松手应用，滑出取消。","调整会清空倒回和选段。分时班次按新时段发车。","关闭道路车流会暂停相关事件，来车提示可单独关。"}}
};
constexpr Chapter updates[]{
    {"本版内容","自由探索和保速挑战","玩法指南",A::Guide,0,
        {"本版加入双向探索、保速挑战和分时通勤。","场所布景等六项效果可分别开启，默认关闭。","以下各页介绍当前开发版的未发布改动。"}},
    {"实景旅行","出发前先看看目的地","选择地图",A::Maps,2,
        {"八张官方地图都有离线实拍，玩家图可预览路网。","点选地点先预览，确认后才加载，途中可以取消。","武理远处高楼保留窗格，管理学院楼去掉重复招牌。"}},
    {"探索成就","每张地图都有一枚纪念章","查看成就",A::Honors,4,
        {"探索和成就可从主菜单、手机分别进入。","按地图和骑行方向收集足迹，点亮成长纪念章。","手机新增骑行记录，查看里程、移动时间和到访地图。"}},
    {"赛事拱门","认准蓝白立柱和棋盘格","赛事中心",A::Routes,16,
        {"起点用青绿，终点用金色。判定和计时沿用原规则。","赛事中心可进车库，选骑行活动，或开始保速挑战。","车队赛可调人数，保速挑战移到骑行活动第四页。"}},
    {"友人对战","把比赛条件带进房间","友人对战",A::Community,1,
        {"建房前选网卡，加入前预览邀请和临时地图。","房主可从房间直接进入赛事中心选线。","预算挑战可导入和另存，导出前核对本单成绩。"}},
    {"整车展示","换个角度看车","进入车库",A::Garage,20,
        {"装车和涂装时可旋转、放大、平移，或只看整车。","预选、组装草稿与实车分开，试骑受限时可查原因。","皮肤可在三维预览中定格，和原稿对照。"}},
    {"我的作品","把创作放到一起","创作工坊",A::Create,18,
        {"路线、地图、场景、剧情、皮肤和声音共用工坊入口。","我的作品支持按类型和地图筛选，跨图先看目的地。","实骑设门可只保存，布置时会提示未保存的修改。"}},
    {"声音管理","听听骑行中的细节","进入声音",A::Sounds,21,
        {"高速风声更柔和，踩踏与滑行能听见不同的传动声。","带刹过弯可听轮胎摩擦，雨天经过水坑有溅水声。","十二项音效共用管理页，替换或移除会保留旧副本。"}},
    {"画面与车流","看清道路上的变化","显示与画质",A::Graphics,13,
        {"同一辆车远近外观连贯，普通车近处可看轮毂转动。","机动车灯面随昼夜变化，减速时刹车灯变亮。","画质页可切换实拍示例，并查看选择是否生效。"}}
};
static_assert(std::size(guide)==guide_chapters && std::size(updates)==guide_chapters);
const Chapter& chapter(SettingsPage page,int topic) {
    return (page==SettingsPage::About?updates:guide)[std::clamp(topic,0,guide_chapters-1)];
}
}
UiAction guide_target(SettingsPage page,int topic) { return chapter(page,topic).target; }

namespace hud {
namespace {
struct KeyHint {std::string text,key;};
void controls_strip(Canvas& c,const HudState& s,int topic,float x,float y,float w) {
    const bool pad=s.input.controller;
    const bool moto=s.ride.vehicle==VehicleId::Trail;
    constexpr const char* touch[]{
        "按住方向键横滑微调，也可以切换成摇杆",
        "点小地图看全图，再点切换地图",
        "点未发现路段，选择入口并导航",
        "自行车至少 10 km/h，摩托车至少 20 km/h",
        "点整车展示，拖动旋转，可切换平移",
        "主菜单内选友人对战，再选实时联机或预算挑战",
        "实骑设门时打开菜单，可放门、撤销或保存路线",
        "拖动起点和终点，点预览检查选段",
        "点清晨、正午、黄昏或深夜，小时和分钟可精调"};
    if(s.input.touch_ui || topic==3 || (pad && topic==5)) {
        const auto label=topic==0 && s.input.touch_joystick?"摇杆左右转向，上下控速":touch[topic];
        c.text(x+w*.5f,y+5,15,label,ice,Face::Bold,.5f,w-14);
        return;
    }
    const auto keys=[&](std::string key,std::string fallback={}){return s.shortcut(key,fallback);};
    std::array<KeyHint,3> hints;
    switch(topic) {
    case 0:
        hints={KeyHint{"加速",pad?"RT":keys("W")},{"刹车",pad?"LT":keys("S")},{moto?"增压":"冲刺",pad?"A":"Shift"}};break;
    case 1:
        if(pad) hints={KeyHint{"地图内换图","View"},{"确认前往","A"},{}};
        else hints={KeyHint{"地图","M"},{"切换地图","T"},{"确认","Enter"}};
        break;
    case 2:
        hints={KeyHint{"筛选",pad?"Y":"Tab"},{"选路","上下键"},{"导航",pad?"Start":"N"}};
        break;
    case 4: hints={KeyHint{"整车展示",pad?"按右摇杆":"V"},{"复位",pad?"Y":"R"},{"纯展示",pad?"A":"Space"}};break;
    case 5: hints={KeyHint{"实时联机","F4"},{"预算挑战","Q"},{}};break;
    case 6: hints={KeyHint{"放门",pad?keys("方向键上"):"C"},{"撤销",pad?keys("方向键下"):"Shift+C"},{}};break;
    case 7: hints={KeyHint{"倒回",pad?keys("按左摇杆","左面键"):keys("Z")},{"区间练习",pad?keys("按右摇杆","未绑定"):keys("F3")},{}};
        if(!pad && w>460) hints[2]={"回放","F2"};
        break;
    case 8: hints={KeyHint{"快捷时刻",pad?"肩键":"Tab"},{"精调","左右键"},{}};break;
    default:return;
    }
    const int count=hints[2].text.empty()?2:3;
    const float cell=w/count;
    for(int i=0;i<count;++i) {
        const float l=x+cell*i;
        const auto& hint=hints[i];
        const float cap=std::clamp(14+c.measure(hint.key,13,Face::Bold),25.f,80.f);
        c.text(l+6,y+5,15,hint.text,white,Face::Body,0,cell-cap-17);
        keycap(c,l+cell-6,y,hint.key,ice);
    }
}
}

void draw_guide_book(Canvas& c,const HudState& s) {
    const auto& m=s.menu;
    const bool wide=c.w>=744,about=m.section==SettingsPage::About;
    const int topic=std::clamp(m.focus,0,guide_chapters-1);
    const auto& page=chapter(m.section,topic);
    const float w=std::min(c.w,1040.f),h=std::min(c.h,860.f),x=(c.w-w)/2,y=(c.h-h)/2;
    const float pad=wide?25:14,l=x+pad,r=x+w-pad,top=y+(wide?82:68),bottom=y+h-50;
    c.rect(0,0,c.w,c.h,{.015f,.025f,.050f,.56f});
    c.box(x,y,w,h,ink,wide?14.f:0.f);
    c.gradient(x,y,w,132,{.14f,.24f,.28f,.77f},{.09f,.12f,.15f,0},wide?14:0);
    const float mid=(top+y)/2;
    c.stroke(l+4,mid+11,l+9,mid-12,6,accent);
    c.text(l+24,mid+9,wide?27:23,about?"版本更新":"骑行指南",white,Face::Bold);
    if(about) c.text(r-94,mid+6,15,m.release,ice,Face::Bold,1,w-2*pad-226);
    else if(wide) c.text(r-117,mid+6,15,"离线操作与帮助",dim,Face::Body,1);
    c.box(r-82,mid-21,82,42,garage_slate,8);
    c.chevron(r-65,mid,-1,ice);
    c.text(r-33,mid+6,16,"返回",white,Face::Bold,.5f);
    c.hit(A::Back,topic,r-82,mid-23,82,46);
    const float tw=wide?std::min(273.f,(w-pad*2)*.31f):(r-l-12)/3;
    const float th=wide?std::min(73.f,(bottom-top)/guide_chapters):std::clamp((h-489)/3,43.f,54.f);
    for(int i=0;i<guide_chapters;++i) {
        const bool sel=i==topic;
        const float X=l+(wide?0:(tw+6)*(i%3)),Y=top+th*(wide?i:i/3);
        c.box(X,Y,tw,th-5,sel?garage_selected:garage_slate,8);
        if(wide) {
            c.text(X+16,Y+th*.5f+3,16,fmt("%02d",i+1),sel?warning:ice,Face::Sport);
            c.text(X+57,Y+th*.5f+4,18,chapter(m.section,i).name,white,Face::Bold,0,tw-84);
            if(sel) c.chevron(X+tw-20,Y+th*.5f-2,1,warning);
        } else c.text(X+tw*.5f,Y+th*.5f+3,16,chapter(m.section,i).name,sel?ice:white,Face::Bold,.5f,tw-13);
        if(sel) c.box(X,Y+th*.21f,4,th*.51f,accent,2);
        c.hit(A::GuideTopic,i,X,Y,tw,th-2);
    }
    const float X=wide?l+tw+24:l,Y=wide?top:top+3*th+6,W=r-X;
    const float base=bottom-49;
    const float ph=std::min(W*.56f,base-Y-(wide?229.f:198.f));
    if(page.image>=16) draw_work_art(c,page.image-16,X,Y,W,ph);
    else if(m.photos) c.photo(page.image,X,Y,W,ph);
    else {
        c.gradient(X,Y,W,ph,garage_selected,garage_slate,10);
        icon(c,page.target,X+W*.5f,Y+ph*.36f,ice,2);
    }
    const auto caption=about?(topic==0?"已发布":"开发版    未发布"):page.name;
    const float cw=c.measure(caption,14,Face::Bold)+25;
    c.box(X+11,Y+11,cw,28,ink,6);
    c.text(X+11+cw*.5f,Y+31,14,caption,ice,Face::Bold,.5f);
    c.gradient(X,Y+ph-65,W,65,{.01f,.02f,.04f,0},{.01f,.02f,.04f,.89f});
    c.text(X+14,Y+ph-14,wide?25:21,page.title,white,Face::Bold,0,W-28);
    const float step=(base-50-Y-ph)/3;
    for(int i=0;i<3;++i) {
        const float midline=Y+ph+(i+.5f)*step;
        c.disc(X+14,midline,11,garage_selected);
        c.text(X+14,midline+5,14,std::to_string(i+1),ice,Face::Bold,.5f);
        c.text(X+37,midline+6,wide?18:16,page.steps[i],white,Face::Body,0,W-39);
        if(i<2) c.rect(X+37,midline+step*.5f,W-37,1,hair);
    }
    if(!about) controls_strip(c,s,topic,X,base-25,W);
    else c.text(X+4,base-18,15,topic?"开发中的改动尚未打包发布":"已安装    "+m.release,dim,Face::Body,0,W-8);
    const bool keylist=!about && topic==0,available=m.chapter_lock.empty();
    float left=X;
    if(keylist) {
        const float kw=std::min(W*.43f,196.f);
        c.box(X,base,kw,49,garage_slate,8);
        const bool show_key=!s.input.touch_ui && kw>=140;
        c.text(X+(kw-(show_key?46:0))*.5f,base+31,16,"按键速查",white,Face::Bold,.5f);
        if(show_key) keycap(c,X+kw-8,base+24,s.input.controller?"X":"Space");
        c.hit(A::Shortcuts,topic,X,base,kw,49);
        left+=kw+10;
    }
    c.box(left,base,r-left,49,available?accent:garage_slate,9);
    c.text((left+r)*.5f,base+31,18,available?page.button:m.chapter_lock,available?ink:dim,Face::Bold,.5f,r-left-40);
    if(available) c.chevron(r-21,base+24,1,ink);
    c.hit(A::GuideVisit,topic,left,base,r-left,49);
    if(!s.ride.toast_text.empty()) return;
    c.text(l,y+h-19,14,s.input.touch_ui?"轻触主题查看说明":s.input.controller?"方向键选页    A 前往    B 返回":"方向键选页    回车前往    Esc 返回",dim,Face::Body,0,r-l-66);
    c.text(r,y+h-19,14,fmt("第 %d 页",topic+1),ice,Face::Bold,1);
}
} // namespace hud
} // namespace forzero
