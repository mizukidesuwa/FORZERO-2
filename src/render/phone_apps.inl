namespace handset {
using App=HandsetContent;
constexpr Color action_blue=rgb(0x245dcc), violet=rgb(0x694bc7), amber=rgb(0xab4c1d);
constexpr const char* weekdays[]={"周一","周二","周三","周四","周五","周六","周日"};

// Only the blocks at the two edges need clipping. Preserve the font atlas UVs
// and antialiased stroke coverage, including on the diagonal of a triangle.
void clip_edge(Canvas& c,std::size_t first,float top,float bottom) {
    auto point_at=[](HudVertex a,HudVertex b,float y) {
        float t=(y-a.y)/(b.y-a.y);
        return HudVertex{a.x+(b.x-a.x)*t,y,a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,
            a.b+(b.b-a.b)*t,a.a+(b.a-a.a)*t,a.u+(b.u-a.u)*t,a.v+(b.v-a.v)*t};
    };
    const float bounds[]={1.f-2.f*top/c.h,1.f-2.f*bottom/c.h};
    std::vector<HudVertex> part(c.verts.begin()+first,c.verts.end());
    c.verts.resize(first);
    for (std::size_t i=0;i<part.size();i+=3) {
        HudVertex a[6]={part[i],part[i+1],part[i+2]},b[6];
        int count=3;
        for (int side=0;side<2 && count;++side) {
            auto inside=[&](HudVertex p){return side?p.y>=bounds[side]:p.y<=bounds[side];};
            int n=0;
            for (int j=0;j<count;++j) {
                auto u=a[j],v=a[(j+1)%count];
                if (inside(u)) b[n++]=u;
                if (inside(u)!=inside(v)) b[n++]=point_at(u,v,bounds[side]);
            }
            count=n;
            std::copy_n(b,n,a);
        }
        for (int j=2;j<count;++j) c.verts.insert(c.verts.end(),{a[0],a[j-1],a[j]});
    }
}

void pin(Canvas& c,float x,float y,Color color) {
    c.disc(x,y-3,7.5f,color);
    c.quad(c.point(x-6,y+1,color),c.point(x+6,y+1,color),
           c.point(x,y+10,color),c.point(x,y+10,color));
    c.disc(x,y-3,3,paper);
}
void offer(Canvas& c,const HandsetContent::Offer& item,float x,float y,float w) {
    const Color chocolate=rgb(0x70361c);
    c.gradient(x,y,w,102,rgb(0xffedbd),rgb(0xffd4a5),18);
    c.box(x+14,y+12,65,19,rgb(0xfffbef,.85f),10);
    c.text(x+46,y+26,12,"店铺推荐",amber,Face::Bold,.5f);
    c.text(x+15,y+58,22,item.item,chocolate,Face::Bold,0,w-130);
    c.text(x+15,y+84,14,item.shop+"    "+item.price,amber,Face::Bold,0,w-120);
    // A takeaway cup, a citrus wheel and ice. Its close target is separate
    // from the shop list and has no purchase or navigation action.
    const float a=x+w-82,b=y+54;
    c.disc(a,b-1,39,rgb(0xffbf72));
    c.box(a-31,b+28,63,6,rgb(0xd47a3f,.46f),3);
    if (!item.coffee)c.stroke(a-2,b-7,a+11,b-44,5,rgb(0x266c5a));
    c.quad(c.point(a-21,b-22,paper),c.point(a+21,b-22,paper),c.point(a+16,b+29,paper),c.point(a-16,b+29,paper));
    if (item.coffee) {
        c.box(a-23,b-25,46,7,chocolate,3);
        c.box(a-19,b-29,38,7,chocolate,3);
        c.box(a-19,b-8,38,22,rgb(0xd7a474),3);
        c.disc(a,b+3,8,chocolate);
        c.stroke(a-4,b+8,a+4,b-2,2,paper);
        for (int i:{-1,1}) c.stroke(a+i*6,b-33,a+i*6+3,b-42,2,paper);
    } else {
        auto juice=rgb(0xf88539);
        c.quad(c.point(a-18,b-12,juice),c.point(a+18,b-12,juice),c.point(a+13,b+26,juice),c.point(a-13,b+26,juice));
        c.box(a-24,b-24,48,6,rgb(0xfffcdf),3);
        c.box(a-12,b-10,11,12,rgb(0xffe699,.93f),3);
        c.box(a+4,b-6,9,10,rgb(0xffdc95),3);
        c.box(a-11,b+10,11,10,rgb(0xffc96a),3);
        c.disc(a+17,b+16,15,rgb(0xffeca1));
        c.disc(a+17,b+16,12,rgb(0xffac23));
        for (int i=0;i<8;++i) {
            const float t=float(kPi)*i/4;
            c.stroke(a+17,b+16,a+17+std::cos(t)*12,b+16+std::sin(t)*12,1.4f,paper);
        }
    }
    const float close=x+w-22;
    c.disc(close,y+22,12,rgb(0xffffff,.74f));
    for(int d:{-1,1}) c.stroke(close-4,y+22+d*4,close+4,y+22-d*4,1.8f,chocolate);
}

void cover(Canvas& c,const JourneyPage& page,float x,float y,float w) {
    c.gradient(x,y,w,121,rgb(0x6578e5),rgb(0x5642ad),19);
    const float base=y+91;
    c.disc(x+w-69,y+42,24,rgb(0xffdc99));
    for (int i=0;i<10;++i) {
        const float u=x+w-125+i*12,v=base-21-i%4*8;
        c.rect(u,v,12,base-v,rgb(0x9898e8));
    }
    const float a=x+w-82;
    const auto wall=rgb(0xffbd9d), windows=rgb(0x8a577d);
    c.rect(a-43,base-32,94,32,wall);
    c.rect(a-11,base-52,31,52,wall);
    c.rect(a-14,base-55,37,4,rgb(0xffedd0));
    for (int i=0;i<9;++i) for (int j=0;j<2;++j)
        c.box(a-39+i*10,base-26+j*13,5,8,windows,1);
    c.disc(a+4,base-41,7,paper);
    c.stroke(a+4,base-41,a+4,base-46,1.6f,windows);
    c.stroke(a+4,base-41,a+8,base-40,1.6f,windows);
    for(int i=0;i<14;++i) c.disc(a-49+i*9,base+2,7+i%4,rgb(0x363479));
    c.box(a-55,base+2,129,8,rgb(0x363479),3);
    c.text(x+18,y+47,23,"校园故事",paper,Face::Bold);
    c.text(x+18,y+76,14,page.subtitle,rgb(0xf1eeff),Face::Body,0,w-154);
}

void dashboard(Canvas& c,const HudState& s,float x,float y,float w) {
    c.gradient(x,y,w,214,rgb(0x183753),rgb(0x0b2339),20);
    const float mid=x+w/2,cy=y+122;
    for (int i=0;i<=50;++i) {
        float a=float(kPi)*(1-i/50.f);
        auto col=i/50.f<=s.energy01?rgb(0x60efb8):rgb(0x345169);
        const float d=i%5==0?81:87;
        c.stroke(mid+d*std::cos(a),cy-d*std::sin(a),mid+95*std::cos(a),cy-95*std::sin(a),3,col);
    }
    c.text(mid,y+104,48,fmt("%.1f",std::abs(s.speed_kmh)),paper,Face::Display,.5f,134);
    c.text(mid,y+127,15,"km/h",rgb(0xbacee1),Face::Bold,.5f);
    c.text(mid,y+155,15,s.vehicle==VehicleId::Bike?"体力":"能量",rgb(0xbacee1),Face::Bold,.5f);
    c.text(mid,y+190,29,fmt("%.0f%%",100*s.energy01),rgb(0x60efb8),Face::Display,.5f);
    const string values[]={fmt("%.2f km",s.trip_km),fmt("%.1f%%",s.grade*100),s.wind_speed,weather(s)};
    const char* names[]={"本程里程","坡度","风速","天气"};
    for (int i=0;i<4;++i) {
        float u=x+i%2*(w+10)*.5f,v=y+225+(i/2)*87;
        c.box(u,v,(w-10)/2,78,paper,15);
        c.text(u+14,v+27,14,names[i],muted);
        c.text(u+14,v+59,21,values[i],text,Face::Bold,0,w/2-32);
    }
}

// Content heights and hit regions come from the same wrapped rows.
struct Block {
    enum Kind { Cover, Meter, Offer, Receipt, NearbyHeading, Note, Calendar, Mornings, Bubble, ReplyHeading, Row };
    Kind kind;
    float y,height;
    int index;
    std::vector<std::string_view> lines;
    int side=0; // Two short replies can share one line.
};

bool quick_reply(const JourneyRow& row) {
    return row.id.starts_with("reply:") || row.id.starts_with("choice:");
}

std::vector<Block> layout(const JourneyPage& page,float width,float& height) {
    const auto& phone=page.phone;
    const auto app=phone.app;
    const bool chat=app==App::Chat, inbox=app==App::Inbox, nearby=app==App::Nearby;
    std::vector<Block> blocks;
    height=12;
    auto add=[&](Block::Kind kind,float h,int index=-1,float gap=10) -> Block& {
        blocks.push_back({kind,height,h,index,{}});
        height+=h+gap;
        return blocks.back();
    };
    if (app==App::Stories) add(Block::Cover,121);
    if (app==App::Ride) add(Block::Meter,390);
    if (nearby && !phone.offer.item.empty()) add(Block::Offer,102);
    if (nearby && !phone.receipts.empty()) add(Block::Receipt,34+phone.receipts.size()*50);
    if (app==App::Schedule && phone.weekday>=0) add(Block::Calendar,51);
    if (app==App::Week) add(Block::Mornings,55*phone.mornings.size()+46);
    if (chat) {
        auto message=[&](std::string_view body,bool stamp,int index) {
            auto lines=letter_lines(body,width-90,16,Face::Body,true);
            auto h=std::max(41.f,18+22.f*lines.size())+(stamp?32:0);
            add(Block::Bubble,h,index,12).lines=std::move(lines);
        };
        if (phone.bubbles.empty()) message(page.body,false,-1);
        for (int i=0;i<int(phone.bubbles.size());++i) {
            auto& b=phone.bubbles[i];
            message(b.text,!b.stamp.empty(),i);
        }
    } else if (!page.body.empty() && app!=App::Week && app!=App::Ride && phone.receipts.empty()) {
        auto lines=letter_lines(page.body,width-32,16,Face::Body,true);
        float h=28+23*lines.size();
        add(Block::Note,h).lines=std::move(lines);
    }
    if (nearby && !page.rows.empty()) add(Block::NearbyHeading,30,-1,4);
    // Show a shared location in the conversation, then the reply tray. Keep
    // the original row indices for the controller and story command checks.
    if (chat) for (int i=0;i<int(page.rows.size());++i)
        if (page.rows[i].id.starts_with("place")) add(Block::Row,66,i);
    for (int i=0;i<int(page.rows.size());++i) {
        const auto& row=page.rows[i];
        if (inbox) { add(Block::Row,78,i,0); continue; }
        if (nearby) { add(Block::Row,65,i,0); continue; }
        if (chat && row.id.starts_with("place")) continue;
        const bool reply=chat && quick_reply(row);
        if (reply) {
            auto same=[&](int j) {
                return j>=0 && j<int(page.rows.size()) && quick_reply(page.rows[j]) && page.rows[j].detail==row.detail;
            };
            if (!same(i-1)) add(Block::ReplyHeading,30,i,3);
            const auto fits=[&](int j) {
                return letter_lines(page.rows[j].title,(width-10)*.5f-46,16,Face::Bold,true).size()==1;
            };
            if (same(i+1) && fits(i) && fits(i+1)) {
                auto& first=add(Block::Row,49,i,8);
                first.side=-1;
                first.lines={row.title};
                auto second=first;
                second.side=1;
                second.index=++i;
                second.lines={page.rows[i].title};
                blocks.push_back(std::move(second));
                continue;
            }
        }
        auto lines=letter_lines(row.title,width-(row.id=="back"?42:chat?62:82),16,Face::Bold,true);
        float h=(row.detail.empty() || reply?29:45)+22*std::max<std::size_t>(1,lines.size());
        add(Block::Row,h,i,chat?9:6).lines=std::move(lines);
    }
    height+=6;
    return blocks;
}

void bubble(Canvas& c,const JourneyPage& p,const Block& b,float x,float y,float w) {
    const auto* note=b.index>=0?&p.phone.bubbles[b.index]:nullptr;
    const bool mine=note && note->mine;
    float h=b.height;
    if (note && !note->stamp.empty()) {
        c.text(x+w*.5f,y+20,13,note->stamp,muted,Face::Body,.5f,w-12);
        y+=32; h-=32;
    }
    float width=22;
    for (auto line:b.lines) width=std::max(width,c.measure(line,16,Face::Body));
    width+=26;
    const float left=mine?x+w-45-width:x+45;
    const auto color=mine?rgb(0x9aedc6):paper;
    avatar(c,mine?"我":p.title,mine?x+w-18:x+18,y+19,18,mine);
    c.box(left,y+1.5f,width,h,rgb(0x172c42,.055f),14);
    c.box(left,y,width,h,color,14);
    const float a=mine?left+width:left, d=mine?1:-1;
    c.quad(c.point(a-d*3,y+11,color),c.point(a+d*5,y+17,color),
           c.point(a-d*3,y+24,color),c.point(a-d*3,y+24,color));
    float base=y+26;
    for (auto line:b.lines) {
        c.text(left+13,base,16,line,text);
        base+=22;
    }
}

void calendar(Canvas& c,const HandsetContent& phone,float x,float y,float w, bool week) {
    if (week) {
        c.box(x,y,w,55*phone.mornings.size()+46,paper,17);
        for (int i=0;i<int(phone.mornings.size());++i) {
            const bool today=i==phone.weekday;
            const float u=y+i*55;
            if (today)c.box(x+5,u+5,w-10,46,rgb(0xeaf2ff),12);
            c.text(x+17,u+34,16,today?"今天":weekdays[i],today?action_blue:muted,Face::Bold);
            c.text(x+68,u+34,16,phone.mornings[i],today?action_blue:text,Face::Bold,0,w-82);
            if (i!=6 && !today)c.rect(x+68,u+54,w-82,1,divider);
        }
        c.text(x+15,y+55*phone.mornings.size()+26,14,phone.week_note,muted,Face::Body,0,w-30);
    } else {
        c.box(x,y,w,51,paper,15);
        for (int i=0;i<7;++i) {
            const float a=x+w/7*(i+.5f);
            const bool today=i==phone.weekday;
            if (today)c.box(a-19,y+6,38,39,action_blue,12);
            c.text(a,y+31,15,weekdays[i],today?paper:muted,Face::Bold,.5f);
        }
    }
}

void summary(Canvas& c,const JourneyPage& p,const Block& b,float x,float y,float w) {
    const auto app=p.phone.app;
    const bool schedule=app==App::Schedule, place=app==App::Place, recap=app==App::Recap;
    const bool color=schedule || place || recap;
    if (color) c.gradient(x,y,w,b.height,place?rgb(0x138572):recap?rgb(0x554891):rgb(0x3774e6),
                         place?rgb(0x076456):recap?rgb(0x382d64):rgb(0x234aba),17);
    else c.box(x,y,w,b.height,paper,16);
    float base=y+30;
    for (int i=0;i<int(b.lines.size());++i) {
        const bool lead=!i && color;
        c.text(x+16,base,16,b.lines[i],color?(lead?paper:rgb(0xf1f6ff)):text,
               lead?Face::Bold:Face::Body,0,w-32);
        base+=23;
    }
}

void contact(Canvas& c,const JourneyRow& row,float x,float y,float w,bool focus) {
    c.box(x,y,w,78,focus?rgb(0xe1f5f0):paper,focus?12:0);
    avatar(c,row.title,x+31,y+39,23);
    c.text(x+65,y+32,17,preview(c,row.title,17,w-127,Face::Bold),text,Face::Bold);
    c.text(x+w-10,y+30,13,row.stamp,muted,Face::Body,1);
    c.text(x+65,y+57,15,preview(c,row.detail,15,w-(row.badge?111:78)),muted);
    badge(c,x+w-21,y+52,row.badge);
    c.rect(x+65,y+77,w-75,1,divider);
}

void ledger(Canvas& c,const HandsetContent& phone,float x,float y,float w) {
    c.box(x,y,w,34+50*phone.receipts.size(),paper,16);
    c.text(x+15,y+24,14,"最近消费",muted,Face::Bold);
    float at=y+29;
    for (const auto& receipt:phone.receipts) {
        c.text(x+15,at+19,16,preview(c,receipt.item,16,w-107,Face::Bold),text,Face::Bold);
        c.text(x+15,at+40,13,preview(c,receipt.shop,13,w-105),muted);
        c.text(x+w-15,at+29,18,receipt.price,amber,Face::Bold,1,75);
        at+=50;
    }
}

void shop(Canvas& c,const JourneyRow& row,float x,float y,float w,bool focus) {
    c.box(x,y,w,65,focus?rgb(0xffedd9):paper,focus?13:0);
    c.disc(x+26,y+32,18,rgb(0xffeedc));
    pin(c,x+26,y+32,amber);
    c.text(x+54,y+28,16,preview(c,row.title,16,w-144,Face::Bold),text,Face::Bold);
    c.text(x+54,y+50,13,preview(c,row.detail,13,w-64),muted);
    c.text(x+w-(row.enabled?29:12),y+28,13,row.stamp,muted,Face::Body,1,62);
    if (row.enabled)c.chevron(x+w-14,y+31,1,amber);
    c.rect(x+55,y+64,w-69,1,divider);
}

void row_icon(Canvas& c,std::string_view id,float x,float y,Color color) {
    c.disc(x,y,17,{color.r,color.g,color.b,.10f});
    if (id.starts_with("place") || id=="map") pin(c,x,y,color);
    else if (id=="week" || id=="schedule") {
        c.box(x-9,y-8,18,17,color,4);
        c.rect(x-7,y-2,14,9,paper);
        for (int i:{-1,1}) c.box(x+i*4-1,y-10,2,5,color,1);
        c.box(x-4,y+1,4,4,color,1);
    } else if (id=="messages" || id=="inbox") {
        c.box(x-10,y-8,20,15,color,5);
        c.stroke(x-3,y+5,x-6,y+10,3,color);
        for(int i=-1;i<=1;++i)c.disc(x+i*5,y,1.4f,paper);
    } else if (id=="yes") {
        c.stroke(x-8,y,x-2,y+6,2.5f,color);
        c.stroke(x-2,y+6,x+8,y-6,2.5f,color);
    } else if (id=="exit" || id=="restart" || id.starts_with("cancel-")) {
        for(int d:{-1,1}) c.stroke(x-6,y+d*6,x+6,y-d*6,2.5f,color);
    } else if (id.starts_with("trip:")) {
        c.disc(x,y,10,color);
        c.disc(x,y,8,paper);
        c.stroke(x,y,x,y-6,2,color);
        c.stroke(x,y,x+4,y+3,2,color);
    } else {
        c.quad(c.point(x-5,y-8,color),c.point(x+8,y,color),
               c.point(x-5,y+8,color),c.point(x-5,y+8,color));
    }
}

void option(Canvas& c,const JourneyRow& row,const Block& b,float x,float y,float w,Color color,
            bool focus,bool chat) {
    const bool back=row.id=="back", place=row.id.starts_with("place");
    const bool reply=chat && quick_reply(row);
    const bool alert=row.id=="restart" || row.id=="exit" || row.id.starts_with("cancel-");
    if (alert)color=rgb(0xc43f4f);
    const float mid=y+b.height*.5f;
    if (focus) c.box(x-1,y-1,w+2,b.height+2,color,15);
    c.box(x,y,w,b.height,focus?blend_tint(paper,color,.075f):back?rgb(0xffffff,.49f):paper,14);
    if (back) {
        c.text(x+w*.5f,mid+6,16,row.title,color,Face::Bold,.5f,w-30);
        return;
    }
    if (chat && place) {
        // A shared pin opens the actual map/place screen. Showing it commits
        // neither the route nor a story reply.
        c.box(x+10,y+9,51,48,rgb(0xcae9d9),10);
        c.stroke(x+13,y+17,x+56,y+46,6,paper);
        c.stroke(x+49,y+12,x+25,y+54,6,paper);
        pin(c,x+36,y+31,rgb(0xf05545));
        c.text(x+73,y+29,16,row.detail,text,Face::Bold,0,w-104);
        c.text(x+73,y+50,14,row.title,muted);
        c.chevron(x+w-17,mid,1,color);
        return;
    }
    float left=x+(chat?14:53);
    if (!chat) row_icon(c,row.id,x+26,mid,color);
    float base=y+(row.detail.empty() || reply?31:26);
    for (auto line:b.lines) {
        c.text(left,base,16,line,!row.enabled?muted:reply || alert?color:text,Face::Bold);
        base+=22;
    }
    if (!reply)c.text(left,base-1,14,row.detail,muted,Face::Body,0,x+w-left-36);
    if (row.enabled) {
        if (reply) {
            c.disc(x+w-23,mid,12,color);
            c.stroke(x+w-29,mid,x+w-17,mid,1.8f,paper);
            c.chevron(x+w-20,mid,1,paper);
        } else c.chevron(x+w-18,mid,1,focus?color:muted);
    }
}

// The scroll viewport also reports off-screen choices to keyboard, controller
// and accessibility checks. Enter cannot dispatch a row hidden behind chrome.
void app(Canvas& c,const HudState& s,JourneyView& view) {
    const auto f=frame(c);
    const auto [x,y,w,h]=f;
    const auto& p=view.page;
    const auto& phone=p.phone;
    const auto kind=phone.app;
    const bool inbox=kind==App::Inbox,chat=kind==App::Chat,nearby=kind==App::Nearby;
    const Color theme=inbox || chat || kind==App::Place || kind==App::Ride?mint:
        nearby?amber:kind==App::Stories || kind==App::Workshop || kind==App::Recap?violet:action_blue;
    const Color background=chat?rgb(0xeef2f5):inbox?paper:nearby?rgb(0xf8f5f1):rgb(0xf1f4f9);
    const float cx=x+w/2,l=x+14,inner=w-28;
    const bool subtitle=!p.subtitle.empty() && kind!=App::Stories && !(phone.weekday>=0 && (chat || inbox));
    const float top=y+(subtitle?109:86);
    float height;
    auto blocks=layout(p,inner,height);
    const bool overflow=height>y+h-32-top;
    const float bottom=y+h-(overflow?70:32);
    const float space=bottom-top;
    if (chat && height<space) {
        bool tray=false;
        for (auto& b:blocks) {
            if (b.kind==Block::ReplyHeading || (b.kind==Block::Row && p.rows[b.index].id=="back")) tray=true;
            if (tray) b.y+=space-height;
        }
    }
    auto& scroll=view.scroll;
    scroll.left=x/c.w; scroll.right=(x+w)/c.w;
    scroll.top=top/c.h; scroll.bottom=bottom/c.h;
    scroll.canvas_height=c.h;
    scroll.limit=std::max(0.f,height-space);
    scroll.stride=space-84;
    // Open a long conversation on the most recent exchange, keeping its
    // first reply visible. Imported long-form letters still open at the start.
    if (!scroll.opened && chat && phone.bubbles.size()>1) {
        for (const auto& b:blocks) if (b.kind==Block::Row) {
            scroll.offset=std::max(0.f,b.y+b.height+74-space);
            break;
        }
    }
    scroll.opened=true;
    if (view.reveal) for (const auto& b:blocks) if (b.kind==Block::Row && b.index==view.focus) {
        if (b.height+6>=space || b.y+b.height>scroll.offset+space)
            scroll.offset=b.y+b.height+6-space;
        else if (b.y<scroll.offset) scroll.offset=b.y-6;
        scroll.refocus=false;
    }
    view.reveal=false;
    scroll.offset=std::clamp(scroll.offset,0.f,scroll.limit);
    const bool up=scroll.offset>0,down=scroll.offset<scroll.limit;
    view.sheet=int(std::ceil(scroll.offset/scroll.stride));
    view.pages=view.sheet+1+int(std::ceil((scroll.limit-scroll.offset)/scroll.stride));
    view.sheets.assign(p.rows.size(),view.sheet);
    c.box(x,y,w,h,background,34);
    c.box(x,y,w,top-y,paper,34);
    c.rect(x,top-35,w,35,paper);
    status(c,s,f,text);
    c.chevron(x+26,y+62,-1,theme);
    c.hit(Action::Back,0,x,y+38,55,46);
    c.text(cx,y+69,20,preview(c,p.title,20,w-136,Face::Bold),text,Face::Bold,.5f);
    c.text(x+w-18,y+67,15,"收起",theme,Face::Bold,1);
    c.hit(Action::JourneyClose,0,x+w-64,y+38,64,46);
    if (subtitle)c.text(cx,y+95,14,p.subtitle,muted,Face::Body,.5f,w-27);
    c.rect(x,top-1,w,1,divider);
    int first_visible=-1;
    for (const auto& b:blocks) {
        const float at=top+b.y-scroll.offset, end=at+b.height;
        const float a=std::max(at,top), z=std::min(end,bottom);
        const bool row=b.kind==Block::Row;
        const bool tappable=z-a>=std::min(36.f,b.height) && end<=bottom+.01f;
        if (row) {
            if (!tappable) view.sheets[b.index]+=end>bottom?1:-1;
            else if (first_visible<0 && p.rows[b.index].enabled) first_visible=b.index;
        }
        if (z<=a) continue;
        const auto begin=c.verts.size();
        switch (b.kind) {
        case Block::Cover: cover(c,p,l,at,inner); break;
        case Block::Meter: dashboard(c,s,l,at,inner); break;
        case Block::Calendar: case Block::Mornings: calendar(c,phone,l,at,inner,b.kind==Block::Mornings); break;
        case Block::Note: summary(c,p,b,l,at,inner); break;
        case Block::Offer:
            offer(c,phone.offer,l,at,inner);
            if (at+22>=top && at+22<bottom)
                c.hit(Action::HideOffer,0,l+inner-44,a,44,std::min(at+44,bottom)-a);
            break;
        case Block::Receipt: ledger(c,phone,l,at,inner); break;
        case Block::NearbyHeading:
            c.text(l+5,at+20,15,"附近地点",text,Face::Bold);
            c.text(l+inner-6,at+20,13,p.rows.front().enabled?"点选导航":"剧情中仅查看",muted,Face::Body,1);
            break;
        case Block::Bubble: bubble(c,p,b,l,at,inner); break;
        case Block::ReplyHeading: {
            const auto& caption=p.rows[b.index].detail;
            c.text(l+4,at+22,14,caption.empty()?"快捷回复":caption,muted,Face::Bold,0,inner-8);
            break;
        }
        case Block::Row: {
            const float width=b.side?(inner-10)*.5f:inner;
            const float left=b.side>0?l+width+10:l;
            auto& item=p.rows[b.index];
            const bool focus=item.enabled && (scroll.refocus?first_visible:view.focus)==b.index &&
                (!s.touch_ui || view.key_focus || s.controller);
            if (inbox) contact(c,item,l,at,inner,focus);
            else if (nearby) shop(c,item,l,at,inner,focus);
            else option(c,item,b,left,at,width,theme,focus,chat);
            if (item.enabled && tappable)c.hit(Action::JourneyPick,b.index,left,a,width,z-a);
            break;
        }
        }
        if (at<top+2 || end>bottom-2) clip_edge(c,begin,top,bottom);
    }
    if (scroll.refocus && first_visible>=0) view.focus=first_visible;
    scroll.refocus=false;
    if (overflow) {
        const float thumb=std::max(24.f,space*space/height);
        c.box(x+w-6,top+(space-thumb)*scroll.offset/scroll.limit,3,thumb,rgb(0x405677,.39f),1.5f);
        c.rect(x,bottom,w,1,divider);
        auto control=[&](int dir,bool active) {
            const float a=cx+dir*45, v=bottom+21;
            const Color col=active?theme:rgb(0xb3c1cc);
            c.stroke(a-7,v-dir*3,a,v+dir*4,2,col);
            c.stroke(a,v+dir*4,a+7,v-dir*3,2,col);
            if (active)c.hit(Action::JourneyTurn,dir,a-36,bottom,72,40);
        };
        control(-1,up); control(1,down);
    }
    handle(c,f,text,Action::PhoneDesktop);
}
} // namespace handset
