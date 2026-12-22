// Only visible while waiting for the first pedal stroke. No hit area over the road.
void launch_hint(Canvas& c,const HudState& s) {
    if (s.touch_ui) {
        const std::string_view text=s.touch_joystick ? "上下滑动控制车速，左右滑动转向" :
            "按住加速起步，在方向键上横滑微调";
        const TouchDashboard f(c,s);
        const float w=std::min(f.notice_w,c.measure(text,16,Face::Bold)+36);
        const float y=TouchDashboard::shown(s) && f.wide?f.timer_y:f.notice_y;
        c.box((c.w-w)/2,y,w,44,panel);
        c.text(c.w/2,y+28,16,text,white,Face::Bold,.5f,w-20);
        return;
    }
    struct Hint { const char* key; const char* pad; const char* what; };
    constexpr Hint hints[]={{"W","RT","加速"},{"A D","左摇杆","转向"},{"S","LT","刹车"},
                             {"Shift","下方键","冲刺"},{"Esc","Start","菜单"}};
    const float gap=c.w<650?14.f:18.f;
    float width=gap;
    const auto key=[&](const Hint& h) { return s.controller?string(h.pad):string(h.key)=="A D"?s.shortcut("A")+" "+s.shortcut("D"):s.shortcut(h.key); };
    const auto unit=[&](const Hint& h) { return std::max(24.f,c.measure(key(h),14,Face::Bold)+13); };
    int count=0;
    const float available=c.w<650?c.w-28:c.w-495;
    for(const auto& hint:hints) {
        const float extra=unit(hint)+40+gap;
        if(width+extra>available && count>=3) break;
        width+=extra;
        ++count;
    }
    float left=(c.w-width)/2;
    const float top=c.h-76-(width>available && c.w>=650?168:0);
    c.box(left,top,width,48,panel,9);
    left+=gap;
    for(int i=0;i<count;++i) {
        const auto& h=hints[i];
        const auto w=unit(h);
        c.box(left,top+11,w,26,i==0?accent:Color{.18f,.22f,.29f,1},5);
        c.text(left+w/2,top+29,14,key(h),i==0?ink:white,Face::Bold,.5f);
        c.text(left+w+8,top+30,15,h.what,white,Face::Body);
        left+=w+40+gap;
    }
}

void ride_guide(Canvas& c,const HudState& s) {
    struct Control { const char* action; const char* keyboard; const char* pad; };
    const Control rows[]={
        {"加速","W","右扳机 RT"},{"刹车","S","左扳机 LT"},{"转向","A D","左摇杆"},
        {s.vehicle==VehicleId::Trail?"增压":"冲刺","Shift","下方键"},
        {"菜单","Esc","Start"},{"确认","Enter","下方键"},{"返回","Esc","右侧键"},
        {"查看大地图","M","菜单 → 地图"},{"切换地图","地图内 T","地图内 View"},
        {"车库","Tab","菜单 → 车库"},{"组装与切页","X  数字键","左侧键"},
        {"手动换挡","逗号  句号","左肩键  右肩键"},{"赛事中心","L","Back"},{"复位或重试","R","上面键"},
        {"倒回","Z","按左摇杆"},{"区间练习","F3","按右摇杆"}
    };
    const float w=std::min(c.w-24,576.f), h=std::min(c.h-24,724.f);
    const float x=(c.w-w)/2,y=(c.h-h)/2,pad=w<430?18.f:28.f;
    c.rect(0,0,c.w,c.h,{.01f,.02f,.05f,.42f});
    c.box(x,y,w,h,ink,14);
    c.text(x+pad,y+43,24,"操作指南",white,Face::Bold);
    c.box(x+w-pad-84,y+12,84,42,blue);
    c.text(x+w-pad-42,y+39,16,"返回",white,Face::Bold,.5f);
    c.hit(Action::Back,0,x+w-pad-84,y+12,84,42);
    const float column=(w-2*pad)/3;
    c.text(x+pad,y+85,15,"骑行动作",dim,Face::Body);
    c.text(x+pad+column,y+85,15,"键盘",ice,Face::Bold);
    c.text(x+pad+2*column,y+85,15,s.controller?"手柄已连接":"手柄",ice,Face::Bold);
    const float pitch=(h-210)/std::size(rows);
    float top=y+98;
    for(const auto& row:rows) {
        c.rect(x+pad,top,w-2*pad,1,hair);
        float base=top+pitch*.5f+6;
        c.text(x+pad,base,17,row.action,white,Face::Bold,0,column-8);
        c.text(x+pad+column,base,16,string(row.keyboard)=="A D"?s.shortcut("A")+"  "+s.shortcut("D"):s.shortcut(row.keyboard),white,Face::Body,0,column-8);
        c.text(x+pad+2*column,base,16,s.shortcut(row.pad),white,Face::Body,0,column);
        top+=pitch;
    }
    c.rect(x+pad,top,w-2*pad,1,hair);
    const float tw=w-2*pad;
    c.text(x+pad,top+29,15,"触屏可按住方向键横滑微调，摇杆上下滑动控速。",ice,Face::Body,0,tw);
    c.text(x+pad,top+57,15,"骑行设置可换手，也能调按键、摇杆与仪表大小。",dim,Face::Body,0,tw);
    c.text(x+pad,top+85,15,"鼠标在左半屏按住拖动，左右转向，上下控速。",dim,Face::Body,0,tw);
}
