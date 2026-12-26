#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace forzero_lab {

namespace detail {

inline void append_hex_escape(std::string& out, unsigned char byte) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(byte));
    out += buf;
}

// Returns the byte length (2, 3, or 4) of a valid UTF-8 sequence starting at s[pos],
// or 0 if the leading byte does not begin a well-formed UTF-8 scalar value.
inline std::size_t valid_utf8_len(std::string_view s, std::size_t pos) {
    const unsigned char b0 = static_cast<unsigned char>(s[pos]);
    const std::size_t avail = s.size() - pos;
    if ((b0 & 0xE0u) == 0xC0u) {
        if (avail < 2 || b0 < 0xC2u) return 0; // overlong
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        return ((b1 & 0xC0u) == 0x80u) ? 2u : 0u;
    }
    if ((b0 & 0xF0u) == 0xE0u) {
        if (avail < 3) return 0;
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[pos + 2]);
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return 0;
        if (b0 == 0xE0u && b1 < 0xA0u) return 0;  // overlong
        if (b0 == 0xEDu && b1 >= 0xA0u) return 0; // UTF-16 surrogate
        return 3u;
    }
    if ((b0 & 0xF8u) == 0xF0u) {
        if (avail < 4 || b0 > 0xF4u) return 0;
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[pos + 2]);
        const unsigned char b3 = static_cast<unsigned char>(s[pos + 3]);
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return 0;
        if (b0 == 0xF0u && b1 < 0x90u) return 0;  // overlong
        if (b0 == 0xF4u && b1 > 0x8Fu) return 0;  // > U+10FFFF
        return 4u;
    }
    return 0;
}

} // namespace detail

// Escapes string content (without surrounding quotes) for RFC 8259 JSON output.
// Valid UTF-8 sequences (Chinese, symbols, emoji) are emitted verbatim for exact
// round-trip; U+0000..U+001F, U+007F, quotes, backslashes, and invalid raw bytes
// are escaped deterministically so diagnostics remain valid JSON without data loss.
inline std::string json_escape_content(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        switch (c) {
            case '"': out += "\\\""; ++i; break;
            case '\\': out += "\\\\"; ++i; break;
            case '\b': out += "\\b"; ++i; break;
            case '\f': out += "\\f"; ++i; break;
            case '\n': out += "\\n"; ++i; break;
            case '\r': out += "\\r"; ++i; break;
            case '\t': out += "\\t"; ++i; break;
            default:
                if (c < 0x20u || c == 0x7Fu) {
                    detail::append_hex_escape(out, c);
                    ++i;
                } else if (c < 0x80u) {
                    out.push_back(static_cast<char>(c));
                    ++i;
                } else {
                    const std::size_t len = detail::valid_utf8_len(s, i);
                    if (len > 0) {
                        out.append(s.data() + i, len);
                        i += len;
                    } else {
                        detail::append_hex_escape(out, c);
                        ++i;
                    }
                }
                break;
        }
    }
    return out;
}

} // namespace forzero_lab
