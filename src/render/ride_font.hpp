#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

namespace forzero {
enum class Face { Body, Bold, Sport };
struct HudGlyph {
    float x, y, w, h, advance;
    float u0, v0, u1, v1;
};

struct FontSheet {
    static constexpr int side = 1536;
    std::vector<std::uint8_t> mask;
    unsigned version = 0;
};

// Layout and submission run on the same thread. Only trusted game/system fonts are opened.
const FontSheet& ride_font_sheet();
HudGlyph ride_glyph(char32_t cp, Face face);
char32_t next_character(std::string_view& text);
} // namespace forzero
