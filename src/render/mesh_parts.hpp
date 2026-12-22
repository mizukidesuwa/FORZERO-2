#pragma once
#include "render/mesh_pack.hpp"
#include <fstream>

namespace forzero {

// Open and validate a whole FZMS once, but keep only the part directory.
// Read from the same file handle so an atomic export cannot mix revisions.
class MeshParts {
public:
    explicit MeshParts(const std::string& path);
    const MeshPack& layout() const { return layout_; }
    SubmeshData part(std::size_t i);
    struct Range { std::size_t vertices,indices; };

private:
    std::ifstream file_;
    std::vector<Range> offsets_;
    MeshPack layout_;
};
} // namespace forzero
