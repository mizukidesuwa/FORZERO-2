#pragma once

#include "gpu/upload.hpp"
#include "render/map_extras.hpp"
#include "render/mesh_pack.hpp"
#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace forzero {

// Non-map uploads and map page planning. StagedMap owns each map's sources
// and delegates destination ownership to gpu::Scene.
class MeshUpload : private gpu::Upload {
public:
    using Upload::Upload;
    using Upload::page_limit;
    using Upload::ring_size;
    using Upload::advance;
    using Upload::finish;
    using Upload::finish_serial;
    using Upload::write;
    using Upload::texture;
    using Upload::block_count;
    using Upload::staging_bytes;
    static constexpr std::size_t chunk_threshold=12000;
    static bool vehicle_mesh(const SubmeshData& part) { return part.name.starts_with("bike_"); }
    static bool spatial_mesh(std::uint32_t material) { return material<=3 || material==10; }

    // Preserve one-round uploads. Larger batches use two pages in flight
    // while still allowing a third submission if the first page is done.
    static constexpr std::size_t map_slots(std::size_t blocks) {
        return blocks > ring_size ? 2 : ring_size;
    }

    // Budget up to three submissions per advance. Allow one maximum texture
    // row of unused space per page and align each layer to 4 bytes.
    static std::size_t map_page_bytes(const MeshPack& mesh,const PropPack& props,const SignPack& signs,
                                      bool serial=false) {
        constexpr std::uint64_t limit=MeshUpload::page_limit;
        constexpr std::uint64_t granularity=64*1024;
        std::uint64_t bytes=mesh.cover_pixels.size(), row=mesh.cover_size, padding=3;
        const auto geometry=[&](const auto& vertices,const auto& indices) {
            bytes+=std::uint64_t(vertices.size())*sizeof(float)+std::uint64_t(indices.size())*sizeof(std::uint32_t);
        };
        for(const auto& part:mesh.submeshes) {
            if(vehicle_mesh(part)) continue;
            if(part.view.owner) {
                bytes+=part.view.vertices.size()+part.view.indices.size()+part.view.attributes.size();
            } else {
                // The renderer can generate extra indices for unpartitioned
                // spatial geometry. Preserve its original transfer budget.
                if(part.chunks.empty() && part.indices.size()>=chunk_threshold &&
                   spatial_mesh(part.material_id)) return limit;
                geometry(part.vertices,part.indices);
            }
        }
        for(const auto& p:props.prototypes) {
            geometry(p.vertices,p.indices);
            geometry(p.far_vertices,p.far_indices);
        }
        for(const auto& sign:signs.groups) {
            const auto stride=std::uint64_t(sign.width)*(sign.is_mask?1:4);
            row=std::max(row,stride);
            bytes+=stride*sign.height*sign.layer_count;
            padding+=std::uint64_t(sign.layer_count)*3;
            geometry(sign.vertices,sign.indices);
        }
        if(!bytes || row>limit) return limit;
        // A blocking load reuses just one page. Right-size a single batch,
        // but do not add fences or submissions to large scenes. All texture
        // layers fit contiguously until the first page boundary.
        if (serial) return std::min(limit,((bytes+padding+granularity-1)/granularity)*granularity);
        const auto minimum=(bytes+limit-1)/limit;
        // Spread a multi-round load across the unused slots of the last
        // round. A single round already allocates only the pages it needs.
        const auto slots=map_slots(minimum);
        const auto blocks=minimum<=ring_size ? minimum : ((minimum+slots-1)/slots)*slots;
        const auto target=(bytes+padding+blocks-1)/blocks+((row+3)&~std::uint64_t(3));
        return std::min(limit,((target+granularity-1)/granularity)*granularity);
    }

    const std::vector<std::uint32_t>& keep(std::vector<std::uint32_t>&& indices) {
        return generated_.emplace_back(std::move(indices));
    }

private:
    std::vector<std::vector<std::uint32_t>> generated_;
};

} // namespace forzero
