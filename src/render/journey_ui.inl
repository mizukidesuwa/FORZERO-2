// Split by glyph boundaries, including ordinary paragraph breaks in letters.
std::vector<std::string_view> letter_lines(std::string_view text, float width, float size, Face face, bool keep_punctuation=false) {
    std::vector<std::string_view> lines;
    while (!text.empty()) {
        auto start=text;
        float used=0;
        while (!text.empty() && text.front()!='\n') {
            auto part=text;
            const float advance=ride_glyph(next_character(part),face).advance*size;
            float need=advance;
            if (keep_punctuation && used) {
                auto tail=part;
                while (!tail.empty()) {
                    auto next=next_character(tail);
                    if (std::u32string_view(U"，。！？、：；）》」』”…,!?").find(next)==std::u32string_view::npos) break;
                    need+=ride_glyph(next,face).advance*size;
                    if (used+need>width) break;
                }
            }
            if (used && used+need>width) break;
            used+=advance;
            text=part;
        }
        lines.push_back(start.substr(0,start.size()-text.size()));
        if (!text.empty() && text.front()=='\n') text.remove_prefix(1);
    }
    return lines;
}

#include "render/phone_home.inl"
#include "render/phone_apps.inl"

void draw_journey(Canvas& c,const HudState& s) {
    auto& view=*s.journey;
    const auto& page=view.page;
    if (page.format==JourneyPage::Home) return handset::home(c,s,view);
    if (s.arcade) { draw_arcade(c,view,*s.arcade); return; }
    const bool preview=s.skin_page && s.skin_preview;
    const float side=preview&&c.w>760?std::min(c.w-540,400.f):0;
    const bool scene=page.format==JourneyPage::Dialogue;
    const bool chat=page.format==JourneyPage::Message;
    if (s.handset && !scene) return handset::app(c,s,view);
    float w=std::min(c.w-20,scene?820.f:510.f), h=std::min(c.h-24,scene?405.f:748.f);
    float x=(c.w-w+side)/2, y=scene?c.h-h-12:(c.h-h)/2;
    if (!scene) c.rect(0,0,c.w,c.h,{.01f,.025f,.05f,.52f});
    c.box(x,y,w,h,ink,21);
    if (!scene) c.box(x+w/2-28,y+9,56,4,hair,2);
    const float l=x+20, inner=w-40;
    c.chevron(l+7,y+43,-1,ice);
    c.hit(Action::Back,0,x,y+16,54,56);
    c.text(l+30,y+52,25,page.title,white,Face::Bold,0,inner-94);
    c.text(x+w-20,y+49,16,"收起",ice,Face::Bold,1);
    c.hit(Action::JourneyClose,0,x+w-72,y+16,72,54);
    c.text(l,y+84,16,page.subtitle,ice,Face::Bold,0,inner);
    c.rect(l,y+100,inner,1,hair);
    const float above=preview&&!side?std::clamp(h-330,0.f,200.f):0;
    if (side) draw_skin_preview(c,s,x-side,y,side-12,h);
    if (above>20) draw_skin_preview(c,s,l,y+112,inner,above-8);
    const float top=y+115+above, bottom=y+h-70;
    float at=top;
    struct Block { int sheet, row; float top, height; std::vector<std::string_view> lines; };
    std::vector<Block> blocks;
    int sheet=0;
    auto space=[&](float height) {
        if (at+height>bottom) { ++sheet; at=top; }
    };
    for (auto line:letter_lines(page.body,inner-(chat?40:4),17,Face::Body)) {
        space(26);
        blocks.push_back({sheet,-1,at,26,{line}});
        at+=26;
    }
    if (!page.body.empty()) at+=12;
    view.sheets.clear();
    for (int i=0;i<int(page.rows.size());++i) {
        const auto& row=page.rows[i];
        auto lines=letter_lines(row.title,inner-47,17,Face::Bold);
        // Very long imported replies stay readable; only the last part is selectable.
        const auto max_lines=std::max(1,std::min(10,int((bottom-top-44)/22)));
        while (int(lines.size())>max_lines) {
            space(25);
            blocks.push_back({sheet,-1,at,25,{lines.front()}});
            lines.erase(lines.begin());
            at+=25;
        }
        float height=(row.detail.empty()?30:44)+22*lines.size();
        space(height);
        view.sheets.push_back(sheet);
        blocks.push_back({sheet,i,at,height,std::move(lines)});
        at+=height+7;
    }
    view.pages=sheet+1;
    view.sheet=std::clamp(view.sheet,0,sheet);
    if (view.reveal && view.focus>=0 && view.focus<int(view.sheets.size())) view.sheet=view.sheets[view.focus];
    view.reveal=false;
    if (chat) {
        float end=top;
        for (const auto& b:blocks) if (b.sheet==view.sheet && b.row<0) end=b.top+b.height;
        if (end>top) c.box(l,top-6,inner-8,end-top+10,{.06f,.23f,.27f,1},12);
    }
    for (const auto& b:blocks) {
        if (b.sheet!=view.sheet) continue;
        if (b.row<0) { c.text(l+(chat?14:2),b.top+18,17,b.lines.front(),white); continue; }
        const auto& row=page.rows[b.row];
        const bool focus=view.focus==b.row && row.enabled;
        c.box(l,b.top,inner,b.height,focus?blue:Color{.088f,.135f,.202f,1},9);
        float ty=b.top+(row.detail.empty()?32:26);
        for (auto line:b.lines) {
            c.text(l+15,ty,17,line,row.enabled?white:dim,Face::Bold);
            ty+=22;
        }
        c.text(l+15,ty,14,row.detail,focus?white:dim,Face::Body,0,inner-47);
        if (row.enabled) {
            c.chevron(l+inner-18,b.top+b.height*.5f,1,focus?white:ice);
            c.hit(Action::JourneyPick,b.row,l,b.top,inner,b.height);
        }
    }
    if (view.pages>1) {
        if (view.sheet>0) race_button(c,Action::JourneyTurn,-1,l,bottom+10,86,44,"上一页");
        if (view.sheet<sheet) race_button(c,Action::JourneyTurn,1,l+inner-86,bottom+10,86,44,"下一页");
        c.text(x+w/2,bottom+37,15,fmt("%d/%d",view.sheet+1,view.pages),dim,Face::Bold,.5f);
    } else {
        c.box(x+w/2-48,y+h-14,96,4,hair,2);
        if (!s.touch_ui) c.text(x+w/2,bottom+34,14,"上下选择    Enter 确认    Esc 返回",dim,Face::Body,.5f);
    }

}

void journey_prompt(Canvas& c,const HudState& s,bool bus_stop) {
    const float pad=c.w<650 ? 14 : 25;
    const TouchDashboard f(c,s);
    const bool small=TouchDashboard::shown(s);
    const float x=small?f.pad:c.w-pad-48;
    const float y=s.touch_ui ? f.tools_y : pad+(c.w<650 ? 184 : 222);
    if(small) c.disc(x+24,y+22,19,{.021f,.05f,.076f,.78f});
    else c.box(x,y,48,44,panel,9);
    icon(c,Action::Phone,x+24,y+22,white);
    if (s.unread) c.box(x+32,y+4,10,10,ice,5);
    c.hit(Action::Phone,0,x,y,48,44);
    const bool venue=!s.venue_prompt.empty();
    if (!bus_stop && (venue || !s.story_hint.empty()) && !(s.touch_ui && (!s.toast_text.empty() || s.loading_map))) {
        const float w=std::min(410.f,s.touch_ui?f.notice_w:c.w-36);
        const float top=s.touch_ui?f.notice_y:s.navigation ? (c.w<650?368.f:192.f)
            : (c.w<900 ? y+58 : 92);
        c.box((c.w-w)/2,top,w,46,panel,9);
        c.text(c.w/2,top+29,16,venue?(s.touch_ui?"":"E    ")+s.venue_prompt:s.story_hint,ice,Face::Bold,.5f,w-20);
        c.hit(venue?Action::Venue:Action::Phone,0,(c.w-w)/2,top,w,46);
    }
}
