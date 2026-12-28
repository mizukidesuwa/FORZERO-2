#pragma once

#include "core/math.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <unordered_map>
#include <vector>

namespace forzero {

struct MeshPack;

// Exact pure-C++ port of FORZERO-6 src/render/radiance-grid.js (zero SDL3 dependency).
class RadianceGrid {
public:
    static constexpr int kCell = 4;
    static constexpr int kWidth = 64;
    static constexpr int kSlices = 16;
    static constexpr int kColumns = 4;
    static constexpr int kBrick = 8;
    static constexpr int kMaxBricks = 8192;
    static constexpr int kHeightSnap = 16;
    static constexpr int kMaxSamples = 4000000;
    static constexpr int kMaxEdgeSteps = 64;
    static constexpr int kAtlasEdge = kWidth * kColumns; // 256
    static constexpr int kSlice = kBrick * kBrick;
    static constexpr int kMasks = (kSlice + 31) / 32;
    static constexpr int kHeader = kBrick * (1 + kMasks);
    static constexpr int kVolume = kBrick * kSlice;

    static RadianceGrid prepare(const MeshPack& pack,const std::atomic_bool* cancelled=nullptr,bool for_export=false);
    // Pages are serialized in insertion order, never hash iteration order.
    std::vector<std::uint64_t> page_keys() const;
    const std::vector<std::uint32_t>& words() const { return packed_; }
    static RadianceGrid from_packed(const std::vector<std::uint64_t>& keys,std::vector<std::uint32_t> words);
    void clear();
    void rasterize(
        const float* vertices,
        std::uint32_t vertex_count,
        const std::uint32_t* indices,
        std::uint32_t index_count,
        std::uint32_t material_id);
    void add_lamps(const std::vector<Vec3>& sites);
    void finish(bool for_export=false);

    // origin_x/y/z must be aligned to brick*cell on XZ and cell on Y.
    // out_rgba must hold kAtlasEdge * kAtlasEdge * 4 bytes (256x256 RGBA8).
    void extract(int origin_x, int origin_y, int origin_z, std::uint8_t* out_rgba) const;

    bool valid() const { return !overflow_ && !pages_.empty(); }

    // Only a validated preview bundle can supply a local, read-only sidecar.
    std::filesystem::path preview_transfer;

private:
    static constexpr int kBatch = kWidth;                    // 64
    static constexpr int kRowsPerBlock = kBatch * kSlice;    // 4096

    static std::uint64_t pack_key(int x, int y, int z);
    void put(int x, int y, int z, std::uint32_t word);
    void discard();

    std::unordered_map<std::uint64_t, std::uint32_t> pages_;
    std::vector<std::vector<std::uint32_t>> offsets_;
    std::vector<std::vector<std::uint32_t>> blocks_;
    std::vector<std::uint32_t> packed_;
    std::uint32_t rows_ = 0;
    int samples_ = 0;
    std::uint32_t occupied_ = 0;
    bool overflow_ = false;
    bool finished_ = false;
};

} // namespace forzero
