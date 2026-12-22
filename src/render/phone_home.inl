// The handset uses the same logical canvas and safe area as the rest of the HUD.
namespace handset {
constexpr Color rgb(unsigned value,float alpha=1.f) {
    return {((value>>16)&255)/255.f,((value>>8)&255)/255.f,(value&255)/255.f,alpha};
}
constexpr Color paper=rgb(0xffffff), text=rgb(0x162235), muted=rgb(0x637185),
                divider=rgb(0xe5e9ef), coral=rgb(0xff4856), mint=rgb(0x047e68);

struct Frame { float x,y,w,h; };
Frame frame(Canvas& c) {
    const float h=std::min(756.f,c.h-42), w=std::min({398.f,c.w-36,h*.555f});
    const float x=c.w>760?c.w-w-42:(c.w-w)/2, y=(c.h-h)/2;
    c.rect(0,0,c.w,c.h,rgb(0x071123,.31f));
    c.box(x-15,y-5,w+30,h+25,rgb(0x030f19,.22f),49);
    c.box(x-12,y-6,w+24,h+20,rgb(0x030f19,.30f),46);
    for (int i=0;i<2;++i) c.box(x-11,y+105+54*i,5,41,rgb(0x354153),2);
    c.box(x+w+6,y+131,5,70,rgb(0x354153),2);
    c.gradient(x-9,y-9,w+18,h+18,rgb(0xafbbc5),rgb(0x374354),43);
    c.box(x-7,y-7,w+14,h+14,rgb(0x0b1018),41);
    return {x,y,w,h};
}

// A one-line preview is ellipsized, never scaled to fit a long conversation.
string preview(Canvas& c,std::string_view value,float size,float width,Face face=Face::Body) {
    value=value.substr(0,value.find('\n'));
    if (c.measure(value,size,face)<=width) return string(value);
    width-=c.measure("…",size,face);
    auto tail=value;
    while (!tail.empty()) {
        auto next=tail;
        width-=ride_glyph(next_character(next),face).advance*size;
        if (width<0) break;
        tail=next;
    }
    return string(value.substr(0,value.size()-tail.size()))+"…";
}
void status(Canvas& c,const HudState& s,const Frame& f,Color color,bool home=false) {
    const auto [x,y,w,h]=f;
    const float cx=x+w*.5f, r=x+w-25;
    c.box(cx-40,y+8,80,22,rgb(0x05080e),11);
    c.disc(cx+27,y+19,5,rgb(0x172232));
    c.disc(cx+28,y+18,2,rgb(0x344459));
    if (home) {
        c.disc(x+24,y+19,4,color);
        c.disc(x+24,y+19,1.8f,rgb(0x376188));
        c.text(x+33,y+24,13,s.map_label,color,Face::Bold,0,w*.5f-79);
    } else c.text(x+26,y+25,15,s.clock_label,color,Face::Bold);
    for(int i=0;i<4;++i)c.box(r-48+i*5,y+21-i*2.8f,3,4+i*2.8f,color,1);
    c.box(r-23,y+13,22,12,{color.r,color.g,color.b,.5f},3);
    c.box(r-21,y+15,16,8,color,1.5f);
    c.box(r,y+17,2,4,color,1);
}
void handle(Canvas& c,const Frame& f,Color color,Action action=Action::JourneyClose) {
    const float cx=f.x+f.w*.5f, b=f.y+f.h;
    c.box(cx-54,b-14,108,4.5f,color,2);
    c.hit(action,0,cx-79,b-30,158,30);
}
void badge(Canvas& c,float x,float y,int n) {
    if (n<=0) return;
    const float w=n<10?21:29;
    c.box(x-w/2,y-10.5f,w,21,coral,11);
    c.text(x,y+5,13,n>99?"99+":to_string(n),paper,Face::Bold,.5f,w-4);
}

// Distant blocks, a cable-stayed bridge and light on the lake. Time is the
// rider's clock, including when the story takes over the free-ride sky.
void wallpaper(Canvas& c,const Frame& f,const HudState& s) {
    const auto [x,y,w,h]=f;
    const bool night=s.clock_minute<330 || s.clock_minute>=1140;
    const bool low=s.clock_minute<540 || s.clock_minute>=990;
    const bool wet=s.is_rain;
    const Color zenith=rgb(night?0x11193e:wet?0x26445c:low?0x33427b:0x115694);
    const Color middle=rgb(night?0x293e76:wet?0x618092:low?0xa378a0:0x61afe0);
    const Color horizon=rgb(night?0x8169a1:wet?0xc9d6ce:low?0xffbd85:0xffdfa9);
    const Color water=rgb(night?0x494680:wet?0x738d98:low?0xc37776:0x599cbc);
    const Color shore=rgb(night?0x16204b:wet?0x2e485b:low?0x393666:0x194874);
    const Color steel=rgb(night?0x100f32:low?0x352c55:0x123756);
    const Color glow=rgb(night?0xffefd4:0xfff3bb);
    const float lake=y+h*.452f, sx=x+w*.735f, sy=lake-h*.092f;
    c.gradient(x,y,w,h,zenith,rgb(0x081a32),34);
    c.gradient(x,y,w,h*.38f,zenith,middle,34);
    c.gradient(x,y+h*.29f,w,h*.162f,blend_tint(zenith,middle,.763f),horizon);
    c.gradient(x,lake,w,h*.24f,water,shore);
    c.gradient(x,lake+h*.24f,w,y+h-(lake+h*.24f)-34,shore,rgb(0x081a32));
    if (!wet) {
        for (int i=4;i>0;--i) c.disc(sx,sy,w*(.072f+i*.027f),{glow.r,glow.g,glow.b,.07f});
        c.disc(sx,sy,w*(night?.046f:.071f),glow);
        if (night) {
            for (int i=0;i<53;++i) {
                float a=(i*83%239)/239.f, b=(i*67%211)/211.f;
                c.disc(x+13+a*(w-26),y+42+b*h*.305f,i%5?.65f:1.2f,rgb(0xfffff5,.68f));
            }
        }
    }
    for(int i=0;i<22;++i) {
        const float a=(i*53%127)/127.f, b=(i*97%149)/149.f;
        float width=w*(.035f+b*.154f);
        c.box(x+1+a*(w-width-2),lake-h*(.036f+.117f*b),width,1+(i%4),
            rgb(0xffead7,night?.045f:.24f),2);
    }
    for(int layer=0;layer<2;++layer) {
        auto col=blend_tint(horizon,shore,layer?.66f:.38f);
        for(int i=0;i<33;++i) {
            float u=x+w*i/33, height=h*(.012f+((i*31+layer*19)%61)/1100.f);
            height*=((i>19 && i<29)?.46f:1.f)*(layer?.78f:1);
            c.rect(u,lake-height,w/33,height,col);
            if (i%3==1)c.rect(u+2,lake-height-3,w/33-4,4,col);
            if (i%3==0)c.rect(u+3,lake-height-7,1,8,col);
            if (night || low) for(int j=0;j<3;++j)
                if (height>7+j*5) c.rect(u+3+(j%2)*3,lake-height+j*5+3,2,2,glow);
        }
    }
    for(int i=0;i<135;++i) {
        float u=(i*37%139)/139.f, v=(i*61%137)/137.f;
        float width=w*(.011f+(i%6)*.01f);
        c.box(x+1+u*(w-width-2),lake+v*h*.23f,width,i%3+1,
              rgb(i%2?0xffefe6:0x081938,.13f*(1-v)),1);
    }
    if (!wet) for(int i=0;i<38;++i) {
        float u=i/38.f,a=(i*31%41)/41.f;
        float width=(1-u*.85f)*w*(.03f+.09f*a);
        c.box(sx+((i*13%37)/37.f-.5f)*w*.135f-width*.5f,lake+u*h*.191f,width,1+(i%3),
              rgb(0xffefb7,(1-u)*(night?.5f:.86f)),1);
    }
    const float deck=lake-h*.021f;
    for(int j=0;j<2;++j) {
        float tx=x+w*(j?.618f:.235f), high=h*(j?.072f:.116f), span=w*(j?.15f:.218f);
        for(int side:{-1,1}) for(int i=1;i<=9;++i)
            c.stroke(tx,deck-high*(.57f+i*.04f),tx+side*span*i/9,deck,.95f,steel);
        c.box(tx-2,deck-high-4,4,high+4,steel,1);
        c.disc(tx,deck-high-4,1.65f,rgb(0xff7251));
        c.rect(tx-3,deck,6,lake-deck+4,steel);
        c.rect(tx-6,lake+2,12,3,steel);
    }
    for(int i=0;i<9;++i) {
        float u=x+w*(i+.5f)/9;
        c.rect(u,deck,2,lake-deck,steel);
        c.rect(u+7,deck-6,1,6,steel);
        c.disc(u+7.5f,deck-6,1.5f,glow);
    }
    c.rect(x,deck,w,3.5f,steel);
    c.rect(x,deck-2,w,.9f,steel);
    if (!night && !wet) for(int i=0;i<5;++i) {
        const float u=x+w*(.4f+i*.045f),v=sy-h*(.015f+(i*7%5)*.009f);
        const float size=i%2?3.5f:5.f;
        c.stroke(u-size,v-2,u,v+1,1.3f,steel);
        c.stroke(u,v+1,u+size,v-2.5f,1.3f,steel);
    }
    if (wet) for (int i=0;i<92;++i) {
        const float u=x+8+(w-16)*(i*29%97)/97.f,v=y+45+h*.54f*(i*53%103)/103.f;
        c.stroke(u,v,u-3,v+9,.9f,rgb(0xd6f6ff,.31f));
    }
    // The near bank is in shadow below the reflections.
    c.gradient(x,lake+h*.072f,w,h*.21f,rgb(0x0a1934,0),rgb(0x091832,.56f));
    c.gradient(x,lake+h*.282f,w,h*.205f,rgb(0x091832,.56f),rgb(0x081a32,0));
}

// Icons share a footprint. Their silhouettes also work without the labels.
void app_icon(Canvas& c,std::string_view id,float x,float y) {
    auto base=[&](unsigned a,unsigned b) {
        c.box(x-26,y-23,52,52,rgb(0x071633,.23f),15);
        c.gradient(x-27,y-27,54,54,rgb(a),rgb(b),14);
    };
    if (id=="ride") {
        base(0x284770,0x11213e);
        for(int i=0;i<27;++i) {
            float t=3.74f-i*.16f;
            auto color=i<21?rgb(0x63f1b1):rgb(0xffb250);
            c.stroke(x+16*std::cos(t),y+3-16*std::sin(t),x+20*std::cos(t),y+3-20*std::sin(t),2,color);
        }
        c.stroke(x-3,y+6,x+10,y-7,3,paper);
        c.disc(x,y+3,3.5f,paper);
        c.box(x-8,y+15,16,2,rgb(0x67e6c1),1);
    } else if (id=="messages" || id=="greet") {
        base(0x55e1ae,0x08a880);
        c.box(x-18,y-14,36,27,paper,12);
        c.quad(c.point(x-10,y+9,paper),c.point(x+2,y+10,paper),
               c.point(x-9,y+18,paper),c.point(x-9,y+16,paper));
        for(int i=-1;i<=1;++i)c.disc(x+8*i,y,2.5f,rgb(0x17ba85));
    } else if (id=="schedule") {
        base(0xfffefe,0xdfeaff);
        c.box(x-27,y-27,54,25,rgb(0xef5157),13);
        c.rect(x-27,y-14,54,5,rgb(0xef5157));
        for (float u:{-10.f,10.f}) c.box(x+u-2,y-23,4,10,paper,2);
        c.stroke(x-11,y+6,x-3,y+14,4.5f,rgb(0x27447e));
        c.stroke(x-4,y+14,x+12,y-1,4.5f,rgb(0x27447e));
    } else if (id=="map") {
        base(0x7edbbb,0x4cb6ef);
        c.stroke(x-23,y-15,x+23,y+17,10,paper);
        c.stroke(x-23,y-15,x+23,y+17,6,rgb(0xffc464));
        c.stroke(x+14,y-25,x-13,y+24,7,paper);
        auto red=rgb(0xf2454b);
        c.disc(x,y-4,12,red);
        c.quad(c.point(x-10,y+2,red),c.point(x+10,y+2,red),c.point(x,y+17,red),c.point(x,y+17,red));
        c.disc(x,y-4,5,paper);
    } else if (id=="venues") {
        base(0xffb34a,0xff642d);
        c.box(x-15,y-4,30,19,rgb(0xffedc6),3);
        c.box(x-10,y+2,10,8,rgb(0xff9955),1);
        c.box(x+4,y+2,6,13,rgb(0xaa4820),1);
        for (int i=-2;i<=2;++i) {
            Color col=i%2?rgb(0xff6a45):paper;
            const float a=x+i*7;
            c.quad(c.point(x+(i-.5f)*6,y-15,col),c.point(x+(i+.5f)*6,y-15,col),
                   c.point(a+3.5f,y-5,col),c.point(a-3.5f,y-5,col));
            c.disc(a,y-5,3.5f,col);
        }
    } else {
        base(0x9f91ff,0x6146df);
        c.box(x-16,y-12,32,27,rgb(0xdecfff),5);
        c.box(x-16,y-16,32,26,paper,5);
        auto violet=rgb(0x7956ed);
        c.quad(c.point(x-4,y-10,violet),c.point(x+7,y-3,violet),
               c.point(x-4,y+4,violet),c.point(x-4,y+4,violet));
    }
}

void avatar(Canvas& c,std::string_view name,float x,float y,float r,bool mine=false) {
    // A stable contact portrait across the notification, inbox and bubbles.
    unsigned hash=0;
    for (unsigned char ch:name) hash=hash*31+ch;
    constexpr unsigned colors[]={0xffc867,0x89d5ce,0x9cbcff,0xffacac,0xc8adfd,0x9bdeab};
    const auto shade=rgb(colors[hash%6]), dark=rgb(0x263552);
    c.disc(x,y,r,shade);
    if (mine) {
        c.disc(x,y,r*.69f,rgb(0xffdfa9));
        c.disc(x,y-r*.16f,r*.68f,rgb(0xf88341));
        c.box(x-r*.73f,y-r*.17f,r*1.46f,r*.51f,dark,r*.2f);
        c.stroke(x-r*.4f,y+r*.18f,x-r*.17f,y-r*.05f,1.6f,paper);
        c.stroke(x+r*.18f,y+r*.18f,x+r*.41f,y-r*.05f,1.6f,paper);
        return;
    }
    if (name.ends_with("群")) {
        for (int i:{-1,1}) {
            const auto color=i<0?rgb(0xfff2da):paper;
            c.disc(x+r*.31f*i,y-.18f*r,.235f*r,color);
            c.box(x+r*(i*.31f-.29f),y+.12f*r,.58f*r,.37f*r,color,.17f*r);
        }
        return;
    }
    if ((hash>>1)%3==0) {
        c.disc(x,y+r*.08f,r*.64f,paper);
        c.disc(x-r*.37f,y-r*.42f,r*.23f,paper);
        c.disc(x+r*.37f,y-r*.42f,r*.23f,paper);
        c.disc(x,y+r*.26f,r*.1f,dark);
    } else if ((hash>>1)%3==1) {
        c.disc(x,y-r*.04f,r*.69f,dark);
        c.box(x-r*.54f,y-r*.32f,r*1.08f,r*.97f,rgb(0xffddae),r*.47f);
        c.box(x-r*.63f,y-r*.58f,r*.84f,r*.39f,dark,r*.2f);
        c.box(x-r*.13f,y+r*.34f,r*.26f,r*.08f,dark,r*.04f);
    } else {
        c.disc(x,y+r*.01f,r*.64f,rgb(0xfff5cf));
        c.disc(x+r*.16f,y-r*.59f,r*.13f,rgb(0xfff5cf));
        c.box(x-r*.28f,y+r*.12f,r*.56f,r*.23f,rgb(0xfb8b34),r*.12f);
    }
    for (int side:{-1,1}) c.disc(x+side*r*.27f,y+r*.015f,r*.08f,dark);
}

void weather_icon(Canvas& c,float x,float y,bool rain,bool night) {
    if (rain) {
        c.disc(x-3,y-2,5,paper);
        c.box(x-9,y-3,18,7,paper,3.5f);
        for(int i=-1;i<=1;++i)c.stroke(x+i*5,y+6,x+i*5-2,y+10,1.5f,rgb(0xb7efff));
    } else if (night) {
        c.disc(x,y,8,rgb(0xffedab));
        c.disc(x+3,y-3,7,rgb(0x263766));
    } else {
        c.disc(x,y,5,rgb(0xffdd80));
        for (int i=0;i<8;++i) {
            float a=i*float(kPi)*.25f;
            c.stroke(x+7*std::cos(a),y+7*std::sin(a),x+10*std::cos(a),y+10*std::sin(a),1.5f,rgb(0xffdd80));
        }
    }
}

void home(Canvas& c,const HudState& s,JourneyView& view) {
    const auto f=frame(c);
    const auto [x,y,w,h]=f;
    const float cx=x+w*.5f, right=x+w, bottom=y+h;
    const auto& page=view.page;
    wallpaper(c,f,s);
    status(c,s,f,paper,true);
    c.box(right-71,y+39,54,30,rgb(0x071634,.36f),15);
    c.text(right-44,y+59,14,"收起",paper,Face::Bold,.5f);
    c.hit(Action::JourneyClose,0,right-83,y+31,78,46);

    const int n=int(page.rows.size());
    view.sheets.assign(n,0);
    view.pages=1; view.sheet=0; view.reveal=false;
    int ride=-1, messages=-1;
    std::vector<int> dock,others;
    for (int i=0;i<n;++i) {
        const auto& id=page.rows[i].id;
        if (id=="ride") ride=i;
        if (id=="messages") messages=i;
        if (id=="ride" || id=="venues" || id=="map" || id=="story") dock.push_back(i);
        else others.push_back(i);
    }
    const bool night=s.clock_minute<330 || s.clock_minute>=1140;
    const float base=y+h*.209f;
    c.text(cx,base,std::min(78.f,h*.105f),s.clock_label,paper,Face::Display,.5f,w-76);
    // The date already includes the time in the journal. On the desktop the
    // time is the clock itself, so display only the weekday here.
    constexpr const char* days[]={"星期一","星期二","星期三","星期四","星期五","星期六","星期日"};
    string date=page.phone.weekday<0?page.subtitle:days[page.phone.weekday];
    string label=date+"   "+weather(s)+"   "+s.wind_speed;
    float length=std::min(c.measure(label,16,Face::Bold),w-74);
    const float row=base+30;
    c.box(cx-length/2-27,row-23,length+54,32,rgb(0x0a264b,.32f),16);
    weather_icon(c,cx-length/2-5,row-7,s.is_rain,night);
    c.text(cx-length/2+12,row-1,16,label,paper,Face::Bold,0,w-74);

    const float dock_y=bottom-87, top_y=dock_y-(h>650?115:99);
    const float card_height=h>650?86:72;
    const float card=(others.empty()?dock_y-77:top_y-53)-card_height;
    const float l=x+19, inner=w-38;
    c.box(l,card+3,inner,card_height,rgb(0x041328,.2f),23);
    c.gradient(l,card,inner,card_height,rgb(0xfffffe,.97f),rgb(0xe2effc,.94f),23);
    const float mid=card+card_height*.5f;
    if (messages>=0 && !page.phone.preview.empty()) {
        avatar(c,page.phone.sender,l+38,mid,22);
        c.text(l+71,mid-5,16,page.phone.sender,text,Face::Bold,0,inner-159);
        c.text(l+inner-17,mid-5,13,page.rows[messages].detail,muted,Face::Body,1,76);
        c.text(l+71,mid+19,15,preview(c,page.phone.preview,15,inner-88),text);
        c.hit(Action::PhoneNotice,0,l,card,inner,card_height);
    } else if (ride>=0) {
        const string data[]={fmt("%.1f",std::abs(s.speed_kmh)),fmt("%.2f",s.trip_km),fmt("%.0f%%",s.energy01*100)};
        const char* units[]={"时速 km/h","里程 km",s.vehicle==VehicleId::Bike?"体力":"能量"};
        float col=inner/3;
        for (int i=0;i<3;++i) {
            float u=l+col*(i+.5f);
            if (i)c.rect(u-col*.5f,mid-17,1,34,rgb(0xc8d7e5));
            c.text(u,mid-6,13,units[i],muted,Face::Bold,.5f,col-6);
            c.text(u,mid+21,23,data[i],i==2?mint:text,Face::Bold,.5f,col-6);
        }
        c.hit(Action::JourneyPick,ride,l,card,inner,card_height);
    }
    c.gradient(x+12,bottom-132,w-24,102,rgb(0xc3dafe,.27f),rgb(0xabbce6,.16f),28);
    auto draw_row=[&](const std::vector<int>& apps,float cy) {
        if (apps.empty()) return;
        const float step=std::min(105.f,(w-34)/apps.size());
        for (int j=0;j<int(apps.size());++j) {
            const int i=apps[j];
            const auto& item=page.rows[i];
            const float a=cx+(j-(apps.size()-1)*.5f)*step;
            if (i==view.focus && (!s.touch_ui || view.key_focus || s.controller)) c.box(a-30,cy-30,60,60,paper,17);
            app_icon(c,item.id,a,cy);
            badge(c,a+22,cy-23,item.badge);
            c.text(a,cy+47,14,item.title,paper,Face::Bold,.5f,step-3);
            if(item.enabled)c.hit(Action::JourneyPick,i,a-step/2,cy-39,step,88);
        }
    };
    draw_row(others,top_y);
    draw_row(dock,dock_y);
    handle(c,f,paper);
}
} // namespace handset
