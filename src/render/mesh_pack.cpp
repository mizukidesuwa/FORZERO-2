#include "render/mesh_pack.hpp"

#include "core/crc32.hpp"

#include <algorithm>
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
    sm.indices.swap(reordered);
}

MeshPack load_mesh_pack(
    const std::string& path,
    const std::atomic<bool>* cancel_flag,
    bool build_chunks,
    double* out_read_ms,
    double* out_decode_ms) {
    using Clock = std::chrono::steady_clock;
    const auto t_read0 = Clock::now();
    if (is_cancelled(cancel_flag)) throw std::runtime_error("Map load cancelled");

    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Failed to open mesh pack: " + path);
    const std::streamsize size = ifs.tellg();
    if (size < 52) throw std::runtime_error("Mesh pack truncated: " + path);
    ifs.seekg(0, std::ios::beg);

    std::vector<char> bytes(static_cast<std::size_t>(size));
    if (!ifs.read(bytes.data(), size)) throw std::runtime_error("Failed to read mesh pack: " + path);
    const auto t_read1 = Clock::now();
    if (out_read_ms) {
        *out_read_ms = std::chrono::duration<double, std::milli>(t_read1 - t_read0).count();
    }
    if (is_cancelled(cancel_flag)) throw std::runtime_error("Map load cancelled");

    const auto t_dec0 = Clock::now();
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
    if (version != 1 && version != 2 && version != 3) {
        throw std::runtime_error("Unsupported mesh pack version: " + std::to_string(version));
    }

    const std::size_t header_size = (version == 3) ? 140u : ((version == 2) ? 56u : 52u);
    if (bytes.size() < header_size) throw std::runtime_error("Mesh pack header truncated: " + path);

    MeshPack pack;
    pack.version = version;
    pack.file_bytes = bytes.size();
    const std::uint32_t count = read_u32(8);
    pack.rear[0] = read_f32(12); pack.rear[1] = read_f32(16); pack.rear[2] = read_f32(20);
    pack.front[0] = read_f32(24); pack.front[1] = read_f32(28); pack.front[2] = read_f32(32);
    pack.pivot[0] = read_f32(36); pack.pivot[1] = read_f32(40); pack.pivot[2] = read_f32(44);
    pack.tyre_radius = read_f32(48);

    const std::uint32_t lamp_count = (version >= 2) ? read_u32(52) : 0u;
    if (version >= 3) {
        pack.map_id = read_fixed_cstr(bytes.data() + 56, 32);
        pack.map_revision = read_fixed_cstr(bytes.data() + 88, 32);
        pack.bounds[0] = read_f32(120);
        pack.bounds[1] = read_f32(124);
        pack.bounds[2] = read_f32(128);
        pack.bounds[3] = read_f32(132);
        pack.crc32 = read_u32(136);

        // CRC32 over header [0..135] + payload [140..EOF]
        std::uint32_t c = crc32_update(0xFFFFFFFFu, bytes.data(), 136u);
        c = crc32_update(c, bytes.data() + 140u, bytes.size() - 140u) ^ 0xFFFFFFFFu;
        if (c != pack.crc32) {
            throw std::runtime_error("Mesh pack CRC32 mismatch: " + path);
        }
    }
    if (is_cancelled(cancel_flag)) throw std::runtime_error("Map load cancelled");

    const std::size_t table_bytes = static_cast<std::size_t>(count) * 64u;
    const std::size_t lamp_bytes = static_cast<std::size_t>(lamp_count) * 12u;
    if (header_size > bytes.size() || table_bytes > bytes.size() - header_size) {
        throw std::runtime_error("Mesh pack submesh table out of bounds: " + path);
    }
    const std::size_t table_end = header_size + table_bytes;
    if (lamp_bytes > bytes.size() - table_end) {
        throw std::runtime_error("Mesh pack lamp table out of bounds: " + path);
    }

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
        if (v_off > bytes.size() || v_bytes > bytes.size() - static_cast<std::size_t>(v_off) ||
            i_off > bytes.size() || i_bytes > bytes.size() - static_cast<std::size_t>(i_off)) {
            throw std::runtime_error("Mesh pack buffer out of bounds for submesh: " + sm.name);
        }

        sm.vertices.resize(static_cast<std::size_t>(sm.vertex_count) * 11u);
        std::memcpy(sm.vertices.data(), bytes.data() + v_off, v_bytes);
        sm.indices.resize(sm.index_count);
        std::memcpy(sm.indices.data(), bytes.data() + i_off, i_bytes);

        for (std::uint32_t idx : sm.indices) {
            if (idx >= sm.vertex_count) {
                throw std::runtime_error("Mesh pack index out of range in submesh: " + sm.name);
            }
        }

        if (build_chunks && should_chunk_submesh(sm)) {
            prepare_mesh_chunks(sm, 48.0);
        }
        pack.submeshes.push_back(std::move(sm));
    }

    pack.lamp_sites.reserve(lamp_count);
    for (std::uint32_t i = 0; i < lamp_count; ++i) {
        const std::size_t loff = table_end + static_cast<std::size_t>(i) * 12u;
        pack.lamp_sites.push_back({read_f32(loff), read_f32(loff + 4), read_f32(loff + 8)});
    }

    const auto t_dec1 = Clock::now();
    if (out_decode_ms) {
        *out_decode_ms = std::chrono::duration<double, std::milli>(t_dec1 - t_dec0).count();
    }
    return pack;
}

} // namespace forzero
