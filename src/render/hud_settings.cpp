#include "render/hud_canvas.hpp"

#include <algorithm>
#include <cmath>

namespace forzero::hud {
namespace {
const char* on_off(bool on) { return on?"开启":"关闭"; }

struct EffectNote {
    std::string_view detail, suggestion;
    int sample=-1;
    std::string_view location{};
};
EffectNote explain(Action action) {
    switch(action) {
    case Action::Quality: return {"自动档会根据骑行时的帧耗调整画质和比例。","切换档位会保留六项独立效果的选择。"};
    case Action::Fsr: return {"超高质量保留更多细节，性能档降低渲染负担。","自定义可调渲染比例，锐化在高级画质中设置。"};
    case Action::FsrAlgorithm: return {"FSR 1 放大单帧，FSR 3.1 结合前后帧细节。","选择算法后，在 FSR 档位中开启。"};
    case Action::PerformanceExport: return {"导出本次骑行的性能记录，只在本机保存。","切换帧生成前后各骑一段，再导出同一份 CSV。"};
    case Action::FrameGeneration: return {"骑行时在两帧之间生成一帧，可独立于超分开启。","建议稳定 60 帧后使用，可能增加延迟和拖影。"};
    case Action::FsrSharpness: return {"仅在 FSR 生效时使用，设为 0% 可关闭锐化。","高速骑行时若护栏或轮辐闪烁，可降低锐化。"};
    case Action::RenderScale: return {"只改变场景分辨率，文字保持清晰。","调整固定档的比例会切到 FSR 自定义。"};
    case Action::FrameLimit: return {"限制每秒绘制的画面数，最高跟随屏幕刷新率。","降低上限可以节约电量，减少发热。"};
    case Action::Fullscreen: return {"在全屏与窗口之间切换。","恢复默认画质不会改变窗口状态。"};
    case Action::ShowFps: return {"骑行时显示实时帧率。","可在同一路段比较调整画质前后的流畅度。"};
    case Action::AirMotes: return {"在近处绘制随风飘动的微粒。","不影响天气、风力或驾驶。"};
    case Action::Developer: return {"显示帧耗、内存和场景绘制信息。","日常骑行可单独开启显示帧率。"};
    case Action::ResetGraphics: return {"重置三个页面的画质选择和性能显示。","窗口、声音、操控与骑行环境都将保留。"};
    case Action::Fxaa: return {"平滑车架、路缘和建筑轮廓的锯齿。","低档节省采样，高档和极致更细致地处理边缘。"};
    case Action::Shadows: return {"调整近处和远处阴影的分辨率。","看阳光下树枝和车轮的影子。"};
    case Action::Reflections: return {"改变水面反射的清晰度与刷新频率。","沿水岸骑行，留意岸边建筑的倒影。"};
    case Action::Occlusion: return {"为相邻表面和角落补上细小暗部。","留意墙根和栏杆脚下的层次。"};
    case Action::VolumeLight: return {"用光照网格表现环境中的反弹光。","关闭后，方向间接光的选择会保留但暂停生效。"};
    case Action::Bloom: return {"让高亮区域向周围散开柔光。","夜间观察灯光附近的亮边。"};
    case Action::Scenery: return {"调整远处装饰物逐渐淡出的距离。","沿长直道观察前方景物的出现位置。"};
    case Action::SkyLighting: return {"云量影响天光，云影从山坡和路面经过。","看远山和坝面的明暗。",0,"大潭水坝    多云    15:30"};
    case Action::SurfaceResponse: return {"加强材质差异和物件落地处的阴影。","看雨中的路面和建筑底部。",2,"布卢姆斯伯里    雨天    12:45"};
    case Action::MotionFilter: return {"减轻骑行时远处细密纹理的闪烁。","匀速沿栅栏骑行，开关对比远处细线和路纹。"};
    case Action::Temporal: return {"结合连续帧，减少移动时轮廓的抖动。","缓慢转动视角，对比树梢和细杆的边缘。"};
    case Action::PlaceDressing: return {"在有合适位置的地图补充街边物件。","留意人行道旁的细节。",4,"武理南湖    街景    10:00"};
    case Action::TransferLighting: return {"结合预计算的遮挡方向，细化间接光。","开启高级画质中的间接光照后使用。",6,"武理南湖    天光开启    16:10"};
    default: return {"操作即时生效。","选中项目查看说明。"};
    }
}

// Only the six independent choices can survive a change of preset with
// a different effective state. Keep a saved preference visible if blocked.
struct Applied { bool active; std::string_view reason; };
Applied applied(const HudMenu& m,Action a) {
    const auto& r=m.actual_graphics;
    switch(a) {
    case Action::SkyLighting: return {r.sky_lighting,{}};
    case Action::SurfaceResponse: return {r.surface_response,{}};
    case Action::MotionFilter:
        if(m.fsr31_active) return {false,"FSR 3.1 生效时暂停运动细节过滤"};
        return {r.motion_filter,{}};
    case Action::Temporal: return {r.temporal && m.temporal_available && m.temporal_reason.empty(),m.temporal_reason};
    case Action::PlaceDressing: return {m.graphics.place_dressing && m.place_reason.empty(),m.place_reason};
    case Action::TransferLighting: return {r.transfer_lighting && m.transfer_active && m.transfer_reason.empty(),m.transfer_reason};
    default: return {false,{}};
    }
}

void settings_home(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows,
                   float x,float top,float width,float height,bool wide) {
    const float left=wide?width*.50f:width;
    const float space=wide?height:height-157;
    const float pitch=space/8;
    for(int i=0;i<8;++i) {
        const auto& r=rows[i];
        const float y=top+i*pitch,mid=y+pitch*.5f;
        const bool selected=i==s.menu.focus;
        if(selected) {
            c.box(x,y+2,left,pitch-4,garage_selected,9);
            c.box(x,mid-12,4,24,accent,2);
        } else c.rect(x+47,y+pitch-1,left-60,1,hair);
        icon(c,r.action,x+25,mid,selected?warning:ice,1.08f);
        c.text(x+50,mid+6,18,r.name,white,Face::Bold,0,left*.52f-49);
        c.text(x+left-35,mid+5,14,r.detail,selected?ice:dim,Face::Body,1,left*.48f-38);
        c.chevron(x+left-16,mid,1,selected?warning:dim);
        c.hit(r.action,i,x,y,left,pitch);
    }
    float rx=wide?x+left+26:x, rw=x+width-rx;
    float qy=top+height-(wide?199:153);
    if(wide) {
        const float ph=qy-top-9;
        c.gradient(rx,top,rw,ph,garage_selected,garage_slate);
        icon(c,Action::CityMapOpen,rx+rw*.5f,top+ph*.36f,ice,2.6f);
        c.gradient(rx,top+ph-106,rw,106,{.02f,.04f,.07f,0},ink);
        c.text(rx+15,top+ph-39,22,s.ride.map_label,white,Face::Bold,0,rw-30);
        c.text(rx+15,top+ph-14,15,"当前    "+s.env.clock_label+"    "+weather_text(s)+"    "+mode_text(s)+"模式",white,Face::Body,0,rw-30);
    }
    c.text(rx+3,qy+24,15,"常用设置",ice,Face::Bold);
    const float qw=(rw-10)/2, qh=(top+height-qy-34)/2;
    for(int i=8;i<12;++i) {
        const float X=rx+i%2*(qw+10),Y=qy+34+(i-8)/2*qh;
        const bool sel=i==s.menu.focus;
        c.box(X,Y,qw,qh-6,sel?garage_selected:garage_slate,8);
        if(sel) c.box(X,Y+10,4,qh-26,accent,2);
        c.text(X+13,Y+qh*.5f-4,16,rows[i].name,white,Face::Bold,0,qw-38);
        c.text(X+13,Y+qh*.5f+15,14,rows[i].detail,sel?warning:ice,Face::Body,0,qw-38);
        if(i<10) c.chevron(X+qw-15,Y+qh*.5f-3,1,dim);
        c.hit(rows[i].action,i,X,Y,qw,qh-4);
    }
}

void option_help(Canvas& c,const HudState& s,const MenuEntry& row,float x,float y,float w,float h) {
    const auto& m=s.menu;
    auto note=explain(row.action);
    const bool selected31=m.graphics.fsr_algorithm==FsrAlgorithm::Fsr31;
    if(row.action==Action::FrameGeneration && !m.generation_available) {
        note={"当前版本或设备无法使用帧生成。","继续显示原始帧，超分选项不受影响。"};
    } else if(row.action==Action::FrameGeneration && m.generation_caution) {
        note={"骑行时在两帧之间生成一帧。","可独立于超分开启。"};
    } else if((row.action==Action::FsrAlgorithm || (row.action==Action::Fsr && selected31)) && !m.fsr31_available) {
        note={"当前版本或设备无法使用 FSR 3.1。",m.fsr_available?
              "放大时改用 FSR 1，100% 比例保持原生。":"可手动调整渲染比例，使用普通缩放。"};
    } else if(row.action==Action::Fsr && !selected31 && !m.fsr_available) {
        note={"当前设备无法使用 FSR 1，已使用普通缩放。","可关闭 FSR 并手动调整渲染比例。"};
    } else if((row.action==Action::FsrAlgorithm || row.action==Action::Fsr) && selected31 &&
              m.graphics.fsr!=FsrMode::Off) {
        note={"FSR 3.1 接管抗锯齿和时域稳定。","自定义比例达到 100% 时启用原生抗锯齿。"};
    } else if(row.action==Action::Fsr && m.graphics.fsr==FsrMode::Custom) {
        note.detail=m.actual_graphics.scale==100?"当前为原生比例，降低渲染比例可启用超分。":"按当前渲染比例放大画面，仪表保持清晰。";
        note.suggestion="自动画质会在比例上限内调节，锐化在高级画质中设置。";
    }
    if(row.action==Action::Quality && fsr_ratio(m.graphics.fsr))
        note.detail="使用 FSR 固定档时，自动画质只调节特效。";
    if(row.action==Action::Fxaa && m.fsr31_active)
        note={"FSR 3.1 正在处理抗锯齿。","停用 FSR 3.1 后恢复这里的设置。"};
    if(row.action==Action::RenderScale && !fsr_ratio(m.graphics.fsr))
        note.suggestion="自动档使用这个比例作为上限。";
    const bool optional=m.graphics_tab==2 && row.action!=Action::Back;
    const auto actual=applied(m,row.action);
    const bool blocked=!actual.reason.empty() && (row.detail=="开启" || row.action==Action::Temporal);
    const bool compact=h<236;
    const bool compare=note.sample>=0 && m.photos;
    const float header=compact?29.f:40.f;
    c.box(x,y,w,h,garage_worktop,10);
    x+=13; w-=26;
    c.text(x,y+header-7,compact?17:21,row.name,white,Face::Bold,0,w*.54f);
    if(optional) {
        c.text(x+w,y+header-8,14,"选择 "+row.detail+(actual.active?"    已生效":row.detail=="关闭"?"    未开启":"    未生效"),
               blocked?warning:ice,Face::Bold,1,w*.46f);
    } else c.text(x+w,y+header-7,17,row.detail,ice,Face::Bold,1,w*.43f);
    const float step=compact?19.f:24.f;
    c.text(x,y+header+step-3,15,note.detail,white,Face::Body,0,w);
    c.text(x,y+header+2*step-3,15,blocked?actual.reason:note.suggestion,blocked?warning:dim,Face::Body,0,w);
    const float pre=y+header+step*2+(compact?5:12);
    if(compare) {
        const float ph=std::min(w*9/16,y+h-pre-10);
        if(ph>40) {
            const float pw=std::min(w,ph*2.28f),left=x+(w-pw)*.5f;
            c.photo(note.sample+int(m.compare_after),left,pre,pw,ph);
            c.box(left+6,pre+6,std::min(104.f,pw-12),25,ink,5);
            c.text(left+14,pre+24,14,m.compare_after?"示例    已开启":"示例    已关闭",m.compare_after?ice:white,Face::Bold,0,pw-26);
            const auto hint=m.compare_after?"查看关闭效果":"查看开启效果";
            if(y+h-pre-ph>62) {
                c.text(x,pre+ph+25,14,note.location,dim,Face::Body,0,w-150);
                c.box(x+w-141,pre+ph+8,141,42,garage_selected,7);
                c.text(x+w-70,pre+ph+35,16,hint,ice,Face::Bold,.5f);
                c.hit(Action::CompareEffect,m.focus,x,pre,w,ph+50);
            } else {
                c.box(left+pw-110,pre+ph-33,104,28,ink,5);
                c.text(left+pw-58,pre+ph-14,14,hint,ice,Face::Bold,.5f);
                c.hit(Action::CompareEffect,m.focus,left,pre,pw,ph);
            }
        }
    } else if(note.sample>=0 && !m.photos && h>138) {
        c.text(x,pre+20,14,"对比图暂不可用",dim);
    }
}

void graphics_page(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows,
                   float x,float top,float width,float height,bool wide) {
    const auto& m=s.menu;
    const bool diagnostic=m.graphics_tab==0;
    const int n=int(rows.size())-1-int(diagnostic);
    if(diagnostic) {
        const float w=std::clamp(width-(width<410?244.f:268.f),84.f,194.f),h=wide?70.f:50.f;
        const float a=x+width-110-w,b=top*.5f-h*.5f;
        c.box(a,b,w,h,m.focus==n?accent:garage_selected,9);
        c.text(a+w*.5f,b+h*.5f+7,20,rows[n].name,m.focus==n?ink:ice,Face::Bold,.5f,w-8);
        c.hit(Action::PerformanceExport,n,a,b,w,h);
    }
    const float tabs=wide?56:48;
    const float tw=(width-12)/3;
    constexpr const char* titles[]{"基础画质","高级画质","独立效果"};
    for(int i=0;i<3;++i) {
        const float X=x+i*(tw+6);
        const bool selected=i==m.graphics_tab;
        c.box(X,top,tw,tabs-8,selected?garage_selected:garage_slate,8);
        c.text(X+tw*.5f,top+tabs*.5f+2,17,titles[i],selected?ice:white,Face::Bold,.5f);
        if(selected) c.rect(X+tw*.27f,top+tabs-11,tw*.46f,3,ice);
        c.hit(Action::GraphicsTab,i,X,top,tw,tabs-5);
    }
    const auto report=fmt("实际  %s    %d%%    %d × %d",graphics_labels[int(m.actual_graphics.quality)],
                          m.actual_graphics.scale,m.world_width,m.world_height);
    c.text(x+4,top+tabs+18,15,report,ice,Face::Bold,0,width-88);
    c.text(x+width-5,top+tabs+18,16,m.frame_rate>0?fmt("%d FPS",m.frame_rate):"— FPS",white,Face::Bold,1,83);
    const float body=top+tabs+31,space=height-tabs-31;
    // Use the space next to the options for larger touch targets in landscape.
    const bool split=s.input.touch_ui && diagnostic && width>=850 && n==11;
    const float left=split?(width-20)*.5f:wide?std::min(width*.48f,435.f):width;
    const float pitch=split?std::min(space/6,(space-82)/5):
        wide?std::min(66.f,space/n):std::min(58.f,(space-(m.graphics_tab==2?157.f:99.f))/n);
    for(int i=0;i<n;++i) {
        const auto& row=rows[i];
        const float a=x+(split && i>=6?left+20:0);
        const float y=body+(split?i%6:i)*pitch,mid=y+pitch/2;
        const bool focus=i==m.focus;
        const auto fg=focus?warning:ice;
        if(focus) {
            c.box(a,y+1,left,pitch-2,{.255f,.171f,.132f,1},8);
            c.box(a,mid-11,4,22,accent,2);
        } else c.rect(a+10,y+pitch-1,left-20,1,hair);
        const bool adjust=menu_adjustable(row.action);
        const bool reset=row.action==Action::ResetGraphics;
        const float rx=a+left;
        const float box=std::min(split?52.f:37.f,pitch-6);
        const float range=adjust?std::min(left*.55f,split?248.f:182.f):reset?90.f:split?97.f:73.f;
        const bool caution=row.action==Action::FrameGeneration && m.generation_caution && m.generation_available;
        const float label=left-range-18;
        if(caution && pitch>=44) {
            c.text(a+14,mid-2,split?21:16,row.name,white,Face::Bold,0,label);
            c.text(a+14,mid+(split?19:16),split?17:14,"部分设备支持可能不佳",warning,Face::Body,0,label);
        } else {
            c.text(a+14,mid+(split?8:6),split?22:17,caution?"FSR 帧生成 · 部分设备支持可能不佳":row.name,
                   white,Face::Bold,0,label);
        }
        c.hit(Action::GraphicsFocus,i,a,y,left-range,pitch);
        if(adjust) {
            for(int k:{0,1}) {
                const float half=split?34.f:22.f;
                const float center=rx-(k?half+1:range-half-1);
                c.box(center-box*.5f,mid-box*.5f,box,box,{1,1,1,.09f},6);
                c.stroke(center-6,mid,center+6,mid,2,fg);
                if(k) c.stroke(center,mid-6,center,mid+6,2,fg);
                c.hit(k?row.action:Action::GraphicsDecrease,i,center-half,y,2*half,pitch);
            }
            c.text(rx-range*.5f,mid+6,split?18:15,row.detail,fg,Face::Bold,.5f,range-(split?136:84));
        } else if(reset) {
            c.text(rx-18,mid+5,15,"查看范围",fg,Face::Bold,1);
            c.hit(row.action,i,rx-range,y,range,pitch);
        } else {
            const bool on=row.detail=="开启";
            const bool blocked=on && ((m.graphics_tab==2 && !applied(m,row.action).active) ||
                (row.action==Action::FrameGeneration && !m.generation_available));
            const float k=split?1.35f:1.f;
            c.box(rx-12-46*k,mid-12*k,46*k,24*k,on?(blocked?warning:ice):Color{.24f,.30f,.34f,1},12*k);
            c.disc(rx-12-(on?12:34)*k,mid,9*k,on?ink:white);
            c.hit(row.action,i,rx-range,y,range,pitch);
        }
    }
    const int focus=std::clamp(m.focus,0,int(rows.size())-1);
    if(split) {
        option_help(c,s,rows[focus],x+left+20,body+5*pitch+3,left,space-5*pitch-3);
    } else if(wide) {
        const float help_height=explain(rows[focus].action).sample<0 ? std::min(space,146.f) : space;
        option_help(c,s,rows[focus],x+left+20,body,width-left-20,help_height);
    }
    else option_help(c,s,rows[focus],x,body+n*pitch+5,width,space-n*pitch-5);
}

// A lightweight clock illustration. The live world, ride history and service
// schedule continue to use the committed RideSky during a drag.
void sky_clock(Canvas& c,const HudState& s,int minute,float x,float y,float w,float h) {
    const float angle=(minute-360.f)*3.14159265f/720.f,alt=std::sin(angle);
    const float day=std::clamp(.46f+alt*1.52f,0.f,1.f);
    const float dusk=std::clamp(1.f-std::abs(alt)*3.f,0.f,1.f);
    const auto zenith=blend_tint({.055f,.095f,.185f,1},{.16f,.52f,.72f,1},day);
    const auto horizon=blend_tint(blend_tint({.19f,.27f,.41f,1},{.81f,.91f,.96f,1},day),{1,.53f,.24f,1},dusk);
    c.gradient(x,y,w,h,zenith,horizon,9);
    const float sunx=x+w*(.73f-.17f*std::cos(angle)),suny=y+h*(.65f-.40f*std::abs(alt));
    const float radius=std::clamp(h*.105f,8.f,22.f);
    if(day<.4f) {
        for(int i=0;i<14;++i) c.disc(x+w*(.40f+.055f*(i*7%11)),y+h*(.12f+.06f*(i*5%7)),i%3?.85f:1.2f,white);
    }
    c.disc(sunx,suny,1.37f*radius,{1,.95f,.75f,.18f});
    c.disc(sunx,suny,radius,alt<0?white:Color{1,.95f,.75f,1});
    for(int b=0;b<2;++b) {
        const Color land=blend_tint(b?ink:garage_slate,b?Color{.09f,.26f,.26f,1}:Color{.2f,.41f,.47f,1},day);
        auto point=[&](int i,bool base) {
            constexpr float ridge[]{.61f,.71f,.48f,.62f,.52f,.72f,.63f,.74f,.58f,.65f,.42f,.61f};
            return c.point(x+w*i/11.f,y+h*(base?1:.16f*b+ridge[(i+4*b)%12]),land);
        };
        for(int i=0;i<11;++i) c.quad(point(i,false),point(i+1,false),point(i+1,true),point(i,true));
    }
    c.gradient(x,y,w,h,{.025f,.065f,.098f,.16f},{.025f,.065f,.098f,.55f},9);
    const float tw=std::min(w*.46f,161.f);
    c.box(x+9,y+9,tw,h-18,{.035f,.075f,.10f,.64f},7);
    c.text(x+18,y+h*.48f,h<90?23:32,fmt("%02d:%02d",minute/60,minute%60),white,Face::Sport,0,tw-20);
    c.text(x+19,y+h*.48f+21,15,s.env.preview_minute>=0?"预览    松手应用":weather_text(s),ice,Face::Bold,0,tw-20);
}

void environment_page(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows,
                      float x,float y,float width,float height,bool wide) {
    const auto& env=s.env;
    const bool locked=env.weather_locked;
    const int n=int(rows.size())-1;
    const float left=wide?width*.48f:width;
    const float rx=wide?x+left+22:x,rw=x+width-rx;
    const float ph=wide?std::min(height*.46f,235.f):std::clamp(height-470,76.f,153.f);
    const int minute=env.preview_minute>=0?env.preview_minute:env.clock_minute;
    sky_clock(c,s,minute,rx,y,rw,ph);
    const float t=y+ph+27,bar=rw-28;
    float end=t+24;
    if(locked) {
        c.text(rx+3,t+3,16,"当前活动锁定了天气、时间和风。",warning,Face::Bold,0,rw-6);
    } else {
        const float start=rx+14;
        c.box(start,t-3,bar,6,garage_slate,3);
        c.box(start+bar*.25f,t-3,bar*.5f,6,ice,3);
        for(int i=0;i<=4;++i) {
            const float tick=start+bar*i/4;
            c.stroke(tick,t-6,tick,t+5,1.4f,white);
            c.text(tick,t+21,12,fmt("%02d",i*6),dim,Face::Bold,.5f);
        }
        const float mark=start+bar*(minute+.5f)/1440.f;
        c.disc(mark,t,10,white);
        c.disc(mark,t,7,accent);
        c.hit(Action::Timeline,0,start,t-22,bar,46);
        constexpr const char* labels[]{"清晨","正午","黄昏","深夜"};
        const float pw=(rw-18)*.25f;
        for(int i=0;i<4;++i) {
            const int value=HudEnvironment::presets[i];
            const float X=rx+i*(pw+6),Y=t+29;
            const bool on=minute==value;
            c.box(X,Y,pw,44,on?garage_selected:garage_slate,7);
            c.text(X+pw*.5f,Y+18,15,labels[i],on?ice:white,Face::Bold,.5f);
            c.text(X+pw*.5f,Y+36,13,fmt("%02d:%02d",value/60,value%60),on?ice:dim,Face::Body,.5f);
            c.hit(Action::TimePreset,value,X,Y,pw,44);
        }
        end=t+81;
    }
    const float start=wide?y:end;
    const float pitch=std::min(66.f,(y+height-start-(wide?0:20))/n);
    for(int i=0;i<n;++i) option_row(c,s,rows[i],i,x,start+i*pitch,left,pitch);
    const auto note=!s.race.traffic?"车流已关，相关动态事件暂停":
        !env.live_traffic?"当前地图没有可用车流":env.scheduled?"调时影响后续班次，在途车继续原行程":
        "调时不重置在途车，计时按发车环境记录";
    const auto reminder="更改环境或车流会清空近期倒回和练习选段";
    if(wide) {
        const float ny=end+22;
        if(!locked) c.text(rx+3,ny,15,s.input.touch_ui?"拖动时间轴预览，滑出取消":
            s.input.controller?"肩键选择快捷时刻，左右精调":"拖动时间轴预览，Tab 选择快捷时刻",ice,Face::Bold,0,rw-6);
        c.text(rx+3,ny+30,15,note,white,Face::Body,0,rw-6);
        c.text(rx+3,ny+55,15,"来车提示可在「界面与提示」单独关闭",dim,Face::Body,0,rw-6);
    } else c.text(x+4,y+height-2,14,note,ice,Face::Body,0,width-8);
    c.text(x+4,c.h-17,15,reminder,warning,Face::Bold,0,width-8);
}

void controls_page(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows,
                   float x,float y,float width,float height,bool wide) {
    const int tab=s.menu.controls_tab,n=int(rows.size())-1;
    const bool editable=rows[n-1].action==Action::Mode;
    const float tw=(width-12)/3;
    constexpr const char* devices[]{"键鼠","手柄","触屏"};
    for(int i=0;i<3;++i) {
        const float X=x+i*(tw+6);
        const bool selected=i==tab;
        c.box(X,y,tw,44,selected?garage_selected:garage_slate,7);
        c.text(X+tw*.5f,y+28,17,devices[i],selected?ice:white,Face::Bold,.5f);
        if(selected) c.rect(X+tw*.27f,y+41,tw*.46f,3,ice);
        c.hit(Action::ControlsTab,i,X,y,tw,46);
    }
    const float body=y+56,space=height-56;
    const float w=wide?width*.49f:width;
    const float pitch=wide?62:std::min(55.f,(space-260)/4);
    const int count=n-int(editable);
    c.text(x+6,body+18,15,tab==2?"触屏布局":"可改操作",ice,Face::Bold);
    for(int i=0;i<count;++i) option_row(c,s,rows[i],i,x,body+26+i*pitch,w,pitch);
    const float note=body+26+count*pitch;
    if(tab==2) {
        c.text(x+8,note+21,15,s.input.touch_joystick?"摇杆左右转向，上下控速。":"按住方向键横滑微调，加速和刹车可连滑。",dim,Face::Body,0,w-16);
        const float ph=wide?std::min(180.f,y+height-note-33):std::min(136.f,y+height-note-181);
        c.box(x,note+32,w,ph,garage_worktop,9);
        draw_touch_sample(c,s,x,note+34,w,ph-4);
    } else {
        c.text(x+8,note+22,15,tab?"可改复位、倒回、练习、设门、天气和驾驶模式。":
            "可改加速、刹车、转向、视角、倒回等骑行按键。",dim,Face::Body,0,w-16);
        c.text(x+6,note+57,15,"固定操作",ice,Face::Bold);
        const float step=std::min(44.f,(y+height-note-65-(wide?0:151))/5);
        const bool motor=s.ride.vehicle==VehicleId::Trail;
        const char* actions[]{tab?"转向":"加速、刹车与转向",tab?"加速与刹车":"鼠标转向与控速",motor?"增压":"冲刺","打开菜单","确认与返回"};
        const char* keys[]{tab?"左摇杆":"方向键",tab?"右扳机    左扳机":"左半屏拖动",tab?"下方键":"Shift",tab?"Start":"Esc",tab?"下方键    右侧键":"Enter    Esc"};
        for(int i=0;i<5;++i) {
            const float base=note+65+(i+.5f)*step+5;
            c.text(x+8,base,16,actions[i],white,Face::Body,0,w*.56f-10);
            c.text(x+w-9,base,15,keys[i],ice,Face::Bold,1,w*.44f-12);
        }
    }
    const float rx=wide?x+w+24:x,rw=x+width-rx,ry=wide?body:y+height-146;
    const int mode=int(s.ride.mode);
    constexpr const char* names[]{"标准","进阶","专业"};
    constexpr const char* align[]{"强","较弱","关闭"};
    constexpr const char* braking[]{"轻","中","完整"};
    constexpr const char* help[]{"回正辅助最强，减轻刹车抱死的影响。","保留部分回正辅助，按键刹车逐段加力。","关闭转向和空中回正，完整表现刹车抱死。"};
    constexpr const char* tip[]{"先练走线，转弯前降低车速。","留意后轮侧滑，向滑出方向轻轻反打。","直线先刹，入弯逐渐松开，落地前摆正车身。"};
    c.box(rx,ry,rw,wide?std::min(space,397.f):146.f,garage_worktop,10);
    if(editable) option_row(c,s,rows[count],count,rx+6,ry+3,rw-12,wide?62:47);
    else {
        c.text(rx+15,ry+34,17,"驾驶模式    "+mode_text(s),white,Face::Bold,0,rw*.56f);
        c.text(rx+rw-16,ry+34,14,"自由骑行可改",dim,Face::Bold,1,rw*.43f-20);
    }
    if(wide) {
        const float col=(rw-24)/3;
        for(int i=0;i<3;++i) {
            const float X=rx+12+col*i;
            c.box(X+2,ry+85,col-4,149,i==mode?garage_selected:garage_slate,8);
            c.text(X+col*.5f,ry+118,19,names[i],i==mode?ice:white,Face::Bold,.5f);
            c.text(X+col*.5f,ry+156,14,"回正辅助",dim,Face::Body,.5f);
            c.text(X+col*.5f,ry+178,17,align[i],white,Face::Bold,.5f);
            c.text(X+col*.5f,ry+214,14,std::string("抱死影响    ")+braking[i],dim,Face::Body,.5f,col-16);
            if(editable) c.hit(Action::SelectMode,i,X+2,ry+85,col-4,149);
        }
    } else {
        for(int i=0;i<3;++i) {
            const float chip=(rw-24)/3,X=rx+12+i*chip;
            c.box(X+2,ry+55,chip-4,27,i==mode?garage_selected:garage_slate,6);
            c.text(X+chip*.5f,ry+74,15,names[i],i==mode?ice:dim,Face::Bold,.5f);
            if(editable) c.hit(Action::SelectMode,i,X+2,ry+50,chip-4,44);
        }
    }
    const float base=ry+(wide?277:107);
    c.text(rx+15,base,16,help[mode],white,Face::Bold,0,rw-30);
    c.text(rx+15,base+(wide?31:23),15,tip[mode],dim,Face::Body,0,rw-30);
}
} // namespace

void draw_confirmation(Canvas& c,const HudState& s) {
    if(c.buttons) c.buttons->clear();
    c.rect(0,0,c.w,c.h,{0,0,0,.69f});
    const float w=std::min(c.w-30,475.f),x=(c.w-w)/2,y=c.h*.5f-116;
    const bool binding=s.menu.pending_confirmation==Action::None && !s.input.waiting_for.empty(),pad=s.input.binding_pad;
    dial_panel(c,x,y,w,232);
    std::string title;
    std::string_view a,b,d;
    std::string_view accept=binding?"恢复单项":"恢复默认";
    if(binding) {
        title="更改按键    "+std::string(s.input.waiting_for);
        a=pad?"按下新的手柄按键。":"按下新的键盘按键。";
        b=pad?"可用左面键或按下摇杆。改绑肩键会占用换挡键。":"可用数字键、F5 到 F10、G、X、N 或 T。";
        d=pad?"View 恢复单项，B 取消":"退格恢复单项，Esc 取消";
    } else if(s.menu.pending_confirmation==Action::EditorCommand) {
        title="清空这条路线的所有路点？";
        a="清空后无法撤销，已保存的路线不会改变。";
        b="只想去掉最后一个路点，可取消后选择撤销。";
        accept="清空路点";
    } else if(s.menu.pending_confirmation==Action::OpenEditor) {
        title="替换本图的路线草稿？";
        a="编辑副本会替换本图尚未保存的路点。";
        b="可先取消，返回绘图页保存当前路线。";
        accept="替换草稿";
    } else if(s.menu.pending_confirmation==Action::Quit) {
        title="还有未保存的创作，确定退出？";
        a="退出游戏会放弃未保存的路点、检查门或场景修改。";
        b="本次骑行在其他地图上保留的草稿也会丢失。";
        accept="放弃并退出";
    } else if(s.menu.pending_confirmation==Action::ResetBindings) {
        title=pad?"恢复手柄默认按键？":"恢复键盘默认按键？";
        a=pad?"清除本档案的手柄改键，区间练习恢复为未绑定。":"清除本档案的键盘改键，恢复原始操作。";
        b=pad?"键鼠与触屏设置保留。":"手柄与触屏设置保留。";
    } else if(s.menu.pending_confirmation==Action::ResetSizes) {
        title="恢复默认尺寸？";
        a="按键和摇杆恢复 100%，仪表恢复自动。";
        b="保留转向位置与触屏操控方式。";
    } else {
        title="恢复默认画质？";
        a="切回自动档，关闭 FSR，比例上限 100%。";
        b="重置高级细项，开启空气粒子，关闭六项独立效果。";
        d="帧率跟随屏幕，关闭帧率显示和开发者模式。";
    }
    c.text(x+20,y+42,22,title,white,Face::Bold,0,w-40);
    c.text(x+20,y+78,16,a,white,Face::Body,0,w-40);
    c.text(x+20,y+105,16,b,white,Face::Body,0,w-40);
    c.text(x+20,y+132,16,d,dim,Face::Body,0,w-40);
    for(int i:{0,1}) {
        const float bw=(w-52)*.5f,X=x+20+i*(bw+12);
        const bool sel=binding?!i:i==s.menu.confirm_selected;
        c.box(X,y+163,bw,48,sel?accent:garage_slate,8);
        c.text(X+bw*.5f,y+193,17,i?accept:"取消",sel?ink:white,Face::Bold,.5f);
        c.hit(binding?(i?Action::RestoreBinding:Action::Back):Action::ConfirmChoice,binding?s.menu.focus:i,X,y+163,bw,48);
    }
}
std::vector<MenuEntry> display_options(const HudState& s) {
    const auto& g=s.menu.graphics;
    const auto d=s.menu.actual_graphics.details();
    constexpr const char* levels[]{"关闭","低","中","高","极致"};
    constexpr const char* effects[]{"关闭","低","高"};
    if(s.menu.graphics_tab==1)
        return {{Action::Fxaa,"抗锯齿",levels[int(d.fxaa)]},
                {Action::Shadows,"阴影质量",levels[int(d.shadows)]},
                {Action::Reflections,"反射质量",levels[int(d.reflections)]},
                {Action::Occlusion,"环境光遮蔽",effects[d.ao]},
                {Action::VolumeLight,"间接光照",on_off(d.volume)},
                {Action::Bloom,"泛光效果",effects[d.bloom]},
                {Action::Scenery,"远景细节",levels[int(d.scenery)]},
                {Action::FsrSharpness,"FSR 锐化",std::to_string(g.sharpness)+"%"},
                {Action::Back,"返回",""}};
    if(s.menu.graphics_tab==2)
        return {{Action::SkyLighting,"动态天光与云影",on_off(g.sky_lighting)},
                {Action::SurfaceResponse,"材质与接触影",on_off(g.surface_response)},
                {Action::MotionFilter,"运动细节过滤",on_off(g.motion_filter)},
                {Action::Temporal,"时域稳定",on_off(g.temporal)},
                {Action::PlaceDressing,"场所布景",on_off(g.place_dressing)},
                {Action::TransferLighting,"方向间接光",on_off(g.transfer_lighting)},
                {Action::Back,"返回",""}};
    const bool selected31=g.fsr_algorithm==FsrAlgorithm::Fsr31;
    const bool fallback=selected31 && !s.menu.fsr31_available;
    const bool native=g.fsr==FsrMode::Custom && s.menu.actual_graphics.scale==100;
    const char* preset=fsr_labels[int(g.fsr)];
    if(g.fsr!=FsrMode::Off) {
        if(native) preset=selected31 && s.menu.fsr31_active?"原生抗锯齿":"原生比例";
        else if((!selected31 || fallback) && !s.menu.fsr_available) preset="普通缩放";
    }
    return {{Action::Quality,"画质档位",graphics_labels[int(g.mode)]},
            {Action::RenderScale,g.mode==GraphicsMode::Auto && !fsr_ratio(g.fsr)?"比例上限":"渲染比例",
                std::to_string(fsr_percent(g.fsr,g.scale))+"%"},
            {Action::FsrAlgorithm,"超分算法",fallback?"3.1 不可用":selected31?"FSR 3.1":"FSR 1"},
            {Action::Fsr,fallback && s.menu.fsr_available && !native?"FSR 1 档位":"FSR 档位",preset},
            {Action::FrameGeneration,"FSR 帧生成",on_off(g.frame_generation)},
            {Action::FrameLimit,"帧率上限",g.fps?std::to_string(g.fps)+" FPS":"跟随屏幕"},
            {Action::Fullscreen,"全屏显示",on_off(s.menu.fullscreen)},
            {Action::ShowFps,"显示帧率",on_off(g.show_fps)},
            {Action::AirMotes,"空气粒子",on_off(g.air_motes)},
            {Action::Developer,"开发者模式",on_off(g.developer)},
            {Action::ResetGraphics,"恢复默认画质",""},
            {Action::PerformanceExport,"导出性能报告",""},
            {Action::Back,"返回",""}};
}

void draw_settings(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows) {
    const bool wide=c.w>=698;
    const bool graphics=s.menu.section==SettingsPage::Graphics;
    const bool environment=s.menu.section==SettingsPage::Environment;
    const bool controls=s.menu.section==SettingsPage::Controls;
    const float panel_width=std::min(1020.f,c.w);
    const float pad=wide?26:16, top=wide?78:66, width=panel_width-2*pad;
    const float height=c.h-top-44;
    c.rect(0,0,c.w,c.h,{.01f,.03f,.05f,.26f});
    c.rect(0,0,panel_width,c.h,ink);
    c.gradient(0,0,panel_width,top+106,{.14f,.22f,.27f,.60f},{.1f,.16f,.21f,0});
    const float mid=top*.5f;
    c.stroke(pad+4,mid+11,pad+9,mid-12,6,accent);
    c.text(pad+24,mid+9,graphics && width<410?20:26,graphics?"显示与画质":environment?"骑行环境":controls?"操控与驾驶":"设置",white,Face::Bold);
    const int back=int(rows.size())-1;
    const bool active=s.menu.focus==back;
    const float bx=panel_width-pad-94;
    c.box(bx,mid-21,94,42,active?accent:garage_slate,8);
    c.chevron(bx+19,mid,-1,active?ink:ice);
    c.text(bx+54,mid+6,16,"返回",active?ink:white,Face::Bold,.5f);
    c.hit(Action::Back,back,bx,mid-22,94,44);
    if(environment) {
        environment_page(c,s,rows,pad,top,width,height,wide);
        return;
    }
    if(controls) controls_page(c,s,rows,pad,top,width,height,wide);
    else if(graphics) graphics_page(c,s,rows,pad,top,width,height,wide);
    else settings_home(c,s,rows,pad,top,width,height,wide);
    if(s.ride.toast_text.empty()) {
        std::string_view hint=s.input.touch_ui?"轻触进入设置，滑出按钮取消":s.input.controller?"方向键选择    A 确认    B 返回":"方向键选择    回车确认    Esc 返回";
        if(controls) hint=s.input.touch_ui?"轻触上方标签切换输入设备":s.input.controller?"肩键切换设备    A 确认    B 返回":"Tab 切换设备    回车确认    Esc 返回";
        if(graphics) {
            if(s.menu.graphics_tab==1) hint="除锐化外，调整高级细项会切到自定义画质";
            else if(s.input.touch_ui) hint=s.menu.graphics_tab==2?"轻触名称看说明，点实拍图切换示例":"轻触名称看说明，用右侧控件调整";
            else if(s.input.controller) hint=s.menu.graphics_tab==2?"肩键换页    A 开关    X 对比实拍":"肩键换页    左右调整    A 确认";
            else hint=s.menu.graphics_tab==2?"Tab 换页    回车开关    空格对比实拍":"Tab 换页    左右调整    回车确认";
        }
        c.text(pad+3,c.h-17,14,hint,dim,Face::Body,0,width-6);
    }
}
} // namespace forzero::hud
