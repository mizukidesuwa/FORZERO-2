// Shared normalized controls for the route chart and the 3D player.
void playback_chart(Canvas& c,const HudState& s,float top,float bottom) {
    const auto& player=*s.playback;
    const auto& data=player.data();
    c.rect(0,0,c.w,c.h,{.043f,.082f,.139f,1});
    auto lo=data.main.frames.front().position, hi=lo;
    auto bounds=[&](const PlaybackTrack& track){for(const auto& f:track.frames) {
        lo.x=std::min(lo.x,f.position.x); hi.x=std::max(hi.x,f.position.x);
        lo.z=std::min(lo.z,f.position.z); hi.z=std::max(hi.z,f.position.z);
    }};
    bounds(data.main);bounds(data.reference);
    for(auto& peer:data.peers)bounds(peer.track);
    const double x0=(lo.x+hi.x)/2,z0=(lo.z+hi.z)/2;
    const double scale=std::min((c.w-80)/std::max(20.,hi.x-lo.x),(bottom-top-66)/std::max(20.,hi.z-lo.z));
    if (scale<=0) return;
    auto x=[&](double v){return float(c.w/2+(v-x0)*scale);};
    auto y=[&](double v){return float((top+bottom)/2+(v-z0)*scale);};
    const double unit=std::pow(10.,std::floor(std::log10(100/scale)));
    const float tick=float(scale*unit*(scale*unit<20?5:scale*unit<50?2:1));
    for (float px=std::fmod(x(0),tick);px<c.w;px+=tick) c.rect(px,top,1,bottom-top,{.52f,.74f,1,.08f});
    for (float py=top+std::fmod(y(0)-top,tick);py<bottom;py+=tick) c.rect(0,py,c.w,1,{.52f,.74f,1,.08f});
    if (s.world) {
        const auto radius=std::min(8000.,std::hypot(c.w,bottom-top)*.5/scale);
        for (const auto& r:s.world->nearby_roads(x0,z0,radius))
            chart_line(c,x(r.x),y(r.z),x(r.end_x),y(r.end_z),c.w/2,(bottom+top)/2,c.w/2,(bottom-top)/2,
                       float(clamp(1.7+scale*1.8,2.,8.)),{.21f,.31f,.43f,1});
    }
    auto trace=[&](const PlaybackTrack& t,Color color) {
        for (size_t i=1;i<t.frames.size();++i) {
            const auto& a=t.frames[i-1].position;
            const auto& b=t.frames[i].position;
            if (t.frames[i].disconnected) continue;
            auto tint=color;
            if (t.frames[i].ms>player.time_ms()) tint.a=.46f;
            c.line(x(a.x),y(a.z),x(b.x),y(b.z),3,tint);
        }
    };
    trace(data.reference,warning);
    const Color pale{.89f,.75f,1,.75f};
    for(const auto& peer:data.peers)trace(peer.track,&peer.track==&player.comparison()?warning:pale);
    trace(data.main,ice);
    for (double split:data.main.splits) {
        const auto p=data.main.at(split).position;
        c.box(x(p.x)-5,y(p.z)-5,10,10,white,5);
        c.box(x(p.x)-3,y(p.z)-3,6,6,ink,3);
    }
    auto pin=[&](const PlaybackTrack& t,Color color,bool selected) {
        const auto f=t.at(player.time_ms());
        const auto px=x(f.position.x),py=y(f.position.z);
        const float r=selected?10:7;
        c.box(px-r-2,py-r-2,2*r+4,2*r+4,ink,r+2);
        c.box(px-r,py-r,2*r,2*r,color,r);
        c.line(px,py,px+r*std::cos(f.heading),py+r*std::sin(f.heading),3,ink);
    };
    for(const auto& peer:data.peers)
        if(&peer.track!=&player.comparison() && peer.track.covers(player.time_ms())) pin(peer.track,pale,false);
    if (player.ghost()) pin(player.comparison(),warning,player.switched());
    pin(data.main,ice,!player.switched());
    c.rect(0,0,c.w,top-10,{.043f,.082f,.139f,1});
    c.rect(0,bottom+10,c.w,c.h-bottom-10,{.043f,.082f,.139f,1});
    c.text(24,bottom-2,14,fmt("%.0f m",tick/scale),dim);
    c.rect(24,bottom+5,tick,2,dim);
}

void draw_playback(Canvas& c,const HudState& s) {
    using P=PlaybackCommand;
    const auto& p=*s.playback;
    const auto& rec=p.data();
    const bool narrow=c.w<610;
    const float width=std::min(800.f,c.w-24), x=(c.w-width)*.5f, l=x+16, inner=width-32;
    const float y=c.h-146;
    if (p.map()) playback_chart(c,s,98,y-18);
    c.box(x,12,width,78,ink,15);
    c.text(l,44,20,route_title(rec.title),white,Face::Bold,0,inner-94);
    c.text(l+inner,43,16,s.touch_ui?"退出":"退出  Esc",ice,Face::Bold,1);
    c.hit(Action::PlaybackCommand,int(P::Exit),x+width-96,12,96,49);
    auto status=p.map()?"走线":p.roadside()?"路边":"跟车";
    if (p.comparing()) {
        auto ref=rec.peer.empty()?"原最佳":p.peer_name();
        const double speed=rec.main.at(p.time_ms()).speed, other=p.comparison().at(p.time_ms()).speed;
        c.text(l,72,15,"本次",ice,Face::Bold);
        c.text(l+46,72,15,ref,warning,Face::Bold,0,narrow?66:140);
        const auto delta=(speed-other)*3.6;
        std::string gap=p.ghost()?fmt("速度差 %+.1f km/h",std::abs(delta)<.05?0.:delta):"对手轨迹缺失";
        if (auto t=p.gap_ms()) gap+="   "+format_delta_time(std::abs(*t)<.5?0.:*t);
        c.text(l+inner,72,15,gap,white,Face::Bold,1,inner-(narrow?120:193));
    } else {
        c.text(l,72,15,string(p.rider().vehicle==VehicleId::Bike?"自行车  ":"摩托车  ")+status,ice,Face::Bold);
        c.text(l+inner,72,15,fmt("%.1f km/h",p.rider().speed*3.6),white,Face::Bold,1);
    }

    c.box(x,y,width,134,ink,15);
    c.text(l,y+28,16,format_race_time(p.time_ms()),white,Face::Bold);
    c.text(l+inner,y+28,16,format_race_time(p.duration_ms()),dim,Face::Bold,1);
    const auto& marks=rec.main.splits;
    auto reached=std::upper_bound(marks.begin(),marks.end(),p.time_ms()+1e-6)-marks.begin();
    std::string message=p.switched() ? (rec.peer.empty()?"原最佳":p.peer_name()) : "本次";
    if (!marks.empty()) message+=p.time_ms()+1e-6>=rec.main.duration()?"  "+rec.finish:
        fmt("  第 %d 段",int(reached)+1-int(marks.front()==0));
    else message=p.playing()?"播放中":p.time_ms()>=p.duration_ms()?"播放结束":"已暂停";
    c.text(c.w/2,y+28,15,message,ice,Face::Bold,.5f,inner-168);
    const float bar=y+53, pos=l+float(inner*p.time_ms()/p.duration_ms());
    c.rect(l,bar-2,inner,4,hair);
    c.rect(l,bar-2,pos-l,4,ice);
    for (double t:marks) c.rect(l+float(inner*t/p.duration_ms())-1,bar-5,2,10,white);
    c.box(pos-7,bar-7,14,14,white,7);
    c.hit(Action::PlaybackSeek,0,l,bar-20,inner,40);
    const int count=p.comparing()?7:6;
    const float pitch=(width-16)/count;
    int index=0;
    auto button=[&](P action,std::string_view label,bool primary=false) {
        const float bx=x+10+pitch*index++;
        c.box(bx,y+78,pitch-4,44,primary?blue:Color{.09f,.145f,.235f,1},8);
        c.text(bx+(pitch-4)/2,y+106,narrow?14:16,label,white,Face::Bold,.5f,pitch-10);
        c.hit(Action::PlaybackCommand,int(action),bx,y+78,pitch-4,44);
    };
    button(P::Previous,marks.empty()?"开头":narrow?"前段":"上一段");
    button(P::Toggle,p.playing()?"暂停":p.time_ms()>=p.duration_ms()?"重播":"播放",true);
    button(P::Next,marks.empty()?"结尾":narrow?"后段":"下一段");
    button(P::Rate,p.rate()==1?"1×":"2×");
    if (p.comparing()) button(P::Switch,"换车");
    button(P::Camera,p.roadside()?"跟车":"路边");
    button(P::Map,p.map()?"实景":"地图");
}
