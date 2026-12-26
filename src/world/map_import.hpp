#pragma once
#include "core/json.hpp"
#include <filesystem>

namespace forzero {
struct ImportedMap {
    std::string canonical,hash;
    JsonValue details;
};
enum class MapOutput { Both, World, Mesh };
ImportedMap compile_map(const std::string& source,const std::filesystem::path& folder,MapOutput output=MapOutput::Both,
                        std::string_view expected_hash={});
std::string map_editor_html(const std::string& draft);
}
