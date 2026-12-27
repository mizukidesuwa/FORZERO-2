#include "render/ride_font.hpp"
#include "core/read_only_file.hpp"
#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/stb/stb_truetype.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <unordered_map>

namespace forzero {
namespace {
struct Typeface {
    ReadOnlyFile bytes;
    stbtt_fontinfo font{};
    void open(std::initializer_list<std::filesystem::path> locations, const Typeface* fallback=nullptr) {
        for (const auto& path : locations) {
            if (!bytes.open(path) || bytes.size()<12) continue;
            int offset = stbtt_GetFontOffsetForIndex(bytes.data(), 0);
            if (offset >= 0 && std::size_t(offset)<=bytes.size()-12 && stbtt_InitFont(&font, bytes.data(), offset))
                return;
        }
        // Share the face bytes when only the packaged font is available.
        if (fallback) { font=fallback->font; return; }
        throw std::runtime_error("Missing Chinese UI font in assets/fonts");
    }
};

struct Atlas {
    FontSheet sheet;
    std::array<Typeface, 3> faces;
    std::unordered_map<unsigned, HudGlyph> glyphs;
    int x = 4, y = 4, row = 0;
    bool full = false;

    Atlas() {
        const auto* root = std::getenv("SystemRoot");
        const auto dir = std::filesystem::path(root ? root : "C:/Windows") / "Fonts";
        const auto cjk = "/system/fonts/NotoSansCJK-Regular.ttc";
        const auto linux_cjk = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc";
        faces[0].open({dir / "msyh.ttc", "assets/fonts/ui.ttf", "assets/fonts/NotoSansSC-Regular.otf", cjk, linux_cjk});
        faces[1].open(
            {dir / "msyhbd.ttc"}, &faces[0]);
        faces[2].open({dir / "segoeuib.ttf", dir / "seguisb.ttf", "/system/fonts/Roboto-Bold.ttf", linux_cjk,
                       "assets/fonts/ui.ttf"}, &faces[1]);
        reset();
    }

    void reset() {
        ++sheet.generation;
        sheet.additions.clear();
        sheet.mask.assign(FontSheet::side * FontSheet::side,0);
        glyphs.clear();
        x = y = 4;
        row = 0;
        full = false;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                sheet.mask[i * FontSheet::side + j] = 255;
        get(0xfffd, Face::Body);
        for (char c = '0'; c <= '9'; ++c) {
            get(c, Face::Sport);
            get(c, Face::Body);
            get(c, Face::Bold);
        }
    }

    HudGlyph get(char32_t cp, Face face, bool measure_only=false) {
        // Display shares the large numeric glyphs without the racing HUD slant.
        if (face==Face::Display) face=Face::Sport;
        if (cp > 127 && face == Face::Sport)
            face = Face::Bold;
        const unsigned key = static_cast<unsigned>(face) * 0x110000u + cp;
        if (auto it = glyphs.find(key); it != glyphs.end())
            return it->second;
        auto& font = faces[static_cast<int>(face)].font;
        const float size = face == Face::Sport ? 84.f : 38.f;
        const float scale = stbtt_ScaleForMappingEmToPixels(&font, size);
        const int glyph = stbtt_FindGlyphIndex(&font, cp);
        int advance, left, x0, y0, x1, y1;
        stbtt_GetGlyphHMetrics(&font, glyph, &advance, &left);
        // Text wrapping can scan many pages that will never be drawn.
        if (measure_only) return {0,0,0,0,advance * scale / size,0,0,0,0};
        stbtt_GetGlyphBitmapBox(&font, glyph, scale, scale, &x0, &y0, &x1, &y1);
        // Mobile builds ship one regular CJK face. Add weight once while
        // caching a glyph if the platform did not supply the bold face.
        // Keep the advance and the visual centre, including around digits.
        const bool regular=font.data==faces[0].font.data;
        const int grow=regular && face!=Face::Body && x1>x0 && y1>y0 ? (face==Face::Sport?3:1) : 0;
        const int w = x1 - x0 + grow, h = y1 - y0 + grow;
        constexpr int side = FontSheet::side;
        if (x + w + 2 >= side) {
            x = 4;
            y += row + 3;
            row = 0;
        }
        if (y + h + 2 >= side) {
            full = true;
            return glyphs.at(0xfffd);
        }
        auto* data=sheet.mask.data() + y * side + x;
        stbtt_MakeGlyphBitmap(&font, data, w-grow, h-grow, side, scale, scale, glyph);
        for(int pass=0;pass<grow;++pass) {
            for(int j=h-1;j>=0;--j) for(int i=w-1;i>=0;--i) {
                auto* p=data+j*side+i;
                if(i) *p=std::max(*p,p[-1]);
                if(j) *p=std::max(*p,p[-side]);
            }
        }
        const HudGlyph result{(x0-grow*.5f) / size,
                              (y0-grow*.5f) / size,
                              w / size,
                              h / size,
                              advance * scale / size,
                              float(x) / side,
                              float(y) / side,
                              float(x + w) / side,
                              float(y + h) / side};
        sheet.additions.push_back({std::uint16_t(x),std::uint16_t(y),std::uint16_t(w),std::uint16_t(h)});
        x += w + 3;
        row = std::max(row, h);
        glyphs.emplace(key, result);
        return result;
    }
};

Atlas& atlas() {
    static thread_local Atlas cache;
    return cache;
}
} // namespace

const FontSheet& ride_font_sheet() { return atlas().sheet; }
bool recycle_full_font_sheet() {
    auto& cache=atlas();
    if (!cache.full) return false;
    cache.reset();
    return true;
}
float ride_advance(char32_t cp, Face face) { return atlas().get(cp,face,true).advance; }
std::vector<FontSheet::Rect> FontSheet::changes_since(unsigned uploaded) const {
    std::vector<Rect> rows;
    for(unsigned i=uploaded;i<version();++i) {
        const auto r=additions[i];
        if (!r.w || !r.h) continue;
        if (rows.empty() || rows.back().y!=r.y) rows.push_back(r);
        else {
            auto& row=rows.back();
            row.w=std::uint16_t(r.x+r.w-row.x);
            row.h=std::max(row.h,r.h);
        }
    }
    return rows;
}
HudGlyph ride_glyph(char32_t cp, Face face) { return atlas().get(cp, face); }

char32_t next_character(std::string_view& s) {
    unsigned char first = s.front();
    s.remove_prefix(1);
    if (first < 128)
        return first;
    if (first < 194 || first > 244)
        return 0xfffd;
    int count = first < 224 ? 1 : first < 240 ? 2 : 3;
    char32_t cp = first & (63 >> count);
    while (count--) {
        if (s.empty() || (s.front() & 192) != 128)
            return 0xfffd;
        cp = (cp << 6) | (s.front() & 63);
        s.remove_prefix(1);
    }
    return cp <= 0x10ffff ? cp : 0xfffd;
}
} // namespace forzero
