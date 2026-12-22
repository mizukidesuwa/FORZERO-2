// Main menu. The race diagram follows the same saved gates as the route library.
void wordmark(Canvas& c,float x,float y,float h) {
    auto stripe=[&](float u,float v,float w,float d,Color col) {
        auto p=[&](float a,float b){return c.point(x+(a+.22f*(1-b))*h,y+b*h,col);};
        c.quad(p(u,v),p(u+w,v),p(u+w,v+d),p(u,v+d));
    };
    stripe(0,0,1.13f,.24f,accent);
    stripe(0,.38f,.78f,.23f,accent);
    stripe(0,.61f,.28f,.39f,accent);
    stripe(.45f,.76f,.56f,.24f,white);
    const float left=x+1.46f*h;
    c.text(left,y+h,h*1.37f,"FOR",white,Face::Sport);
    const float mid=left+c.measure("FOR",h*1.37f,Face::Sport);
    c.text(mid,y+h,h*1.37f,"ZERO",accent,Face::Sport);
    c.text(mid+c.measure("ZERO",h*1.37f,Face::Sport)+h*.21f,y+h,h*1.37f,"2",white,Face::Sport);
}

// North points up in both the featured event and the full route library.
struct CoursePlot {
    const CustomRoute& route;
    size_t count;
    double mx, mz, scale;
    float cx, cy;
    Vec3 sample(size_t i) const { return route.preview.size()>1 ? route.preview[i] : route.gates[i].pos; }
    float px(Vec3 p) const { return cx+float((p.x-mx)*scale); }
    float py(Vec3 p) const { return cy+float((p.z-mz)*scale); }

    CoursePlot(const CustomRoute& r,float x,float y,float w,float h)
        : route(r),count(r.preview.size()>1?r.preview.size():r.gates.size()),cx(x+w/2),cy(y+h/2) {
        Vec3 lo=sample(0),hi=lo;
        for(size_t i=1;i<count;++i) {
            auto p=sample(i);
            lo.x=std::min(lo.x,p.x);hi.x=std::max(hi.x,p.x);
            lo.z=std::min(lo.z,p.z);hi.z=std::max(hi.z,p.z);
        }
        mx=(lo.x+hi.x)*.5; mz=(lo.z+hi.z)*.5;
        scale=std::min(w/std::max(1.,hi.x-lo.x),h/std::max(1.,hi.z-lo.z));
    }
    void trace(Canvas& c,float weight,Color col,float dy=0) const {
        float u=px(sample(0)),v=py(sample(0))+dy;
        c.disc(u,v,weight*.5f,col);
        for(size_t i=1;i<count;++i) {
            const float x=px(sample(i)),y=py(sample(i))+dy;
            if(i+1<count && std::hypot(x-u,y-v)<1.6f) continue;
            c.stroke(u,v,x,y,weight,col);
            c.disc(x,y,weight*.5f,col);
            u=x; v=y;
        }
    }
};

void race_flag(Canvas& c,float x,float y,float size,Color col) {
    const float d=size/5;
    c.stroke(x,y-1,x-.17f*size,y+size,2*d/3,col);
    for(int j=0;j<3;++j)
        for(int i=0;i<5;++i) if(!((i+j)%2)) {
            float a=x+(i-j*.17f)*d, b=y+j*d;
            c.quad(c.point(a,b,col),c.point(a+d,b,col),c.point(a+.83f*d,b+d,col),c.point(a-.17f*d,b+d,col));
        }
}

void keycap(Canvas& c,float right,float cy,std::string_view key,Color col=white) {
    if(key.empty()) return;
    const float w=std::clamp(14+c.measure(key,13,Face::Bold),25.f,80.f);
    c.box(right-w,cy-12,w,24,{.84f,.92f,.99f,.25f},5);
    c.box(right-w+1,cy-11,w-2,21,{.066f,.10f,.13f,.93f},4);
    c.text(right-w/2,cy+4.5f,13,key,col,Face::Bold,.5f,w-8);
}

// Cut-paper dusk behind the saved course. Landscape and course share no
// coordinates, so even a short player-made sprint always fits the poster.
void race_poster(Canvas& c,const HudState& s,float x,float y,float w,float h,bool short_card,
                 bool selected,const string& key) {
    const float pad=short_card?18:std::clamp(.068f*w,20.f,32.f);
    c.gradient(x,y,w,h,{.39f,.153f,.105f,1},{.99f,.431f,.202f,1},13);
    const float horizon=y+h*.73f;
    const float sun=std::min(h*(short_card?.128f:.139f),w*.136f);
    const float sx=x+w*(short_card?.46f:.825f),sy=horizon-sun*1.08f;
    c.disc(sx,sy,sun,{1.f,.735f,.413f,.86f});
    auto ridge=[&](Color col,std::initializer_list<float> profile){
        const float step=w/(profile.size()-1);
        float u=x,v=y+h*.87f;
        for(auto i=profile.begin()+1;i!=profile.end();++i) {
            c.quad(c.point(u,horizon-h*i[-1],col),c.point(u+step,horizon-h*(*i),col),
                   c.point(u+step,v,col),c.point(u,v,col));
            u+=step;
        }
    };
    ridge({.763f,.326f,.187f,1},{.23f,.19f,.14f,.15f,.12f,.04f,.08f,.155f,.113f,.14f,.08f,.122f,.19f});
    ridge({.47f,.19f,.136f,1},{.128f,.17f,.16f,.087f,.073f,.042f,.028f,.035f,.07f,.055f,.098f,.13f});
    // A tiny viaduct below the ridge, inspired by the reservoir crossing.
    const Color bridge{.27f,.132f,.107f,1};
    if(s.home_course && s.home_course->campus=="tai-tam-tuk") {
        const float deck=horizon-h*.097f;
        c.rect(x,deck,w*.38f,h*.009f,bridge);
        for(int i=0;i<7;++i) {
            const float u=x+w*(.04f+i*.052f);
            c.rect(u,deck,w*.007f,h*.1f,bridge);
            c.rect(u-w*.006f,deck,w*.019f,h*.018f,bridge);
            if(i%2) {
                c.stroke(u,deck,u,deck-h*.027f,1.5f,bridge);
                c.disc(u,deck-h*.027f,1.7f,{1,.77f,.46f,1});
            }
        }
    }
    ridge({.195f,.114f,.102f,1},{.15f,.092f,.068f,.07f,.039f,.022f,.014f,.01f,.039f,.05f,.096f});
    c.gradient(x,horizon-1,w,h*.1f,{.195f,.114f,.102f,1},{.15f,.10f,.093f,1});
    c.gradient(x,horizon+h*.07f,w,h*.20f,{.15f,.10f,.093f,1},{.064f,.076f,.091f,1},13);
    c.gradient(x,y,w,h*.49f,{.065f,.057f,.058f,.56f},{.09f,.062f,.042f,0},13);
    const auto* r=s.home_course;
    const float head=y+pad+(short_card?14.f:18.f);
    race_flag(c,x+pad+2,head-(short_card?10:13),short_card?19:26,{1,.70f,.44f,1});
    c.text(x+pad+(short_card?30:41),head+(short_card?9:12),short_card?26:34,"赛事中心",white,Face::Bold);
    if(!short_card) {
        if (!key.empty()) keycap(c,x+w-pad,head,key);
        else c.chevron(x+w-pad-4,head,1,white);
    }
    if (r && !r->gates.empty()) {
        float diagramTop=short_card?y+21:head+39;
        float diagramHeight=short_card?h-42:horizon-diagramTop-29;
        const CoursePlot plot(*r,short_card?x+w*.567f:x+pad,diagramTop,short_card?w*.36f:w-pad*2,diagramHeight);
        const float weight=short_card?3.5f:std::clamp(h/88,3.6f,5.6f);
        const Color shadow{.208f,.107f,.077f,1};
        plot.trace(c,weight+3.5f,shadow,1);
        plot.trace(c,weight,{1,.945f,.8f,1});
        const float startX=plot.px(r->gates.front().pos),startY=plot.py(r->gates.front().pos);
        c.disc(startX,startY,2.14f*weight,shadow);
        c.disc(startX,startY,1.69f*weight,white);
        c.disc(startX,startY,.97f*weight,accent);
        const auto end=r->gates.back().pos;
        if(std::hypot(plot.px(end)-startX,plot.py(end)-startY)>weight*5) {
            c.disc(plot.px(end),plot.py(end),1.7f*weight,shadow);
            c.disc(plot.px(end),plot.py(end),1.2f*weight,ice);
        }
    }
    const float maxW=short_card?w*.49f:w-2*pad;
    const float base=y+h-(short_card?18:pad*.94f);
    if(r) {
        c.text(x+pad,base-(short_card?24:33),short_card?18:24,route_title(r->name),white,Face::Bold,0,maxW);
        string distance=r->length_m>0?fmt("%.2f km    ",r->length_m*.001):"";
        auto stats=distance+fmt("%d 道门",r->timed_gate_count());
        if(!short_card && s.home_best) stats+="    最佳  "+format_race_time(*s.home_best);
        c.text(x+pad,base,short_card?14:17,stats,{1,.815f,.67f,1},Face::Bold,0,maxW);
        if(short_card && s.home_best && h>159)
            c.text(x+pad,head+35,13,"最佳  "+format_race_time(*s.home_best),white,Face::Body,0,maxW);
    } else c.text(x+pad,base,17,"选择路线",white,Face::Bold);
    if(selected) c.rect(x+pad,y+h-3,56,3,accent);
}

// Large, two-tone wayfinding symbols for the four frequent destinations.
void home_symbol(Canvas& c,int item,float x,float y,float k,Color color,bool bike) {
    auto l=[&](float a,float b,float u,float v,Color col,float width=2.1f) {
        c.stroke(x+a*k,y+b*k,x+u*k,y+v*k,width*k,col);
        c.disc(x+a*k,y+b*k,width*k/2,col);
        c.disc(x+u*k,y+v*k,width*k/2,col);
    };
    auto ring=[&](float a,float b,float r,float start,float end,Color col) {
        const int n=std::max(10,int((end-start)*.105f));
        for(int i=0;i<n;++i) {
            const float t=float(kPi/180)*(start+i*(end-start)/n),v=t+float(kPi/180)*(end-start)/n;
            c.stroke(x+(a+r*std::cos(t))*k,y+(b+r*std::sin(t))*k,
                     x+(a+r*std::cos(v))*k,y+(b+r*std::sin(v))*k,2.1f*k,col);
        }
    };
    switch(item) {
    case 2:
        ring(-13,6,8,0,360,dim);ring(13,6,8,0,360,dim);
        l(13,6,6,-12,color);l(6,-12,11,-12,color);
        if(bike) {
            l(-13,6,-6,-6,color); l(-6,-6,8,-7,color);
            l(-13,6,-1,6,color); l(-1,6,8,-6,color);
            l(-1,6,-7,-10,color); l(-10,-10,-4,-10,white);
            l(-1,6,1,9,white);
        } else {
            l(-13,6,-4,4,color); l(-4,4,2,4,color,4);
            l(2,4,7,-4,color,4); l(7,-4,1,-5,color,4);
            l(1,-5,-3,-3,color,4); l(-3,-3,-16,-6,white,3);
            l(10,-4,16,-4,white);
        }
        break;
    case 3:
        l(-17,-8,-6,-13,dim);l(-6,-13,0,-10,dim);
        l(-17,-8,-17,15,dim);l(-17,15,-6,10,dim);
        l(-6,10,6,15,dim); l(6,15,17,10,dim);
        l(17,10,17,1,dim); l(-6,-13,-6,10,dim);l(6,15,6,10,dim);
        ring(9,-9,8,146,394,color);l(2.4f,-4.5f,9,6,color);l(15.6f,-4.5f,9,6,color);
        c.disc(x+9*k,y-9*k,2.65f*k,color);
        break;
    case 4:
        ring(0,0,16,188,512,dim);
        l(-16,-2,-19,-10,dim);l(-16,-2,-8,-6,dim);
        l(-4,-7,7,0,color);l(7,0,-4,7,color);l(-4,7,-4,-7,color);
        break;
    default:
        l(0,-17,17,-8,dim);l(17,-8,0,1,color);l(0,1,-17,-8,color);l(-17,-8,0,-17,dim);
        l(0,1,0,18,dim);l(-17,-8,-17,9,dim);l(-17,9,0,18,dim);
        l(0,18,17,9,dim);l(17,9,17,-8,dim);
        l(-8,-12,8.5f,-3,color);l(8.5f,-3,8.5f,4,color);
        break;
    }
}

void home_shortcut_icon(Canvas& c,Action a,float x,float y,Color color) {
    if(a==Action::Community) {
        for(int j=0;j<2;++j) {
            float u=x-6+j*12;
            c.disc(u,y-5,4.5f,color);
            c.disc(u,y-5,2.6f,ink);
            c.stroke(u-5.5f,y+8,u-4,y+3,2,color);
            c.stroke(u-4.5f,y+3,u+4.5f,y+3,2,color);
            c.stroke(u+4,y+3,u+5.5f,y+8,2,color);
        }
    } else icon(c,a,x,y,color,1.13f);
}

void ride_home(Canvas& c,const HudState& s,const std::vector<MenuEntry>& rows) {
    const bool tall=c.w<830, tight=c.w<1050, low=!tall && c.h<676;
    const float W=std::min(1520.f,c.w*(low?.946f:tall?.925f:.905f)),X=(c.w-W)/2,R=X+W;
    const float H=std::min(c.h-22,tall?865.f:812.f),Y=(c.h-H)*.5f;
    const float gap=tall?11:18, railH=tall?std::min(130.f,H*.184f):std::clamp(H*.112f,64.f,86.f);
    const float rail=Y+H-(tall?50:59)-railH,bot=rail-gap;
    const float drift=1-s.reveal;
    const float top=Y+(tall?std::max(92.f,H*.17f):std::clamp(H*.16f,94.f,147.f))+drift*12;
    const float posterW=tall?W:std::min(W*.367f,470.f), posterH=tall?(bot-top-gap)*.455f:bot-top;
    const float side=tall?(W-gap)/2:std::min(W*.332f,424.f);
    const bool keys=!s.touch_ui&&!s.controller;
    const Color shade{.017f,.044f,.073f,.84f},clear{.017f,.044f,.073f,0};
    const Color surface{.056f,.092f,.12f,.93f},lit{.125f,.184f,.224f,.94f};
    // Keep the road and the rider visible. Only the backplate extends into
    // display cutouts. All hit rectangles are relative to the safe viewport.
    const float left=-c.w*c.margins.left,full=c.w*(1+c.margins.left+c.margins.right);
    const float above=-c.h*c.margins.top,below=c.h*(1+c.margins.bottom);
    c.rect(0,0,c.w,c.h,{.024f,.047f,.071f,(tall?.36f:.13f)*s.reveal});
    c.gradient(left,above,full,top+95-above,shade,clear);
    c.gradient(left,bot-25,full,below-bot+25,clear,shade);
    const float header=Y+(tall?35:top-Y>114?56:42);
    const float logo=tall?std::min(25.f,(W-177)/9.2f):tight?25:32;
    wordmark(c,X,header-logo*.5f,logo);
    const float phone=tall?48:keys?115:low?111:94,resume=tall?107:keys?172:low?160:141;
    const float phoneX=R-resume-phone-10;
    if(!tight || tall) {
        const float loc=tall?X:X+1.67f*logo+c.measure("FORZERO2",1.37f*logo,Face::Sport)+49,mid=tall?header+38:header;
        const float available=(tall?R:phoneX)-loc;
        if(!tall) c.rect(loc-20,mid-14,1,28,{1,1,1,.32f});
        c.disc(loc+6,mid-2,5.8f,ice); c.disc(loc+6,mid-2,2.3f,ink);
        c.stroke(loc+2,mid+1,loc+6,mid+8,1.8f,ice);c.stroke(loc+10,mid+1,loc+6,mid+8,1.8f,ice);
        const float size=tall?14:low?19:16;
        const float label=std::min(c.measure(s.map_label,size,Face::Bold),available-155);
        c.text(loc+20,mid+size*.36f,size,s.map_label,white,Face::Bold,0,label);
        c.text(loc+label+36,mid+size*.36f,size,s.clock_label+"   "+weather(s),white,Face::Body,0,available-label-44);
    }
    auto frame=[&](int i,float x,float y,float w,float h,float radius) {
        const bool active=s.focus==i;
        c.box(x,y+4,w,h,{.012f,.024f,.043f,.2f},radius);
        if(active) c.box(x-2.2f,y-2.2f,w+4.4f,h+4.4f,accent,radius+2);
        else c.box(x-1,y-1,w+2,h+2,{.85f,.93f,1,.17f},radius+1);
        c.hit(rows[i].action,i,x,y,w,h);
    };
    const float bh=low?57:46;
    frame(10,phoneX,header-bh*.5f,phone,bh,9);
    c.box(phoneX,header-bh*.5f,phone,bh,s.focus==10?lit:surface,9);
    icon(c,Action::Phone,phoneX+(tall?24:low&&!keys?28:20),header,white,low?1.18f:1);
    if(!tall) c.text(phoneX+(low&&!keys?49:36),header+(low?7:6),low&&!keys?20:16,"手机",white,Face::Bold);
    if(!tall && keys) keycap(c,phoneX+phone-11,header,rows[10].detail);
    if(s.unread>0) c.disc(phoneX+(tall?31:27),header-9,4,accent);
    frame(0,R-resume,header-bh*.5f,resume,bh,9);
    const bool live=s.focus==0;
    c.box(R-resume,header-bh*.5f,resume,bh,live?accent:surface,9);
    const Color back=live?ink:white;
    const float play=R-resume+(tall?13:low&&!keys&&!s.controller?28:19);
    c.verts.insert(c.verts.end(),{c.point(play,header-7,back),c.point(play+11,header,back),c.point(play,header+7,back)});
    c.text(play+19,header+(low?7:6),tall?15:low&&!keys?20:17,s.paused?"返回暂停":"返回骑行",back,Face::Bold);
    if(keys&&!tall) keycap(c,R-12,header,rows[0].detail);
    if(s.controller&&!tall) c.text(R-15,header+6,15,"B",back,Face::Bold,1);

    frame(1,X,top,posterW,posterH,13);
    race_poster(c,s,X,top,posterW,posterH,tall,s.focus==1,keys?rows[1].detail:"");
    const string captions[]={s.vehicle==VehicleId::Bike?"自行车改装":"摩托车改装",s.map_label,
        s.ride_history_sec>=2?fmt("最近 %.0f 秒",s.ride_history_sec):"选段、倒回与回放","路线与场景"};
    const float colTop=top+(tall?posterH+gap:0);
    const float gutter=tall?gap:10, tileH=(bot-colTop+gutter)/(tall?2:4)-gutter;
    for(int k=0;k<4;++k) {
        const int i=k+2;
        const float x=tall?X+(k%2)*(side+gap):R-side;
        const float y=colTop+(tall?k/2:k)*(tileH+gutter), cy=y+tileH/2;
        const bool active=s.focus==i, stack=tall && tileH>99;
        frame(i,x,y,side,tileH,11);
        c.gradient(x,y,side,tileH,active?Color{.245f,.204f,.18f,.99f}:lit,surface,11);
        const float offset=stack?34:tall?25:tight?36:51;
        home_symbol(c,i,x+offset,stack?cy-25:cy,stack?.90f:tall?.63f:tight?.89f:1.13f,
                    active?accent:ice,s.vehicle==VehicleId::Bike);
        const float a=x+(stack?16:tall?48:tight?72:94);
        const float title=stack?cy+15:cy-(tall?3:1);
        const float room=x+side-a-(tall?9:tight?32:64);
        c.text(a,title,tall?18:tight?20:low?26:24,rows[i].name,white,Face::Bold,0,room);
        c.text(a,title+(tall?20:26),tall?13:low?18:15,captions[k],dim,Face::Body,0,room);
        if(keys && (!tight||stack) && !rows[i].detail.empty()) keycap(c,x+side-17,stack?y+30:cy,rows[i].detail);
        else if(!tall || stack) c.chevron(x+side-(tall?19:24),stack?y+29:cy,1,active?accent:dim);
    }

    const Color bar{.075f,.111f,.144f,.96f};
    c.gradient(X,rail,posterW,railH,bar,surface,11);
    if(!tall) c.gradient(R-side,rail,side,railH,bar,surface,11);
    const float dy=railH/(tall?2:1);
    if(tall) c.rect(X+14,rail+dy,W-28,1,hair);
    for(int k=0;k<4;++k) {
        const int i=k+6;
        const bool right=!tall && k>=2;
        const float column=(right?side:posterW)*.5f;
        const float x=(right?R-side:X)+(k%2)*column,y=rail+(tall?k/2:0)*dy;
        const float cy=y+dy/2;
        const bool active=s.focus==i;
        if(k%2) c.rect(x,cy-dy*.25f,1,dy*.5f,hair);
        if(active) {
            c.box(x+1,y+1,column-2,dy-2,accent,10);
            c.box(x+3,y+3,column-6,dy-6,{.157f,.155f,.152f,1},8);
        }
        const float size=tall?16:tight?17:low?22:20;
        const float a=x+column*.5f-(c.measure(rows[i].name,size,Face::Bold)+37)*.5f;
        home_shortcut_icon(c,rows[i].action,a+11,cy,active?accent:dim);
        c.text(a+37,cy+size*.37f,size,rows[i].name,white,Face::Bold);
        c.hit(rows[i].action,i,x,y,column,dy);
    }
    const float foot=rail+railH+(tall?30:34);
    if(!s.touch_ui&&!tall) {
        c.text(X,foot,14,s.controller?"方向键选择      A 确认      B 返回":"方向键选择      Enter 确认      Esc 返回",white,Face::Body);
    }
    const float ver=R-(rows.size()>11?142:0);
    c.text(tall||s.touch_ui?X:ver,foot,low?17:14,s.release,dim,Face::Body,tall||s.touch_ui?0:1,W-130);
    if(rows.size()>11) {
        if(s.focus==11) c.box(R-120,foot-27,120,42,lit);
        icon(c,Action::Quit,R-97,foot-6,s.focus==11?accent:dim,.86f);
        c.text(R-11,foot,16,"退出游戏",white,Face::Bold,1);
        c.hit(Action::Quit,11,R-120,foot-27,120,42);
    }
}
