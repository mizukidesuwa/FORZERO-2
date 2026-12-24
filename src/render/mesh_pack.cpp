#include "render/mesh_pack.hpp"
#include "render/mesh_parts.hpp"

#include "core/crc32.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace forzero {

namespace {

bool is_cancelled(const std::atomic<bool>* flag) {
    return flag && flag->load(std::memory_order_relaxed);
}

std::string read_fixed_cstr(const char* src, std::size_t max_len) {
    std::size_t n = 0;
    while (n < max_len && src[n] != '\0') ++n;
    return std::string(src, n);
}

bool legacy_back_cull_rule(const std::string& name) {
    return name == "terrain" ||
           name == "scenery" ||
           name == "water" ||
           name == "ridgelines" ||
           name == "bike_frame" ||
           name == "bike_steering" ||
           name == "bike_fork_lower" ||
           name == "bike_body";
}

bool should_chunk_submesh(const SubmeshData& sm) {
    if (sm.name.rfind("bike_", 0) == 0) return false;
    if (sm.material_id == 4u || sm.material_id == 7u) return false; // water, ridgelines
    return sm.index_count >= 12000u;
}

std::int64_t pack_grid_key(int gx, int gz) {
    return (static_cast<std::int64_t>(gx) << 32) | static_cast<std::uint32_t>(gz);
}

struct CellBucket {
    int gx = 0;
    int gz = 0;
    std::vector<std::uint32_t> tris;
    Vec3 lo{std::numeric_limits<double>::infinity(),
            std::numeric_limits<double>::infinity(),
            std::numeric_limits<double>::infinity()};
    Vec3 hi{-std::numeric_limits<double>::infinity(),
            -std::numeric_limits<double>::infinity(),
            -std::numeric_limits<double>::infinity()};
};

} // namespace

void compute_mesh_aabb(std::span<const float> vertices, Vec3& out_lo, Vec3& out_hi, std::size_t stride) {
    out_lo = {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    out_hi = {-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    for (std::size_t i = 0; i + 2u < vertices.size(); i += stride) {
        out_lo.x = std::min(out_lo.x, static_cast<double>(vertices[i]));
        out_lo.y = std::min(out_lo.y, static_cast<double>(vertices[i + 1u]));
        out_lo.z = std::min(out_lo.z, static_cast<double>(vertices[i + 2u]));
        out_hi.x = std::max(out_hi.x, static_cast<double>(vertices[i]));
        out_hi.y = std::max(out_hi.y, static_cast<double>(vertices[i + 1u]));
        out_hi.z = std::max(out_hi.z, static_cast<double>(vertices[i + 2u]));
    }
}

const SubmeshData* MeshPack::find(const std::string& name) const {
    for (const auto& s : submeshes) {
        if (s.name == name) return &s;
    }
    return nullptr;
}

void prepare_mesh_chunks(SubmeshData& sm, double cell_size) {
    sm.chunks.clear();
    if (sm.indices.size() < 3 || sm.vertices.size() < 11) return;

    std::unordered_map<std::int64_t, CellBucket> grid;
    const std::size_t tri_count = sm.indices.size() / 3;
    grid.reserve(std::min<std::size_t>(tri_count / 32 + 16, 8192));

    const double inv_cell = 1.0 / cell_size;
    for (std::size_t t = 0; t + 2 < sm.indices.size(); t += 3) {
        const std::uint32_t i0 = sm.indices[t];
        const std::uint32_t i1 = sm.indices[t + 1];
        const std::uint32_t i2 = sm.indices[t + 2];
        const float* v0 = &sm.vertices[static_cast<std::size_t>(i0) * 11];
        const float* v1 = &sm.vertices[static_cast<std::size_t>(i1) * 11];
        const float* v2 = &sm.vertices[static_cast<std::size_t>(i2) * 11];
        const double cx = (v0[0] + v1[0] + v2[0]) / 3.0;
        const double cz = (v0[2] + v1[2] + v2[2]) / 3.0;
        const int gx = static_cast<int>(std::floor(cx * inv_cell));
        const int gz = static_cast<int>(std::floor(cz * inv_cell));
        const std::int64_t key = pack_grid_key(gx, gz);
        auto it = grid.find(key);
        if (it == grid.end()) {
            CellBucket b;
            b.gx = gx;
            b.gz = gz;
            it = grid.emplace(key, std::move(b)).first;
        }
        CellBucket& cell = it->second;
        cell.tris.push_back(i0);
        cell.tris.push_back(i1);
        cell.tris.push_back(i2);
        const float* vs[3] = {v0, v1, v2};
        for (const float* vp : vs) {
            cell.lo.x = std::min(cell.lo.x, static_cast<double>(vp[0]));
            cell.lo.y = std::min(cell.lo.y, static_cast<double>(vp[1]));
            cell.lo.z = std::min(cell.lo.z, static_cast<double>(vp[2]));
            cell.hi.x = std::max(cell.hi.x, static_cast<double>(vp[0]));
            cell.hi.y = std::max(cell.hi.y, static_cast<double>(vp[1]));
            cell.hi.z = std::max(cell.hi.z, static_cast<double>(vp[2]));
        }
    }

    std::vector<CellBucket*> ordered;
    ordered.reserve(grid.size());
    for (auto& kv : grid) ordered.push_back(&kv.second);
    std::sort(ordered.begin(), ordered.end(), [](const CellBucket* a, const CellBucket* b) {
        if (a->gx != b->gx) return a->gx < b->gx;
        return a->gz < b->gz;
    });

    std::vector<std::uint32_t> reordered;
    reordered.reserve(sm.indices.size());
    sm.chunks.reserve(ordered.size());
    for (const CellBucket* cell : ordered) {
        MeshChunk ch;
        ch.first_index = static_cast<std::uint32_t>(reordered.size());
        ch.index_count = static_cast<std::uint32_t>(cell->tris.size());
        ch.aabb_min = cell->lo;
        ch.aabb_max = cell->hi;
        reordered.insert(reordered.end(), cell->tris.begin(), cell->tris.end());
        sm.chunks.push_back(ch);
    }

    // Distant detail LOD proxies (exact FORZERO-6 distant-detail.js solidProxies / terrainPatches)
    const float* v = sm.vertices.data();
    const std::size_t orig_count = reordered.size();
    if (sm.material_id == 0u) {
        constexpr float kThreshold = 0.135f * 0.135f;
        std::vector<std::uint32_t> far_buf;
        for (auto& ch : sm.chunks) {
            if (ch.index_count < 36u) continue;
            far_buf.clear();
            const std::uint32_t end = ch.first_index + ch.index_count;
            for (std::uint32_t i = ch.first_index; i + 2u < end; i += 3u) {
                const std::size_t a = static_cast<std::size_t>(reordered[i]) * 11u;
                const std::size_t b = static_cast<std::size_t>(reordered[i + 1u]) * 11u;
                const std::size_t c = static_cast<std::size_t>(reordered[i + 2u]) * 11u;
                if (v[a + 10u] > -32.0f && v[b + 10u] > -32.0f && v[c + 10u] > -32.0f) {
                    const float x = v[b] - v[a], y = v[b + 1u] - v[a + 1u], z = v[b + 2u] - v[a + 2u];
                    const float u = v[c] - v[a], w = v[c + 1u] - v[a + 1u], t = v[c + 2u] - v[a + 2u];
                    const float dx2 = x - u, dy2 = y - w, dz2 = z - t;
                    const float edge2 = std::max({x * x + y * y + z * z, u * u + w * w + t * t, dx2 * dx2 + dy2 * dy2 + dz2 * dz2});
                    const float cx = y * t - z * w, cy = z * u - x * t, cz = x * w - y * u;
                    const float cross2 = cx * cx + cy * cy + cz * cz;
                    if (cross2 <= kThreshold * edge2) continue;
                }
                far_buf.push_back(reordered[i]);
                far_buf.push_back(reordered[i + 1u]);
                far_buf.push_back(reordered[i + 2u]);
            }
            if (!far_buf.empty() && static_cast<double>(far_buf.size()) <= static_cast<double>(ch.index_count) * 0.74) {
                ch.far_first_index = static_cast<std::uint32_t>(reordered.size());
                ch.far_index_count = static_cast<std::uint32_t>(far_buf.size());
                reordered.insert(reordered.end(), far_buf.begin(), far_buf.end());
            }
        }
    } else if (sm.material_id == 1u) {
        float step = 0.0f;
        for (std::size_t i = 0; i + 5u < orig_count; i += 3u) {
            const std::uint32_t a = reordered[i];
            if (reordered[i + 1u] != a + 1u || reordered[i + 2u] != a + 2u ||
                reordered[i + 3u] != a || reordered[i + 4u] != a + 2u || reordered[i + 5u] != a + 3u) continue;
            const std::size_t p = static_cast<std::size_t>(a) * 11u;
            if (p + 43u >= sm.vertices.size()) continue;
            const float s = v[p + 13u] - v[p + 2u];
            if (s > 0.0f && v[p + 11u] == v[p] && v[p + 22u] == v[p] + s &&
                v[p + 24u] == v[p + 13u] && v[p + 33u] == v[p] + s && v[p + 35u] == v[p + 2u]) {
                step = s;
                break;
            }
        }
        if (step > 0.0f) {
            constexpr int kN = 4;
            constexpr float kErrHalf = 0.11f;
            constexpr float kColTol = 0.06f;
            std::vector<std::uint32_t> far_buf;
            for (auto& ch : sm.chunks) {
                const std::uint32_t begin = ch.first_index;
                const std::uint32_t end = begin + ch.index_count;
                std::unordered_map<std::int64_t, std::array<std::uint32_t, kN * kN>> blocks;
                std::unordered_map<std::int64_t, std::uint32_t> block_masks;
                for (std::uint32_t i = begin; i + 5u < end; i += 3u) {
                    const std::uint32_t a = reordered[i];
                    if (reordered[i + 1u] != a + 1u || reordered[i + 2u] != a + 2u ||
                        reordered[i + 3u] != a || reordered[i + 4u] != a + 2u || reordered[i + 5u] != a + 3u) continue;
                    const std::size_t p = static_cast<std::size_t>(a) * 11u;
                    if (p + 43u >= sm.vertices.size()) continue;
                    const float x = v[p], z = v[p + 2u];
                    if (v[p + 11u] != x || v[p + 13u] != z + step || v[p + 22u] != x + step ||
                        v[p + 24u] != z + step || v[p + 33u] != x + step || v[p + 35u] != z) continue;
                    const int col = static_cast<int>(std::lround(x / step));
                    const int row = static_cast<int>(std::lround(z / step));
                    const int bx = static_cast<int>(std::floor(static_cast<double>(col) / kN));
                    const int bz = static_cast<int>(std::floor(static_cast<double>(row) / kN));
                    const std::int64_t bkey = pack_grid_key(bx, bz);
                    const int slot = (row - bz * kN) * kN + (col - bx * kN);
                    blocks[bkey][static_cast<std::size_t>(slot)] = i;
                    block_masks[bkey] |= (1u << slot);
                    i += 3u;
                }
                std::unordered_map<std::uint32_t, bool> skip_offset;
                std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> replace_fan;
                for (const auto& [bkey, mask] : block_masks) {
                    if (mask != ((1u << (kN * kN)) - 1u)) continue;
                    const auto& blk = blocks[bkey];
                    auto at = [&](int lx, int lz) -> std::uint32_t {
                        const int cx_i = std::min(lx, kN - 1);
                        const int cz_i = std::min(lz, kN - 1);
                        const std::uint32_t off = blk[static_cast<std::size_t>(cz_i * kN + cx_i)];
                        return reordered[off] + (lx == kN ? (lz == kN ? 2u : 3u) : (lz == kN ? 1u : 0u));
                    };
                    const std::size_t origin = static_cast<std::size_t>(at(0, 0)) * 11u;
                    const float y0 = v[origin + 1u];
                    const float dx = (v[static_cast<std::size_t>(at(kN, 0)) * 11u + 1u] - y0) / kN;
                    const float dz = (v[static_cast<std::size_t>(at(0, kN)) * 11u + 1u] - y0) / kN;
                    bool flat = true;
                    for (int lz = 0; lz <= kN && flat; ++lz) {
                        for (int lx = 0; lx <= kN; ++lx) {
                            const std::size_t p = static_cast<std::size_t>(at(lx, lz)) * 11u;
                            if (std::abs(v[p + 1u] - y0 - lx * dx - lz * dz) > kErrHalf ||
                                std::max({std::abs(v[p + 6u] - v[origin + 6u]),
                                          std::abs(v[p + 7u] - v[origin + 7u]),
                                          std::abs(v[p + 8u] - v[origin + 8u])}) > kColTol) {
                                flat = false;
                                break;
                            }
                        }
                    }
                    if (!flat) continue;
                    std::vector<std::uint32_t> rim;
                    rim.reserve(kN * 4);
                    for (int k = 0; k < kN; ++k) rim.push_back(at(0, k));
                    for (int k = 0; k < kN; ++k) rim.push_back(at(k, kN));
                    for (int k = 0; k < kN; ++k) rim.push_back(at(kN, kN - k));
                    for (int k = 0; k < kN; ++k) rim.push_back(at(kN - k, 0));
                    const std::uint32_t center = at(kN / 2, kN / 2);
                    std::vector<std::uint32_t> fan;
                    fan.reserve(rim.size() * 3u);
                    for (std::size_t k = 0; k < rim.size(); ++k) {
                        fan.push_back(center);
                        fan.push_back(rim[k]);
                        fan.push_back(rim[(k + 1u) % rim.size()]);
                    }
                    for (std::uint32_t off : blk) skip_offset[off] = true;
                    replace_fan.emplace(blk[0], std::move(fan));
                }
                if (skip_offset.empty()) continue;
                far_buf.clear();
                for (std::uint32_t i = begin; i + 2u < end; i += 3u) {
                    if (auto rit = replace_fan.find(i); rit != replace_fan.end()) {
                        far_buf.insert(far_buf.end(), rit->second.begin(), rit->second.end());
                        i += 3u;
                        continue;
                    }
                    if (skip_offset.count(i) != 0u) {
                        i += 3u;
                        continue;
                    }
                    far_buf.push_back(reordered[i]);
                    far_buf.push_back(reordered[i + 1u]);
                    far_buf.push_back(reordered[i + 2u]);
                }
                if (!far_buf.empty() && static_cast<double>(far_buf.size()) <= static_cast<double>(ch.index_count) * 0.90) {
                    ch.far_first_index = static_cast<std::uint32_t>(reordered.size());
                    ch.far_index_count = static_cast<std::uint32_t>(far_buf.size());
                    reordered.insert(reordered.end(), far_buf.begin(), far_buf.end());
                }
            }
        }
    }
    sm.indices.swap(reordered);
    sm.index_count = static_cast<std::uint32_t>(sm.indices.size());
}

static MeshPack read_mesh_pack(
    std::ifstream& ifs,
    const std::string& path,
    const std::atomic<bool>* cancel_flag,
    bool build_chunks,
    double* out_read_ms,
    double* out_decode_ms,
    std::vector<MeshParts::Range>* parts) {
    using Clock = std::chrono::steady_clock;
    const auto t_read0 = Clock::now();
    if (is_cancelled(cancel_flag)) throw std::runtime_error("Map load cancelled");

    ifs.open(path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Failed to open mesh pack: " + path);
    const std::streamsize size = ifs.tellg();
    if (size < 52) throw std::runtime_error("Mesh pack truncated: " + path);
    ifs.seekg(0, std::ios::beg);

    // Read metadata first. The payload will go directly into its final vectors,
    // with a single streaming checksum over the original byte order.
    const auto file_size=static_cast<std::size_t>(size);
    auto io=Clock::now()-t_read0;
    auto read=[&](void* dst,std::size_t length) {
        if(is_cancelled(cancel_flag)) throw std::runtime_error("Map load cancelled");
        const auto start=Clock::now();
        if(length && !ifs.read(static_cast<char*>(dst),std::streamsize(length)))
            throw std::runtime_error("Failed to read mesh pack: "+path);
        io+=Clock::now()-start;
    };
    std::vector<char> bytes(52);
    read(bytes.data(),bytes.size());
    if (std::memcmp(bytes.data(), "FZMS", 4) != 0) {
        throw std::runtime_error("Invalid mesh pack magic in: " + path);
    }

    auto read_u32 = [&](std::size_t off) -> std::uint32_t {
        std::uint32_t v = 0;
        std::memcpy(&v, bytes.data() + off, 4);
        return v;
    };
    auto read_u64 = [&](std::size_t off) -> std::uint64_t {
        std::uint64_t v = 0;
        std::memcpy(&v, bytes.data() + off, 8);
        return v;
    };
    auto read_f32 = [&](std::size_t off) -> float {
        float v = 0.0f;
        std::memcpy(&v, bytes.data() + off, 4);
        return v;
    };

    const std::uint32_t version = read_u32(4);
    if (version != 1 && version != 2 && version != 3 && version != 4 && version != 5) {
        throw std::runtime_error("Unsupported mesh pack version: " + std::to_string(version));
    }

    const std::size_t header_size = version == 5 ? 280u : (version >= 4) ? 156u : ((version == 3) ? 140u : ((version == 2) ? 56u : 52u));
    if (file_size < header_size) throw std::runtime_error("Mesh pack header truncated: " + path);
    bytes.resize(header_size);
    read(bytes.data()+52,header_size-52);

    MeshPack pack;
    pack.version = version;
    pack.file_bytes = file_size;
    const std::uint32_t count = read_u32(8);
    pack.rear[0] = read_f32(12); pack.rear[1] = read_f32(16); pack.rear[2] = read_f32(20);
    pack.front[0] = read_f32(24); pack.front[1] = read_f32(28); pack.front[2] = read_f32(32);
    pack.pivot[0] = read_f32(36); pack.pivot[1] = read_f32(40); pack.pivot[2] = read_f32(44);
    pack.tyre_radius = read_f32(48);

    const std::uint32_t lamp_count = (version >= 2) ? read_u32(52) : 0u;
    std::uint32_t cover_offset = 0u;
    if (version >= 3) {
        pack.map_id = read_fixed_cstr(bytes.data() + 56, 32);
        pack.map_revision = read_fixed_cstr(bytes.data() + 88, 32);
        pack.bounds[0] = read_f32(120);
        pack.bounds[1] = read_f32(124);
        pack.bounds[2] = read_f32(128);
        pack.bounds[3] = read_f32(132);
        pack.crc32 = read_u32(136);
        if (version == 5) {
            pack.map_id = read_fixed_cstr(bytes.data()+156,52);
            pack.map_revision = read_fixed_cstr(bytes.data()+208,68);
            pack.preview_world_crc = read_u32(276);
        }

    }
    if (version >= 4) {
        pack.cover_origin_x = read_f32(140);
        pack.cover_origin_z = read_f32(144);
        pack.cover_size = read_u32(148);
        cover_offset = read_u32(152);
    }
    if (is_cancelled(cancel_flag)) throw std::runtime_error("Map load cancelled");

    const std::size_t table_bytes = static_cast<std::size_t>(count) * 64u;
    const std::size_t lamp_bytes = static_cast<std::size_t>(lamp_count) * 12u;
    if (table_bytes > file_size - header_size) {
        throw std::runtime_error("Mesh pack submesh table out of bounds: " + path);
    }
    const std::size_t table_end = header_size + table_bytes;
    if (lamp_bytes > file_size - table_end) {
        throw std::runtime_error("Mesh pack lamp table out of bounds: " + path);
    }

    bytes.resize(table_end+lamp_bytes);
    read(bytes.data()+header_size,bytes.size()-header_size);
    struct Region {
        std::size_t offset,length;
        std::vector<float>* vertices=nullptr;
        std::vector<std::uint32_t>* indices=nullptr;
        std::uint32_t vertex_count=0;
    };
    // reserve keeps the member addresses in Region stable.
    std::vector<Region> regions;
    regions.reserve(2*std::size_t(count)+1);
    pack.submeshes.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (is_cancelled(cancel_flag)) throw std::runtime_error("Map load cancelled");
        const std::size_t base = header_size + static_cast<std::size_t>(i) * 64u;
        SubmeshData sm;
        sm.name = read_fixed_cstr(bytes.data() + base, 32);
        sm.material_id = read_u32(base + 32);
        sm.vertex_count = read_u32(base + 36);
        sm.index_count = read_u32(base + 40);
        sm.flags = (version >= 3) ? read_u32(base + 44) : 0u;
        const std::uint64_t v_off = read_u64(base + 48);
        const std::uint64_t i_off = read_u64(base + 56);

        if (version < 3 && legacy_back_cull_rule(sm.name)) {
            sm.flags |= SubmeshData::kFlagBackCull;
        }
        if (sm.index_count % 3u != 0u) {
            throw std::runtime_error("Mesh pack index_count not divisible by 3: " + sm.name);
        }

        const std::size_t v_bytes = static_cast<std::size_t>(sm.vertex_count) * 11u * sizeof(float);
        const std::size_t i_bytes = static_cast<std::size_t>(sm.index_count) * sizeof(std::uint32_t);
        if (v_off > file_size || v_bytes > file_size - static_cast<std::size_t>(v_off) ||
            i_off > file_size || i_bytes > file_size - static_cast<std::size_t>(i_off)) {
            throw std::runtime_error("Mesh pack buffer out of bounds for submesh: " + sm.name);
        }

        pack.submeshes.push_back(std::move(sm));
        if(parts) parts->push_back({std::size_t(v_off),std::size_t(i_off)});
        auto& last=pack.submeshes.back();
        if(v_bytes) regions.push_back({std::size_t(v_off),v_bytes,&last.vertices,nullptr});
        if(i_bytes) regions.push_back({std::size_t(i_off),i_bytes,nullptr,&last.indices,last.vertex_count});
    }

    pack.lamp_sites.reserve(lamp_count);
    for (std::uint32_t i = 0; i < lamp_count; ++i) {
        const std::size_t loff = table_end + static_cast<std::size_t>(i) * 12u;
        pack.lamp_sites.push_back({read_f32(loff), read_f32(loff + 4), read_f32(loff + 8)});
    }

    if (version >= 4 && pack.cover_size > 0u) {
        const std::size_t cover_bytes = static_cast<std::size_t>(pack.cover_size) * static_cast<std::size_t>(pack.cover_size);
        if (static_cast<std::size_t>(cover_offset) > file_size ||
            cover_bytes > file_size - static_cast<std::size_t>(cover_offset)) {
            throw std::runtime_error("Mesh pack groundCover out of bounds: " + path);
        }
        regions.push_back({cover_offset,cover_bytes});
    }

    std::sort(regions.begin(),regions.end(),[](const auto& a,const auto& b){return a.offset<b.offset;});
    auto offset=bytes.size();
    std::uint32_t crc=0xffffffffu;
    if(version>=3) {
        crc=crc32_update(crc,bytes.data(),136);
        crc=crc32_update(crc,bytes.data()+140,bytes.size()-140);
    }
    auto consume=[&](char* dst,std::size_t n) {
        while(n) {
            const auto part=std::min<std::size_t>(n,1024*1024);
            read(dst,part);
            if(version>=3) {
                const auto start=Clock::now();
                crc=crc32_update(crc,dst,part);
                pack.check_ms+=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            }
            dst+=part;
            n-=part;
            offset+=part;
        }
    };
    auto advance=[&](std::size_t pos) {
        if(pos<offset) throw std::runtime_error("Overlapping mesh pack sections: "+path);
        std::array<char,16384> padding;
        while(offset<pos) consume(padding.data(),std::min(padding.size(),pos-offset));
    };
    std::vector<std::uint32_t> index_scratch;
    for(const auto& region:regions) {
        advance(region.offset);
        auto fill=[&](auto& values) {
            values.resize(region.length/sizeof(values[0]));
            consume(reinterpret_cast<char*>(values.data()),region.length);
        };
        // Part libraries still checksum all ranges in file order. advance()
        // streams unused vertex blocks through its bounded scratch buffer.
        if(parts && region.vertices) advance(offset+region.length);
        else if(parts && region.indices) {
            fill(index_scratch);
            for(auto index:index_scratch)
                if(index>=region.vertex_count) throw std::runtime_error("Mesh part index out of range: "+path);
        }
        else if(region.vertices) fill(*region.vertices);
        else if(region.indices) fill(*region.indices);
        else fill(pack.cover_pixels);
    }
    advance(file_size);
    if(version>=3 && (crc^0xffffffffu)!=pack.crc32)
        throw std::runtime_error("Mesh pack CRC32 mismatch: "+path);

    for(auto& sm:pack.submeshes) {
        if(is_cancelled(cancel_flag)) throw std::runtime_error("Map load cancelled");
        for(std::uint32_t idx:sm.indices) {
            if(idx>=sm.vertex_count) throw std::runtime_error("Mesh pack index out of range in submesh: "+sm.name);
        }
        if(build_chunks && should_chunk_submesh(sm)) {
            const auto start=Clock::now();
            prepare_mesh_chunks(sm,48.);
            pack.chunks_ms+=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        }
    }
    const auto elapsed=Clock::now()-t_read0;
    if(out_read_ms) *out_read_ms=std::chrono::duration<double,std::milli>(io).count();
    if(out_decode_ms) *out_decode_ms=std::chrono::duration<double,std::milli>(elapsed-io).count();
    return pack;
}

MeshPack load_mesh_pack(const std::string& path,const std::atomic<bool>* cancel_flag,
                        bool build_chunks,double* out_read_ms,double* out_decode_ms) {
    std::ifstream file;
    return read_mesh_pack(file,path,cancel_flag,build_chunks,out_read_ms,out_decode_ms,nullptr);
}

MeshParts::MeshParts(const std::string& path)
    : layout_(read_mesh_pack(file_,path,nullptr,false,nullptr,nullptr,&offsets_)) {}

SubmeshData MeshParts::part(std::size_t i) {
    auto sm=layout_.submeshes.at(i);
    const auto offsets=offsets_.at(i);
    auto read=[&](std::size_t pos,auto& dst,std::size_t count) {
        dst.resize(count);
        file_.seekg(pos);
        if (!file_.read(reinterpret_cast<char*>(dst.data()),count*sizeof(dst[0])))
            throw std::runtime_error("Mesh part truncated: "+sm.name);
    };
    read(offsets.vertices,sm.vertices,std::size_t(sm.vertex_count)*11);
    read(offsets.indices,sm.indices,sm.index_count);
    if (std::any_of(sm.indices.begin(),sm.indices.end(),[&](auto index){return index>=sm.vertex_count;}))
        throw std::runtime_error("Mesh part index out of range: "+sm.name);
    return sm;
}

} // namespace forzero
