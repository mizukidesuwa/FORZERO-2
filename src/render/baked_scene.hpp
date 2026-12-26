#pragma once
#include "render/mesh_pack.hpp"
#include "render/map_extras.hpp"
#include "render/radiance_grid.hpp"
#include "render/map_vertex.h"
#include <bit>

namespace forzero::baked {

// FZMB stores little-endian 32-bit scalars. Counts precede each contiguous
// section. No native pointers, STL layouts or implicit struct padding on disk.
// The checksum covers all data from source_crc through the last sign group.
inline constexpr std::uint32_t version=4;
struct Header {
    char magic[4];
    std::uint32_t format,crc,source_crc,world_crc,props_crc,signs_crc;
    char id[32],revision[32];
    float bounds[4],rear[3],front[3],pivot[3],tyre_radius;
    float cover_x,cover_z;
    std::uint32_t cover_size,lamps,keys,words,meshes;
};
struct Part {
    char name[32];
    std::uint32_t material,flags,vertices,indices,chunks,index_bytes,attributes,uvs;
    float lo[3],hi[3];
};
struct Sign {
    std::uint32_t width,height,layers,bpp,vertices,indices,encoded;
};
static_assert(sizeof(Sign)==28);
struct Chunk {
    std::uint32_t first,count,far_first,far_count,base;
    float lo[3],hi[3];
};
static_assert(std::endian::native==std::endian::little);
static_assert(sizeof(Header)==176 && sizeof(Part)==88 && sizeof(Chunk)==44);

inline bool needs_cpu(std::string_view name,std::uint32_t material) {
    return name.starts_with("bike_") || material==4 || material==12;
}

struct Pairing {
    std::uint32_t world,props,signs;
};

// label is diagnostic only. Mesh/sign views share ownership of the
// immutable source and stay valid through the last staged GPU copy.
MeshPack decode(std::shared_ptr<const ReadOnlyFile> file,const std::string& label,
                RadianceGrid& light,SignPack& signs,Pairing& pairing,
                const std::atomic_bool* cancel,double& decode_ms,double& grid_ms);

MeshPack load(const std::string& path,RadianceGrid& light,SignPack& signs,Pairing& pairing,
              const std::atomic_bool* cancel,double& read_ms,double& decode_ms,double& grid_ms);

} // namespace forzero::baked
