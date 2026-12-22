// Keep the options in reading order. Only the independent Back control
// lives in the header. The same indices are used by touch and keyboard.
std::string_view settings_heading(Action action) {
    switch(action) {
    case Action::Detail: return "画面";
    case Action::TouchStyle: return "操控";
    case Action::Ghost: return "骑行";
    case Action::Mute: return "系统";
    default: return {};
    }
}

string menu_title(const HudState& s) {
    if(s.online_race) return "好友联机";
    switch(s.section) {
    case SettingsPage::RideTools: return "练习与回放";
    case SettingsPage::Create: return "创作工坊";
    case SettingsPage::Community: return "好友与挑战";
    case SettingsPage::Environment: return "骑行环境";
    case SettingsPage::Graphics: return "画质与帧率";
    case SettingsPage::Storage: return "作品与存档";
    case SettingsPage::Bindings: return "按键绑定";
    default: return s.options_open?"骑行设置":ride(s)+"已暂停";
    }
}

void option_row(Canvas& c,const HudState& s,const MenuEntry& row,int i,float x,float y,float w,float h) {
    const bool active=i==s.focus;
    const bool narrow=w<240, low=c.h<676 && !narrow;
    const float mid=y+h*.5f,left=x+(narrow?9:14),right=x+w-(narrow?10:15);
    const float size=narrow?15:low?18:h<43?16:17;
    const auto action=row.action;
    const Color fg=active?warning:ice;
    if(active) {
        c.gradient(x,y+1,w,h-2,{.264f,.176f,.132f,1},{.209f,.143f,.12f,1},8);
        c.box(x,y+h*.22f,3.5f,h*.56f,accent,1.75f);
    } else c.rect(left,y+h-1,right-left,1,{.71f,.83f,.87f,.11f});
    c.hit(action,i,x,y,w,h);
    const auto detail=std::string_view(row.detail);
    const float line=mid+size*.36f;
    if(menu_adjustable(action)) {
        // RideNavigation treats the left part of the row as decrement.
        c.box(left-3,mid-15,30,30,{1,1,1,.085f},6);
        c.box(right-27,mid-15,30,30,{1,1,1,.085f},6);
        for(float a:{left+12,right-12}) c.stroke(a-5,mid,a+5,mid,2,fg);
        c.stroke(right-12,mid-5,right-12,mid+5,2,fg);
        c.text(left+40,line,size,row.name,white,Face::Bold,0,(w-108)*.44f);
        c.text(right-40,line,size-1,detail,fg,Face::Bold,1,(w-108)*.51f);
        return;
    }
    switch(action) {
    case Action::Fxaa: case Action::VolumeLight: case Action::ShowFps: case Action::Developer:
    case Action::Fullscreen: case Action::Ghost: case Action::Mute: case Action::TrafficHints: {
        const bool on=action==Action::Fxaa?s.actual_graphics.details().fxaa:
                      action==Action::VolumeLight?s.actual_graphics.details().volume:
                      action==Action::ShowFps?s.graphics.show_fps:action==Action::Developer?s.graphics.developer:
                      action==Action::Fullscreen?s.fullscreen:action==Action::Ghost?s.ghost_enabled:
                      action==Action::TrafficHints?s.traffic_hints:!s.muted;
        const float scale=h<36?.82f:1.f;
        c.text(left,line,size,row.name,white,Face::Bold,0,right-left-44);
        c.box(right-40*scale,mid-11*scale,40*scale,22*scale,on?ice:Color{.24f,.30f,.34f,1},11*scale);
        c.disc(right-(on?11:29)*scale,mid,8*scale,on?ink:white);
        break;
    }
    case Action::Bindings: case Action::Environment: case Action::Storage:
    case Action::Guide: case Action::Sizes: case Action::Graphics: {
        const float l=narrow?mid-4:line;
        const float tw=narrow?right-left-20:(right-left-24)*.5f;
        c.text(left,l,size,row.name,white,Face::Bold,0,tw);
        c.text(narrow?left:right-21,narrow?mid+14:line-1,narrow?13:15,detail,dim,Face::Body,narrow?0:1,tw-4);
        c.chevron(right-3,mid,1,fg);
        break;
    }
    case Action::Detail: case Action::Camera: case Action::TouchStyle: case Action::TouchSide:
    case Action::Mode: case Action::Traffic: {
        const float text=narrow?13:15;
        const float bh=std::min(31.f,h-8);
        const float bw=std::min(w*(narrow?.51f:.52f),std::max(narrow?66.f:104.f,c.measure(detail,text,Face::Bold)+(narrow?19:35)));
        c.text(left,line,size,row.name,white,Face::Bold,0,right-left-bw-4);
        c.box(right-bw,mid-bh/2,bw,bh,{.8f,.87f,.94f,.085f},6);
        c.text(right-((narrow?12:17)+bw)*.5f,mid+text*.36f,text,detail,fg,Face::Bold,.5f,bw-(narrow?20:32));
        const float dot=right-(narrow?11:15);
        c.stroke(dot-4,mid-2,dot,mid+2,1.7f,fg);
        c.stroke(dot,mid+2,dot+4,mid-2,1.7f,fg);
        break;
    }
    case Action::Bind:
        c.text(left,line,size,row.name,white,Face::Bold,0,right-left-85);
        keycap(c,right,mid,detail,fg);
        break;
    default: {
        c.text(left,line,size,row.name,white,Face::Bold,0,(right-left)*(detail.empty()?1.f:.55f));
        c.text(right,line,15,detail,fg,Face::Body,1,(right-left)*.43f);
        break;
    }
    }
}

void menu(Canvas& c, const HudState& s) {
    // On a short display spend any spare canvas width on legibility. The
    // inputs use normalized hit boxes, independent of this page's scale.
    const float zoom=std::max(1.f,std::min({c.w/390.f,c.h/620.f,c.w/c.pixels}));
    c.w/=zoom;
    c.h/=zoom;
    auto rows=ride_menu(s);
    if(!s.options_open)for(auto& row:rows)row.detail=s.shortcut(row.detail);
    if(rows.size()>1 && rows[1].action==Action::Routes && rows[0].action==Action::Resume) {
        ride_home(c,s,rows);
        return;
    }
    const bool settings=s.options_open && !s.online_race;
    const bool main=settings && s.section==SettingsPage::Root;
    const bool back=!rows.empty() && rows.back().action==Action::Back;
    const int n=int(rows.size())-int(back);
    const bool dual=main ? c.w>=636 || c.h<763 : n>9 && (c.w>=640 || c.h<(s.section==SettingsPage::Graphics?575:735));
    const float panelWidth=dual?std::min(c.h<676?866.f:790.f,c.w):c.w<570?c.w:472.f;
    const bool small=panelWidth<490,narrow=dual && panelWidth<550;
    const float pad=narrow?12:small?20:32;
    const float x=pad-9*(1-s.reveal);
    const float content=panelWidth-2*pad;
    const float gap=dual?(narrow?10:29):0;
    const float column=dual?(content-gap)/2:content;
    const float header=small?70:87;
    const float hints=small?48:63;
    const float banner=main?(dual?36:23):0;
    int split=n;
    if(dual) {
        split=(n+1)/2;
        if(main)for(int i=0;i<n;++i) if(rows[i].action==Action::Ghost){ split=i;break; }
    }
    const int lines=std::max(split,n-split);
    const float pitch=std::min(settings?62.f:72.f,(c.h-header-hints-banner*(dual?2:4))/std::max(1,lines));
    const float inset=(c.h-header-hints-banner*(dual?2:4)-pitch*lines)*(settings?.18f:.4f);
    const float start=std::max(0.f,inset);
    c.rect(0,0,c.w,c.h,{.013f,.033f,.052f,.19f*s.reveal});
    c.rect(0,0,panelWidth,c.h,{.045f,.067f,.087f,.978f});
    const float l=c.w*c.margins.left,t=c.h*c.margins.top;
    c.gradient(-l,-t,panelWidth+l+(c.w==panelWidth?c.margins.right*c.w:0),t+c.h*.62f,
               {.135f,.19f,.226f,.7f},{.10f,.135f,.16f,0});
    c.rect(panelWidth-1,0,1,c.h,hair);
    if(c.w>panelWidth+285) {
        const float edge=c.w-32;
        const Color shade{.01f,.04f,.06f,.81f};
        c.gradient(panelWidth,c.h-171,c.w-panelWidth+c.margins.right*c.w,171+c.margins.bottom*c.h,
                   {.01f,.04f,.06f,0},shade);
        const float room=c.w-panelWidth-64;
        c.text(edge,c.h-63,25,s.map_label,white,Face::Bold,1,room);
        const auto vehicle=string(s.vehicle==VehicleId::Bike?"自行车":"摩托车");
        c.text(edge,c.h-33,16,vehicle+"    "+mode(s)+"模式    "+s.clock_label+"    "+weather(s),white,Face::Body,1,room);
    }
    const float titleMid=start+header*.51f;
    c.stroke(x+4,titleMid+13,x+9,titleMid-13,6,accent);
    c.text(x+24,titleMid+10,small?26:30,menu_title(s),white,Face::Bold,0,content-(back?142:40));
    if(back) {
        const bool active=s.focus==n;
        const float bw=small?85:107, bx=x+content-bw;
        c.box(bx,titleMid-21,bw,42,active?accent:Color{.85f,.9f,.98f,.10f},8);
        c.chevron(bx+19,titleMid,-1,active?ink:white);
        c.text(bx+bw*.5f+7,titleMid+6,16,"返回",active?ink:white,Face::Bold,.5f);
        c.hit(Action::Back,n,bx,titleMid-22,bw,44);
    }
    if(!main) c.rect(x,start+header-2,content,1,hair);
    float top=start+header;
    for(int i=0;i<n;++i) {
        const auto& row=rows[i];
        if(i==split) top=start+header;
        const float left=x+(i>=split?column+gap:0);
        if(main) {
            const auto group=settings_heading(row.action);
            if(!group.empty()) {
                c.text(left+4,top+banner-6,dual?15:14,group,ice,Face::Bold);
                c.rect(left+47,top+banner-11,column-51,1,hair);
                top+=banner;
            }
        }
        if(settings) option_row(c,s,row,i,left,top,column,pitch);
        else {
            const float mid=top+pitch*.5f;
            const bool active=i==s.focus;
            if(active) c.gradient(left,top+3,column,pitch-6,{1,.566f,.29f,1},accent,10);
            else c.rect(left+14,top+pitch-1,column-28,1,hair);
            icon(c,row.action,left+30,mid,active?ink:ice,1.1f);
            const bool key=!s.touch_ui && !s.controller && !row.detail.empty();
            c.text(left+59,mid+7,20,row.name,active?ink:white,Face::Bold,0,column-(key?158:98));
            if(key) keycap(c,left+column-16,mid,row.detail);
            else c.chevron(left+column-24,mid,1,active?ink:dim);
            c.hit(row.action,i,left,top,column,pitch);
        }
        top+=pitch;
    }
    c.rect(pad,c.h-hints+4,content,1,hair);
    if(!s.toast_text.empty() || s.loading_map) return;
    string hint=s.touch_ui?"轻触选择，滑出按钮取消":s.controller?"方向键选择      A 确认      B 返回":"方向键选择      Enter 确认      Esc 返回";
    if(s.section==SettingsPage::Bindings) hint="选择后按新键    退格恢复单项    Esc 取消";
    if(s.section==SettingsPage::Storage) hint=s.transfer_busy?"正在处理文件…":"使用中  "+s.current_profile+"    重启切换";
    if(s.section==SettingsPage::Environment) hint="左右调整，计时按发车环境记录";
    if(s.section==SettingsPage::Graphics) hint=fmt("当前 %s  %d × %d",graphics_labels[int(s.actual_graphics.quality)],
        s.world_width,s.world_height)+(s.frame_rate>0?fmt("    %d FPS",s.frame_rate):"");
    c.text(pad,c.h-hints*.5f+8,14,hint,dim,Face::Body,0,content-(main?122:0));
    if(main) c.text(panelWidth-pad,c.h-hints*.5f+8,13,s.release,dim,Face::Body,1,110);
}
