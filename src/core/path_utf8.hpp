#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace forzero {

// The OS and SDL use native separators. ZIP entry names always use '/'.
inline std::string path_utf8(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

inline std::string generic_path_utf8(const std::filesystem::path& path) {
    const auto text = path.generic_u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

inline std::filesystem::path path_from_utf8(std::string_view text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

} // namespace forzero
