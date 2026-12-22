void section_button(Canvas& c,Action a,int index,float x,float y,float w,const string& label,bool primary){
    c.gradient(x,y,w,46,primary?blend_tint(accent,white,.13f):Color{.17f,.224f,.255f,1},
               primary?accent:Color{.105f,.154f,.194f,1},9);
    c.stroke(x+9,y+.5f,x+w-9,y+.5f,1,hair);
    c.text(x+w/2,y+29,16,label,primary?key_ink:white,Face::Bold,.5f,w-12);
    c.hit(a,index,x,y,w,46);
}
void draw_section_editor(Canvas& c,const HudState& s){
    const auto& e=*s.trim;
    const auto& p=*s.history;
    const bool narrow=c.w<660;
    const bool side=c.w>=990;
    const float w=side?std::min(510.f,c.w*.425f):std::min(c.w-24,820.f);
    const float x=side?c.w-w-22:(c.w-w)/2,y=c.h-249;
    const string hint=s.controller?"上下选择起终点    左右微调    X 预览    A 开始":
        s.touch_ui?"拖动两端选取路段":"拖动两端选段    上下选择起终点    左右微调";
    const float header=narrow?166.f:std::min(c.w-166,193+c.measure(hint,15,Face::Body));
    dial_panel(c,16,16,header,54);
    icon(c,Action::Section,44,43,accent);
    c.text(68,51,22,"区间练习",white,Face::Bold);
    if(!narrow) c.text(180,49,15,hint,dim,Face::Body,0,header-180);
    section_button(c,Action::Back,0,c.w-124,20,108,"取消选段",false);
    dial_panel(c,x,y,w,233,15);
    c.text(x+18,y+34,narrow?20:24,fmt("%.0f m     %.2f s",e.distance(p),(e.last-e.first)*e.step),
           white,Face::Sport,0,w*.49f);
    c.text(x+w-18,y+33,narrow?14:16,fmt("入弯 %.1f km/h",p.source(e.first).speed*3.6),ice,Face::Bold,1,w*.41f);
    const auto pos=[&](int i){return x+30+(w-60)*(i-e.lead)/float(e.limit-e.lead);};
    const float a=pos(e.first),b=pos(e.last);
    c.box(x+30,y+70,w-60,5,hair,2.5f);
    c.box(a,y+61,b-a,23,{1,.51f,.24f,.12f},5);
    c.box(a,y+69,b-a,7,accent,3.5f);
    const auto seconds=(e.limit-e.lead)*e.step;
    const int tick=seconds<=12?1:seconds<=60?5:15;
    for(int t=tick;t<seconds;t+=tick) {
        const float mark=x+w-30-(w-60)*float(t/seconds);
        c.stroke(mark,y+54,mark,y+64,1.5f,mark>=a && mark<=b?dim:hair);
    }
    for(int k=0;k<2;++k){
        const float h=k?b:a;
        c.box(h-11,y+52,22,41,ink,8);
        c.box(h-9,y+54,18,37,k==int(e.end)?accent:white,7);
        c.box(h-1.5f,y+65,3,15,key_ink,1.5f);
    }
    if(e.playing)c.rect(pos(e.cursor)-1,y+50,3,44,ice);
    c.hit(Action::SectionTrack,0,x+15,y+43,w-30,58);
    float half=(w-44)/2;
    for(int k=0;k<2;++k) {
        const float l=x+16+k*(half+12);
        const auto t=(e.limit-(k?e.last:e.first))*e.step;
        const string label=k?"终点":"起点";
        const string offset=t<.005?"刚刚":fmt("%.2f 秒前",t);
        const bool active=k==int(e.end);
        c.box(l,y+107,half,46,active?Color{.27f,.155f,.10f,1}:dial_base,8);
        if(half<209) {
            c.text(l+half/2,y+124,13,label,active?warning:dim,Face::Bold,.5f);
            c.text(l+half/2,y+143,15,offset,white,Face::Bold,.5f,half-75);
        } else c.text(l+half/2,y+136,16,label+"  "+offset,active?warning:white,Face::Bold,.5f,half-78);
        c.hit(Action::SectionHandle,k,l,y+107,half,46);
        for(int d:{-1,1}) {
            float u=l+(d<0?0:half-36);
            c.stroke(u+12,y+130,u+24,y+130,2,white);
            if(d>0)c.stroke(u+18,y+124,u+18,y+136,2,white);
            c.hit(Action::SectionNudge,d*(k+1),u,y+107,36,46);
        }
    }
    section_button(c,Action::SectionPlay,0,x+16,y+171,half,e.playing?"暂停预览":"预览路段",false);
    section_button(c,Action::SectionStart,0,x+28+half,y+171,half,s.touch_ui||s.controller?"开始练习":"开始练习   Enter",true);
}

void section_result(Canvas& c,const HudState& s){
    const auto& r=s.practice_stats;
    c.rect(0,0,c.w,c.h,{.015f,.034f,.055f,.55f});
    const float w=std::min(488.f,c.w-28),x=(c.w-w)*.5f,y=(c.h-526)*.5f,mid=c.w*.5f;
    dial_panel(c,x,y,w,526,16);
    icon(c,Action::Routes,x+32,y+30,accent,.9f);
    c.text(x+54,y+38,20,s.testing_kit?"临时试骑完成":"区间练习完成",white,Face::Bold,0,w-172);
    c.text(x+w-22,y+37,14,fmt("第 %d 次",r.attempt_count),dim,Face::Body,1);
    c.text(mid-4,y+110,60,format_race_time(r.section_ms),white,Face::Sport,.5f,w-52);
    const auto gain=std::round(r.orig_section_ms)-std::round(r.section_ms);
    const auto tone=gain>-.5?ice:warning;
    const string delta=std::abs(gain)<.5?"与原段持平":fmt("比原段%s %.3f 秒",gain>=0?"快":"慢",std::abs(gain)*.001);
    const float band=std::min(w-36,c.measure(delta,17,Face::Bold)+30);
    c.box(mid-band/2,y+124,band,32,blend_tint(dial_base,tone,.12f),8);
    c.text(mid,y+146,17,delta,tone,Face::Bold,.5f,band-18);
    c.text(mid,y+185,15,"原段  "+format_race_time(r.orig_section_ms)+"      练习最佳  "+format_race_time(r.best_ms.value_or(r.section_ms)),dim,Face::Body,.5f,w-38);
    c.rect(x+20,y+204,w-40,1,hair);
    const float stride=(w-52)/4;
    const string head[]={"","弯心 km/h","出弯 km/h","配装"};
    for(int i=1;i<4;++i)c.text(x+26+(i+1)*stride,y+227,14,head[i],dim,Face::Body,1,stride-4);
    auto row=[&](float line,const string& name,double minimum,double exit,int cost,Color color) {
        c.text(x+26,line,15,name,color,Face::Bold);
        c.text(x+26+stride*2,line,16,fmt("%.1f",minimum),color,Face::Bold,1);
        c.text(x+26+stride*3,line,16,fmt("%.1f",exit),color,Face::Bold,1);
        c.text(x+w-26,line,16,fmt("¥%d",cost),color,Face::Bold,1,stride-4);
    };
    row(y+253,"原段",r.orig_min_kmh,r.orig_exit_kmh,s.original_cost,dim);
    c.box(x+15,y+262,w-30,32,blend_tint(dial_base,ice,.1f),7);
    row(y+284,"本次",r.min_apex_kmh,r.exit_speed_kmh,s.practice_cost,white);
    c.text(mid,y+318,14,fmt("入弯 %.1f km/h    ",r.entry_speed_kmh)+(s.testing_kit?"试骑配装未装上":"仅作练习，不计入正式成绩"),ice,Face::Body,.5f,w-32);
    float half=(w-52)*.5f;
    section_button(c,Action::Retry,0,x+20,y+342,w-40,s.touch_ui||s.controller?"再练一次":"再练一次    "+s.shortcut("R"),s.result_focus==0);
    section_button(c,Action::Section,0,x+20,y+399,half,"调整区间",s.result_focus==1);
    section_button(c,Action::Garage,0,mid+6,y+399,half,s.testing_kit?"返回车库":"改车再试",s.result_focus==2);
    section_button(c,Action::Leave,0,x+20,y+456,w-40,"结束练习，返回骑行",s.result_focus==3);
}
