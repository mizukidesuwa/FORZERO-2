#pragma once

#include "core/math.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace forzero {
class ReadOnlyFile;

void compute_mesh_aabb(std::span<const float> vertices,Vec3& lo,Vec3& hi,std::size_t stride);

struct MeshChunk {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    std::uint32_t far_first_index = 0;
    std::uint32_t far_index_count = 0;
    Vec3 aabb_min{0.0, 0.0, 0.0};
    Vec3 aabb_max{0.0, 0.0, 0.0};
    std::uint32_t base_vertex = 0;
};

// Immutable GPU payload in the map file. Bike and water meshes still have
// CPU users, so they keep the ordinary float/index vectors below.
struct MeshView {
    std::shared_ptr<const ReadOnlyFile> owner;
    std::span<const std::uint8_t> vertices,indices,attributes;
    Vec3 lo{},hi{};
    bool short_indices=false;
};

struct SubmeshData {
    static constexpr std::uint32_t kFlagBackCull = 1u << 0;

    std::string name;
    std::uint32_t material_id = 0;
    std::uint32_t vertex_count = 0;
    std::uint32_t index_count = 0;
    std::uint32_t flags = 0;
    std::vector<float> vertices;         // 11 floats per vertex: pos3, norm3, col3, uv2
    std::vector<std::uint32_t> indices;
    std::vector<MeshChunk> chunks;       // Optional precomputed spatial chunks
    MeshView view;
};

struct MeshPack {
    std::uint32_t version = 0;
    std::string map_id;
    std::string map_revision;
    std::uint32_t preview_world_crc = 0;
    float bounds[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // minX, maxX, minZ, maxZ
    std::uint32_t crc32 = 0;
    std::size_t file_bytes = 0;
    double check_ms = 0, chunks_ms = 0;
    bool baked = false;

    float rear[3] = {0.0f, 0.0f, 0.0f};
    float front[3] = {0.0f, 0.0f, 0.0f};
    float pivot[3] = {0.0f, 0.0f, 0.0f};
    float tyre_radius = 0.347f;
    std::vector<SubmeshData> submeshes;
    std::vector<Vec3> lamp_sites;
    float cover_origin_x = 0.0f;
    float cover_origin_z = 0.0f;
    std::uint32_t cover_size = 0;
    std::vector<std::uint8_t> cover_pixels;

    const SubmeshData* find(const std::string& name) const;
};

void prepare_mesh_chunks(SubmeshData& sm, double cell_size = 48.0);

MeshPack load_mesh_pack(
    const std::string& path,
    const std::atomic<bool>* cancel_flag = nullptr,
    bool build_chunks = false,
    double* out_read_ms = nullptr,
    double* out_decode_ms = nullptr);

} // namespace forzero
