#pragma once
#include "render/mesh_parts.hpp"
#include <array>
#include <filesystem>
#include <map>

namespace forzero {

// A finish refers either to a complete FZMS (legacy and shared bicycles)
// or to an exact colour table applied to selected parts of the classic model.
class GarageParts {
public:
    void select(const std::string& finish,double expected_crc,
                const std::filesystem::path& folder="assets/garage");
    SubmeshData part(std::size_t index);
private:
    struct ColourChange {
        std::array<std::uint32_t,3> from,to;
    };
    std::map<std::filesystem::path,MeshParts> models_;
    std::filesystem::path model_;
    std::vector<ColourChange> changes_;
};
} // namespace forzero
