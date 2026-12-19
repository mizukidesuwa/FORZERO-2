#include "render/ride_font.hpp"
#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/stb/stb_truetype.h"
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <unordered_map>

namespace forzero {
namespace {
struct Typeface {
    std::vector<unsigned char> bytes;
    stbtt_fontinfo font{};
    void open(std::initializer_list<std::filesystem::path> locations) {
        for (const auto& path : locations) {
            std::ifstream f(path, std::ios::binary | std::ios::ate);
            if (!f)
                continue;
            bytes.resize(static_cast<size_t>(f.tellg()));
            f.seekg(0);
            if (bytes.size() < 12 || !f.read(reinterpret_cast<char*>(bytes.data()), bytes.size()))
                continue;
            int offset = stbtt_GetFontOffsetForIndex(bytes.data(), 0);
            if (offset >= 0 && stbtt_InitFont(&font, bytes.data(), offset))
                return;
        }
        throw std::runtime_error("Missing Chinese UI font. Install Microsoft YaHei or provide assets/fonts/ui.ttf");
    }
};

struct Atlas {
    FontSheet sheet;
    std::array<Typeface, 3> faces;
    std::unordered_map<unsigned, HudGlyph> glyphs;
    int x = 4, y = 4, row = 0;

    Atlas() {
        const auto* root = std::getenv("SystemRoot");
        const auto dir = std::filesystem::path(root ? root : "C:/Windows") / "Fonts";
        const auto cjk = "/system/fonts/NotoSansCJK-Regular.ttc";
        const auto linux_cjk = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc";
        faces[0].open({dir / "msyh.ttc", cjk, linux_cjk, "assets/fonts/ui.ttf"});
        faces[1].open(
            {dir / "msyhbd.ttc", "/system/fonts/NotoSansCJK-Bold.ttc", cjk, linux_cjk, "assets/fonts/ui.ttf"});
        faces[2].open({dir / "segoeuib.ttf", dir / "seguisb.ttf", "/system/fonts/Roboto-Bold.ttf", linux_cjk,
                       "assets/fonts/ui.ttf"});
        sheet.mask.resize(FontSheet::side * FontSheet::side);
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

    HudGlyph get(char32_t cp, Face face) {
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
        stbtt_GetGlyphBitmapBox(&font, glyph, scale, scale, &x0, &y0, &x1, &y1);
        const int w = x1 - x0, h = y1 - y0;
        constexpr int side = FontSheet::side;
        if (x + w + 2 >= side) {
            x = 4;
            y += row + 3;
            row = 0;
        }
        if (y + h + 2 >= side)
            return glyphs.at(0xfffd);
        stbtt_MakeGlyphBitmap(&font, sheet.mask.data() + y * side + x, w, h, side, scale, scale, glyph);
        const HudGlyph result{x0 / size,
                              y0 / size,
                              w / size,
                              h / size,
                              advance * scale / size,
                              float(x) / side,
                              float(y) / side,
                              float(x + w) / side,
                              float(y + h) / side};
        x += w + 3;
        row = std::max(row, h);
        ++sheet.version;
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
