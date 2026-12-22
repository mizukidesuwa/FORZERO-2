#include "render/map_extras.hpp"

#include "core/crc32.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace forzero {

namespace {

std::string read_fixed_str(const char* src, std::size_t max_len) {
    std::size_t n = 0;
    while (n < max_len && src[n] != '\0') ++n;
    return std::string(src, n);
}

bool read_all_if_exists(const std::string& path, std::vector<char>& out) {
    if (!std::filesystem::exists(path)) return false;
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return false;
    const std::streamsize sz = ifs.tellg();
    if (sz <= 0) return false;
    ifs.seekg(0, std::ios::beg);
    out.resize(static_cast<std::size_t>(sz));
    return static_cast<bool>(ifs.read(out.data(), sz));
}

} // namespace

PropPack load_prop_pack(const std::string& path) {
    PropPack pack;
    std::vector<char> bytes;
    if (!read_all_if_exists(path, bytes)) return pack;
    if (bytes.size() < 16u) throw std::runtime_error("FZPR header truncated: " + path);
    if (std::memcmp(bytes.data(), "FZPR", 4) != 0) throw std::runtime_error("Invalid FZPR magic: " + path);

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
    if (version != 1u) throw std::runtime_error("Unsupported FZPR version: " + std::to_string(version));
    const std::uint32_t expected_crc = read_u32(8);
    const std::uint32_t actual_crc = crc32_bytes(bytes.data() + 12u, bytes.size() - 12u);
    if (actual_crc != expected_crc) throw std::runtime_error("FZPR CRC32 mismatch: " + path);

    const std::uint32_t proto_count = read_u32(12);
    constexpr std::size_t kEntrySize = 112u; // 32 + 4 + 12 + 20 + 40 + 4 pad = 112
    if (16u + static_cast<std::size_t>(proto_count) * kEntrySize > bytes.size()) {
        throw std::runtime_error("FZPR table truncated: " + path);
    }

    pack.prototypes.reserve(proto_count);
    for (std::uint32_t i = 0; i < proto_count; ++i) {
        const std::size_t base = 16u + static_cast<std::size_t>(i) * kEntrySize;
        PropPrototypeData p;
        p.name = read_fixed_str(bytes.data() + base, 32);
        p.flags = read_u32(base + 32);
        p.radius = read_f32(base + 36);
        p.bottom = read_f32(base + 40);
        p.top = read_f32(base + 44);
        const std::uint32_t v_count = read_u32(base + 48);
        const std::uint32_t i_count = read_u32(base + 52);
        const std::uint32_t fv_count = read_u32(base + 56);
        const std::uint32_t fi_count = read_u32(base + 60);
        const std::uint32_t inst_count = read_u32(base + 64);
        // base + 68 is u32 reserved pad
        const std::uint64_t v_off = read_u64(base + 72);
        const std::uint64_t i_off = read_u64(base + 80);
        const std::uint64_t fv_off = read_u64(base + 88);
        const std::uint64_t fi_off = read_u64(base + 96);
        const std::uint64_t inst_off = read_u64(base + 104);

        auto copy_slice = [&](std::uint64_t off, std::size_t byte_len, void* dst) {
            if (byte_len == 0u) return;
            if (off > bytes.size() || byte_len > bytes.size() - static_cast<std::size_t>(off)) {
                throw std::runtime_error("FZPR slice out of bounds in proto: " + p.name);
            }
            std::memcpy(dst, bytes.data() + off, byte_len);
        };

        p.vertices.resize(static_cast<std::size_t>(v_count) * 11u);
        p.indices.resize(i_count);
        p.far_vertices.resize(static_cast<std::size_t>(fv_count) * 11u);
        p.far_indices.resize(fi_count);
        p.instances.resize(inst_count);

        copy_slice(v_off, p.vertices.size() * sizeof(float), p.vertices.data());
        copy_slice(i_off, p.indices.size() * sizeof(std::uint32_t), p.indices.data());
        copy_slice(fv_off, p.far_vertices.size() * sizeof(float), p.far_vertices.data());
        copy_slice(fi_off, p.far_indices.size() * sizeof(std::uint32_t), p.far_indices.data());
        copy_slice(inst_off, p.instances.size() * sizeof(PropInstanceData), p.instances.data());

        if (v_count > 0u && i_count > 0u && inst_count > 0u) {
            pack.prototypes.push_back(std::move(p));
        }
    }
    return pack;
}

SignPack load_sign_pack(const std::string& path) {
    SignPack pack;
    std::vector<char> bytes;
    if (!read_all_if_exists(path, bytes)) return pack;
    if (bytes.size() < 16u) throw std::runtime_error("FZSG header truncated: " + path);
    if (std::memcmp(bytes.data(), "FZSG", 4) != 0) throw std::runtime_error("Invalid FZSG magic: " + path);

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

    const std::uint32_t version = read_u32(4);
    if (version != 1u) throw std::runtime_error("Unsupported FZSG version: " + std::to_string(version));
    const std::uint32_t expected_crc = read_u32(8);
    const std::uint32_t actual_crc = crc32_bytes(bytes.data() + 12u, bytes.size() - 12u);
    if (actual_crc != expected_crc) throw std::runtime_error("FZSG CRC32 mismatch: " + path);

    const std::uint32_t group_count = read_u32(12);
    constexpr std::size_t kEntrySize = 48u; // 6 * u32 + 3 * u64 = 48
    if (16u + static_cast<std::size_t>(group_count) * kEntrySize > bytes.size()) {
        throw std::runtime_error("FZSG table truncated: " + path);
    }

    pack.groups.reserve(group_count);
    for (std::uint32_t i = 0; i < group_count; ++i) {
        const std::size_t base = 16u + static_cast<std::size_t>(i) * kEntrySize;
        SignGroupData g;
        g.width = read_u32(base + 0);
        g.height = read_u32(base + 4);
        g.layer_count = read_u32(base + 8);
        g.is_mask = (read_u32(base + 12) != 0u);
        const std::uint32_t v_count = read_u32(base + 16);
        const std::uint32_t i_count = read_u32(base + 20);
        const std::uint64_t pix_off = read_u64(base + 24);
        const std::uint64_t v_off = read_u64(base + 32);
        const std::uint64_t i_off = read_u64(base + 40);

        const std::size_t bpp = g.is_mask ? 1u : 4u;
        const std::size_t pix_bytes = static_cast<std::size_t>(g.width) * g.height * g.layer_count * bpp;
        const std::size_t v_bytes = static_cast<std::size_t>(v_count) * 15u * sizeof(float);
        const std::size_t i_bytes = static_cast<std::size_t>(i_count) * sizeof(std::uint32_t);

        auto copy_slice = [&](std::uint64_t off, std::size_t byte_len, void* dst) {
            if (byte_len == 0u) return;
            if (off > bytes.size() || byte_len > bytes.size() - static_cast<std::size_t>(off)) {
                throw std::runtime_error("FZSG slice out of bounds in group " + std::to_string(i));
            }
            std::memcpy(dst, bytes.data() + off, byte_len);
        };

        g.pixels.resize(pix_bytes);
        g.vertices.resize(static_cast<std::size_t>(v_count) * 15u);
        g.indices.resize(i_count);
        copy_slice(pix_off, pix_bytes, g.pixels.data());
        copy_slice(v_off, v_bytes, g.vertices.data());
        copy_slice(i_off, i_bytes, g.indices.data());

        if (g.width > 0u && g.height > 0u && g.layer_count > 0u && i_count > 0u) {
            pack.groups.push_back(std::move(g));
        }
    }
    return pack;
}

} // namespace forzero
