#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace forzero {
class ReadOnlyFile;

// Pure C++ loader for optional per-map props.fzpr (FZPR v1) and signs.fzsg (FZSG v1).
// Zero SDL3 dependency.

struct PropInstanceData {
    float x, y, z, scale;
    float yaw, phase, tint, flag;
};

struct PropPrototypeData {
    static constexpr std::uint32_t kFlagCastsShadow = 1u << 0;
    static constexpr std::uint32_t kFlagIsFoliage = 1u << 1;
    static constexpr std::uint32_t kFlagIsAvenue = 1u << 2;

    std::string name;
    std::uint32_t flags = 0;
    float radius = 1.0f;
    float bottom = 0.0f;
    float top = 1.0f;
    std::vector<float> vertices;         // 11 floats per vertex
    std::vector<std::uint32_t> indices;
    std::vector<float> far_vertices;     // Optional canopyEnvelope (11 floats per vertex)
    std::vector<std::uint32_t> far_indices;
    std::vector<PropInstanceData> instances;
};

struct PropPack {
    std::uint32_t crc32=0;
    std::vector<PropPrototypeData> prototypes;
    bool empty() const { return prototypes.empty(); }
};

struct SignGroupData {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t layer_count = 0;
    bool is_mask = false; // true = R8 mask, false = RGBA8 color
    std::shared_ptr<const ReadOnlyFile> source;
    // Original pack pixels or independently encoded rows inside a baked map.
    std::span<const std::uint8_t> pixels;
    std::vector<std::uint32_t> row_offsets;
    void index_runs();
    void copy_rows(std::uint8_t* out,std::uint32_t first,std::uint32_t count) const;
    std::vector<float> vertices; // 15 floats per vertex: pos3, norm3, col3, uv2, label4
    std::vector<std::uint32_t> indices;
};

struct SignPack {
    std::uint32_t crc32=0;
    std::vector<SignGroupData> groups;
    bool empty() const { return groups.empty(); }
};

PropPack load_prop_pack(const std::string& path);
SignPack load_sign_pack(const std::string& path);

} // namespace forzero
