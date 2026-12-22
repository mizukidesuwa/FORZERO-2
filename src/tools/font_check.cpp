#include "render/ride_font.hpp"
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
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
