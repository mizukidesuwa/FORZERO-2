// Cache only the visible library's worth of fixed-angle portraits. Entries
// must not keep a deleted or replaced model alive.
void draw_skin_portrait(Canvas& c,const SkinPtr& skin,float cx,float cy) {
    struct Portrait {
        std::weak_ptr<const RiderSkin> source;
        std::vector<SkinViewPoint> points;
    };
    static thread_local std::array<Portrait,12> cache;
    static thread_local size_t next=0;
    auto it=std::find_if(cache.begin(),cache.end(),[&](const Portrait& p){return p.source.lock()==skin;});
    if(it==cache.end()) {
        it=cache.begin()+next;
        next=(next+1)%cache.size();
        it->source=skin;
        it->points=project_skin(*skin,skin->trail && !skin->bike,skin_angles[5],.7,true,36,36);
    }
    c.box(cx-18,cy-18,36,36,dial_base,6);
    for(const auto& v:it->points)
        c.verts.push_back(c.point(cx-18+v.x,cy-18+v.y,{v.r,v.g,v.b,v.a}));
}

// A compact work surface for collections. The preview stays in place while
// the list scrolls. A record and its export are separate keyboard stops.
void draw_directory(Canvas& c,const HudState& s,const JourneyView& view,JourneyLayout& layout) {
    const auto& p=view.page;
    const bool room=p.format==JourneyPage::Lobby,budget=p.format==JourneyPage::Budget;
    const bool skins=s.journey.skin_page,story=p.format==JourneyPage::StoryLibrary;
    const bool replay=p.format==JourneyPage::Directory && !skins;
    const bool wide=c.w>=810;
    const auto color=budget?warning:ice;
    const int art=room?9:budget?10:skins?4:story?3:8;
    const float pad=wide?22:13,w=std::min(c.w-16,wide?1090.f:578.f),x=(c.w-w)/2;
    const float l=x+pad,r=x+w-pad,inner=r-l;
    const float max_h=std::min(c.h-22,wide?776.f:890.f);
    const float side=wide?std::min(inner*.40f,415.f):inner;
    const float left=wide?l+side+24:l,width=r-left;
    const int n=int(p.rows.size());
    const int count=int(std::count_if(p.rows.begin(),p.rows.end(),[](const auto& row){
        return row.id!="record" && !row.id.starts_with("import") && !row.id.starts_with("share:");
    }));
    const string subtitle=replay ? (s.ride.map_label+"\n"+to_string(count)+" 条记录") : p.subtitle;
    const float banner=skins ? std::clamp(max_h*(wide?.47f:.268f),148.f,358.f)
        : wide?std::min(194.f,side*.54f):86.f;
    const float banner_w=wide || skins?side:std::min(142.f,side*.4f);
    const float title_width=wide || skins?side:side-banner_w-14;
    const auto heading=letter_lines(subtitle,title_width,17,Face::Bold,true);
    const float heading_h=heading.size()*23.f;
    const float header_h=(wide || skins)?banner+heading_h+12:std::max(banner,heading_h);
    struct Note {std::string_view text; int kind; float y;};
    std::vector<Note> notes;
    float note_h=0;
    auto note=[&](std::string_view value,int kind) {
        const bool member=kind==2;
        for(auto line:letter_lines(value,side-(member?46:8),15,kind?Face::Bold:Face::Body,true)) {
            notes.push_back({line,kind,note_h});
            note_h+=member?37:kind?27:22;
        }
    };
    auto body=std::string_view(p.body);
    if(room && p.members!=string::npos && p.members<body.size()) {
        note("本轮规则",1);
        note(body.substr(0,p.members),0);
        note_h+=6;
        note("房间成员",1);
        note(body.substr(p.members+1),2);
    } else if(!body.empty()) note(body,0);

    int apply=-1,cancel=-1,angle=-1,freeze=-1;
    if(skins) for(int i=0;i<n;++i) {
        const auto& id=p.rows[i].id;
        if(id=="apply") apply=i;
        if(id=="cancel") cancel=i;
        if(id=="angle") angle=i;
        if(id=="freeze") freeze=i;
    }
    const float pinned=header_h+10+(angle>=0?51:0)+(apply>=0?54:0);
    const bool notes_aside=wide && pinned+note_h<max_h-102;
    const float aside=pinned+(notes_aside?note_h:0);
    const float above=wide?0:pinned;
    struct Card {
        int index,share;
        float y,h;
        std::string_view group;
        std::vector<std::string_view> lines;
    };
    std::vector<Card> cards;
    auto group=[&](int i)->std::string_view {
        const auto& id=p.rows[i].id;
        if(skins) {
            if(id=="default" || id=="example" || id.starts_with("wear:")) return "我的衣橱";
            if(id=="paste" || id=="import" || id=="template") return "导入与创作";
            if(id=="sheet") return "三维预览";
            if(id=="delete" || id=="rename" || id=="export" || id=="pin" || id=="upgrade") return "管理模型";
            return "原稿与部件";
        }
        if(room) {
            if(id=="ask-leave" || id=="leave") return "结束连接";
            if(p.rules>=0 && i>=p.rules) return "调整房间规则";
            return p.members!=string::npos?"房间操作":"连接选项";
        }
        if(budget) {
            if(id=="route" || id=="limit" || id=="issue") return "新建挑战单";
            if(id.starts_with("pick:")) return "已有挑战";
            if(id.starts_with("split:")) return "区间与累计差距";
            if(id.starts_with("compare:") || id.starts_with("rank:")) return "独立成绩";
            if(id=="begin" || id=="garage") return "实车与挑战";
            if(id=="back") return {};
            return "离线交换";
        }
        if(story) {
            if(id=="install") return "添加作品";
            if(id=="starter" || id.starts_with("file:")) return "选择作品";
            if(id=="trial" || id=="play") return "游玩方式";
            return {};
        }
        if(id=="record") return {};
        if(id.starts_with("import")) return "导入友人回放";
        if(id.starts_with("friend:")) return "友人记录";
        return "本机记录";
    };
    float at=notes_aside || notes.empty()?0:note_h+10;
    std::string_view previous;
    for(int i=0;i<n;++i) {
        if(i==apply || i==cancel || i==angle || i==freeze) continue;
        const auto& row=p.rows[i];
        const int share=replay && i+1<n && p.rows[i+1].id.starts_with("share:")?i+1:-1;
        const auto label=group(i);
        const bool show=previous!=label && !label.empty();
        if(show) at+=30;
        previous=label;
        // Incompatible replays retain all original times below the title.
        auto detail=std::string_view(row.detail);
        const auto split=row.title.find('\n');
        if(replay && split!=string::npos) detail=std::string_view(row.title).substr(split+1);
        const float detail_w=width-(share>=0?140:82);
        auto lines=letter_lines(detail,detail_w,14,Face::Body,true);
        // Keep the last phrase together when a narrow card wraps by a glyph.
        if(lines.size()==2 && c.measure(lines.back(),14,Face::Body)<56 && detail.find('\n')==string::npos) {
            auto cut=lines.front().rfind("  ");
            if(cut==string::npos) {
                cut=lines.front().rfind("，");
                if(cut!=string::npos) cut+=std::string_view("，").size();
            }
            if(cut!=string::npos && cut>0 && c.measure(detail.substr(cut),14,Face::Body)<=detail_w) {
                lines[0]=detail.substr(0,cut);
                lines[1]=detail.substr(cut);
                while(lines[1].starts_with(' ')) lines[1].remove_prefix(1);
            }
        }
        const float h=lines.empty()?55.f:46+19.f*lines.size();
        cards.push_back({i,share,at,h,show?label:std::string_view{},std::move(lines)});
        at+=h+7;
        if(share>=0) ++i;
    }
    const float h=std::min(max_h,92+std::max(aside,above+at));
    const float y=(c.h-h)/2,start=y+70,top=start+above;
    const bool overflow=top+at>y+h-14;
    const float bottom=y+h-(overflow?62:14),space=bottom-top;
    layout.has_scroll=true;
    auto& scroll=layout.scroll;
    scroll.opened=true;
    scroll.canvas_height=c.h;
    scroll.left=left/c.w;scroll.right=r/c.w;scroll.top=top/c.h;scroll.bottom=bottom/c.h;
    scroll.limit=std::max(0.f,at-space);
    scroll.stride=std::max(48.f,space-82);
    if(layout.reveal) for(const auto& card:cards) {
        if(card.index!=layout.focus && card.share!=layout.focus) continue;
        if(card.y<scroll.offset) scroll.offset=card.y-30;
        else if(card.y+card.h>scroll.offset+space) scroll.offset=card.y+card.h-space+6;
        scroll.refocus=false;
    }
    layout.reveal=false;
    scroll.offset=std::clamp(scroll.offset,0.f,scroll.limit);
    layout.sheet=int(std::ceil(scroll.offset/scroll.stride));
    layout.pages=layout.sheet+1+int(std::ceil((scroll.limit-scroll.offset)/scroll.stride));
    layout.sheets.assign(n,layout.sheet);

    c.rect(0,0,c.w,c.h,{.008f,.022f,.036f,.63f});
    c.box(x,y,w,h,ink,15);
    c.chevron(l+8,y+32,-1,ice);
    c.text(l+28,y+40,23,p.title,white,Face::Bold,0,inner-114);
    c.hit(Action::Back,0,x,y,w-pad-80,60);
    race_button(c,Action::JourneyClose,0,r-73,y+10,73,43,room && p.members!=string::npos?"收起":"关闭",false,ice);
    c.rect(l,y+60,inner,1,hair);
    int cover=-1;
    if(replay) for(const auto& card:cards) {
        const auto& row=p.rows[card.index];
        const float b=card.y-scroll.offset;
        if(!row.enabled || row.id=="record" || row.id.starts_with("import") ||
           std::min(space,b+card.h)-std::max(0.f,b)<36) continue;
        if(cover<0 || layout.focus==card.index || layout.focus==card.share) cover=card.index;
    }
    if(skins && s.journey.skin_preview) draw_skin_preview(c,s,l,start,banner_w,banner);
    else draw_work_art(c,replay && cover<0?6:art,l,start,banner_w,banner);
    const bool stacked=wide || skins;
    const float tx=stacked?l:l+banner_w+14;
    float ty=start+(stacked?banner+12:(header_h-heading_h)/2)+18;
    for(auto line:heading) {
        c.text(tx,ty,17,line,color,Face::Bold,0,title_width);
        ty+=23;
    }
    if(wide) c.rect(left-12,start,1,h-92,hair);
    float controls=start+header_h+6;
    auto pair=[&](int i,int j) {
        if(i<0 || j<0) return;
        const float span=(side-8)/2;
        for(int k:{i,j}) {
            const auto& row=p.rows[k];
            const bool focus=layout.focus==k;
            const float a=l+(k==i?0:span+8);
            const auto label=i==angle && k==i?"角度  "+row.detail:row.title;
            race_button(c,Action::JourneyPick,k,a,controls,span,45,label,k==apply,focus?ice:white);
            if(focus) c.box(a+3,controls+9,3,27,k==apply?ink:accent,1.5f);
        }
        controls+=51;
    };
    pair(angle,freeze);
    pair(apply,cancel);
    const float base=notes_aside?start+pinned:top-scroll.offset;
    if(!notes.empty()) {
        const float nx=notes_aside?l:left,nw=notes_aside?side:width;
        const auto before=c.verts.size();
        for(auto line:notes) {
            const float b=base+line.y;
            if(!notes_aside && (b+37<top || b>bottom)) continue;
            if(line.kind==2) {
                c.box(nx,b,nw,33,garage_slate,7);
                c.disc(nx+17,b+13,5,ice);
                c.box(nx+9,b+19,16,7,ice,3);
                c.text(nx+34,b+22,15,line.text,white,Face::Bold,0,nw-42);
            } else c.text(nx+2,b+17,15,line.text,line.kind?color:dim,line.kind?Face::Bold:Face::Body,0,nw-6);
        }
        if(!notes_aside && (base<top || base+note_h>bottom)) handset::clip_edge(c,before,top,bottom);
    }
    int visible=-1;
    for(const auto& card:cards) {
        const auto& row=p.rows[card.index];
        const float b=top+card.y-scroll.offset,end=b+card.h;
        const float a=std::max(b,top),z=std::min(end,bottom);
        const bool tappable=z-a>=36;
        if(!tappable) {
            const int page=layout.sheet+(end>bottom?1:-1);
            layout.sheets[card.index]=page;
            if(card.share>=0) layout.sheets[card.share]=page;
        } else if(visible<0 && row.enabled) visible=card.index;
        if(b-30>=bottom || end<=top) continue;
        const auto before=c.verts.size();
        const int selected=scroll.refocus?visible:layout.focus;
        const bool focus=row.enabled && selected==card.index;
        const bool leave=row.id=="ask-leave" || row.id=="leave" || (skins && row.id=="delete");
        const auto& id=row.id;
        const bool play=replay && id!="record" && !id.starts_with("import");
        const bool primary=id=="ready" || id=="start" || id=="begin" || id=="host" || id=="join" || id=="issue" || id=="play";
        const float cw=width-(card.share>=0?75:0),mid=b+card.h*.5f;
        if(!card.group.empty()) c.text(left+2,b-9,15,card.group,dim,Face::Bold);
        const auto tint=!row.enabled?dim:leave?warning:primary?accent:color;
        c.box(left,b,cw,card.h,!row.enabled?dial_base:focus?garage_selected:garage_slate,9);
        if(focus) c.box(left,b+10,4,card.h-20,accent,2);
        const float cx=left+26;
        if(play && row.enabled) {
            c.disc(cx,mid,16,focus?accent:ice);
            c.quad(c.point(cx-4,mid-7,ink),c.point(cx+7,mid,ink),c.point(cx-4,mid+7,ink),c.point(cx-4,mid-7,ink));
        } else if(replay && id=="record") {
            c.disc(cx,mid,13,ink);c.disc(cx,mid,8,warning);
        } else if(id.starts_with("import") || id=="install" || id=="open-document" || id=="paste") {
            c.stroke(cx,mid-10,cx,mid+4,2,tint);
            for(int d:{-1,1}) c.stroke(cx,mid+5,cx+d*6,mid-1,2,tint);
            c.box(cx-9,mid+9,18,2,tint,1);
        } else if(skins && (id=="example" || id=="default" || id.starts_with("wear:"))) {
            SkinPtr skin;
            if(id=="example") skin=SkinStudio::example();
            else if(id.starts_with("wear:") && s.journey.skin_studio) {
                for(const auto& model:s.journey.skin_studio->collection())
                    if(model->id==std::string_view(id).substr(5)) {skin=model;break;}
            }
            if(skin) draw_skin_portrait(c,skin,cx,mid);
            else {
                c.disc(cx,mid,17,dial_base);
                c.disc(cx,mid-5,6,tint);c.box(cx-10,mid+3,20,9,tint,4);
            }
        } else if(!row.enabled) {
            c.disc(cx,mid,10,hair);c.box(cx-5,mid-1,10,2,dim,1);
        } else {
            const auto symbol=id=="garage"?Action::Garage:leave || id=="back"?Action::Leave:
                id=="route" || id=="maps"?Action::Maps:story?Action::Story:
                room?Action::Friends:skins?Action::Options:Action::Challenges;
            icon(c,symbol,cx,mid,tint);
        }
        const float title_y=card.lines.empty()?mid+6:b+26;
        c.text(left+49,title_y,17,handset::preview(c,row.title,17,cw-76,Face::Bold),
               !row.enabled?dim:leave?warning:white,Face::Bold,0,cw-76);
        float detail_y=b+48;
        for(auto line:card.lines) {
            c.text(left+49,detail_y,14,line,focus?white:dim,Face::Body,0,cw-64);
            detail_y+=19;
        }
        if(row.enabled && tappable) {
            if(!play) c.chevron(left+cw-17,mid,1,tint);
            c.hit(Action::JourneyPick,card.index,left,a,cw,z-a);
        }
        if(card.share>=0) {
            const bool active=selected==card.share;
            c.box(r-68,b,68,card.h,active?garage_selected:garage_slate,9);
            if(active) c.box(r-68,b+10,3,card.h-20,accent,1.5f);
            const float sx=r-34;
            c.stroke(sx,mid-22,sx,mid-8,2,ice);
            for(int d:{-1,1}) c.stroke(sx,mid-22,sx+d*6,mid-16,2,ice);
            c.box(sx-9,mid-5,18,2,ice,1);
            c.text(sx,mid+19,14,"导出",white,Face::Bold,.5f);
            if(tappable) c.hit(Action::JourneyPick,card.share,r-68,a,68,z-a);
        }
        if(b-30<top || end>bottom) handset::clip_edge(c,before,top,bottom);
    }
    // Keep the record itself first in the navigation order.
    if(cover>=0) c.hit(Action::JourneyPick,cover,l,start,banner_w,banner);
    if(scroll.refocus && visible>=0) layout.focus=visible;
    scroll.refocus=false;
    if(overflow && scroll.limit>0) {
        const float thumb=std::max(24.f,space*space/at);
        c.box(r+4,top+(space-thumb)*scroll.offset/scroll.limit,3,thumb,color,1.5f);
        if(scroll.offset>0) race_button(c,Action::JourneyTurn,-1,left,bottom+6,85,44,"向上");
        if(scroll.offset<scroll.limit) race_button(c,Action::JourneyTurn,1,r-85,bottom+6,85,44,"向下");
        c.text(left+width/2,bottom+34,14,s.input.touch_ui?"上下滑动":s.input.controller?"方向键选择":"滚轮浏览",dim,Face::Body,.5f,width-180);
    }
}
