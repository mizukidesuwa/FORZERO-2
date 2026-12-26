#include "bench_stats.hpp"
#include "glb_backend.hpp"
#include "json_escape.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace forzero_lab {

namespace {

constexpr char kBaselineMagic[8] = {'F', 'Z', 'G', 'L', 'B', 'R', 'E', 'F'};
constexpr std::uint32_t kBaselineVersion = 1u;

void append_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    const std::size_t pos = out.size();
    out.resize(pos + 4);
    std::memcpy(out.data() + pos, &v, 4);
}

void append_f32(std::vector<std::uint8_t>& out, float v) {
    const std::size_t pos = out.size();
    out.resize(pos + 4);
    std::memcpy(out.data() + pos, &v, 4);
}

void append_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    const std::size_t pos = out.size();
    out.resize(pos + 2);
    std::memcpy(out.data() + pos, &v, 2);
}

std::vector<std::uint8_t> build_glb(
    const std::string& json_raw,
    const std::vector<std::uint8_t>& bin_raw,
    bool include_bin = true) {
    std::string json = json_raw;
    while (json.size() % 4 != 0) json.push_back(' ');
    std::vector<std::uint8_t> bin = bin_raw;
    while (bin.size() % 4 != 0) bin.push_back(0);

    std::uint32_t total = 12u + 8u + static_cast<std::uint32_t>(json.size());
    if (include_bin && !bin.empty()) {
        total += 8u + static_cast<std::uint32_t>(bin.size());
    }

    std::vector<std::uint8_t> out;
    out.reserve(total);
    append_u32(out, 0x46546C67u);
    append_u32(out, 2u);
    append_u32(out, total);

    append_u32(out, static_cast<std::uint32_t>(json.size()));
    append_u32(out, 0x4E4F534Au);
    out.insert(out.end(), json.begin(), json.end());

    if (include_bin && !bin.empty()) {
        append_u32(out, static_cast<std::uint32_t>(bin.size()));
        append_u32(out, 0x004E4942u);
        out.insert(out.end(), bin.begin(), bin.end());
    }
    return out;
}

void write_bytes(const fs::path& p, const std::vector<std::uint8_t>& bytes) {
    fs::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    if (!ofs) throw std::runtime_error("Cannot write sample: " + p.string());
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// Minimal standalone FIPS 180-4 SHA-256 for baseline integrity verification.
std::string sha256_impl(std::span<const std::uint8_t> data) {
    static constexpr std::array<std::uint32_t, 64> K = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };
    auto rotr = [](std::uint32_t x, std::uint32_t n) { return (x >> n) | (x << (32u - n)); };
    std::array<std::uint32_t, 8> h = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };

    const std::uint64_t bit_len = static_cast<std::uint64_t>(data.size()) * 8u;
    std::vector<std::uint8_t> msg(data.begin(), data.end());
    msg.push_back(0x80u);
    while ((msg.size() % 64u) != 56u) msg.push_back(0u);
    for (int i = 7; i >= 0; --i) {
        msg.push_back(static_cast<std::uint8_t>((bit_len >> (i * 8)) & 0xffu));
    }

    for (std::size_t off = 0; off < msg.size(); off += 64u) {
        std::uint32_t w[64]{};
        for (int i = 0; i < 16; ++i) {
            const std::size_t p = off + static_cast<std::size_t>(i) * 4u;
            w[i] = (std::uint32_t(msg[p]) << 24) | (std::uint32_t(msg[p + 1]) << 16) |
                   (std::uint32_t(msg[p + 2]) << 8) | std::uint32_t(msg[p + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        std::uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ ((~e) & g);
            const std::uint32_t temp1 = hh + S1 + ch + K[static_cast<std::size_t>(i)] + w[i];
            const std::uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = S0 + maj;
            hh = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    std::string hex;
    hex.resize(64);
    for (int i = 0; i < 8; ++i) {
        std::snprintf(hex.data() + i * 8, 9, "%08x", h[static_cast<std::size_t>(i)]);
    }
    return hex;
}

template <typename T>
void bin_write(std::ostream& os, const T& v) {
    os.write(reinterpret_cast<const char*>(&v), sizeof(T));
}

template <typename T>
void bin_read(std::istream& is, T& v) {
    if (!is.read(reinterpret_cast<char*>(&v), sizeof(T))) {
        throw std::runtime_error("Truncated GLB baseline file");
    }
}

void write_str(std::ostream& os, const std::string& s) {
    const std::uint32_t len = static_cast<std::uint32_t>(s.size());
    bin_write(os, len);
    if (len > 0) os.write(s.data(), static_cast<std::streamsize>(len));
}

std::string read_str(std::istream& is) {
    std::uint32_t len = 0;
    bin_read(is, len);
    if (len > 16u * 1024u * 1024u) throw std::runtime_error("Invalid string length in GLB baseline");
    std::string s(len, '\0');
    if (len > 0 && !is.read(s.data(), static_cast<std::streamsize>(len))) {
        throw std::runtime_error("Truncated string in GLB baseline");
    }
    return s;
}

void write_record(std::ostream& os, const GlbRecord& r) {
    write_str(os, r.name);
    write_str(os, r.category);
    write_str(os, r.sample_sha256);
    bin_write(os, r.byte_size);
    bin_write(os, r.uniform_scale);
    const std::uint8_t flags = (r.expected_accept ? 1u : 0u) | (r.actual_accept ? 2u : 0u);
    bin_write(os, flags);
    write_str(os, r.error);
    if (!r.actual_accept) return;

    write_str(os, r.model.path);
    bin_write(os, r.model.bounds_min.x);
    bin_write(os, r.model.bounds_min.y);
    bin_write(os, r.model.bounds_min.z);
    bin_write(os, r.model.bounds_max.x);
    bin_write(os, r.model.bounds_max.y);
    bin_write(os, r.model.bounds_max.z);
    const std::uint32_t sm_count = static_cast<std::uint32_t>(r.model.submeshes.size());
    bin_write(os, sm_count);
    for (const auto& sm : r.model.submeshes) {
        write_str(os, sm.name);
        bin_write(os, sm.roughness);
        bin_write(os, sm.metallic);
        const std::uint32_t vcount = static_cast<std::uint32_t>(sm.vertices.size());
        const std::uint32_t icount = static_cast<std::uint32_t>(sm.indices.size());
        bin_write(os, vcount);
        bin_write(os, icount);
        if (vcount > 0) os.write(reinterpret_cast<const char*>(sm.vertices.data()), static_cast<std::streamsize>(vcount * sizeof(float)));
        if (icount > 0) os.write(reinterpret_cast<const char*>(sm.indices.data()), static_cast<std::streamsize>(icount * sizeof(std::uint32_t)));
    }
}

GlbRecord read_record(std::istream& is) {
    GlbRecord r;
    r.name = read_str(is);
    r.category = read_str(is);
    r.sample_sha256 = read_str(is);
    bin_read(is, r.byte_size);
    bin_read(is, r.uniform_scale);
    std::uint8_t flags = 0;
    bin_read(is, flags);
    r.expected_accept = (flags & 1u) != 0u;
    r.actual_accept = (flags & 2u) != 0u;
    r.error = read_str(is);
    if (!r.actual_accept) return r;

    r.model.path = read_str(is);
    bin_read(is, r.model.bounds_min.x);
    bin_read(is, r.model.bounds_min.y);
    bin_read(is, r.model.bounds_min.z);
    bin_read(is, r.model.bounds_max.x);
    bin_read(is, r.model.bounds_max.y);
    bin_read(is, r.model.bounds_max.z);
    std::uint32_t sm_count = 0;
    bin_read(is, sm_count);
    if (sm_count > 4096u) throw std::runtime_error("Invalid submesh count in GLB baseline");
    r.model.submeshes.resize(sm_count);
    for (auto& sm : r.model.submeshes) {
        sm.name = read_str(is);
        bin_read(is, sm.roughness);
        bin_read(is, sm.metallic);
        std::uint32_t vcount = 0, icount = 0;
        bin_read(is, vcount);
        bin_read(is, icount);
        if (vcount > 64u * 1024u * 1024u || icount > 64u * 1024u * 1024u) {
            throw std::runtime_error("Invalid buffer count in GLB baseline");
        }
        sm.vertices.resize(vcount);
        sm.indices.resize(icount);
        if (vcount > 0 && !is.read(reinterpret_cast<char*>(sm.vertices.data()), static_cast<std::streamsize>(vcount * sizeof(float)))) {
            throw std::runtime_error("Truncated vertices in GLB baseline");
        }
        if (icount > 0 && !is.read(reinterpret_cast<char*>(sm.indices.data()), static_cast<std::streamsize>(icount * sizeof(std::uint32_t)))) {
            throw std::runtime_error("Truncated indices in GLB baseline");
        }
    }
    return r;
}

} // namespace

std::string sha256_hex(std::span<const std::uint8_t> bytes) {
    return sha256_impl(bytes);
}

std::string sha256_file_hex(const fs::path& path) {
    return sha256_impl(read_file_bytes(path));
}

std::vector<std::uint8_t> read_file_bytes(const fs::path& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Cannot open file: " + path.string());
    const auto sz = ifs.tellg();
    if (sz < 0) throw std::runtime_error("Cannot stat file: " + path.string());
    ifs.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz));
    if (sz > 0 && !ifs.read(reinterpret_cast<char*>(bytes.data()), sz)) {
        throw std::runtime_error("Cannot read file: " + path.string());
    }
    return bytes;
}

std::string json_escape(const std::string& s) {
    return json_escape_content(s);
}

std::string compiler_id_string() {
#if defined(__clang__)
    return std::string("Clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("GCC ") + __VERSION__;
#elif defined(_MSC_VER)
    return "MSVC " + std::to_string(_MSC_VER);
#else
    return "unknown";
#endif
}

std::size_t model_geom_bytes(const forzero::ExternalModel& model) {
    std::size_t total = 0;
    for (const auto& sm : model.submeshes) {
        total += sm.vertices.size() * sizeof(float) + sm.indices.size() * sizeof(std::uint32_t);
    }
    return total;
}

std::vector<GlbSample> generate_glb_samples(const fs::path& repo_root, const fs::path& out_dir) {
    std::vector<GlbSample> samples;
    auto add_real = [&](const std::string& name, const std::string& rel) {
        fs::path p = repo_root / rel;
        if (fs::is_regular_file(p)) {
            samples.push_back({name, "real_repo", p, true, true, true});
        }
    };
    add_real("dam-roadblock.glb", "assets/external/dam-roadblock.glb");
    add_real("quaternius-bench.glb", "tools/map-kit/lab/art/quaternius-bench.glb");
    add_real("courtyard.glb", "tools/map-kit/lab/art/dist/courtyard.glb");
    add_real("courtyard-far.glb", "tools/map-kit/lab/art/dist/courtyard-far.glb");

    auto add_syn = [&](const std::string& name, const std::string& cat, const std::vector<std::uint8_t>& bytes, bool accept, bool bench = false) {
        fs::path p = out_dir / name;
        write_bytes(p, bytes);
        samples.push_back({name, cat, p, accept, false, bench});
    };

    const float tri_pos[9] = {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.5f};
    const float tri_norm[9] = {0.f, -0.4472136f, 0.8944272f, 0.f, -0.4472136f, 0.8944272f, 0.f, -0.4472136f, 0.8944272f};

    // 1. valid_trs_hierarchy.glb
    {
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        for (float v : tri_norm) append_f32(bin, v);
        append_u16(bin, 0); append_u16(bin, 1); append_u16(bin, 2);
        bin.resize(80, 0);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":80}],
            "bufferViews":[
                {"buffer":0,"byteOffset":0,"byteLength":36},
                {"buffer":0,"byteOffset":36,"byteLength":36},
                {"buffer":0,"byteOffset":72,"byteLength":6}
            ],
            "accessors":[
                {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]},
                {"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
                {"bufferView":2,"componentType":5123,"count":3,"type":"SCALAR"}
            ],
            "materials":[{"name":"Paint","pbrMetallicRoughness":{"baseColorFactor":[0.2,0.5,0.9,1.0],"metallicFactor":0.3,"roughnessFactor":0.4}}],
            "meshes":[{"name":"Tri","primitives":[{"attributes":{"POSITION":0,"NORMAL":1},"indices":2,"material":0}]}],
            "nodes":[
                {"name":"Parent","translation":[2.0,1.0,-3.0],"rotation":[0.0,0.70710678,0.0,0.70710678],"scale":[2.0,0.5,1.0],"children":[1]},
                {"name":"Child","matrix":[1,0,0,0, 0,2,0,0, 0,0,0.5,0, 0.5,1.0,-0.25,1],"mesh":0}
            ],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("valid_trs_hierarchy.glb", "synthetic_valid", build_glb(j, bin), true);
    }

    // 2. valid_multi_prim_materials.glb + valid_escaped_labels.glb + valid_unescaped_utf8_labels.glb
    {
        std::vector<std::uint8_t> bin;
        const float p0[3][3] = {{0,0,0},{1,0,0},{0,1,0}};
        const float n0[3][3] = {{0,0,1},{0,0,1},{0,0,1}};
        const std::uint16_t uv0[3][2] = {{0,0},{65535,0},{0,65535}};
        const std::uint8_t c0[3][4] = {{255,0,0,255},{0,255,0,255},{0,0,255,255}};
        for (int i = 0; i < 3; ++i) {
            append_f32(bin, p0[i][0]); append_f32(bin, p0[i][1]); append_f32(bin, p0[i][2]);
            append_f32(bin, n0[i][0]); append_f32(bin, n0[i][1]); append_f32(bin, n0[i][2]);
            append_u16(bin, uv0[i][0]); append_u16(bin, uv0[i][1]);
            bin.push_back(c0[i][0]); bin.push_back(c0[i][1]); bin.push_back(c0[i][2]); bin.push_back(c0[i][3]);
        }
        bin.push_back(0); bin.push_back(1); bin.push_back(2); bin.push_back(0);
        append_u32(bin, 0); append_u32(bin, 1); append_u32(bin, 2);
        const float c1[9] = {1.f,0.5f,0.2f, 0.3f,0.8f,0.1f, 0.9f,0.9f,0.9f};
        for (float v : c1) append_f32(bin, v);
        bin.push_back(0); bin.push_back(128); bin.push_back(255); bin.push_back(0); bin.push_back(128); bin.push_back(255);
        bin.resize(156, 0);
        const float p3[9] = {2.f,0.f,0.f, 3.f,0.f,0.f, 2.5f,1.f,0.f};
        for (float v : p3) append_f32(bin, v);

        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":192}],
            "bufferViews":[
                {"buffer":0,"byteOffset":0,"byteLength":96,"byteStride":32},
                {"buffer":0,"byteOffset":96,"byteLength":3},
                {"buffer":0,"byteOffset":100,"byteLength":12},
                {"buffer":0,"byteOffset":112,"byteLength":36},
                {"buffer":0,"byteOffset":148,"byteLength":6},
                {"buffer":0,"byteOffset":156,"byteLength":36}
            ],
            "accessors":[
                {"bufferView":0,"byteOffset":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
                {"bufferView":0,"byteOffset":12,"componentType":5126,"count":3,"type":"VEC3"},
                {"bufferView":0,"byteOffset":24,"componentType":5123,"normalized":true,"count":3,"type":"VEC2"},
                {"bufferView":0,"byteOffset":28,"componentType":5121,"normalized":true,"count":3,"type":"VEC4"},
                {"bufferView":1,"componentType":5121,"count":3,"type":"SCALAR"},
                {"bufferView":2,"componentType":5125,"count":3,"type":"SCALAR"},
                {"bufferView":3,"componentType":5126,"count":3,"type":"VEC3"},
                {"bufferView":4,"componentType":5121,"normalized":true,"count":3,"type":"VEC2"},
                {"bufferView":5,"componentType":5126,"count":3,"type":"VEC3","min":[2,0,0],"max":[3,1,0]}
            ],
            "materials":[
                {"name":"InterleavedMat","pbrMetallicRoughness":{"baseColorFactor":[0.8,0.7,0.6,1.0],"metallicFactor":0.9,"roughnessFactor":0.02}},
                {"name":"DefaultPbr","pbrMetallicRoughness":{}}
            ],
            "meshes":[{"name":"MultiPrim","primitives":[
                {"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2,"COLOR_0":3},"indices":4,"material":0},
                {"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":7,"COLOR_0":6},"indices":5,"material":1},
                {"attributes":{"POSITION":8},"mode":4}
            ]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("valid_multi_prim_materials.glb", "synthetic_valid", build_glb(j, bin), true);

        auto escaped = j;
        escaped.replace(escaped.find("MultiPrim"), sizeof("MultiPrim") - 1, R"(\u5e7f\u5de5)");
        escaped.replace(escaped.find("InterleavedMat"), sizeof("InterleavedMat") - 1, R"(\u53cd\u5149\u5e26)");
        escaped.replace(escaped.find("DefaultPbr"), sizeof("DefaultPbr") - 1, R"(\ud83d\udeb2\"\\u0041)");
        add_syn("valid_escaped_labels.glb", "synthetic_valid", build_glb(escaped, bin), true);

        // 29th sample: raw unescaped UTF-8 Chinese + emoji + escaped quote + literal backslash.
        auto raw_utf8 = j;
        raw_utf8.replace(raw_utf8.find("MultiPrim"), sizeof("MultiPrim") - 1, "\xE5\xB9\xBF\xE5\xB7\xA5"); // 广工
        raw_utf8.replace(raw_utf8.find("InterleavedMat"), sizeof("InterleavedMat") - 1, "\xE5\x8F\x8D\xE5\x85\x89\xE5\xB8\xA6"); // 反光带
        raw_utf8.replace(raw_utf8.find("DefaultPbr"), sizeof("DefaultPbr") - 1, "\xE8\x87\xAA\xE8\xA1\x8C\xE8\xBD\xA6\xF0\x9F\x9A\xB2\\\"\\\\u0041"); // 自行车🚲\"\\u0041
        add_syn("valid_unescaped_utf8_labels.glb", "synthetic_valid", build_glb(raw_utf8, bin), true);
    }

    // 3. valid_no_normals.glb
    {
        std::vector<std::uint8_t> bin;
        const float qpos[12] = {0,0,0, 2,0,0, 2,0,2, 0,0,2};
        for (float v : qpos) append_f32(bin, v);
        const std::uint16_t idx[6] = {0, 2, 1, 0, 3, 2};
        for (std::uint16_t i : idx) append_u16(bin, i);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":60}],
            "bufferViews":[
                {"buffer":0,"byteOffset":0,"byteLength":48},
                {"buffer":0,"byteOffset":48,"byteLength":12}
            ],
            "accessors":[
                {"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[0,0,0],"max":[2,0,2]},
                {"bufferView":1,"componentType":5123,"count":6,"type":"SCALAR"}
            ],
            "meshes":[{"name":"FlatQuad","primitives":[{"attributes":{"POSITION":0},"indices":1}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("valid_no_normals.glb", "synthetic_valid", build_glb(j, bin), true);
    }

    // 4. valid_no_scenes_fallback.glb
    {
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":36}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]}],
            "meshes":[{"name":"OrphanMesh","primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"children":[1]},{"mesh":0,"translation":[0,0.5,0]}]
        })";
        add_syn("valid_no_scenes_fallback.glb", "synthetic_valid", build_glb(j, bin), true);
    }

    // 5. valid_non_triangle_skipped.glb
    {
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":36}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]}],
            "meshes":[{"name":"MixedMode","primitives":[
                {"attributes":{"POSITION":0},"mode":1},
                {"attributes":{"POSITION":0},"mode":4}
            ]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("valid_non_triangle_skipped.glb", "synthetic_valid", build_glb(j, bin), true);
    }

    // 6. valid_stress_sphere_6k.glb
    {
        const int segs = 100;
        const int rings = 30;
        std::vector<std::uint8_t> bin;
        std::vector<std::uint32_t> indices;
        float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f, min_z = 1e9f, max_z = -1e9f;
        const std::uint32_t vcount = static_cast<std::uint32_t>((rings + 1) * (segs + 1));
        std::vector<float> pos; pos.reserve(vcount * 3);
        std::vector<float> nrm; nrm.reserve(vcount * 3);
        for (int r = 0; r <= rings; ++r) {
            const float phi = static_cast<float>(r) / rings * 3.14159265f;
            for (int s = 0; s <= segs; ++s) {
                const float th = static_cast<float>(s) / segs * 6.2831853f;
                const float nx = std::sin(phi) * std::cos(th);
                const float ny = std::cos(phi);
                const float nz = std::sin(phi) * std::sin(th);
                pos.push_back(nx); pos.push_back(ny); pos.push_back(nz);
                nrm.push_back(nx); nrm.push_back(ny); nrm.push_back(nz);
                min_x = std::min(min_x, nx); max_x = std::max(max_x, nx);
                min_y = std::min(min_y, ny); max_y = std::max(max_y, ny);
                min_z = std::min(min_z, nz); max_z = std::max(max_z, nz);
            }
        }
        for (int r = 0; r < rings; ++r) {
            for (int s = 0; s < segs; ++s) {
                const std::uint32_t a = static_cast<std::uint32_t>(r * (segs + 1) + s);
                const std::uint32_t b = a + static_cast<std::uint32_t>(segs + 1);
                indices.push_back(a); indices.push_back(b); indices.push_back(a + 1);
                indices.push_back(a + 1); indices.push_back(b); indices.push_back(b + 1);
            }
        }
        const std::size_t pos_bytes = pos.size() * 4;
        const std::size_t nrm_bytes = nrm.size() * 4;
        const std::size_t idx_bytes = indices.size() * 4;
        for (float v : pos) append_f32(bin, v);
        for (float v : nrm) append_f32(bin, v);
        for (std::uint32_t i : indices) append_u32(bin, i);
        std::ostringstream j;
        j << "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":" << bin.size() << "}],"
          << "\"bufferViews\":["
          << "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":" << pos_bytes << "},"
          << "{\"buffer\":0,\"byteOffset\":" << pos_bytes << ",\"byteLength\":" << nrm_bytes << "},"
          << "{\"buffer\":0,\"byteOffset\":" << (pos_bytes + nrm_bytes) << ",\"byteLength\":" << idx_bytes << "}],"
          << "\"accessors\":["
          << "{\"bufferView\":0,\"componentType\":5126,\"count\":" << vcount << ",\"type\":\"VEC3\",\"min\":[" << min_x << "," << min_y << "," << min_z << "],\"max\":[" << max_x << "," << max_y << "," << max_z << "]},"
          << "{\"bufferView\":1,\"componentType\":5126,\"count\":" << vcount << ",\"type\":\"VEC3\"},"
          << "{\"bufferView\":2,\"componentType\":5125,\"count\":" << indices.size() << ",\"type\":\"SCALAR\"}],"
          << "\"materials\":[{\"name\":\"SphereMat\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.7,0.3,0.2,1.0],\"metallicFactor\":0.1,\"roughnessFactor\":0.6}}],"
          << "\"meshes\":[{\"name\":\"StressSphere\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"indices\":2,\"material\":0}]}],"
          << "\"nodes\":[{\"mesh\":0}],\"scene\":0,\"scenes\":[{\"nodes\":[0]}]}";
        add_syn("valid_stress_sphere_6k.glb", "synthetic_valid", build_glb(j.str(), bin), true, true);
    }

    // Invalid / Security / Budget samples
    add_syn("invalid_truncated_header.glb", "synthetic_invalid", {0x67, 0x6C, 0x54, 0x46, 2, 0, 0, 0}, false);
    {
        auto b = build_glb(R"({"asset":{"version":"2.0"}})", {}, false);
        b[0] = 'X';
        add_syn("invalid_bad_magic.glb", "synthetic_invalid", b, false);
    }
    {
        auto b = build_glb(R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36}]})", std::vector<std::uint8_t>(36, 0));
        b.resize(b.size() - 12);
        add_syn("invalid_truncated_chunk.glb", "synthetic_invalid", b, false);
    }
    {
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":36,"uri":"evil.bin"}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_external_uri.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin(36, 0);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_data_uri.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        append_u16(bin, 0); append_u16(bin, 1); append_u16(bin, 99);
        bin.resize(44, 0);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":44}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],
            "accessors":[
                {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]},
                {"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}
            ],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_oob_index.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin(16, 0);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":16}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":64}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_oob_bufferview.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin(36, 0);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":36}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36,"byteStride":8}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_bad_stride_small.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin(1024, 0);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":1024}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":1024,"byteStride":256}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_bad_stride_large.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin(64, 0);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":64}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":4},{"buffer":0,"byteOffset":40,"byteLength":12}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5],
                "sparse":{"count":1,"indices":{"bufferView":1,"componentType":5123},"values":{"bufferView":2}}}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_sparse_accessor.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":36}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"children":[1]},{"children":[0],"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_node_cycle.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        std::ostringstream nodes;
        nodes << "[";
        for (int i = 0; i < 66; ++i) {
            if (i > 0) nodes << ",";
            if (i < 65) nodes << "{\"children\":[" << (i + 1) << "]}";
            else nodes << "{\"mesh\":0}";
        }
        nodes << "]";
        std::string j = "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":36}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36}],\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0.5]}],\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],\"nodes\":" + nodes.str() + ",\"scene\":0,\"scenes\":[{\"nodes\":[0]}]}";
        add_syn("invalid_depth_over_64.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        std::ostringstream prims;
        prims << "[";
        for (int i = 0; i < 1025; ++i) {
            if (i > 0) prims << ",";
            prims << "{\"attributes\":{\"POSITION\":0}}";
        }
        prims << "]";
        std::string j = "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":36}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36}],\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0.5]}],\"meshes\":[{\"primitives\":" + prims.str() + "}],\"nodes\":[{\"mesh\":0}],\"scene\":0,\"scenes\":[{\"nodes\":[0]}]}";
        add_syn("invalid_prim_over_1024.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin;
        const int vcount = 3000;
        for (int i = 0; i < vcount; ++i) {
            append_f32(bin, static_cast<float>(i % 10));
            append_f32(bin, static_cast<float>((i / 10) % 10));
            append_f32(bin, static_cast<float>(i / 100));
        }
        std::ostringstream prims;
        prims << "[";
        for (int i = 0; i < 260; ++i) {
            if (i > 0) prims << ",";
            prims << "{\"attributes\":{\"POSITION\":0}}";
        }
        prims << "]";
        std::ostringstream j;
        j << "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":" << bin.size() << "}],"
          << "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":" << bin.size() << "}],"
          << "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":" << vcount << ",\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[9,9,29]}],"
          << "\"meshes\":[{\"primitives\":" << prims.str() << "}],\"nodes\":[{\"mesh\":0}],\"scene\":0,\"scenes\":[{\"nodes\":[0]}]}";
        add_syn("invalid_geom_over_32mib.glb", "synthetic_invalid", build_glb(j.str(), bin), false);
    }
    {
        std::string pad(2u * 1024 * 1024 + 64, ' ');
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        std::string j = "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":36}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36}],\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0.5]}],\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],\"nodes\":[{\"mesh\":0}],\"scene\":0,\"scenes\":[{\"nodes\":[0]}]}" + pad;
        add_syn("invalid_json_over_2mib.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin;
        append_f32(bin, std::numeric_limits<float>::infinity());
        append_f32(bin, 0.f); append_f32(bin, 0.f);
        append_f32(bin, 1.f); append_f32(bin, 0.f); append_f32(bin, 0.f);
        append_f32(bin, 0.f); append_f32(bin, 1.f); append_f32(bin, 0.f);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":36}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],
            "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_nonfinite_pos.glb", "synthetic_invalid", build_glb(j, bin), false);
    }
    {
        std::vector<std::uint8_t> bin;
        for (float v : tri_pos) append_f32(bin, v);
        append_u16(bin, 0); append_u16(bin, 1); append_u16(bin, 2); append_u16(bin, 0);
        std::string j = R"({
            "asset":{"version":"2.0"},
            "buffers":[{"byteLength":44}],
            "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":8}],
            "accessors":[
                {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0.5]},
                {"bufferView":1,"componentType":5123,"count":4,"type":"SCALAR"}
            ],
            "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],
            "nodes":[{"mesh":0}],
            "scene":0,
            "scenes":[{"nodes":[0]}]
        })";
        add_syn("invalid_non_multiple_of_3_indices.glb", "synthetic_invalid", build_glb(j, bin), false);
    }

    return samples;
}

ModelDiff compare_models(
    const forzero::ExternalModel& a,
    const forzero::ExternalModel& b,
    const char* ref_label,
    const char* actual_label) {
    ModelDiff d;
    if (a.submeshes.size() != b.submeshes.size()) {
        d.ok = false;
        d.first_diff = std::string("submesh count mismatch: ") + ref_label + "=" + std::to_string(a.submeshes.size()) +
                       " " + actual_label + "=" + std::to_string(b.submeshes.size());
        return d;
    }
    auto check_bound = [&](const char* label, double va, double vb) {
        const double diff = std::abs(va - vb);
        d.max_abs_bounds_diff = std::max(d.max_abs_bounds_diff, diff);
        if (diff > kGlbBoundsTol && d.ok) {
            d.ok = false;
            std::ostringstream os;
            os << label << " diff=" << diff << " (" << ref_label << "=" << va << ", " << actual_label << "=" << vb << ")";
            d.first_diff = os.str();
        }
    };
    check_bound("bounds_min.x", a.bounds_min.x, b.bounds_min.x);
    check_bound("bounds_min.y", a.bounds_min.y, b.bounds_min.y);
    check_bound("bounds_min.z", a.bounds_min.z, b.bounds_min.z);
    check_bound("bounds_max.x", a.bounds_max.x, b.bounds_max.x);
    check_bound("bounds_max.y", a.bounds_max.y, b.bounds_max.y);
    check_bound("bounds_max.z", a.bounds_max.z, b.bounds_max.z);
    if (!d.ok) return d;

    for (std::size_t si = 0; si < a.submeshes.size(); ++si) {
        const auto& sa = a.submeshes[si];
        const auto& sb = b.submeshes[si];
        if (sa.name != sb.name) {
            d.ok = false;
            d.first_diff = "submesh[" + std::to_string(si) + "].name " + ref_label + "='" + sa.name + "' " +
                           actual_label + "='" + sb.name + "'";
            return d;
        }
        if (std::abs(sa.roughness - sb.roughness) > kGlbFloatTol || std::abs(sa.metallic - sb.metallic) > kGlbFloatTol) {
            d.ok = false;
            std::ostringstream os;
            os << "submesh[" << si << "] material " << ref_label << "=(" << sa.roughness << "," << sa.metallic
               << ") " << actual_label << "=(" << sb.roughness << "," << sb.metallic << ")";
            d.first_diff = os.str();
            return d;
        }
        if (sa.indices.size() != sb.indices.size() || sa.vertices.size() != sb.vertices.size()) {
            d.ok = false;
            d.first_diff = "submesh[" + std::to_string(si) + "] size mismatch verts=(" +
                           std::to_string(sa.vertices.size()) + " vs " + std::to_string(sb.vertices.size()) +
                           ") idx=(" + std::to_string(sa.indices.size()) + " vs " + std::to_string(sb.indices.size()) + ")";
            return d;
        }
        for (std::size_t ii = 0; ii < sa.indices.size(); ++ii) {
            if (sa.indices[ii] != sb.indices[ii]) {
                d.ok = false;
                d.first_diff = "submesh[" + std::to_string(si) + "].indices[" + std::to_string(ii) + "] " +
                               ref_label + "=" + std::to_string(sa.indices[ii]) + " " +
                               actual_label + "=" + std::to_string(sb.indices[ii]);
                return d;
            }
        }
        for (std::size_t vi = 0; vi < sa.vertices.size(); ++vi) {
            const double diff = std::abs(static_cast<double>(sa.vertices[vi]) - static_cast<double>(sb.vertices[vi]));
            d.max_abs_vertex_diff = std::max(d.max_abs_vertex_diff, diff);
            if (diff > kGlbFloatTol && d.ok) {
                d.ok = false;
                std::ostringstream os;
                os << "submesh[" << si << "].vertices[" << vi << "] (vert " << (vi / 11) << " comp " << (vi % 11)
                   << ") " << ref_label << "=" << sa.vertices[vi] << " " << actual_label << "=" << sb.vertices[vi]
                   << " diff=" << diff;
                d.first_diff = os.str();
                return d;
            }
        }
    }
    return d;
}

BenchStats compute_bench_stats(std::vector<double> samples_ms, std::size_t peak_heap_bytes) {
    const auto stats = summarize_samples_ms(std::move(samples_ms));
    return {stats.median_ms, stats.p95_ms, stats.min_ms, stats.max_ms, peak_heap_bytes};
}

void write_glb_baseline(const fs::path& path, const GlbBaseline& b) {
    fs::create_directories(path.parent_path());
    std::ofstream os(path, std::ios::binary | std::ios::trunc);
    if (!os) throw std::runtime_error("Cannot write baseline: " + path.string());
    os.write(kBaselineMagic, sizeof(kBaselineMagic));
    bin_write(os, kBaselineVersion);
    write_str(os, b.backend);
    write_str(os, b.source_file);
    write_str(os, b.source_sha256);
    write_str(os, b.compiler);
    const std::uint8_t over = b.oversized_16mib_rejected ? 1u : 0u;
    bin_write(os, over);
    bin_write(os, b.cumulative_geom_bytes);
    const std::uint32_t lc = static_cast<std::uint32_t>(b.load_checks.size());
    bin_write(os, lc);
    for (const auto& r : b.load_checks) write_record(os, r);
    const std::uint32_t rc = static_cast<std::uint32_t>(b.records.size());
    bin_write(os, rc);
    for (const auto& r : b.records) write_record(os, r);
    if (!os) throw std::runtime_error("Failed writing baseline: " + path.string());
}

GlbBaseline read_glb_baseline(const fs::path& path) {
    std::ifstream is(path, std::ios::binary);
    if (!is) throw std::runtime_error("Cannot open GLB baseline: " + path.string());
    char magic[8]{};
    if (!is.read(magic, sizeof(magic)) || std::memcmp(magic, kBaselineMagic, sizeof(magic)) != 0) {
        throw std::runtime_error("Invalid GLB baseline magic: " + path.string());
    }
    std::uint32_t ver = 0;
    bin_read(is, ver);
    if (ver != kBaselineVersion) {
        throw std::runtime_error("Unsupported GLB baseline version: " + std::to_string(ver));
    }
    GlbBaseline b;
    b.backend = read_str(is);
    b.source_file = read_str(is);
    b.source_sha256 = read_str(is);
    b.compiler = read_str(is);
    std::uint8_t over = 0;
    bin_read(is, over);
    b.oversized_16mib_rejected = over != 0u;
    bin_read(is, b.cumulative_geom_bytes);
    std::uint32_t lc = 0;
    bin_read(is, lc);
    if (lc > 1024u) throw std::runtime_error("Invalid load_checks count in GLB baseline");
    b.load_checks.reserve(lc);
    for (std::uint32_t i = 0; i < lc; ++i) b.load_checks.push_back(read_record(is));
    std::uint32_t rc = 0;
    bin_read(is, rc);
    if (rc > 4096u) throw std::runtime_error("Invalid record count in GLB baseline");
    b.records.reserve(rc);
    for (std::uint32_t i = 0; i < rc; ++i) b.records.push_back(read_record(is));
    return b;
}

} // namespace forzero_lab
