// The same page rows drive pointer hits, keyboard selection and story actions.
struct PhoneBounds { float x,y,w,h; };
PhoneBounds handset_frame(Canvas& c) {
    const float h=std::min(732.f,c.h-48), w=std::min(c.w-44,h*.54f);
    const float x=c.w>760?c.w-w-44:(c.w-w)/2, y=(c.h-h)/2;
    const float right=x+w;
    c.rect(0,0,c.w,c.h,{.01f,.03f,.065f,.28f});
    c.box(x-13,y-7,w+26,h+26,{.01f,.025f,.04f,.34f},47);
    c.box(x-12,y+97,5,45,dim,2);
    c.box(x-12,y+153,5,45,dim,2);
    c.box(right+7,y+137,5,71,dim,2);
    c.box(x-10,y-10,w+20,h+20,{.34f,.44f,.49f,1},43);
    c.box(x-8,y-8,w+16,h+16,{.016f,.028f,.045f,1},41);
    return {x,y,w,h};
}

void handset_status(Canvas& c,const HudState& s,float x,float y,float w) {
    const float cx=x+w*.5f, right=x+w;
    c.box(cx-43,y+9,86,22,{.009f,.016f,.026f,1},11);
    c.box(cx+25,y+15,10,10,{.048f,.091f,.12f,1},5);
    c.text(x+29,y+26,15,s.clock_label,white,Face::Bold);
    for(int i=0;i<4;++i)c.rect(right-72+i*5,y+24-i*3,3,3+i*3,white);
    c.box(right-47,y+15,22,12,white,3);
    c.rect(right-24,y+19,2,4,white);
    c.box(right-45,y+17,18,8,ink,2);
    c.rect(right-44,y+18,15,6,white);
}

void handset_home(Canvas& c,const HudState& s,JourneyView& v) {
    const auto [x,y,w,h]=handset_frame(c);
    const float cx=x+w*.5f, right=x+w;
    const Color night{.026f,.112f,.167f,1}, sky{.073f,.246f,.341f,1}, dawn{.38f,.79f,.77f,1};
    c.box(x,y,w,h,night,34);
    c.box(x,y,w,h*.54f,sky,34);
    c.quad(c.point(x,y+36,sky),c.point(right,y+36,sky),
           c.point(right,y+h*.49f,dawn),c.point(x,y+h*.49f,dawn));
    const float horizon=y+h*.50f;
    c.box(right-w*.32f,horizon-90,64,64,{1,.85f,.59f,1},32);
    auto ridge=[&](Color col,std::initializer_list<float> points) {
        const float step=w/(points.size()-1);
        float u=x;
        for(auto it=points.begin()+1;it!=points.end();++it,u+=step)
            c.quad(c.point(u,horizon-it[-1],col),c.point(u+step,horizon-*it,col),
                   c.point(u+step,horizon+34,col),c.point(u,horizon+34,col));
    };
    ridge({.20f,.53f,.57f,1},{53,24,43,17,33,25,54,30,43});
    ridge({.08f,.32f,.39f,1},{30,50,21,26,8,17,0,13,10});
    ridge(night,{18,6,-4,5,-11,-9,12,23,15});
    c.rect(x,horizon+32,w,12,night);
    handset_status(c,s,x,y,w);
    c.text(x+20,y+66,18,s.map_label,white,Face::Bold,0,w-112);
    c.box(right-76,y+40,60,38,{.02f,.11f,.17f,.67f},19);
    c.text(right-46,y+65,15,"收起",white,Face::Bold,.5f);
    c.hit(Action::JourneyClose,0,right-85,y+33,82,52);
    const float top=y+89, wh=h*.21f;
    c.box(x+15,top,w-30,wh,{.018f,.085f,.138f,.88f},22);
    c.text(x+33,top+30,15,v.page.subtitle,ice,Face::Bold,0,w-149);
    c.text(right-32,top+30,15,weather(s),white,Face::Bold,1,85);
    c.text(x+32,top+wh-40,45,fmt("%.1f",std::abs(s.speed_kmh)),white,Face::Bold,0,w*.4f);
    c.text(right-32,top+wh-40,28,fmt("%.2f",s.trip_km),white,Face::Bold,1,w*.37f);
    c.text(x+34,top+wh-17,14,"km/h",ice,Face::Bold);
    c.text(right-32,top+wh-17,14,"km",ice,Face::Bold,1);
    const int count=int(v.page.rows.size());
    v.sheets.assign(count,0);
    v.pages=1; v.sheet=0; v.reveal=false;
    constexpr int columns=4;
    const float step=(w-20)/columns, dy=std::min(107.f,(h*.46f-52)/2);
    for(int i=0;i<count;++i) {
        const auto& row=v.page.rows[i];
        const auto& id=row.id;
        const float a=x+10+(i%columns+.5f)*step,b=horizon+57+(i/columns)*dy;
        if(i==v.focus)c.box(a-31,b-31,62,62,white,19);
        const Color col=id=="map"?Color{1,.83f,.46f,1}:id=="ride"?Color{.49f,.94f,.76f,1}:
            id=="messages"?ice:id=="venues"?Color{1,.60f,.49f,1}:id=="schedule"?Color{.5f,.76f,1,1}:Color{.78f,.69f,1,1};
        c.box(a-28,b-28,56,56,col,16);
        auto line=[&](float u,float t,float r,float d){c.line(a+u,b+t,a+r,b+d,2.5f,night);};
        if(id=="ride") {
            for(int j=0;j<16;j++){
                float t=float(kPi)*j/16,u=float(kPi)*(j+1)/16;
                line(-15*std::cos(t),6-15*std::sin(t),-15*std::cos(u),6-15*std::sin(u));
            }
            line(0,6,8,-5); c.box(a-3,b+3,6,6,night,3);
        } else if(id=="map") {
            for(int j=0;j<4;++j) {
                float u=-15.f+10*j,d=j%2?-3.f:2.f;
                line(u,d-11,u,d+11);
                if(j<3)for(float t:{-11.f,11.f})line(u,d+t,u+10,-1-d+t);
            }
        } else if(id=="venues") {
            c.box(a-14,b-6,28,20,night,4); c.rect(a-10,b-2,20,12,col);
            line(-7,-5,-7,-12);line(7,-5,7,-12);line(-7,-12,7,-12);
        } else if(id=="messages"){
            c.box(a-15,b-12,30,22,night,7);line(-6,9,-10,14);
            for(int j=-1;j<=1;++j)c.box(a+j*8-2,b-3,4,4,col,2);
            if(row.detail.find("未读")!=string::npos)c.box(a+17,b-30,14,14,{.99f,.22f,.21f,1},7);
        } else if(id=="schedule"){
            c.box(a-13,b-12,26,25,night,4);c.rect(a-10,b-4,20,14,col);
            line(-7,-15,-7,-9);line(7,-15,7,-9);line(-6,3,-2,6);line(-2,6,5,0);
        } else {
            c.box(a-15,b-11,30,23,night,4);c.rect(a-12,b-8,24,16,col);
            line(0,-10,0,13);line(-10,-3,-4,-3);line(4,-3,10,-3);
        }
        c.text(a,b+48,14,row.title,white,Face::Bold,.5f,step-3);
        if(row.enabled)c.hit(Action::JourneyPick,i,a-step/2,b-32,step,84);
        if(id=="ride")c.hit(Action::JourneyPick,i,x+15,top,w-30,wh);
    }
    if(count<=4 && h>=540) {
        const float card=y+h-154;
        c.box(x+16,card,w-32,84,{.055f,.19f,.25f,1},21);
        const float col=(w-32)/3;
        const string data[]={fmt("%.1f%%",s.grade*100),s.wind_speed,fmt("%.0f%%",100*s.energy01)};
        const char* labels[]={"坡度","风速",s.vehicle==VehicleId::Bike?"体力":"能量"};
        for(int i=0;i<3;i++) {
            const float mid=x+16+col*(i+.5f);
            if(i)c.rect(mid-col/2,card+19,1,46,hair);
            c.text(mid,card+30,14,labels[i],ice,Face::Body,.5f);
            c.text(mid,card+60,19,data[i],white,Face::Bold,.5f,col-8);
        }
    }
    if(!s.touch_ui)c.text(cx,y+h-42,13,s.controller?"方向键选择   下方键打开":"方向键选择   Enter 打开   Esc 收起",dim,Face::Body,.5f,w-24);
    c.box(cx-52,y+h-15,104,5,white,2.5f);
    c.hit(Action::JourneyClose,0,cx-78,y+h-35,156,35);
}
