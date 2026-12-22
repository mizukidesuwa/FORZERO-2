void chart_line(Canvas &c, float x, float y, float X, float Y, float cx, float cy, float rx, float ry,
                float thickness, Color color) {
    float lo = 0, hi = 1;
    const float dx = X - x, dy = Y - y;
    const auto clip = [&](float p, float d, float r) {
        if (std::abs(d) < .001f)
            return std::abs(p) <= r;
        const float u = (-r - p) / d, v = (r - p) / d;
        lo = std::max(lo, std::min(u, v));
        hi = std::min(hi, std::max(u, v));
        return hi > lo;
    };
    if (clip(x - cx, dx, rx) && clip(y - cy, dy, ry))
        c.stroke(x + lo * dx, y + lo * dy, x + hi * dx, y + hi * dy, thickness, color);
}

// Plot the saved path, including routes whose source network isn't loaded.
void course_diagram(Canvas& c,const HudState& s,const CustomRoute& route,float x,float y,float w,float h) {
    c.gradient(x,y,w,h,{.102f,.157f,.183f,1},{.053f,.088f,.115f,1},12);
    if(route.gates.empty()) return;
    const int n=int(route.gates.size());
    const bool named=route.gate_names.size()==route.gates.size() && n>1;
    const bool reference=named && s.medals && s.medals->splits_ms.size()==route.gates.size();
    const bool timeline=named && w>=555 && h>=176;
    const float key=timeline?std::clamp(w*.32f,202.f,278.f):0;
    const float width=w-key;
    const float margin=h<140?13:23;
    const CoursePlot plot(route,x+margin,y+margin,width-2*margin,h-2*margin);
    for(float i=x+18;i<x+width-10;i+=29)
        for(float j=y+16;j<y+h-10;j+=29) c.disc(i,j,1.1f,{.60f,.78f,.82f,.15f});
    if(s.course_roads) {
        const float line=std::clamp(float(plot.scale)*2,1.25f,4.f);
        for(const auto& seg:*s.course_roads) {
            const Vec3 a{seg.x,0,seg.z},b{seg.end_x,0,seg.end_z};
            chart_line(c,plot.px(a),plot.py(a),plot.px(b),plot.py(b),x+width/2,y+h/2,
                       width/2-5,h/2-6,line,{.19f,.275f,.33f,1});
        }
    }
    const float weight=std::clamp(h/70,2.5f,5.f);
    plot.trace(c,weight+4,ink);
    plot.trace(c,weight,accent);
    // Aim for a handful of arrows even with many hairpins or several laps.
    const float interval=std::max(85.f,float(plot.scale*route.length_m/std::max(1,route.laps))*.17f);
    float remaining=interval*.43f;
    for(size_t i=1;i<plot.count;++i) {
        const auto a=plot.sample(i-1),b=plot.sample(i);
        const float dx=plot.px(b)-plot.px(a),dy=plot.py(b)-plot.py(a);
        const float len=std::hypot(dx,dy);
        if(len<.001f) continue;
        while(remaining<len) {
            const float u=dx/len,v=dy/len;
            const float X=plot.px(a)+remaining*u,Y=plot.py(a)+remaining*v;
            for(float sign:{-1.f,1.f})
                c.stroke(X-6*u-sign*4*v,Y-6*v+sign*4*u,X+u,Y+v,2.5f,white);
            remaining+=interval;
        }
        remaining-=len;
    }
    const float r=std::clamp(h/56,4.f,7.f);
    const auto start=route.gates.front().pos,end=route.gates.back().pos;
    for(int i=1;i<n-1;++i) {
        const auto& p=route.gates[i].pos;
        c.disc(plot.px(p),plot.py(p),weight*.78f,ink);
        c.disc(plot.px(p),plot.py(p),weight*.53f,white);
    }
    c.disc(plot.px(start),plot.py(start),r+2,ink);
    c.disc(plot.px(start),plot.py(start),r,ice);
    c.disc(plot.px(start),plot.py(start),r*.48f,ink);
    if(std::hypot(plot.px(end)-plot.px(start),plot.py(end)-plot.py(start))>r*2+3) {
        const float a=plot.px(end),b=plot.py(end);
        c.box(a-r-1,b-r-1,2*r+2,2*r+2,white,2);
        c.rect(a-r,b-r,r,r,ink); c.rect(a,b,r,r,ink);
    }
    const float north=x+width-21;
    c.text(north,y+22,12,"N",dim,Face::Bold,.5f);
    c.stroke(north-4,y+35,north,y+27,2,dim);
    c.stroke(north,y+27,north+4,y+35,2,dim);
    if(timeline) {
        const float left=x+width+19,right=x+w-19;
        c.rect(x+width,y+19,1,h-38,hair);
        c.text(left,y+31,14,"沿途检查门",dim,Face::Bold);
        if(reference) c.text(right,y+31,13,"参考用时",dim,Face::Bold,1);
        const int rows=std::min(n,std::clamp(int((h-48)/46),3,6));
        const float first=y+59,last=y+h-27;
        c.rect(left+4,first,1.5f,last-first,hair);
        for(int i=0;i<rows;++i) {
            const int k=int(std::round(double(n-1)*i/(rows-1)));
            const float cy=first+(last-first)*i/(rows-1);
            const Color color=i==0?ice:i+1==rows?accent:dim;
            c.disc(left+5,cy,7,{.078f,.12f,.15f,1});
            c.disc(left+5,cy,4,color);
            const float maxW=right-left-21-(reference?80:0);
            c.text(left+20,cy+5,16,route.gate_names[k],white,Face::Bold,0,maxW);
            if(reference) c.text(right,cy+5,14,format_race_time(s.medals->splits_ms[k]),color,Face::Bold,1,75);
        }
    } else if(h>=140 && named && route.gate_names.front()!="起点") {
        const string label=route.gate_names.front()+"  →  "+route.gate_names.back();
        const float bw=std::min(w*.62f,c.measure(label,13,Face::Bold)+22);
        c.box(x+9,y+9,bw,27,ink,6);
        c.text(x+19,y+27,13,label,white,Face::Bold,0,bw-20);
    }
}

void race_button(Canvas &c, Action action, int i, float x, float y, float w, float h, const string &text,
                 bool primary = false, Color color = white) {
    if(primary) c.gradient(x,y,w,h,{1,.545f,.257f,1},accent,9);
    else c.box(x,y,w,h,{.12f,.165f,.196f,1},8);
    c.text(x+w*.5f,y+h*.5f+6,primary?19:16,text,primary?ink:color,Face::Bold,.5f,w-16);
    c.hit(action,i,x,y,w,h);
}

Color medal_color(const MedalTargets& m,double time) {
    if(time<=m.author_ms) return {.83f,.64f,1,1};
    if(time<=m.gold_ms) return {1,.82f,.38f,1};
    if(time<=m.silver_ms) return {.84f,.9f,1,1};
    return {1,.66f,.46f,1};
}

void route_library(Canvas& c,const HudState& s) {
    const bool wide=c.w>=810;
    const float pad=wide?std::clamp(c.w*.022f,18.f,32.f):15.f;
    const float top=wide?82:112,bottom=c.h-(wide?52:15);
    const float list=wide?std::min(470.f,c.w*.39f):c.w;
    const float inner=list-pad*2,share_y=wide?bottom-43:62;
    const int n=int(s.route_items.size());
    const float pitch=wide?std::clamp(c.h*.10f,65.f,83.f):c.h>760?54.f:48.f;
    const int rows=wide?std::max(3,int((share_y-top-45)/pitch)):std::clamp(int((c.h-500)/pitch),2,5);
    const bool pages=n>rows;
    const float page_space=!wide && pages?110:0;
    const int base=std::clamp(s.route_cursor-rows/2,0,std::max(0,n-rows));

    c.rect(0,0,c.w,c.h,{.028f,.045f,.06f,.93f});
    if(wide) {
        c.rect(0,0,list,c.h,{.055f,.082f,.107f,.91f});
        c.rect(list,0,1,c.h,hair);
    }
    const float head=wide?39:31;
    c.chevron(pad+6,head,-1,ice);
    c.text(pad+25,head+9,wide?26:23,"赛事中心",white,Face::Bold);
    c.hit(Action::Back,0,0,3,pad+131,head*2-5);
    if(s.workshop_available) {
        const float width=std::min(146.f,inner-138);
        race_button(c,Action::OpenEditor,0,list-pad-width,head-21,width,42,
                    string(s.draft_available?"继续绘制":"绘制新路线")+(s.touch_ui?"":"   N"),false,ice);
    }
    const float share=(inner-8-page_space)*.5f;
    race_button(c,Action::RouteCopy,0,pad,share_y,share,42,"复制路线",false,dim);
    race_button(c,Action::RoutePaste,0,pad+share+8,share_y,share,42,"粘贴路线",false,dim);
    for(int i=base;i<std::min(base+rows,n);++i) {
        const auto& item=s.route_items[i];
        const auto& course=item.route;
        const bool selected=i==s.route_cursor;
        const float y=top+pitch*(i-base),mid=y+(pitch-5)*.5f;
        if(selected) {
            c.gradient(pad,y,inner,pitch-5,{.34f,.196f,.136f,1},{.253f,.133f,.09f,1},9);
            c.box(pad,y+9,3,pitch-23,accent,1.5f);
        } else if(i+1<std::min(n,base+rows)) c.rect(pad+6,y+pitch-3,inner-12,1,hair);
        const string type=course.id.starts_with("designed-")?"原创":course.official?"官方":item.builtin?"经典":"自制";
        const auto label=item.builtin?route_title(course.name):course.name;
        if(wide) {
            const float size=std::min(pitch-19,58.f);
            if(!course.gates.empty()) {
                const CoursePlot preview(course,pad+12,mid-size/2+3,size,size-6);
                preview.trace(c,2.5f,selected?warning:Color{.60f,.75f,.80f,1});
            }
            const float tx=pad+size+24,end=list-pad-12;
            c.text(tx,mid-2,18,label,white,Face::Bold,0,end-tx);
            const auto detail=course.length_m>0 ? fmt("%.2f km",course.length_m*.001) :
                                                   fmt("%d 道门",course.timed_gate_count());
            c.text(tx,mid+19,14,type+"   "+detail,selected?warning:dim,Face::Bold,0,(end-tx)*.55f);
            const auto score=item.pb_ms ? format_race_time(*item.pb_ms) :
                                         course.length_m>0?fmt("%d 道门",course.timed_gate_count()):string{};
            c.text(end,mid+19,14,score,item.pb_ms?ice:dim,Face::Bold,1,(end-tx)*.43f);
        } else {
            c.text(pad+11,mid+5,13,type,selected?warning:dim,Face::Bold);
            c.text(pad+49,mid+6,17,label,white,Face::Bold,0,inner-157);
            c.text(list-pad-11,mid+5,14,item.pb_ms?format_race_time(*item.pb_ms):fmt("%d 道门",course.timed_gate_count()),
                   selected?white:ice,Face::Bold,1,90);
        }
        c.hit(Action::RoutePick,i,pad,y,inner,pitch-5);
    }
    const float foot=top+pitch*std::min(rows,n);
    if(pages) {
        if(wide) c.text(list*.5f,foot+26,14,fmt("第 %d 项，共 %d 项",s.route_cursor+1,n),dim,Face::Body,.5f);
        for(int d:{-1,1}) {
            const float bx=wide?(d<0?pad:list-pad-74):list-pad-(d<0?101:47);
            const float by=wide?foot:share_y,bw=wide?74:47;
            c.box(bx,by,bw,42,{.12f,.165f,.196f,1},8);
            c.chevron(bx+bw/2,by+21,float(d),ice);
            c.hit(Action::Page,d*rows,bx,by,bw,42);
        }
    }
    if(!s.route_preview || !n) return;
    const auto& route=*s.route_preview;
    const auto& entry=s.route_items[s.route_cursor];
    const float x=wide?list+pad:pad,w=c.w-x-pad;
    const float y=wide?28:foot+10;
    const float mark=wide?37:0;
    if(wide) race_flag(c,x+4,y,25,accent);
    c.text(x+mark,y+21,wide?27:21,route_title(route.name),white,Face::Bold,0,w-mark-106);
    const auto stat=route.length_m>0?fmt("%.2f km",route.length_m*.001):fmt("%d 道门",route.timed_gate_count());
    c.text(x+w,y+20,wide?19:16,stat,ice,Face::Bold,1,97);
    const auto budget = build_cost(s.vehicle, s.parts, s.budget_class,s.tuning);
    const float action_y = bottom - 54;
    const float tools = action_y - 57;
    const float info = tools - 80;
    const float graph_y=y+(wide?42:33),graph_h=info-graph_y-(s.can_reverse?59:10);
    if (s.can_reverse) {
        const float half = (w-8)*.5f;
        race_button(c,Action::Direction,0,x,info-50,half,42,
                    string(s.reverse ? "反向" : "正向") + (s.touch_ui ? "  ›" : "   ←"),false,ice);
        if (s.can_repeat)
            race_button(c,Action::Laps,0,x+half+8,info-50,half,42,
                        fmt("%d 圈",s.laps)+(s.laps>1?fmt("   每圈 %.2f km",route.length_m*.001/s.laps):string{})+
                        (s.touch_ui ? "  ›" : "   →"),false,ice);
        else
            c.text(x+half+8+half*.5f,info-23,15,"单程",dim,Face::Body,.5f);
    }
    if (graph_h >= 65)
        course_diagram(c, s, route, x, graph_y, w, graph_h);
    constexpr const char* road_conditions[]{"无车流","稀疏车流","标准车流","高峰车流"};
    const auto conditions=(w>560 ? s.map_label+"    " : string{}) + weather(s)+"    "+road_conditions[s.traffic];
    c.text(x, info + 16, 15, conditions, dim, Face::Body, 0, w * .55f);
    c.text(x + w, info + 16, 15, entry.pb_ms ? "最佳 " + format_race_time(*entry.pb_ms) : "暂无成绩", ice, Face::Bold,
           1);
    const string limit = budget.limit > 0                       ? fmt("预算 %d 元", budget.limit)
                         : s.budget_class == BudgetClass::Party ? "派对组"
                                                                : "不限预算";
    c.box(x,info+27,w,45,{.088f,.132f,.158f,1},8);
    c.text(x + 12, info + 56, 16, string(s.vehicle == VehicleId::Bike ? "自行车" : "摩托车") + "    " + limit, white,
           Face::Bold, 0, w * .55f);
    c.text(x + w - 32, info + 56, 16, fmt("装车 %d 元", budget.total_price), budget.valid ? ice : warning, Face::Bold,
           1, w * .38f);
    c.chevron(x + w - 16, info + 49, 1, ice);
    c.hit(Action::Garage, 0, x, info + 27, w, 45);
    const bool edit = s.workshop_available && !route.waypoints.empty();
    if (!entry.builtin) {
        const float bw = (w - (edit ? 16 : 8)) / (edit ? 3 : 2);
        race_button(c, Action::RouteRename, 0, x, tools, bw, 46, "改名");
        if (edit)
            race_button(c, Action::OpenEditor, 1, x + bw + 8, tools, bw, 46, "编辑副本");
        race_button(c, Action::RouteDelete, 0, x + w - bw, tools, bw, 46, "删除", false, warning);
    } else if (s.medals) {
        const auto& m=*s.medals;
        if (m.eligible) {
            const double times[]{m.author_ms,m.gold_ms,m.silver_ms,m.bronze_ms};
            const auto earned=entry.pb_ms ? m.medal(*entry.pb_ms) : string{};
            for (int i=0;i<4;++i) {
                const auto label=m.medal(times[i]);
                const float at=x+(i+.5f)*w/4;
                const bool won=!earned.empty() && earned==label;
                const Color tone=medal_color(m,times[i]);
                if(won) c.box(x+i*w/4+1,tools,w/4-2,47,blend_tint(ink,tone,.2f),7);
                const float cx=at-18;
                for(float sign:{-1.f,1.f})
                    c.stroke(cx+4*sign,tools+4,cx,tools+11,3.5f,tone);
                c.disc(cx,tools+14,5.5f,tone);
                if(!won) c.disc(cx,tools+14,3,ink);
                c.text(at+8,tools+17,14,label,tone,Face::Bold,.5f);
                c.text(at,tools+39,14,format_race_time(times[i]),white,Face::Bold,.5f,w/4-5);
            }
        } else c.text(x,tools+28,15,"仅记录个人最佳    参考用时 "+format_race_time(m.benchmark_ms),dim,Face::Body,0,w);
    } else
        c.text(x, tools + 29, 15,
               s.workshop_available ? "可在路线工坊绘制自己的路线" : "自由骑行时可以沿途放置检查门", dim);
    const float side = (w - 16) * .29f, start_x = x + 2 * (side + 8);
    race_button(c, Action::Garage, 0, x, action_y, side, 54, s.touch_ui ? "进车库" : "车库   Tab");
    race_button(c, Action::Activities, 0, x + side + 8, action_y, side, 54, s.touch_ui ? "更多玩法" : "更多玩法   J");
    race_button(c, Action::Select, s.route_cursor, start_x, action_y, x + w - start_x, 54,
                s.touch_ui ? "开始计时" : "开始计时   Enter", true);
    if (wide)
        c.text(pad,c.h-22,14,s.touch_ui ? "轻触配装栏进入车库" :
               "↑ ↓ 选择    Ctrl+C 复制    Ctrl+V 粘贴    F2 改名",dim,Face::Body,0,inner);
    if (!s.confirm_delete && !s.renaming_route)
        return;
    if (c.buttons)
        c.buttons->clear();
    c.rect(0, 0, c.w, c.h, {0, 0, .02f, .75f});
    const float bw = std::min(430.f, c.w - 28), bx = (c.w - bw) * .5f, by = std::min(c.h * .29f, 230.f);
    c.box(bx, by, bw, 186, panel);
    c.text(bx + 20, by + 39, 21, s.renaming_route ? "路线名称" : "确定删除这条路线吗？", white, Face::Bold);
    c.box(bx + 18, by + 55, bw - 36, 47, ink);
    c.text(bx + 30, by + 85, 18, s.renaming_route ? s.route_input + "│" : route.name, ice, Face::Body, 0, bw - 60);
    race_button(c, Action::Back, 0, bx + 18, by + 119, bw * .5f - 24, 47, "取消");
    race_button(c, s.renaming_route ? Action::RouteRename : Action::RouteDelete, 1, bx + bw * .5f + 6, by + 119,
                bw * .5f - 24, 47, s.renaming_route ? "保存" : "确认删除", true);
}

void trial_result(Canvas& c,const HudState& s) {
    const auto& run=*s.result;
    const int first=s.first_timed_gate,n=int(run.splits_ms.size());
    const int pages=std::max(1,(n-first+4)/5);
    const int page=std::clamp(s.split_page,0,pages-1);
    const bool named=s.route_preview && int(s.route_preview->gate_names.size())==n;
    const bool reference=s.medals && int(s.medals->splits_ms.size())==n;
    const bool wide=c.w>=768;
    const float w=std::min(c.w-30,wide?670.f:504.f),x=(c.w-w)*.5f;
    const float pad=wide?25:17,left=x+pad,right=x+w-pad;
    const float header=wide?154:145,pitch=wide?35:34;
    const float grid=35+pitch*std::min(5,n-first);
    const float height=header+grid+(pages>1?46:0)+(s.advice?48:0)+133;
    const float y=(c.h-height)*.5f;
    c.rect(0,0,c.w,c.h,{.016f,.03f,.05f,.58f});
    c.box(x,y,w,height,{.046f,.073f,.097f,.985f},15);
    c.gradient(x,y,w,header,{.155f,.218f,.24f,1},{.058f,.094f,.119f,1},15);
    const auto medal=s.medals?s.medals->medal(run.time_ms):string{};
    const auto heading=s.isolated?string("挑战完成"):s.team?fmt("车队赛第 %d 名",s.team_rank):
                       s.last_new_pb?string(s.last_finish_delta_ms?"刷新个人最佳":"首次完赛"):string("计时完成");
    const auto color=s.last_new_pb?ice:accent;
    race_flag(c,left+4,y+19,22,color);
    c.text(left+35,y+37,wide?22:19,heading,color,Face::Bold,0,w*.52f-34);
    c.text(right,y+36,16,route_title(s.route_name),white,Face::Bold,1,w*.44f-pad);
    const float right_clock=wide?left+275:right-(!medal.empty() || s.last_finish_delta_ms?91:0);
    c.text(left-2,y+99,wide?52:43,format_race_time(run.time_ms),white,Face::Sport,0,right_clock-left);
    if(wide && s.route_preview && !s.route_preview->gates.empty()) {
        const CoursePlot preview(*s.route_preview,right-135,y+55,132,header-77);
        preview.trace(c,3.5f,{.45f,.72f,.71f,1});
        c.disc(preview.px(preview.sample(preview.count-1)),preview.py(preview.sample(preview.count-1)),5,ice);
        c.disc(preview.px(preview.sample(0)),preview.py(preview.sample(0)),5,accent);
    }
    const float info_end=wide?right-164:right;
    if(!medal.empty()) {
        const Color tone=medal_color(*s.medals,run.time_ms);
        const float mid=y+(s.last_finish_delta_ms?68:84);
        c.box(info_end-65,mid-13,65,26,blend_tint(ink,tone,.19f),6);
        c.text(info_end-32.5f,mid+5,15,medal,tone,Face::Bold,.5f);
    }
    if(s.last_finish_delta_ms)
        c.text(info_end,y+(medal.empty()?94:106),wide?20:16,format_delta_time(*s.last_finish_delta_ms),
               *s.last_finish_delta_ms<=0?ice:warning,Face::Bold,1,wide?124:85);
    const auto summary=s.isolated?s.challenge_result:s.team_unranked?"娱乐改装不计榜":
                       s.team?fmt("本赛道同档胜场 %d",s.team_wins):
                       s.pb_ms?"个人最佳  "+format_race_time(*s.pb_ms):"首次完赛";
    c.text(left,y+header-18,16,summary,dim,Face::Body,0,info_end-left-83);
    c.text(info_end,y+header-18,15,fmt("%d 道门",n-first),dim,Face::Bold,1,77);

    const float top=y+header,span=right-left;
    const float seg=left+span*(reference?.516f:.63f),sum=reference?left+span*.766f:right;
    const float name_w=span*(reference?.26f:.345f);
    c.text(left,top+23,14,"检查门",dim,Face::Bold);
    c.text(seg,top+23,14,"本段用时",dim,Face::Bold,1);
    c.text(sum,top+23,14,"累计用时",dim,Face::Bold,1);
    if(reference) c.text(right,top+23,14,"较参考",dim,Face::Bold,1);
    c.rect(left,top+33,span,1,hair);
    for(int i=first+page*5;i<std::min(n,first+page*5+5);++i) {
        const float yy=top+35+pitch*((i-first)%5);
        const int stride=s.laps>1?(n-1)/s.laps:0;
        const bool lap_end=stride>0 && i>0 && i%stride==0;
        const bool finish=i==n-1;
        const string label=lap_end?fmt("第 %d 圈",i/stride):named && !s.route_preview->gate_names[i].empty()?
                           s.route_preview->gate_names[i]:finish?"终点":fmt("第 %d 门",i-first+1);
        if(finish) c.box(left-7,yy+1,span+14,pitch-2,{.093f,.196f,.195f,1},6);
        else if((i-first)%5!=4) c.rect(left,yy+pitch-.5f,span,.7f,hair);
        const float baseline=yy+pitch*.5f+5;
        const float index_w=named && !lap_end && !finish && name_w>=104?29:0;
        if(index_w>0) c.text(left,baseline,13,fmt("%02d",i-first+1),dim,Face::Bold,0,index_w-4);
        c.text(left+index_w,baseline,16,label,finish?ice:white,Face::Bold,0,name_w-index_w);
        c.text(seg,baseline,16,format_race_time(run.splits_ms[i]-(i?run.splits_ms[i-1]:0.)),
               dim,Face::Body,1,seg-left-name_w-6);
        c.text(sum,baseline,16,format_race_time(run.splits_ms[i]),white,Face::Bold,1,sum-seg-6);
        if(reference) {
            const double delta=run.splits_ms[i]-s.medals->splits_ms[i];
            c.text(right,baseline,15,format_delta_time(delta),delta<=0?ice:warning,Face::Bold,1,right-sum-5);
        }
    }
    if(pages>1) {
        const float nav=top+grid+4;
        c.text(c.w*.5f,nav+26,14,fmt("第 %d 页，共 %d 页",page+1,pages),dim,Face::Body,.5f);
        if(page) race_button(c,Action::ResultPage,-1,left,nav,80,40,"上一页");
        if(page+1<pages) race_button(c,Action::ResultPage,1,right-80,nav,80,40,"下一页");
    }
    if (s.advice) {
        const auto& tip=*s.advice;
        const auto cost=build_cost(run.vehicle,tip.parts,s.budget_class,tip.tuning);
        auto name=part_labels::part_name(run.vehicle,tip.slot,tip.part);
        if (tip.tuning.assembly && tip.slot==1 && run.vehicle==VehicleId::Bike) {
            const auto drive=resolve_assembly(*tip.tuning.assembly);
            name=fmt("前 %d 齿、后 %d 齿",drive.ring,drive.cog);
        }
        const auto label=fmt("%s占时 %d%%，试试",tip.slot?"爬坡":"碎石路",tip.percent)
            +name
            +(cost.over?fmt("，超出预算 ¥%d",cost.over):fmt("，整车 ¥%d",cost.total_price));
        race_button(c,Action::Garage,1,x+20,y+height-170,w-40,40,label+"  ›");
    }
    race_button(c, Action::Playback, 0, x + 20, y + height - 124, w * .5f - 24, 50,
                s.touch_ui ? "查看回放" : "查看回放   F2");
    race_button(c, Action::Retry, 0, x + w * .5f + 4, y + height - 124, w * .5f - 24, 50,
                s.touch_ui ? "立即重试" : "立即重试   R", true);
    race_button(c, s.isolated ? Action::Challenges : Action::Routes, 0, x + 20, y + height - 66, w * .5f - 24, 46, s.isolated ? "返回挑战" : "赛前准备");
    race_button(c, Action::Leave, 0, x + w * .5f + 4, y + height - 66, w * .5f - 24, 46, "自由骑行");
}
