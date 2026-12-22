// Included beside Canvas. CityMap owns the viewport in virtual HUD units.
template<class X, class Y>
void draw_city_minimap(Canvas& c, const HudState& s, float cx, float cy, float r, X px, Y py) {
    const CityLabel* nearby=nullptr;
    double best=42*42;
    for (const auto& l : city_labels(*s.world)) {
        if (l.kind==CityLabel::Road) {
            const double x=s.position.x-l.x, z=s.position.z-l.z, dist=x*x+z*z;
            if (dist<best) { best=dist; nearby=&l; }
            continue;
        }
        if (l.kind>CityLabel::Venue) continue;
        const float x=px(l.x), y=py(l.z);
        if (std::abs(x-cx)>r-6 || std::abs(y-cy)>r-6) continue;
        const bool station=l.kind==CityLabel::Station;
        c.box(x-5,y-5,10,10,ink,station?1:5);
        c.box(x-4,y-4,8,8,station?Color{.34f,1,.75f,1}:Color{.84f,.7f,1,1},station?1:4);
        c.rect(x-2,y-2,4,4,ink);
    }
    if (nearby) {
        const float w=std::min(c.measure(nearby->name,12,Face::Bold)+8,2*r-32);
        c.box(cx-w/2+9,cy-r+3,w,19,ink,4);
        c.text(cx+9,cy-r+17,12,nearby->name,dim,Face::Bold,.5f,w-6);
    }
}

void city_button(Canvas& c, float x, float y, float w, std::string_view text, Action action, int param,
                 bool primary = false) {
    c.box(x, y, w, 44, primary ? blue : Color{.09f, .145f, .235f, 1}, 9);
    c.text(x+w/2, y+28, 16, text, white, Face::Bold, .5f, w-12);
    c.hit(action,param,x,y,w,44);
}

void draw_city_map(Canvas& c, const HudState& s) {
    using M = CityMap;
    using P = M::Point;
    const auto& map = *s.city_map;
    map.captions.clear();
    const auto v = map.canvas_view(c.w, c.h);
    const bool compact = c.w < 710;
    const float edge = compact ? 14 : 24;
    constexpr Color bar{.026f,.048f,.09f,1}, road{.23f,.35f,.48f,1}, grid{.52f,.74f,1,.08f};
    constexpr Color mint{.34f,1,.75f,1}, gold{1,.83f,.4f,1}, lilac{.84f,.7f,1,1};
    constexpr Color colors[]{mint,lilac,gold,white,dim};
    constexpr const char* kinds[]{"车站","活动地点","闪送地标","地名","道路"};
    constexpr auto command = Action::CityMapCommand;
    c.rect(0,0,c.w,c.h,{.043f,.082f,.139f,1});
    const float unit = std::pow(10.f,std::floor(std::log10(100/v.scale)));
    const float step = unit * (unit*v.scale<20 ? 5 : unit*v.scale<50 ? 2 : 1);
    const float spacing = step*v.scale;
    const auto origin = v.pixel({0,0});
    for (float x = std::fmod(origin.x,spacing); x<c.w; x+=spacing) c.rect(x,v.top,1,v.bottom-v.top,grid);
    for (float y = v.top+std::fmod(origin.y-v.top,spacing); y<v.bottom; y+=spacing) c.rect(0,y,c.w,1,grid);

    auto segment = [&](P a, P b, float width, Color color) {
        if (std::max(a.x,b.x)<0 || std::min(a.x,b.x)>c.w ||
            std::max(a.y,b.y)<v.top || std::min(a.y,b.y)>v.bottom) return;
        c.line(a.x,a.y,b.x,b.y,width,color);
    };
    auto at = [&](double x, double z) { return v.pixel({float(x),float(z)}); };
    float thickness = std::clamp(1.7f+v.scale*1.8f,2.f,8.f);
    for (const auto& r : map.roads) segment(at(r.x,r.z),at(r.end_x,r.end_z),thickness,road);
    if (s.guide_path && !(s.can_navigate && map.pin)) {
        const auto& line = *s.guide_path;
        for (size_t i=1; i<line.size(); ++i)
            segment(at(line[i-1].x,line[i-1].z),at(line[i].x,line[i].z),4,ice);
    }
    for (auto peer : s.peer_points) {
        auto p = at(peer.x,peer.z);
        if (v.contains(p,6)) c.box(p.x-6,p.y-6,12,12,warning,6);
    }

    struct Space { float x, y, width, height; };
    std::vector<Space> occupied{{c.w-edge-23,v.top+64,29,54},{edge+spacing/2+28,v.bottom-24,spacing/2+32,24},
                                {c.w-edge-24,v.bottom-22,31,18}};
    const auto rider = v.pixel(map.rider);
    occupied.push_back({rider.x,rider.y,16,16});
    auto marker = s.marker ? s.marker : s.can_navigate ? map.destination : std::nullopt;
    if (s.can_navigate && map.pin) marker=Vec3{map.pin->x,0,map.pin->y};
    if (marker) {
        auto p = at(marker->x,marker->z);
        c.box(p.x-13,p.y-13,26,26,ink,13);
        c.box(p.x-10,p.y-10,20,20,warning,10);
        c.box(p.x-5,p.y-5,10,10,white,5);
        occupied.push_back({p.x,p.y,15,15});
    }
    auto pin = [&](P p, CityLabel::Kind kind, bool chosen) {
        const float r = chosen ? 10.f : 6.f;
        Color col = chosen ? ice : colors[kind];
        const auto size = kind == CityLabel::Station ? 2.f : r;
        c.box(p.x-r,p.y-r,r*2,r*2,col,size);
        c.box(p.x-r+2,p.y-r+2,r*2-4,r*2-4,ink,std::max(1.f,size-2));
        c.rect(p.x-2,p.y-2,4,4,col);
        occupied.push_back({p.x,p.y,r+3,r+3});
    };
    std::vector<int> visible;
    for (int i=0; i<int(map.labels.size()); ++i) {
        const auto& l = map.labels[i];
        const auto p = v.pixel(M::at(l));
        if (!v.contains(p,5) || (!map.visible(l) && i!=map.selected)) continue;
        if (i!=map.selected) visible.push_back(i);
    }
    // Several venue doors coincide with delivery landmarks. Reserve and paint
    // the pins back to front so entrances and shuttle stops stay visible.
    for (auto it=visible.rbegin();it!=visible.rend();++it) {
        const auto& l = map.labels[*it];
        if (l.kind<=CityLabel::Landmark) pin(v.pixel(M::at(l)),l.kind,false);
    }
    if (map.selected>=0) {
        const auto& l = map.labels[map.selected];
        pin(v.pixel(M::at(l)),l.kind,true);
        visible.insert(visible.begin(),map.selected);
    }
    std::vector<std::string_view> drawn;
    for (int i : visible) {
        const auto& l = map.labels[i];
        if (std::find(drawn.begin(),drawn.end(),l.name)!=drawn.end()) continue;
        const auto p = v.pixel(M::at(l));
        const bool chosen = i==map.selected;
        const bool small = l.kind==CityLabel::Road;
        float font = chosen ? 17 : small ? 13 : 14;
        auto face = small ? Face::Body : Face::Bold;
        float width = std::min(c.measure(l.name,font,face),c.w*.54f);
        float half = width/2+6;
        float x = std::clamp(p.x,half,c.w-half);
        for (float dy : {l.kind<=CityLabel::Landmark || chosen ? -23.f : 0.f, 23.f, -27.f, 28.f}) {
            float y = p.y+dy;
            if (y<v.top+12 || y>v.bottom-12) continue;
            if (std::any_of(occupied.begin(),occupied.end(),[&](auto a) {
                return std::abs(a.x-x)<half+a.width && std::abs(a.y-y)<11+a.height;
            })) continue;
            c.box(x-half+2,y-10,half*2-4,20,panel,4);
            c.text(x,y+font*.34f,font,l.name,chosen ? ice : colors[l.kind],face,.5f,width);
            map.captions.push_back({i,x,y,half-2});
            occupied.push_back({x,y,half,11});
            drawn.push_back(l.name);
            break;
        }
    }
    if (v.contains(rider)) {
        float fx=float(std::cos(s.heading)), fy=float(std::sin(s.heading));
        auto arrow = [&](float r, Color col) {
            return c.point(rider.x + fx*r, rider.y + fy*r,col);
        };
        c.box(rider.x-12,rider.y-12,24,24,blue,12);
        c.quad(arrow(16,white),c.point(rider.x-fx*8-fy*8,rider.y-fy*8+fx*8,white),arrow(-4,white),
               c.point(rider.x-fx*8+fy*8,rider.y-fy*8-fx*8,white));
    }

    c.rect(0,0,c.w,v.top,bar);
    c.rect(0,v.bottom,c.w,c.h-v.bottom,bar);
    c.text(edge,compact ? 31 : 46,22,s.map_label,white,Face::Bold,0,c.w-(compact ? 142 : 455));
    const float y=compact ? 49 : 16;
    const float start=compact ? edge : c.w-edge-395;
    city_button(c,start,y,106,map.filter ? kinds[map.filter-1] : "全部地点",command,M::Filter);
    city_button(c,start+114,y,86,"定位",command,M::Locate);
    city_button(c,start+208,y,78,"全图",command,M::Overview);
    city_button(c,c.w-edge-96,compact ? 3 : y,96,s.touch_ui ? "返回" : "返回  Esc",Action::Back,0);
    if(s.can_travel)
        city_button(c,edge,v.top+16,112,s.controller?"切换地图 View":s.touch_ui?"切换地图":"切换地图  T",Action::Maps,0);
    if(s.can_travel && !s.weather_locked) city_button(c,edge,v.top+68,112,"返回出生点",Action::Spawn,0);
    city_button(c,c.w-edge-46,v.top+16,46,"+",command,M::ZoomIn);
    city_button(c,c.w-edge-46,v.top+68,46,"−",command,M::ZoomOut);
    c.box(edge-5,v.bottom-39,spacing+77,31,ink);
    c.rect(edge,v.bottom-23,spacing,2,white);
    for (float x : {edge,edge+spacing}) c.rect(x,v.bottom-28,2,7,white);
    c.text(edge+spacing+9,v.bottom-18,13,fmt("%.0f 米",step),white,Face::Bold);
    c.box(c.w-edge-51,v.bottom-39,56,31,ink);
    c.text(c.w-edge,v.bottom-18,14,fmt("%.1fx",map.zoom),white,Face::Bold,1);
    const bool nav=s.can_navigate && (map.can_route() || map.destination);
    const float room=c.w-edge*2-(compact ? 0 : nav ? 249 : 125);
    if (map.selected>=0) {
        const auto& l=map.labels[map.selected];
        c.text(edge,v.bottom+35,21,l.name,white,Face::Bold,0,room);
        auto msg=string(l.category.empty() ? std::string_view(kinds[l.kind]) : l.category)+
            fmt("    距你 %.0f 米",std::hypot(s.position.x-l.x,s.position.z-l.z));
        c.text(edge,v.bottom+61,15,msg,colors[l.kind],Face::Bold,0,room);
        c.hit(command,M::Focus,edge,v.bottom+4,room,compact ? 64 : 78);
    } else if (s.can_navigate && (map.pin || map.destination)) {
        auto point=map.pin ? *map.pin : P{float(map.destination->x),float(map.destination->z)};
        c.text(edge,v.bottom+35,21,map.pin ? "地图标记" : map.destination_name,white,Face::Bold,0,room);
        auto msg=fmt("距你 %.0f 米    坐标 %.0f，%.0f",std::hypot(s.position.x-point.x,s.position.z-point.y),point.x,point.y);
        c.text(edge,v.bottom+61,15,msg,ice,Face::Bold,0,room);
    } else {
        c.text(edge,v.bottom+34,17,s.can_navigate ? "轻点导航，长按查看详情" : "选择地点查看距离",white,Face::Bold,0,room);
        c.text(edge,v.bottom+59,14,s.touch_ui ? "拖动平移，双指或双击缩放" : compact ? "滚轮缩放，R 定位" :
            "滚轮缩放    方向键平移    R 定位    Tab 切换类别    翻页键选地点",dim,Face::Body,0,room);
    }
    const float controls=v.bottom+(compact ? 73 : 22);
    if (nav) {
        const bool cancel=map.cancel_selected();
        const auto label=string(cancel ? "取消导航" : "导航到此")+(s.touch_ui ? "" : "  N");
        city_button(c,compact ? edge : c.w-edge-239,controls,117,label,command,M::Navigate,!cancel);
    }
    city_button(c,c.w-edge-114,controls,53,"上个",command,M::Previous);
    city_button(c,c.w-edge-53,controls,53,"下个",command,M::Next);
}

void draw_bus_prompt(Canvas& c, const HudState& s) {
    const auto& b=*s.bus;
    const auto& stop=b.stops()[b.nearby(s.position)];
    const string text=stop.name+"    "+b.primary()+(s.touch_ui ? "" : "  E");
    const TouchDashboard f(c,s);
    const float width=std::min(s.touch_ui?f.notice_w:c.w-30,c.measure(text,17,Face::Bold)+38);
    const float y=s.touch_ui?f.notice_y:s.navigation?(c.w<650?368.f:190.f):c.w<650?280.f:c.h-118;
    city_button(c,(c.w-width)/2,y,width,text,Action::BusCommand,BusRide::Action,true);
}

void draw_bus_ride(Canvas& c, const HudState& s) {
    const auto& b=*s.bus;
    const float w=std::min(480.f,c.w-28), x=(c.w-w)/2;
    if (b.choosing()) {
        const float pitch=57, height=158+(b.stops().size()-1)*pitch, y=(c.h-height)/2;
        c.rect(0,0,c.w,c.h,{0,0,0,.54f});
        c.box(x,y,w,height,ink,14);
        c.text(x+22,y+39,23,b.service(),white,Face::Bold);
        c.text(x+w-22,y+38,16,b.stops()[b.origin()].name,ice,Face::Bold,1,w-166);
        c.text(x+22,y+70,15,"选择目的站",dim,Face::Body);
        int row=0;
        for (int i=0; i<int(b.stops().size()); ++i) {
            if (i==b.origin()) continue;
            const float top=y+84+pitch*row++;
            bool active=b.cursor()==i;
            c.box(x+12,top,w-24,50,active ? blue : Color{.079f,.12f,.19f,1});
            c.text(x+26,top+32,18,b.stops()[i].name,white,Face::Bold,0,w-205);
            c.text(x+w-25,top+31,15,b.detail(i),active ? white : dim,Face::Body,1,147);
            c.hit(Action::BusCommand,BusRide::Select+i,x+12,top,w-24,50);
        }
        city_button(c,x+12,y+height-59,w-24,s.touch_ui ? "继续骑行" : "继续骑行  Esc",Action::BusCommand,BusRide::Cancel);
        return;
    }
    const float y=22;
    c.box(x,y,w,142,ink,14);
    c.text(x+20,y+35,21,string(b.service())+"  前往"+b.stops()[b.destination()].name,white,Face::Bold,0,w-40);
    c.text(x+20,y+66,16,b.hint(),ice,Face::Bold,0,w-40);
    city_button(c,x+14,y+84,94,"暂停",Action::Menu,0);
    if (b.waiting()) city_button(c,x+116,y+84,88,"取消",Action::BusCommand,BusRide::Cancel);
    if (!b.primary().empty())
        city_button(c,x+w-142,y+84,128,b.primary()+(s.touch_ui ? "" : "  E"),Action::BusCommand,BusRide::Action,true);
}
