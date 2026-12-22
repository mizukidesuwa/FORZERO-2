#include "race/playback.hpp"
#include "render/skin_mesh.hpp"
#include "render/hud_overlay.hpp"
#include "race/venues.hpp"
#include "app/garage.hpp"
#include "app/section_editor.hpp"
#include "sim/part_labels.hpp"
#include "race/official_courses.hpp"
#include "world/roadside.hpp"
#include "world/city_map.hpp"
#include "race/activities.hpp"
#include "app/route_editor.hpp"
#include "app/scene_studio.hpp"
#include "core/touch_layout.hpp"
#include "core/sound_slots.hpp"
#include "render/ride_font.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace forzero {
namespace {
using Action = UiAction;
using Color = HudColor;
using std::string;
using std::to_string;

constexpr Color white{.969f,.973f,.965f,1}, dim{.70f,.76f,.79f,1}, accent{1,.464f,.218f,1};
constexpr Color ice{.408f,.867f,.773f,1}, warning{1,.60f,.37f,1}, hair{.76f,.85f,.9f,.17f};
constexpr Color panel{.067f,.098f,.128f,.94f}, ink{.043f,.066f,.088f,.965f};
// Darker orange keeps white button text readable.
constexpr Color blue{.77f,.247f,.078f,1};

Color blend_tint(Color a, Color b, float t) {
    return {a.r+(b.r-a.r)*t, a.g+(b.g-a.g)*t, a.b+(b.b-a.b)*t, a.a+(b.a-a.a)*t};
}

template <class... Args> string fmt(const char* format, Args... args) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), format, args...);
    return buf;
}
string route_title(const string& name) {
    if (name == "HK DAM SPRINT")
        return "大潭水坝冲刺";
    if (name == "UCL QUAD DASH")
        return "伦敦大学学院冲刺";
    if (name == "QINGYUN SPRINT")
        return "青云冲刺";
    if (name == "QIAI LAKE SPRINT")
        return "栖霭湖冲刺";
    if (name == "GDUT CAMPUS RUN")
        return "广工校园挑战";
    if (name == "ZZU CAMPUS RUN")
        return "郑大校园挑战";
    if (name == "WHUT CAMPUS RUN")
        return "武理校园挑战";
    if (name == "WENSHAN SPRINT")
        return "粤海校区冲刺";
    return name;
}
string weather(const HudState& s) {
    return !s.weather_label.empty() ? s.weather_label : s.is_rain ? "雨天" : "晴天";
}
string mode(const HudState& s) {
    return s.ride_mode == RideMode::Standard ? "标准" : s.ride_mode == RideMode::Advanced ? "进阶" : "专业";
}
string ride(const HudState& s) {
    if (s.event) return s.event->chase()?"影子追捕":"闪送";
    if (s.bus && s.bus->active()) return "乘车";
    if (s.team) return "车队赛";
    if (s.practice_phase != PracticePhase::Off)
        return "区间练习";
    if (s.trial_phase == TrialPhase::Workshop)
        return "路线工坊";
    if (s.trial_phase != TrialPhase::FreeRide)
        return "计时挑战";
    return "自由骑行";
}

struct Canvas {
    float w, h;
    const float pixels;
    HudMargins margins{};
    std::vector<HudVertex> verts;
    std::vector<UiButton>* buttons;
    Canvas(int width, int height, std::vector<UiButton>* controls) : pixels(float(width)), buttons(controls) {
        const float u = hud_scale(width, height);
        w = width / u;
        h = height / u;
        verts.reserve(5000);
    }
    HudVertex point(float x, float y, Color c, float u = .001f, float v = .001f) const {
        return {2 * x / w - 1, 1 - 2 * y / h, c.r, c.g, c.b, c.a, u, v};
    }
    void quad(HudVertex a, HudVertex b, HudVertex c, HudVertex d) { verts.insert(verts.end(), {a, b, c, a, c, d}); }
    void rect(float x, float y, float width, float height, Color c) {
        float right=x+width,bottom=y+height;
        if ((width==w && x==0) || (height==h && y==0)) {
            if(x==0) x-=w*margins.left;
            if(y==0) y-=h*margins.top;
            if(right==w) right+=w*margins.right;
            if(bottom==h) bottom+=h*margins.bottom;
        }
        quad(point(x,y,c),point(right,y,c),point(right,bottom,c),point(x,bottom,c));
    }
    // Geometry extends by one pixel for coverage in hud.frag. The nine
    // patches meet exactly, so translucent fills have no seams at the corners.
    void gradient(float x,float y,float width,float height,Color top,Color bottom,float radius=0) {
        if (width<=0 || height<=0) return;
        const float r=std::min({radius,width*.5f,height*.5f});
        if (r<=0) {
            quad(point(x,y,top),point(x+width,y,top),point(x+width,y+height,bottom),point(x,y+height,bottom));
            return;
        }
        const float bleed=std::min(r,w/pixels), outer=r+bleed, t=outer/r;
        if (2*r==width && 2*r==height) {
            const float a=x+r, b=y+r;
            quad(point(a-outer,b-outer,top,4-t,-t),point(a+outer,b-outer,top,4+t,-t),
                 point(a+outer,b+outer,bottom,4+t,t),point(a-outer,b+outer,bottom,4-t,t));
            return;
        }
        const float X[]={x-bleed,x+r,x+width-r,x+width+bleed};
        const float Y[]={y-bleed,y+r,y+height-r,y+height+bleed};
        const float uv[]={-t,0,0,t};
        const Color colors[]={top,blend_tint(top,bottom,r/height),blend_tint(bottom,top,r/height),bottom};
        auto p=[&](int i,int j){ return point(X[i],Y[j],colors[j],4+uv[i],uv[j]); };
        for(int j=0;j<3;++j)
            for(int i=0;i<3;++i)
                if (X[i+1]>X[i] && Y[j+1]>Y[j]) quad(p(i,j),p(i+1,j),p(i+1,j+1),p(i,j+1));
    }
    void box(float x, float y, float width, float height, Color c, float r = 7) {
        gradient(x,y,width,height,c,c,r);
    }
    void disc(float x,float y,float r,Color c) {
        box(x-r,y-r,r*2,r*2,c,r);
    }
    void stroke(float x,float y,float X,float Y,float size,Color c) {
        if (size<=0) return;
        const float pixel=w/pixels, r=std::max(size,pixel)*.5f;
        c.a*=std::min(1.f,size/pixel);
        const float outer=r+std::min(r,pixel);
        const float t=outer/r, f=outer/std::max(.0001f,std::hypot(X-x,Y-y));
        const float dx=(Y-y)*f,dy=(x-X)*f;
        quad(point(x+dx,y+dy,c,4,t),point(X+dx,Y+dy,c,4,t),
             point(X-dx,Y-dy,c,4,-t),point(x-dx,y-dy,c,4,-t));
    }
    void line(float x, float y, float X, float Y, float size, Color c) {
        float f = .5f * size / std::max(.0001f, std::hypot(X - x, Y - y));
        float dx = (Y - y) * f, dy = (x - X) * f;
        quad(point(x + dx, y + dy, c), point(X + dx, Y + dy, c), point(X - dx, Y - dy, c),
             point(x - dx, y - dy, c));
    }
    void chevron(float x, float y, float dir, Color c) {
        stroke(x - dir * 3, y - 6, x + dir * 3, y, 2, c);
        stroke(x + dir * 3, y, x - dir * 3, y + 6, 2, c);
    }
    void hit(Action a, int i, float x, float y, float width, float height) {
        if (buttons)
            buttons->push_back({a, i, x / w, y / h, width / w, height / h});
    }
    float measure(std::string_view s, float size, Face face) {
        float total = 0;
        while (!s.empty())
            total += ride_glyph(next_character(s), face).advance * size;
        return total;
    }
    // Positions use a common baseline, including mixed Chinese / Latin labels.
    void text(float x, float baseline, float size, std::string_view s, Color c = white, Face face = Face::Body,
              float align = 0, float max_width = 10000) {
        if (align || max_width < 10000) {
            float width = measure(s, size, face);
            if (width > max_width)
                size *= max_width / width;
            x -= align * std::min(width, max_width);
        }
        while (!s.empty()) {
            auto g = ride_glyph(next_character(s), face);
            float x0 = x + g.x * size, x1 = x0 + g.w * size, y0 = baseline + size * g.y, y1 = y0 + size * g.h;
            const float tilt = face == Face::Sport ? .145f : 0.f;
            const float a = (baseline - y0) * tilt, b = (baseline - y1) * tilt;
            if (g.w > 0 && g.h > 0)
                quad(point(x0 + a, y0, c, g.u0, g.v0), point(x1 + a, y0, c, g.u1, g.v0),
                     point(x1 + b, y1, c, g.u1, g.v1), point(x0 + b, y1, c, g.u0, g.v1));
            x += size * g.advance;
        }
    }
};

// Full controls on desktop and in the optional detailed instrument view.
struct RideFrame {
    bool small,compact,top,stacked;
    float pad,dial_w,map_size,dial_y,timer_x,timer_y,timer_w;
    RideFrame(const Canvas& c,const HudState& s) {
        small=c.w<650;
        compact=c.w<900;
        top=s.touch_ui || small;
        const bool guidance=s.touch_ui && (s.navigation || s.event);
        stacked=small && (guidance || s.trial_phase!=TrialPhase::FreeRide || s.practice_phase!=PracticePhase::Off);
        pad=compact?14.f:25.f;
        dial_w=compact?186.f:242.f;
        map_size=compact?116.f:154.f;
        timer_y=c.w<1040?pad+52:pad;
        float left=pad,right=c.w-pad;
        if (top && !small && c.w<1040) {
            left+=dial_w+8;
            right-=map_size+8;
        }
        timer_w=std::min(388.f,right-left);
        timer_x=std::clamp((c.w-timer_w)/2,left,std::max(left,right-timer_w));
        dial_y=pad+52+(stacked?(guidance?52:104):0);
    }
};

// On touch screens the two instrument rows are no taller than the map.
// Keep the user's manual HUD scale. Buttons and steering have independent sizes.
struct TouchDashboard {
    static bool shown(const HudState& s) {
        return s.touch_ui && s.detail!=2 && s.trial_phase!=TrialPhase::Finished
            && s.practice_phase!=PracticePhase::SectionFinished;
    }
    bool wide;
    float u,pad,gap,row,map_size,span,timer_x,timer_y,timer_w,tools_y,notice_y,notice_w;
    TouchDashboard(const Canvas& c,const HudState& s) {
        wide=c.w>=865 && c.w>c.h;
        u=s.sizes.hud?1.f:wide?std::clamp(c.w/1080.f,1.f,1.28f):std::clamp(c.w/425.f,1.f,1.32f);
        pad=12*u; gap=6*u; row=44*u;
        map_size=2*row+gap;
        span=std::min(418*u,c.w-2*pad-map_size-gap);
        timer_y=wide?pad:pad+row+gap;
        timer_w=wide?std::min(365*u,c.w-2*pad-476*u):span;
        timer_x=wide?(c.w-timer_w)*.5f:pad;
        const bool status=s.navigation || s.event || s.trial_phase!=TrialPhase::FreeRide ||
                          s.practice_phase!=PracticePhase::Off;
        tools_y=pad+gap+(!wide && status?map_size:row);
        notice_y=wide ? pad+row+gap : pad+map_size+gap;
        if(!wide && status && (s.phone_available || s.can_shift)) notice_y=tools_y+row+gap;
        notice_w=wide?timer_w:c.w-32;
        if(s.touch_ui && s.detail==2) {
            // Guidance fits the same slot as the clock. Keep room below it
            // for the detailed dial, shifter and map, even at maximum scale.
            const RideFrame frame(c,s);
            u=1; row=44;
            timer_x=frame.timer_x; timer_y=frame.timer_y; timer_w=frame.timer_w;
            tools_y=frame.dial_y+frame.map_size+6;
            if(frame.small) {
                notice_y=frame.stacked?(c.h<740?298:326):272;
                const TouchLayout layout(c.w,c.h,s.touch_swapped,s.touch_joystick,s.sizes);
                notice_w=c.w-32;
                if(notice_y+98>layout.skill.y)
                    notice_w=std::min(notice_w,c.w-2*(20+layout.skill.w));
            } else {
                notice_y=timer_y+(status?50:0);
                notice_w=std::min(388.f,c.w-2*(frame.pad+frame.dial_w+8));
            }
        }
    }
};

void icon(Canvas& c, Action a, float x, float y, Color col,float scale=1) {
    auto l = [&](float u, float v, float U, float V) { c.stroke(x + u*scale, y + v*scale, x + U*scale, y + V*scale, 1.85f*scale, col); };
    switch (a) {
    case Action::Resume:
        l(-5, -8, 7, 0);
        l(7, 0, -5, 8);
        l(-5, 8, -5, -8);
        break;
    case Action::SceneStudio:
        l(-9,-4,0,-9);l(0,-9,9,-4);l(9,-4,0,1);l(0,1,-9,-4);
        l(0,1,0,10);l(-9,-4,-9,5);l(9,-4,9,5);l(-9,5,0,10);l(0,10,9,5);
        break;
    case Action::CityMapOpen:
    case Action::Maps:
        for (int i = -9; i <= 3; i += 6) {
            float d = i == -3 ? -2.f : 2.f;
            l(i, -7 + d, i + 6, -7 - d);
            l(i, 7 + d, i + 6, 7 - d);
            l(i, -7 + d, i, 7 + d);
        }
        l(9, -9, 9, 5);
        break;
    case Action::Phone:
        l(-6,-9,6,-9); l(6,-9,6,9); l(-6,9,6,9); l(-6,-9,-6,9); l(-2,6,2,6);
        break;
    case Action::Story:
        l(-9,-7,0,-5); l(0,-5,9,-7); l(-9,-7,-9,6); l(9,-7,9,6); l(-9,6,0,8); l(0,8,9,6); l(0,-5,0,8);
        break;
    case Action::Challenges:
    case Action::Activities:
    case Action::Routes:
    case Action::Start:
        l(-7, 10, -7, -9);
        l(-7, -9, 8, -9);
        l(8, -9, 5, -4);
        l(5, -4, 8, 1);
        l(8, 1, -7, 1);
        break;
    case Action::Section:
        l(-8, -7, -8, 7);
        l(8, -7, 8, 7);
        l(-4, -4, 4, 0);
        l(4, 0, -4, 4);
        l(-4, 4, -4, -4);
        break;
    case Action::Garage:
        l(-10, -1, 0, -9);
        l(0, -9, 10, -1);
        l(-8, -2, -8, 8);
        l(8, -2, 8, 8);
        l(-8, 8, 8, 8);
        l(-5, 0, 5, 0);
        l(-5, 4, 5, 4);
        break;
    case Action::Community: case Action::RideTools:
        c.chevron(x,y,1,col); break;
    case Action::Options:
        for (int i = -6; i <= 6; i += 6) {
            l(-9, i, 9, i);
            float k = i ? -4 : 4;
            l(k, i - 3, k, i + 3);
        }
        break;
    case Action::Leave:
    case Action::Quit:
        l(0, -8, -8, -8);
        l(-8, -8, -8, 8);
        l(-8, 8, 0, 8);
        l(-3, 0, 9, 0);
        c.chevron(x + 6, y, 1, col);
        break;
    case Action::Retry:
    case Action::Rewind:
        l(-8, -4, 6, -4);
        l(6, -4, 6, 6);
        l(6, 6, -5, 6);
        c.chevron(x - 5, y - 4, -1, col);
        break;
    default:
        l(-8, 0, 8, 0);
        l(0, -8, 0, 8);
        break;
    }
}
} // namespace

std::vector<MenuEntry> ride_menu(const HudState& s) {
    if (s.online_race) return {{Action::Resume,"继续比赛","Esc"},
                               {Action::Friends,"好友房间","F4"},
                               {Action::Leave,"退出比赛",""}};
    const bool free = !s.event && !(s.bus && s.bus->active()) && s.trial_phase == TrialPhase::FreeRide && s.practice_phase == PracticePhase::Off;
    if (free && s.section==SettingsPage::RideTools) {
        return {{Action::Section,"区间练习","F3"},{Action::Rewind,"倒回","Z"},
                {Action::Playback,"骑行回放","F2"},{Action::Back,"返回","Esc"}};
    }
    if (free && s.section==SettingsPage::Create) {
        std::vector<MenuEntry> tools{{Action::Place,"在此放置检查门","C"},{Action::Routes,"路线与工坊","L"}};
        if(!s.weather_locked) tools.push_back({Action::SceneStudio,"地图布置","F12"});
        tools.push_back({Action::Back,"返回","Esc"});
        return tools;
    }
    if (free && s.section==SettingsPage::Community)
        return {{Action::Friends,"好友联机","F4"},{Action::Challenges,"好友预算挑战","Q"},{Action::Back,"返回","Esc"}};
    if (s.section==SettingsPage::Bindings && !s.binding_rows.empty()) return s.binding_rows;
    if (s.section==SettingsPage::Guide) return {{Action::Back,"返回","Esc"}};
    if (s.section==SettingsPage::Environment && free && !s.weather_locked) {
        return {{Action::Weather, "天气", weather(s)},
                {Action::Hour, "小时", s.clock_label},
                {Action::Minute, "分钟", s.clock_label},
                {Action::DayLength, "昼夜周期", s.cycle_label},
                {Action::WindSpeed, "风速",s.wind_speed},
                {Action::WindDirection, "风向",s.wind_direction},
                {Action::Gusts, "风力变化",s.gusts?"阵风":"稳定"},
                {Action::Back,"返回","Esc"}};
    }
    if (s.section==SettingsPage::Storage) {
        return {{Action::ProfileCycle,"下次启动",s.next_profile},
                {Action::Backup,"导出当前档案","ZIP"},
                {Action::Restore,"从备份恢复","另存为新档案"},
                {Action::ProfileNew,"新建空白档案","保留原档案"},
                {Action::StoryImport,"安装剧情","JSON"},
                {Action::Back,"返回","Esc"}};
    }
    if (s.section==SettingsPage::Graphics) {
        const auto d=s.actual_graphics.details();
        constexpr const char* levels[]{"","低","中","高","极致"};
        constexpr const char* effects[]{"关闭","低","高"};
        return {{Action::Quality,"画质档位",graphics_labels[int(s.graphics.mode)]},
                {Action::RenderScale,s.graphics.mode==GraphicsMode::Auto?"比例上限":"渲染比例",std::to_string(s.graphics.scale)+"%"},
                {Action::FrameLimit,"帧率上限",s.graphics.fps?std::to_string(s.graphics.fps)+" FPS":"跟随屏幕"},
                {Action::Fxaa,"抗锯齿",""},
                {Action::Shadows,"阴影质量",levels[int(d.shadows)]},
                {Action::Reflections,"反射质量",levels[int(d.reflections)]},
                {Action::Occlusion,"环境光遮蔽",effects[d.ao]},
                {Action::VolumeLight,"间接光照",""},
                {Action::Bloom,"泛光效果",effects[d.bloom]},
                {Action::Scenery,"远景细节",levels[int(d.scenery)]},
                {Action::ShowFps,"显示帧率",""},
                {Action::Developer,"开发者模式",""},
                {Action::ResetGraphics,"恢复默认画质",""},
                {Action::Back,"返回","Esc"}};
    }
    if (s.section==SettingsPage::Sizes) {
        return {{Action::ButtonSize,"按键大小",std::to_string(s.sizes.buttons)+"%"},
                {Action::StickSize,"摇杆大小",std::to_string(s.sizes.stick)+"%"},
                {Action::InstrumentSize,"仪表大小",s.sizes.hud?std::to_string(s.sizes.hud)+"%":"自动"},
                {Action::ResetSizes,"恢复默认尺寸",""},
                {Action::Back,"返回","Esc"}};
    }
    if (s.options_open) {
        std::vector<MenuEntry> rows{{Action::Detail, "仪表信息",
                                     s.detail == 0   ? "自动"
                                     : s.detail == 1 ? "简略"
                                                     : "详细"},
                                    {Action::Camera, "视角", s.camera_label},
                                    {Action::Graphics, "画质与帧率", graphics_labels[int(s.graphics.mode)]},
                                    {Action::Fullscreen, "全屏显示", s.fullscreen ? "开启" : "关闭"},
                                    {Action::TouchStyle, "触屏操控", s.touch_joystick ? "摇杆" : "双键与横滑"},
                                    {Action::TouchSide, "转向位置", s.touch_swapped ? "右手" : "左手"},
                                    {Action::Sizes, "控件尺寸", "按键、摇杆与仪表"},
                                    {Action::Bindings,"按键绑定","键盘与手柄"},
                                    {Action::Ghost, "个人最佳影子", s.ghost_enabled ? "开启" : "关闭"}};
        if (free) {
            rows.push_back({Action::Mode, "驾驶模式", mode(s)});
            if (!s.weather_locked) {
                rows.push_back({Action::Environment, "骑行环境", s.clock_label+"  "+weather(s)});
            }
            constexpr const char* levels[]{"关闭","稀疏","标准","高峰","随时间变化"};
            rows.push_back({Action::Traffic, "道路车流", levels[s.traffic]});
            rows.push_back({Action::TrafficHints, "来车提示", s.traffic_hints ? "开启" : "关闭"});
        }
        rows.push_back({Action::Mute, "游戏声音", s.muted ? "关闭" : "开启"});
        if(free && !s.weather_locked) rows.push_back({Action::Storage, "作品与存档", "备份与恢复"});
        rows.push_back({Action::Guide,"操作指南","键鼠、手柄与触屏"});
        rows.push_back({Action::Back, "返回", "Esc"});
        return rows;
    }
    std::vector<MenuEntry> rows{{Action::Resume, s.paused ? "返回暂停画面" : "继续" + ride(s), "Esc"}};
    if (free) {
        rows.insert(rows.end(),{
            {Action::Routes,"赛事中心","L"},{Action::Garage,"车库","Tab"},
            {Action::CityMapOpen,"地图与旅行","M"},{Action::RideTools,"练习与回放",""},
            {Action::Create,"创作工坊",""},{Action::Activities,"骑行活动","J"},
            {Action::Story,"剧情与生涯","Shift+I"},{Action::Community,"好友联机",""},
            {Action::Options,"设置",""},{Action::Phone,"手机","I"}});
        if(s.can_quit) rows.push_back({Action::Quit,"退出游戏",""});
        return rows;
    } else {
        if (s.bus && s.bus->active()) {
            if (!s.bus->primary().empty()) rows.push_back({Action::BusCommand, s.bus->primary(), "E"});
        } else if (s.event) {
            rows.push_back({Action::Retry, "重新开始", "R"});
            if (s.event->running()) rows.push_back({Action::CityMapOpen, "查看大地图", "M"});
            if (s.event->phase()==ActivityPhase::Chasing) rows.push_back({Action::EventRecover, "回到路上", "F"});
        } else if (s.trial_phase == TrialPhase::Workshop) {
            rows.push_back({Action::Place, "放置检查门", "C"});
            rows.push_back({Action::Undo, "撤销上一道门", "Shift+C"});
            rows.push_back({Action::Start, "保存并挑战", "Enter"});
        } else if (s.practice_phase == PracticePhase::Off || s.practice_is_section) {
            if (s.practice_is_section) {
                rows.push_back({Action::Section,"调整区间","F3"});
                rows.push_back({Action::Garage, "改车再试", "Tab"});
            }
            rows.push_back({Action::Retry, "重新开始", "R"});
        }
        rows.push_back({Action::Leave, s.practice_is_section?"结束练习，返回骑行":"退出到自由骑行", ""});
    }
    rows.push_back({Action::Options, "骑行设置", ""});
    return rows;
}

std::string format_race_time(double ms) {
    const int t = static_cast<int>(std::llround(std::max(0., ms)));
    return fmt("%02d:%02d.%03d", t / 60000, t / 1000 % 60, t % 1000);
}
std::string format_delta_time(double ms) { return fmt("%+.3f s", ms * .001); }

namespace {
#include "render/ride_guide.inl"

#include "render/ride_home.inl"

#include "render/ride_options.inl"

#include "render/time_trial_ui.inl"
#include "render/garage.inl"
#include "render/route_editor.inl"
#include "render/scene_studio.inl"
#include "render/city_map_ui.inl"
#include "render/activity_ui.inl"
#include "render/venue_ui.inl"
#include "render/skin_preview.inl"
#include "render/journey_ui.inl"
#include "render/playback_ui.inl"

void drawer(Canvas& c, const HudState& s) {
    const float w = std::min(c.w, 490.f), edge = w - 30;
    const float y = std::max(22.f, (c.h - 650) * .4f);
    c.rect(0, 0, c.w, c.h, {0, 0, .02f, .28f});
    c.rect(0, 0, w, c.h, ink);
    c.chevron(34, y + 19, -1, ice);
    c.text(57, y + 29, 26, s.maps_open ? "切换地图" : "车库与调校", white, Face::Bold);
    c.text(edge, y + 26, 15, s.touch_ui ? "返回" : "返回  Esc", dim, Face::Body, 1);
    c.hit(Action::Back, 0, 0, y - 6, w, 56);
    if (s.maps_open) {
        const int n = int(s.map_items.size());
        c.text(30, y + 70, 15, "选择骑行地点", ice);
        c.text(edge, y + 70, 15, fmt("第 %d 项，共 %d 项", s.map_cursor+1, n), dim, Face::Bold, 1);
        const float pitch = std::min(61.f, (c.h-y-157)/8);
        for (int i=0; i<n; ++i) {
            const float top=y+90+i*pitch;
            const bool selected=i==s.map_cursor;
            if (selected) c.box(21, top, w-42, pitch-4, blue);
            else c.rect(30, top+pitch-3, w-60, 1, hair);
            const auto& m=s.map_items[i];
            c.text(35,top+pitch/2+4,14,fmt("%02d",i+1),selected ? white : dim,Face::Bold);
            c.text(72,top+pitch/2+5,18,m.label,white,Face::Bold,0,w-225);
            c.text(edge-23,top+pitch/2+4,15,m.active ? "当前地点" : "前往",selected ? white : ice,Face::Body,1);
            c.chevron(edge-4,top+pitch/2-2,1,white);
            c.hit(Action::Select,i,21,top,w-42,pitch-4);
        }
        c.text(30,c.h-28,14,s.touch_ui ? "轻触列表选择，轻触顶部返回" : "↑ ↓ 选择     Enter 前往",dim);
        return;
    }
    const char* tabs[] = {"装车", "驾驶调校", "声音", "骑手皮肤"};
    const float tw = (w - 48) / 4;
    for (int i = 0; i < 4; ++i) {
        float x = 24 + i * tw;
        if (s.garage_tab == i)
            c.rect(x, y + 100, tw, 3, blue);
        c.text(x + tw / 2, y + 85, 17, tabs[i], s.garage_tab == i ? white : dim, Face::Bold, .5f);
        c.hit(i==3?Action::Skins:Action::Tab, i==3?0:i, x, y + 51, tw, 52);
    }
    const bool tune = s.garage_tab == 1, bike = s.vehicle == VehicleId::Bike;
    c.text(30, y + 138, 15, tune ? "调校不占用改装预算" : fmt("已载入 %d 个自定义音效", s.custom_wav_count),ice);
    c.text(edge, y + 138, 15, "恢复默认", white, Face::Bold, 1);
    c.hit(Action::Reset, 0, edge - 90, y + 107, 96, 45);
    const char* tuning[] = {"预设", "胎压", "制动力度", "转向响应", "传动微调"};
    const char* sound[] = {"音量", "静音", "音源", "试听", "重新扫描", "导入 WAV"};
    const int count=tune?5:6;
    const float pitch = std::min(62.f, (c.h - y - (tune?279:232)) / count);
    for (int i = 0; i < count; ++i) {
        const float top = y + 156 + i * pitch;
        const bool sel = i == (tune ? s.tuning_row : s.audio_row);
        if (sel)
            c.box(20, top, w - 40, pitch - 3, {.09f, .21f, .44f, 1});
        string label = tune ? tuning[i] : sound[i], val;
        if (tune)
            val = i ? fmt("%+.0f%%", 100 * s.tuning.param(i - 1)) : s.tuning_preset_label;
        else if (i == 0)
            val = fmt("%.0f%%", 100 * s.audio_volume);
        else if (i == 1)
            val = s.muted ? "开启" : "关闭";
        else if (i == 2)
            val = s.audio_use_custom ? "优先使用自定义音效" : "原版音效";
        else
            val = i == 3 ? sound_slots[s.audio_preview_slot].name : i==4 ? "扫描 WAV 文件" :
                std::string("用于")+sound_slots[s.audio_preview_slot].name+"  30 秒以内";
        c.text(33, top + pitch * .5f + 5, 16, label, sel ? white : dim);
        c.text((w + 98) * .5f, top + pitch * .5f + 5, 16, val, white, Face::Bold, .5f, w - 215);
        c.hit(Action::Select, i, 20, top, w - 40, pitch - 3);
        if (tune || i < 4)
            for (int d : {-1, 1}) {
                float x = d == -1 ? 145 : edge - 10;
                c.chevron(x, top + pitch * .5f - 1, float(d), sel ? white : dim);
                c.hit(Action::Adjust, (i + 1) * d, x - 22, top, 44, pitch - 3);
            }
    }
    if (tune) {
        const auto bt = build_tuned_vehicle(s.vehicle, s.parts, s.tuning);
        c.text(30, c.h - 83, 15,
               fmt("公路 %.1f    %s %.1f km/h", bt.road_speed * 3.6, bike ? "冲刺" : "增压", bt.sprint_speed * 3.6),
               ice);
        c.text(30, c.h - 56, 14,
               fmt("抓地 %.2f   制动 %.2f   转向 %.2f   动力 %.2f", bt.road_grip, bt.brake_power, bt.steer_scale,
                   bt.force),
               dim, Face::Body, 0, w - 60);
    }
    if (!s.toast_text.empty() || s.loading_map) return;
    c.text(30, c.h - 24, 14,
           s.touch_ui ? (tune ? "轻触箭头调整，轻触顶部返回" : "选择试听音效，再导入对应的 WAV")
           : tune     ? "[ ] 切换分页    ← → 调整"
                      : "← → 调整    Enter 试听、扫描或导入",
           dim);
}

#include "render/ride_instruments.inl"
} // namespace

std::vector<HudVertex> build_game_hud(const HudState& s,int width,int height,
                                      std::vector<UiButton>* buttons,HudMargins margins) {
    if (buttons)
        buttons->clear();
    if (!s.visible || width <= 0 || height <= 0)
        return {};
    Canvas c(width, height, buttons);
    c.margins=margins;
    float ride_notice_y=0,notice_width=c.w-32;
    if(s.trim) draw_section_editor(c,s);
    else if(s.studio) draw_scene_studio(c,s);
    else if (s.playback) draw_playback(c,s);
    else if (s.journey) draw_journey(c,s);
    else if (s.city_map) draw_city_map(c,s);
    else if (s.activities) draw_activity_panel(c,s);
    else if (s.bus && (s.bus->choosing() || (s.bus->active() && !s.menu_open && !s.paused)))
        draw_bus_ride(c,s);
    else if (s.editor)
        draw_route_editor(c,s);
    else if (s.routes_open && s.route_preview)
        route_library(c,s);
    else if (s.garage_open && s.garage_tab==0)
        garage_parts(c,s);
    else if (s.maps_open || s.routes_open || s.garage_open)
        drawer(c, s);
    else if (s.menu_open && s.section==SettingsPage::Guide) ride_guide(c,s);
    else if (s.menu_open && s.section==SettingsPage::Sizes) {
        // Preview the real layout without registering any live driving controls.
        Canvas preview(width,height,nullptr);
        const float unit=s.sizes.scale(width,height);
        preview.w=width/unit;
        preview.h=height/unit;
        auto sample=s;
        sample.touch_ui=true;
        sample.touch_joystick=s.focus==1 || (s.focus!=0 && s.touch_joystick);
        instruments(preview,sample);
        c.verts=std::move(preview.verts);
        const float panel_width=std::min(c.w-24,378.f);
        const float x=(c.w-panel_width)/2;
        const float y=c.w<840?std::min(c.h*.33f,252.f):18.f;
        const float pitch=std::clamp((c.h-y-190)/5.f,40.f,54.f);
        c.box(x,y,panel_width,62+5*pitch,ink,14);
        c.text(x+20,y+35,21,"控件尺寸",white,Face::Bold);
        c.text(x+panel_width-18,y+34,13,"实时预览",ice,Face::Bold,1);
        const auto rows=ride_menu(s);
        for(int i=0;i<int(rows.size());++i) {
            const auto& row=rows[i];
            const float top=y+50+i*pitch, mid=top+pitch*.5f+4;
            const bool active=i==s.focus;
            const bool adjustable=row.action!=Action::Back && row.action!=Action::ResetSizes;
            if(active) c.box(x+9,top,panel_width-18,pitch-3,blue);
            c.text(x+(adjustable?51:21),mid,17,row.name,white,Face::Bold);
            if(adjustable) {
                c.text(x+21,mid,18,"−",active?white:ice,Face::Bold);
                c.text(x+panel_width-21,mid,18,"+",active?white:ice,Face::Bold,1);
                c.text(x+panel_width-54,mid,16,row.detail,active?white:ice,Face::Body,1);
            }
            c.hit(row.action,i,x+9,top,panel_width-18,pitch-3);
        }
    }
    else if (s.menu_open)
        menu(c, s);
    else if (s.practice_phase==PracticePhase::SectionFinished && !s.paused) section_result(c,s);
    else if (s.result && !s.paused)
        trial_result(c,s);
    else {
        if (s.event && !s.event->running()) draw_event_result(c,s);
        else {
            const float unit=s.sizes.scale(width,height);
            c.w=width/unit;
            c.h=height/unit;
            notice_width=c.w-32;
            const bool bus_stop=s.bus && !s.bus->active() && s.bus->nearby(s.position)>=0;
            const bool prompt=bus_stop || !s.story_hint.empty() || !s.venue_prompt.empty();
            if(TouchDashboard::shown(s) || (s.touch_ui && s.trial_phase==TrialPhase::FreeRide &&
                                             s.practice_phase==PracticePhase::Off)) {
                const TouchDashboard f(c,s);
                ride_notice_y=f.notice_y+(bus_stop?52:0);
                notice_width=f.notice_w;
            }
            instruments(c,s);
            performance_hud(c,s);
            if(s.first_ride && !s.paused && !s.loading_map && !prompt && !s.navigation && !s.event &&
               s.toast_text.empty()) launch_hint(c,s);
            race_info(c,s);
            if (s.event || s.navigation) draw_event_status(c,s);
            if (s.phone_available) journey_prompt(c,s,bus_stop);
            if (bus_stop) draw_bus_prompt(c,s);
        }
        if (s.paused) {
            c.box(c.w / 2 - 107, c.h / 2 - 28, 214, 56, ink);
            c.text(c.w / 2, c.h / 2 + 7, 18, s.touch_ui ? "轻触继续骑行" : s.controller ? "按下方键继续骑行" : "按 P 继续骑行", white, Face::Bold, .5f);
            c.hit(Action::Unpause, 0, c.w / 2 - 107, c.h / 2 - 28, 214, 56);
        }
    }
    // The workbench has a reserved feedback line beside the current action.
    const bool bench_note=s.garage_open && s.garage_tab==0 && s.garage_state && !s.garage_state->styling;
    const string message = s.loading_map ? "正在加载" + s.loading_target : bench_note ? "" : s.toast_text;
    if (!message.empty()) {
        const float tw=std::min(notice_width,c.measure(message,16,Face::Bold)+42);
        const bool drawer_open = s.garage_open || s.maps_open || s.routes_open || s.menu_open;
        const bool free_ride = s.trial_phase == TrialPhase::FreeRide && s.practice_phase == PracticePhase::Off;
        float y=s.touch_ui || c.w<650?c.h-69:c.h-201;
        if(ride_notice_y>0) y=ride_notice_y;
        else if(s.garage_open && s.garage_tab==0 && !s.loading_map) y=c.h*.20f-22;
        else if(s.routes_open && c.w<810) y=c.h*.5f-22;
        else if(drawer_open) y=c.h-47;
        else if(s.touch_ui && c.w<tw+645) y=free_ride?272:c.h-285;
        c.box((c.w - tw) / 2, y, tw, 44, ink);
        c.text(c.w / 2, y + 28, 16, message, white, Face::Bold, .5f, tw - 24);
    }
    return std::move(c.verts);
}
} // namespace forzero
