#include "render/ride_font.hpp"
#include "render/hud_overlay.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace forzero;

int main() try {
    const auto& sheet=ride_font_sheet();
    auto simulated=sheet.mask;
    const auto first=sheet.version();
    auto cursor=first;
    std::size_t copied=0;
    auto apply=[&] {
        const auto dirty=sheet.changes_since(cursor);
        for(auto r:dirty) {
            if(!r.w || !r.h || r.x+r.w>sheet.side || r.y+r.h>sheet.side)
                throw std::runtime_error("Invalid font region");
            copied+=r.w*r.h;
            for (int y=r.y;y<r.y+r.h;++y) {
                const auto offset=y*sheet.side+r.x;
                std::copy_n(sheet.mask.begin()+offset,r.w,simulated.begin()+offset);
            }
        }
        cursor=sheet.version();
        if (sheet.mask!=simulated || !sheet.changes_since(cursor).empty())
            throw std::runtime_error("Incremental atlas differs from full atlas");
    };
    for(auto face:{Face::Body,Face::Bold,Face::Sport,Face::Display}) {
        for(char32_t cp:std::u32string_view(U" 手机 消息 课程 ABC 12.0")) ride_glyph(cp,face);
        apply();
    }
    const auto ready=cursor;
    for(char32_t cp:std::u32string_view(U" 手机 消息 课程 ABC 12.0")) ride_glyph(cp,Face::Body);
    if (ready!=sheet.version() || !copied || copied>=sheet.mask.size())
        throw std::runtime_error("Repeated text must reuse its glyphs");
    for(int i=0;i<520;++i) {
        ride_glyph(0x4e00+i,Face::Body);
        if (i%73==72) apply();
    }
    apply();
    if (sheet.changes_since(first).size()<2 || sheet.mask[0]!=255)
        throw std::runtime_error("Row wrap or solid white HUD texel");
    std::cout<<"[PASS] Incremental atlas, repeated labels, missed frames and row wraps, "
             <<cursor<<" glyphs, "<<copied<<" bytes\n";
    // Paginating a long document must not consume the bitmap budget.
    for (char32_t cp=0x6000;cp<0x7000;++cp)
        if (ride_advance(cp,Face::Body)<=0) throw std::runtime_error("Missing layout metric");
    if (sheet.version()!=cursor) throw std::runtime_error("Layout allocated offscreen glyphs");

    HudState state;
    state.menu.open=state.menu.options_open=true;
    state.menu.section=SettingsPage::Graphics;
    std::vector<UiButton> buttons;
    for(int tab:{1,2,1,2}) {
        const auto generation=sheet.generation;
        const auto fallback=ride_glyph(0xfffd,Face::Body);
        for(char32_t cp=0x7000;cp<0x9000;++cp) {
            const auto g=ride_glyph(cp,Face::Body);
            if(g.u0==fallback.u0 && g.v0==fallback.v0) break;
        }
        state.menu.graphics_tab=tab;
        state.menu.focus=tab==1?5:0;
        const auto page=build_game_hud(state,2560,1334,&buttons);
        const auto count=buttons.size();
        if(sheet.generation!=generation+1 || !count || page.empty() || sheet.mask[0]!=255)
            throw std::runtime_error("Failed to rebuild graphics page on atlas rollover");
        const auto rebuilt=sheet.version();
        const auto repeat=build_game_hud(state,2560,1334,&buttons);
        if(sheet.version()!=rebuilt || sheet.generation!=generation+1 || buttons.size()!=count ||
           repeat.size()!=page.size() || !std::equal(page.begin(),page.end(),repeat.begin(),[](auto a,auto b) {
               return a.u==b.u && a.v==b.v && a.x==b.x && a.y==b.y;
           })) throw std::runtime_error("Stale glyph UVs or duplicate controls after rollover");
        for (auto face:{Face::Body,Face::Bold}) {
            for(char32_t cp:std::u32string_view(U"泛光效果夜间观察灯附近动态材质过滤时域场所未开启")) {
                const auto g=ride_glyph(cp,face);
                if((g.u0==fallback.u0 && g.v0==fallback.v0) || !g.w || !g.h || g.advance!=ride_advance(cp,face))
                    throw std::runtime_error("Missing graphics glyph after rollover");
            }
        }
    }
    std::cout<<"[PASS] Layout-only metrics and four HUD atlas rebuilds\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
