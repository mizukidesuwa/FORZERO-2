#include "render/gltf_loader.hpp"

#include "core/json.hpp"
#include "render/camera.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <set>

namespace forzero {

namespace {

constexpr std::uint32_t kGlbMagic = 0x46546C67u;      // "glTF"
constexpr std::uint32_t kChunkJson = 0x4E4F534Au;     // "JSON"
constexpr std::uint32_t kChunkBin = 0x004E4942u;      // "BIN\0"

constexpr int kCompByte = 5120;
constexpr int kCompUByte = 5121;
constexpr int kCompShort = 5122;
constexpr int kCompUShort = 5123;
constexpr int kCompUInt = 5125;
constexpr int kCompFloat = 5126;

std::uint32_t read_u32(const std::uint8_t* p) {
    std::uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

std::uint16_t read_u16(const std::uint8_t* p) {
    std::uint16_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

float read_f32(const std::uint8_t* p) {
    float v = 0.0f;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

int type_components(const std::string& t) {
    if (t == "SCALAR") return 1;
    if (t == "VEC2") return 2;
    if (t == "VEC3") return 3;
    if (t == "VEC4") return 4;
    if (t == "MAT4") return 16;
    throw std::runtime_error("Unsupported glTF accessor type: " + t);
}

std::size_t comp_size(int comp_type) {
    switch (comp_type) {
        case kCompByte:
        case kCompUByte: return 1;
        case kCompShort:
        case kCompUShort: return 2;
        case kCompUInt:
        case kCompFloat: return 4;
        default: throw std::runtime_error("Unsupported glTF componentType");
    }
}

struct AccessorView {
    const std::uint8_t* base = nullptr;
    std::size_t count = 0;
    std::size_t stride = 0;
    int component_type = 0;
    int num_components = 0;
    bool normalized = false;
};

AccessorView resolve_accessor(const JsonValue& gltf, const std::vector<std::uint8_t>& bin, int acc_idx) {
    const auto& accessors = gltf.at("accessors").as_array();
    const auto& buffer_views = gltf.at("bufferViews").as_array();
    if (acc_idx < 0 || static_cast<std::size_t>(acc_idx) >= accessors.size()) {
        throw std::runtime_error("Invalid glTF accessor index");
    }
    const auto& acc = accessors[static_cast<std::size_t>(acc_idx)];
    const int bv_idx = acc.at("bufferView").as_int();
    if (bv_idx < 0 || static_cast<std::size_t>(bv_idx) >= buffer_views.size()) {
        throw std::runtime_error("Invalid glTF bufferView index");
    }
    const auto& bv = buffer_views[static_cast<std::size_t>(bv_idx)];

    AccessorView v;
    v.count = static_cast<std::size_t>(acc.at("count").as_int());
    v.component_type = acc.at("componentType").as_int();
    v.num_components = type_components(acc.at("type").as_string());
    v.normalized = acc.has("normalized") ? acc.at("normalized").as_bool() : false;

    const std::size_t elem_bytes = static_cast<std::size_t>(v.num_components) * comp_size(v.component_type);
    const std::size_t bv_offset = bv.has("byteOffset") ? static_cast<std::size_t>(bv.at("byteOffset").as_int()) : 0;
    const std::size_t acc_offset = acc.has("byteOffset") ? static_cast<std::size_t>(acc.at("byteOffset").as_int()) : 0;
    v.stride = bv.has("byteStride") ? static_cast<std::size_t>(bv.at("byteStride").as_int()) : elem_bytes;

    const std::size_t length=bv.at("byteLength").as_int();
    if (bv.at("buffer").as_int()!=0 || acc.has("sparse") || !v.count ||
        bv_offset>bin.size() || length>bin.size()-bv_offset || acc_offset>length ||
        v.stride<elem_bytes || v.stride>252 || elem_bytes>length-acc_offset ||
        v.count-1>(length-acc_offset-elem_bytes)/v.stride)
        throw std::runtime_error("Invalid GLB buffer view or stride");
    v.base = bin.data()+bv_offset+acc_offset;
    return v;
}

float read_component_norm(const std::uint8_t* p, int comp_type) {
    switch (comp_type) {
        case kCompFloat: return read_f32(p);
        case kCompUByte: return static_cast<float>(*p) / 255.0f;
        case kCompUShort: return static_cast<float>(read_u16(p)) / 65535.0f;
        default: throw std::runtime_error("Unsupported glTF attribute component type");
    }
}

std::uint32_t read_index(const AccessorView& idx_view, std::size_t i) {
    const std::uint8_t* p = idx_view.base + i * idx_view.stride;
    switch (idx_view.component_type) {
        case kCompUByte: return static_cast<std::uint32_t>(*p);
        case kCompUShort: return static_cast<std::uint32_t>(read_u16(p));
        case kCompUInt: return read_u32(p);
        default: throw std::runtime_error("Unsupported glTF index component type");
    }
}

Mat4 node_local_matrix(const JsonValue& node) {
    if (node.has("matrix")) {
        const auto& arr = node.at("matrix").as_array();
        if (arr.size() != 16) throw std::runtime_error("glTF node matrix must have 16 elements");
        Mat4 m;
        for (std::size_t i = 0; i < 16; ++i) {
            m.m[i] = static_cast<float>(arr[i].as_number());
        }
        return m;
    }
    Vec3 t{0.0, 0.0, 0.0};
    std::array<double, 4> q{0.0, 0.0, 0.0, 1.0};
    Vec3 s{1.0, 1.0, 1.0};
    if (node.has("translation")) {
        const auto& a = node.at("translation").as_array();
        if(a.size()!=3) throw std::runtime_error("Invalid translation");
        t = {a[0].as_number(), a[1].as_number(), a[2].as_number()};
    }
    if (node.has("rotation")) {
        const auto& a = node.at("rotation").as_array();
        if(a.size()!=4) throw std::runtime_error("Invalid rotation");
        q = {a[0].as_number(), a[1].as_number(), a[2].as_number(), a[3].as_number()};
    }
    if (node.has("scale")) {
        const auto& a = node.at("scale").as_array();
        if(a.size()!=3) throw std::runtime_error("Invalid scale");
        s = {a[0].as_number(), a[1].as_number(), a[2].as_number()};
    }
    return mat4_from_trs(t, q, s);
}

// Compute cofactor matrix of upper 3x3 (column-major) for correct normal transform under non-uniform scale.
std::array<double, 9> normal_matrix_3x3(const Mat4& m) {
    const double a00 = m.m[0], a01 = m.m[4], a02 = m.m[8];
    const double a10 = m.m[1], a11 = m.m[5], a12 = m.m[9];
    const double a20 = m.m[2], a21 = m.m[6], a22 = m.m[10];
    return {
        a11 * a22 - a12 * a21, -(a10 * a22 - a12 * a20), a10 * a21 - a11 * a20,
        -(a01 * a22 - a02 * a21), a00 * a22 - a02 * a20, -(a00 * a21 - a01 * a20),
        a01 * a12 - a02 * a11, -(a00 * a12 - a02 * a10), a00 * a11 - a01 * a10,
    };
}

Vec3 transform_normal(const std::array<double, 9>& nm, const Vec3& n) {
    const double x = nm[0] * n.x + nm[1] * n.y + nm[2] * n.z;
    const double y = nm[3] * n.x + nm[4] * n.y + nm[5] * n.z;
    const double z = nm[6] * n.x + nm[7] * n.y + nm[8] * n.z;
    const double len = std::hypot(x, y, z);
    if (len < 1e-8) return {0.0, 1.0, 0.0};
    return {x / len, y / len, z / len};
}

float linear_to_srgb(float c) {
    return std::pow(std::clamp(c, 0.0f, 1.0f), 1.0f / 2.2f);
}

struct ImportBudget {
    std::set<int> nodes;
    std::size_t geometry=32u*1024*1024;
    unsigned primitives=0;
};

void process_node(
    const JsonValue& gltf,
    const std::vector<std::uint8_t>& bin,
    int node_idx,
    const Mat4& parent_world,
    double uniform_scale,
    std::vector<ExternalSubmesh>& out_submeshes, ImportBudget& budget, int depth=0) {
    const auto& nodes = gltf.at("nodes").as_array();
    if (node_idx < 0 || static_cast<std::size_t>(node_idx)>=nodes.size() || depth>64 ||
        !budget.nodes.insert(node_idx).second)
        throw std::runtime_error("Invalid or repeated GLB node");
    const auto& node = nodes[static_cast<std::size_t>(node_idx)];
    const Mat4 world = mat4_multiply(parent_world, node_local_matrix(node));

    if (node.has("mesh") && gltf.has("meshes")) {
        const int mesh_idx = node.at("mesh").as_int();
        const auto& meshes = gltf.at("meshes").as_array();
        if (mesh_idx >= 0 && static_cast<std::size_t>(mesh_idx) < meshes.size()) {
            const auto& mesh = meshes[static_cast<std::size_t>(mesh_idx)];
            const std::string mesh_name = mesh.has("name") ? mesh.at("name").as_string() : ("mesh_" + std::to_string(mesh_idx));
            const auto& prims = mesh.at("primitives").as_array();
            const auto nm = normal_matrix_3x3(world);

            for (std::size_t pi = 0; pi < prims.size(); ++pi) {
                const auto& prim = prims[pi];
                const int mode = prim.has("mode") ? prim.at("mode").as_int() : 4;
                if (mode != 4) continue; // Only TRIANGLES

                const auto& attrs = prim.at("attributes");
                if (!attrs.has("POSITION")) continue;

                const AccessorView pos_view = resolve_accessor(gltf, bin, attrs.at("POSITION").as_int());
                const bool has_norm = attrs.has("NORMAL");
                const AccessorView norm_view = has_norm ? resolve_accessor(gltf, bin, attrs.at("NORMAL").as_int()) : AccessorView{};
                const bool has_uv = attrs.has("TEXCOORD_0");
                const AccessorView uv_view = has_uv ? resolve_accessor(gltf, bin, attrs.at("TEXCOORD_0").as_int()) : AccessorView{};
                const bool has_col = attrs.has("COLOR_0");
                const AccessorView col_view = has_col ? resolve_accessor(gltf, bin, attrs.at("COLOR_0").as_int()) : AccessorView{};

                if (pos_view.num_components!=3 || pos_view.component_type!=kCompFloat ||
                    (has_norm && (norm_view.num_components!=3 || norm_view.component_type!=kCompFloat ||
                                  norm_view.count!=pos_view.count)) ||
                    (has_uv && (uv_view.num_components!=2 || uv_view.count!=pos_view.count)) ||
                    (has_col && ((col_view.num_components!=3 && col_view.num_components!=4) ||
                                 col_view.count!=pos_view.count)))
                    throw std::runtime_error("Unsupported GLB attribute layout");

                float base_lin[3] = {0.82f, 0.82f, 0.82f};
                float roughness = 0.70f;
                float metallic = 0.0f;
                std::string mat_name;

                if (prim.has("material") && gltf.has("materials")) {
                    const int mat_idx = prim.at("material").as_int();
                    const auto& mats = gltf.at("materials").as_array();
                    if (mat_idx >= 0 && static_cast<std::size_t>(mat_idx) < mats.size()) {
                        const auto& mat = mats[static_cast<std::size_t>(mat_idx)];
                        if (mat.has("name")) mat_name = mat.at("name").as_string();
                        if (mat.has("pbrMetallicRoughness")) {
                            const auto& pbr = mat.at("pbrMetallicRoughness");
                            if (pbr.has("baseColorFactor")) {
                                const auto& f = pbr.at("baseColorFactor").as_array();
                                if (f.size() >= 3) {
                                    base_lin[0] = static_cast<float>(f[0].as_number());
                                    base_lin[1] = static_cast<float>(f[1].as_number());
                                    base_lin[2] = static_cast<float>(f[2].as_number());
                                }
                            } else {
                                base_lin[0] = base_lin[1] = base_lin[2] = 1.0f;
                            }
                            metallic = static_cast<float>(pbr.number_or("metallicFactor", 1.0));
                            roughness = static_cast<float>(pbr.number_or("roughnessFactor", 1.0));
                        }
                    }
                }

                std::vector<std::uint32_t> raw_indices;
                if (prim.has("indices")) {
                    const AccessorView idx_view = resolve_accessor(gltf, bin, prim.at("indices").as_int());
                    if (idx_view.num_components!=1 || idx_view.count>budget.geometry/sizeof(std::uint32_t))
                        throw std::runtime_error("Invalid or oversized index buffer");
                    raw_indices.resize(idx_view.count);
                    for (std::size_t i = 0; i < idx_view.count; ++i) {
                        raw_indices[i] = read_index(idx_view, i);
                        if (raw_indices[i]>=pos_view.count) throw std::runtime_error("Invalid vertex index");
                    }
                } else {
                    raw_indices.resize(pos_view.count);
                    for (std::size_t i = 0; i < pos_view.count; ++i) {
                        raw_indices[i] = static_cast<std::uint32_t>(i);
                    }
                }

                const std::size_t bytes=(has_norm?pos_view.count:raw_indices.size())*11*sizeof(float)
                                        +raw_indices.size()*sizeof(std::uint32_t);
                if (bytes>budget.geometry || ++budget.primitives>1024 || raw_indices.size()%3)
                    throw std::runtime_error("Invalid or oversized GLB geometry");
                budget.geometry-=bytes;

                auto read_pos = [&](std::size_t vi) -> Vec3 {
                    const std::uint8_t* p = pos_view.base + vi * pos_view.stride;
                    const Vec3 local{read_f32(p), read_f32(p + 4), read_f32(p + 8)};
                    const Vec3 w = mat4_transform_point(world, local);
                    return {w.x * uniform_scale, w.y * uniform_scale, w.z * uniform_scale};
                };

                auto read_col_srgb = [&](std::size_t vi) -> std::array<float, 3> {
                    float r = base_lin[0], g = base_lin[1], b = base_lin[2];
                    if (has_col && vi < col_view.count) {
                        const std::uint8_t* c = col_view.base + vi * col_view.stride;
                        const std::size_t cs = comp_size(col_view.component_type);
                        r *= read_component_norm(c, col_view.component_type);
                        g *= read_component_norm(c + cs, col_view.component_type);
                        b *= read_component_norm(c + 2 * cs, col_view.component_type);
                    }
                    return {linear_to_srgb(r), linear_to_srgb(g), linear_to_srgb(b)};
                };

                auto read_uv = [&](std::size_t vi) -> std::array<float, 2> {
                    if (!has_uv || vi >= uv_view.count) return {0.0f, 0.0f};
                    const std::uint8_t* u = uv_view.base + vi * uv_view.stride;
                    const auto type=uv_view.component_type;
                    return {read_component_norm(u,type),read_component_norm(u+comp_size(type),type)};
                };

                ExternalSubmesh sm;
                sm.name = mat_name.empty() ? (mesh_name + "_" + std::to_string(pi)) : (mesh_name + ":" + mat_name);
                sm.roughness = std::clamp(roughness, 0.06f, 0.98f);
                sm.metallic = std::clamp(metallic, 0.0f, 1.0f);

                if (has_norm) {
                    sm.vertices.reserve(pos_view.count * 11);
                    for (std::size_t vi = 0; vi < pos_view.count; ++vi) {
                        const Vec3 p = read_pos(vi);
                        const std::uint8_t* np = norm_view.base + vi * norm_view.stride;
                        const Vec3 n = transform_normal(nm, {read_f32(np), read_f32(np + 4), read_f32(np + 8)});
                        const auto col = read_col_srgb(vi);
                        const auto uv = read_uv(vi);
                        sm.vertices.insert(sm.vertices.end(), {
                            static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z),
                            static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z),
                            col[0], col[1], col[2],
                            uv[0], uv[1]
                        });
                    }
                    sm.indices = std::move(raw_indices);
                } else {
                    // Generate flat per-triangle normals when NORMAL attribute is omitted
                    sm.vertices.reserve(raw_indices.size() * 11);
                    sm.indices.reserve(raw_indices.size());
                    for (std::size_t ti = 0; ti + 2 < raw_indices.size(); ti += 3) {
                        const std::uint32_t i0 = raw_indices[ti];
                        const std::uint32_t i1 = raw_indices[ti + 1];
                        const std::uint32_t i2 = raw_indices[ti + 2];
                        const Vec3 p0 = read_pos(i0);
                        const Vec3 p1 = read_pos(i1);
                        const Vec3 p2 = read_pos(i2);
                        const Vec3 e1{p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
                        const Vec3 e2{p2.x - p0.x, p2.y - p0.y, p2.z - p0.z};
                        Vec3 n{
                            e1.y * e2.z - e1.z * e2.y,
                            e1.z * e2.x - e1.x * e2.z,
                            e1.x * e2.y - e1.y * e2.x
                        };
                        const double nlen = std::hypot(n.x, n.y, n.z);
                        if (nlen > 1e-8) { n.x /= nlen; n.y /= nlen; n.z /= nlen; }
                        else { n = {0.0, 1.0, 0.0}; }

                        const std::uint32_t base_v = static_cast<std::uint32_t>(sm.vertices.size() / 11);
                        const std::uint32_t tri_ids[3] = {i0, i1, i2};
                        const Vec3 tri_pos[3] = {p0, p1, p2};
                        for (int k = 0; k < 3; ++k) {
                            const auto col = read_col_srgb(tri_ids[k]);
                            const auto uv = read_uv(tri_ids[k]);
                            sm.vertices.insert(sm.vertices.end(), {
                                static_cast<float>(tri_pos[k].x), static_cast<float>(tri_pos[k].y), static_cast<float>(tri_pos[k].z),
                                static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z),
                                col[0], col[1], col[2],
                                uv[0], uv[1]
                            });
                            sm.indices.push_back(base_v + static_cast<std::uint32_t>(k));
                        }
                    }
                }

                if (!sm.indices.empty()) {
                    if (sm.name.size()>512 ||
                        !std::all_of(sm.vertices.begin(),sm.vertices.end(),[](float v){return std::isfinite(v);}))
                        throw std::runtime_error("Invalid GLB vertex data");
                    out_submeshes.push_back(std::move(sm));
                }
            }
        }
    }

    if (node.has("children")) {
        for (const auto& ch : node.at("children").as_array()) {
            process_node(gltf, bin, ch.as_int(), world, uniform_scale, out_submeshes,budget,depth+1);
        }
    }
}

} // namespace

ExternalModel load_glb_model(const std::string& path, double uniform_scale) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Failed to open GLB file: " + path);
    const std::streamsize file_size = ifs.tellg();
    if (file_size < 20 || file_size>std::streamsize(max_model_bytes)) throw std::runtime_error("Invalid GLB file size: " + path);
    ifs.seekg(0, std::ios::beg);

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(file_size));
    if (!ifs.read(reinterpret_cast<char*>(bytes.data()), file_size)) {
        throw std::runtime_error("Failed to read GLB file: " + path);
    }

    return parse_glb_model(bytes,path,uniform_scale);
}

ExternalModel parse_glb_model(std::span<const std::uint8_t> bytes,const std::string& path,double uniform_scale) {
    if (bytes.size()<20 || bytes.size()>max_model_bytes || !std::isfinite(uniform_scale) || uniform_scale<=0)
        throw std::runtime_error("Invalid GLB length or scale");
    const std::uint32_t magic = read_u32(bytes.data());
    const std::uint32_t version = read_u32(bytes.data() + 4);
    const std::uint32_t length = read_u32(bytes.data() + 8);
    if (magic != kGlbMagic || version != 2 || length != bytes.size()) {
        throw std::runtime_error("Invalid glTF 2.0 GLB header: " + path);
    }

    std::string json_text;
    std::vector<std::uint8_t> bin_chunk;
    std::size_t offset = 12;
    while (offset + 8 <= length) {
        const std::uint32_t chunk_len = read_u32(bytes.data() + offset);
        const std::uint32_t chunk_type = read_u32(bytes.data() + offset + 4);
        offset += 8;
        if (offset + chunk_len > length) {
            throw std::runtime_error("Truncated GLB chunk in: " + path);
        }
        if (chunk_type == kChunkJson && json_text.empty()) {
            if(chunk_len>2u*1024*1024) throw std::runtime_error("Excessive GLB metadata");
            json_text.assign(reinterpret_cast<const char*>(bytes.data() + offset), chunk_len);
        } else if (chunk_type == kChunkBin && bin_chunk.empty()) {
            bin_chunk.assign(bytes.data() + offset, bytes.data() + offset + chunk_len);
        }
        offset += chunk_len;
    }

    if (json_text.empty()) throw std::runtime_error("GLB missing JSON chunk: " + path);
    const JsonValue gltf = parse_json(json_text);

    const auto& buffers=gltf.at("buffers").as_array();
    if(buffers.size()!=1 || buffers.front().has("uri") ||
        std::size_t(buffers.front().at("byteLength").as_int())>bin_chunk.size())
        throw std::runtime_error("Expected a single embedded GLB buffer");
    ImportBudget budget;
    ExternalModel model;
    model.path = path;

    if (gltf.has("scenes") && !gltf.at("scenes").as_array().empty()) {
        const int scene_idx = gltf.has("scene") ? gltf.at("scene").as_int() : 0;
        const auto& scene = gltf.at("scenes").as_array().at(static_cast<std::size_t>(scene_idx));
        if (scene.has("nodes")) {
            for (const auto& n : scene.at("nodes").as_array()) {
                process_node(gltf, bin_chunk, n.as_int(), mat4_identity(), uniform_scale, model.submeshes,budget);
            }
        }
    } else if (gltf.has("nodes")) {
        const auto& nodes = gltf.at("nodes").as_array();
        std::set<int> children;
        for(const auto& n:nodes) if(n.has("children"))
            for(const auto& child:n.at("children").as_array()) children.insert(child.as_int());
        for (int i=0;i<int(nodes.size());++i) if (!children.contains(i))
            process_node(gltf, bin_chunk, i, mat4_identity(), uniform_scale, model.submeshes,budget);
    }

    if (model.submeshes.empty()) {
        throw std::runtime_error("GLB contains no triangle meshes: " + path);
    }

    Vec3 bmin{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Vec3 bmax{-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    for (const auto& sm : model.submeshes) {
        for (std::size_t i = 0; i < sm.vertices.size(); i += 11) {
            const double x = sm.vertices[i];
            const double y = sm.vertices[i + 1];
            const double z = sm.vertices[i + 2];
            bmin.x = std::min(bmin.x, x); bmax.x = std::max(bmax.x, x);
            bmin.y = std::min(bmin.y, y); bmax.y = std::max(bmax.y, y);
            bmin.z = std::min(bmin.z, z); bmax.z = std::max(bmax.z, z);
        }
    }

    // Center XZ and ground bottom to y = 0
    const float shift_x = static_cast<float>(-0.5 * (bmin.x + bmax.x));
    const float shift_y = static_cast<float>(-bmin.y);
    const float shift_z = static_cast<float>(-0.5 * (bmin.z + bmax.z));
    for (auto& sm : model.submeshes) {
        for (std::size_t i = 0; i < sm.vertices.size(); i += 11) {
            sm.vertices[i] += shift_x;
            sm.vertices[i + 1] += shift_y;
            sm.vertices[i + 2] += shift_z;
        }
    }

    model.bounds_min = {bmin.x + shift_x, 0.0, bmin.z + shift_z};
    model.bounds_max = {bmax.x + shift_x, bmax.y + shift_y, bmax.z + shift_z};
    return model;
}

} // namespace forzero
