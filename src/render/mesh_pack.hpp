#pragma once

#include "core/math.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace forzero {

struct SubmeshData {
    std::string name;
    std::uint32_t material_id = 0;
    std::uint32_t vertex_count = 0;
    std::uint32_t index_count = 0;
    std::vector<float> vertices;         // 11 floats per vertex: pos3, norm3, col3, uv2
    std::vector<std::uint32_t> indices;
};

struct MeshPack {
    float rear[3] = {0.0f, 0.0f, 0.0f};
    float front[3] = {0.0f, 0.0f, 0.0f};
    float pivot[3] = {0.0f, 0.0f, 0.0f};
    float tyre_radius = 0.347f;
    std::vector<SubmeshData> submeshes;
    std::vector<Vec3> lamp_sites;

    const SubmeshData* find(const std::string& name) const;
};

MeshPack load_mesh_pack(const std::string& path);

} // namespace forzero
