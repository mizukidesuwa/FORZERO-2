#include "render/mesh_pack.hpp"

#include <cstring>
#include <fstream>
#include <stdexcept>

namespace forzero {

const SubmeshData* MeshPack::find(const std::string& name) const {
    for (const auto& s : submeshes) {
        if (s.name == name) return &s;
    }
    return nullptr;
}

MeshPack load_mesh_pack(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Failed to open mesh pack: " + path);
    const std::streamsize size = ifs.tellg();
    if (size < 52) throw std::runtime_error("Mesh pack truncated: " + path);
    ifs.seekg(0, std::ios::beg);

    std::vector<char> bytes(static_cast<std::size_t>(size));
    if (!ifs.read(bytes.data(), size)) throw std::runtime_error("Failed to read mesh pack: " + path);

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
    if (version != 1 && version != 2) throw std::runtime_error("Unsupported mesh pack version");
    const std::uint32_t count = read_u32(8);

    MeshPack pack;
    pack.rear[0] = read_f32(12); pack.rear[1] = read_f32(16); pack.rear[2] = read_f32(20);
    pack.front[0] = read_f32(24); pack.front[1] = read_f32(28); pack.front[2] = read_f32(32);
    pack.pivot[0] = read_f32(36); pack.pivot[1] = read_f32(40); pack.pivot[2] = read_f32(44);
    pack.tyre_radius = read_f32(48);

    const std::size_t header_size = (version >= 2) ? 56u : 52u;
    if (bytes.size() < header_size) throw std::runtime_error("Mesh pack header truncated");
    const std::uint32_t lamp_count = (version >= 2) ? read_u32(52) : 0u;

    const std::size_t table_end = header_size + static_cast<std::size_t>(count) * 64u;
    const std::size_t lamp_end = table_end + static_cast<std::size_t>(lamp_count) * 12u;
    if (lamp_end > bytes.size()) throw std::runtime_error("Mesh pack table out of bounds");

    pack.submeshes.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::size_t base = header_size + static_cast<std::size_t>(i) * 64u;
        char name_buf[33] = {};
        std::memcpy(name_buf, bytes.data() + base, 32);

        SubmeshData sm;
        sm.name = name_buf;
        sm.material_id = read_u32(base + 32);
        sm.vertex_count = read_u32(base + 36);
        sm.index_count = read_u32(base + 40);
        const std::uint64_t v_off = read_u64(base + 48);
        const std::uint64_t i_off = read_u64(base + 56);

        const std::size_t v_bytes = static_cast<std::size_t>(sm.vertex_count) * 11 * sizeof(float);
        const std::size_t i_bytes = static_cast<std::size_t>(sm.index_count) * sizeof(std::uint32_t);
        if (v_off + v_bytes > bytes.size() || i_off + i_bytes > bytes.size()) {
            throw std::runtime_error("Mesh pack buffer out of bounds for submesh: " + sm.name);
        }

        sm.vertices.resize(static_cast<std::size_t>(sm.vertex_count) * 11);
        std::memcpy(sm.vertices.data(), bytes.data() + v_off, v_bytes);
        sm.indices.resize(sm.index_count);
        std::memcpy(sm.indices.data(), bytes.data() + i_off, i_bytes);
        pack.submeshes.push_back(std::move(sm));
    }

    pack.lamp_sites.reserve(lamp_count);
    for (std::uint32_t i = 0; i < lamp_count; ++i) {
        const std::size_t loff = table_end + static_cast<std::size_t>(i) * 12u;
        pack.lamp_sites.push_back({read_f32(loff), read_f32(loff + 4), read_f32(loff + 8)});
    }

    return pack;
}

} // namespace forzero
