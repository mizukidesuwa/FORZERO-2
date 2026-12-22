void draw_activity_panel(Canvas& c, const HudState& s) {
    const float w = std::min(c.w - 24, 560.f), x = (c.w - w) * .5f;
    const float y = (c.h - 508) * .5f, l=x+20, r=x+w-20, inner=w-40;
    c.rect(0,0,c.w,c.h,{0,.02f,.04f,.46f});
    c.box(x,y,w,508,ink,14);
    c.rect(l,y,66,4,ice);
    c.chevron(l+6,y+38,-1,ice);
    c.text(l+26,y+46,23,"骑行活动",white,Face::Bold);
    c.hit(Action::Back,0,x,y,172,62);
    c.text(r,y+44,15,s.map_label,dim,Face::Body,1,inner-156);
    const char* names[]{"车队赛","影子追捕","闪送"};
    const float span=(inner+8)/3;
    for (int i=0;i<3;++i)
        race_button(c,Action::EventTab,i,l+i*span,y+75,span-8,48,names[i],s.event_tab==i);
    const int tab=s.event_tab;
    const auto& p=*s.progress;
    c.text(l,y+160,15,tab==2 ? "送达地点" : "比赛路线",dim);
    c.text(r,y+160,15,tab==0 ? fmt("同档胜场 %d",s.team_wins) :
           tab==1 ? fmt("已追上 %d 次",p.wins) : fmt("已送达 %d 单",p.total_deliveries),ice,Face::Bold,1);
    c.box(l,y+174,inner,77,{.055f,.105f,.185f,1});
    for (int i:{-1,1}) {
        c.chevron(i<0?l+21:r-21,y+212,i,ice);
        c.hit(Action::EventChoice,i,i<0?l:r-56,y+174,56,77);
    }
    c.text(c.w/2,y+207,21,route_title(s.event_title),white,Face::Bold,.5f,inner-98);
    c.text(c.w/2,y+232,14,s.event_note,dim,Face::Body,.5f,inner-98);
    constexpr const char* levels[]{"标准","强劲","精英","个人最佳"};
    if (!tab) {
        race_button(c,Action::EventOption,0,l,y+268,inner*.5f-4,48,fmt("%d 名对手",s.team_size));
        race_button(c,Action::EventOption,1,l+inner*.5f+4,y+268,inner*.5f-4,48,levels[s.difficulty],false,ice);
    } else if (tab==1) {
        race_button(c,Action::EventOption,1,l,y+268,inner,48,s.strong?"强力追捕":"标准追捕",false,ice);
    } else {
        c.text(l,y+298,16,fmt("最长连续送达 %d 单",p.best_streak),white,Face::Bold);
    }
    c.text(l,y+348,16,tab==0 ? "紧跟前车积累尾流，蓄满后向侧面切出。" :
           tab==1 ? "目标先出发三秒，贴近并跟住它。" : "沿导航送到地标，连续接单时碰撞会扣时。",white,Face::Body,0,inner);
    c.text(l,y+375,15,tab==0 ? "车队赛只记胜场，个人计时成绩不变。" :
           tab==1 ? "目标离开视线后，地图会短暂保留线索。" : "连续接单时优先指引最近的一单。",dim,Face::Body,0,inner);
    race_button(c,Action::EventStart,0,l,y+396,inner,56,tab==0?"参加车队赛":tab==1?"开始追捕":"原地接单",true);
    c.text(c.w/2,y+485,14,s.touch_ui?"轻触选项切换设置":"左右换活动    上下换地点    Q 和 E 调整    Enter 开始",dim,Face::Body,.5f,inner);
}

void draw_event_status(Canvas& c, const HudState& s) {
    const auto& e=s.navigation ? *s.navigation : *s.event;
    const TouchDashboard f(c,s);
    const bool compact=s.touch_ui;
    const float w=compact?f.timer_w:std::min(372.f,c.w-32),x=compact?f.timer_x:(c.w-w)*.5f;
    const float y=compact?f.timer_y:c.w<650?262:c.w<1050?84:25;
    c.box(x,y,w,compact?f.row:94,compact?Color{.021f,.05f,.076f,.82f}:panel,10);
    if(!compact) c.rect(x+16,y,48,3,ice);
    string title, detail;
    double angle=0;
    bool arrow=false;
    if (e.chase()) {
        title=e.strong() ? "强力追捕" : "影子追捕";
        if (e.countdown()) detail=fmt("等目标先走，%d 秒后出发",int(std::ceil(e.countdown_ms()*.001)));
        else if (e.visible_runner()) detail=e.lock_ms()>0 ? fmt("锁定 %d%%",int(e.lock_ms()/6.5)) : fmt("目标在视线内    %.1f 米",e.distance());
        else if (const auto ping=e.ping()) detail=ping->landmark.empty() ? "留意地图上的最后位置" : "上次出现于"+string(ping->landmark);
        else detail="寻找逃跑影子";
    } else {
        const auto& g=e.guide();
        title=s.navigation?s.destination_name:e.target() ? string(e.target()->name) : "闪送";
        angle=g.heading-s.heading;
        arrow=true;
        detail=fmt("还剩 %.0f 米",g.distance);
        if (g.turn_now) detail+=g.turn>0?"    现在右转":"    现在左转";
        else if (g.turn_distance>0) detail+=fmt("    %.0f 米后",std::ceil(g.turn_distance/5)*5)+string(g.turn>0?"右转":"左转");
    }
    const auto status=s.navigation?(e.guide().line.empty()?"直线指引":"导航中"):
                      e.chase()?format_race_time(e.elapsed_ms()):fmt("剩余 %.1f 秒",e.remaining_sec());
    const Color tone=!s.navigation && !e.chase() && e.remaining_sec()<10?warning:ice;
    if(compact) {
        const float u=f.u,left=x+(arrow?42:11)*u;
        const float end=x+w-11*u;
        c.text(left,y+17*u,14*u,title,white,Face::Bold,0,end-left-c.measure(status,13*u,Face::Bold)-7*u);
        c.text(end,y+17*u,13*u,status,tone,Face::Bold,1);
        c.text(left,y+36*u,15*u,detail,dim,Face::Bold,0,end-left);
    } else {
        c.text(x+16,y+32,20,title,white,Face::Bold,0,w-164);
        c.text(x+w-16,y+32,18,status,tone,Face::Bold,1);
        c.text(x+16,y+71,16,detail,dim,Face::Body,0,w-68);
    }
    if (arrow) {
        const float a=float(angle), dx=std::sin(a), dy=-std::cos(a);
        const float u=compact?f.u:1.f, X=compact?x+21*u:x+w-33,Y=compact?y+22*u:y+65;
        c.stroke(X-dx*11*u,Y-dy*11*u,X+dx*12*u,Y+dy*12*u,3*u,ice);
        for (float k:{-1.f,1.f}) c.stroke(X-dy*k*9*u,Y+dx*k*9*u,X+dx*12*u,Y+dy*12*u,3*u,ice);
    }
}

void draw_event_result(Canvas& c, const HudState& s) {
    const auto& e=*s.event;
    const float w=std::min(c.w-32,424.f),x=(c.w-w)/2,y=(c.h-290)/2;
    const bool won=e.phase()==ActivityPhase::Caught || e.phase()==ActivityPhase::Delivered;
    c.rect(0,0,c.w,c.h,{0,0,.02f,.4f});
    c.box(x,y,w,290,ink,12);
    c.rect(x+20,y,70,4,won?ice:warning);
    c.text(x+22,y+48,24,e.chase()?(won?"追捕成功":"目标逃脱"):(won?"已送达":"配送时间到"),won?ice:warning,Face::Bold);
    c.text(x+20,y+111,37,e.chase()?format_race_time(e.elapsed_ms()):fmt("本次送达 %d 单",e.deliveries()),white,Face::Bold);
    const auto& p=*s.progress;
    c.text(x+22,y+152,16,e.unranked()?"娱乐改装不计榜":e.chase()?(e.new_best()?"刷新追捕纪录":fmt("参加 %d 次，成功 %d 次",p.attempts,p.wins)):
            fmt("累计送达 %d 单，最长连续 %d 单",p.total_deliveries,p.best_streak),dim,Face::Body,0,w-42);
    const float span=(w-32)/3;
    race_button(c,Action::Leave,0,x+20,y+189,span-8,54,"自由骑行");
    race_button(c,Action::Playback,0,x+20+span,y+189,span-8,54,
                s.touch_ui || w<400?"查看回放":"回放  F2");
    race_button(c,Action::Retry,0,x+20+2*span,y+189,span-8,54,"再来一次",true);
}
