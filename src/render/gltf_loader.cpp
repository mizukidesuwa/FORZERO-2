#include "render/gltf_loader.hpp"

#include "core/binary_reader.hpp"
#include "core/json.hpp"
#include "render/camera.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4505)
#endif
#define CGLTF_IMPLEMENTATION
#include "../../third_party/cgltf/cgltf.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace forzero {

namespace {

constexpr std::uint32_t kGlbMagic = 0x46546C67u;  // "glTF"
constexpr std::uint32_t kChunkJson = 0x4E4F534Au; // "JSON"
constexpr std::uint32_t kChunkBin = 0x004E4942u;  // "BIN\0"
constexpr std::size_t kMaxJsonBytes = 2u * 1024u * 1024u;
constexpr std::size_t kMaxGeometryBytes = 32u * 1024u * 1024u;
constexpr unsigned kMaxPrimitives = 1024u;
constexpr int kMaxNodeDepth = 64;

// resolve_accessor has already checked the full strided range.
template<class T> T component(const std::uint8_t* p) {
    T value;
    std::memcpy(&value, p, sizeof(value));
    return value;
}

// Hard-block any external file I/O inside cgltf.
cgltf_result reject_file_read(
    const cgltf_memory_options*,
    const cgltf_file_options*,
    const char*,
    cgltf_size*,
    void**) {
    return cgltf_result_io_error;
}

void noop_file_release(
    const cgltf_memory_options*,
    const cgltf_file_options*,
    void*) {}

struct CgltfGuard {
    cgltf_data* data = nullptr;
    ~CgltfGuard() {
        if (data) cgltf_free(data);
    }
};

struct AccessorView {
    const std::uint8_t* base = nullptr;
    std::size_t count = 0;
    std::size_t stride = 0;
    cgltf_component_type component_type = cgltf_component_type_invalid;
    std::size_t num_components = 0;
};

AccessorView resolve_accessor(
    const cgltf_data* data,
    const cgltf_accessor* acc,
    std::span<const std::uint8_t> bin) {
    if (!acc || !acc->buffer_view || !acc->buffer_view->buffer) {
        throw std::runtime_error("Missing glTF accessor, bufferView, or buffer");
    }
    const cgltf_buffer_view* bv = acc->buffer_view;
    if (bv->buffer != &data->buffers[0]) {
        throw std::runtime_error("GLB bufferView references non-embedded buffer");
    }
    if (acc->is_sparse || acc->count == 0) {
        throw std::runtime_error("Sparse or empty GLB accessor rejected");
    }

    AccessorView v;
    v.count = acc->count;
    v.component_type = acc->component_type;
    // cgltf also counts invalid accessors as scalars and MAT2 as four
    // components. Neither is part of the supported vertex/index layouts.
    switch (acc->type) {
        case cgltf_type_scalar: case cgltf_type_vec2: case cgltf_type_vec3:
        case cgltf_type_vec4: case cgltf_type_mat4: break;
        default: throw std::runtime_error("Unsupported glTF accessor type");
    }
    v.num_components = cgltf_num_components(acc->type);
    const auto component_size = cgltf_component_size(v.component_type);
    if (!component_size) throw std::runtime_error("Unsupported glTF componentType");

    const std::size_t elem_bytes = v.num_components * component_size;
    const std::size_t bv_offset = bv->offset;
    const std::size_t acc_offset = acc->offset;
    const std::size_t length = bv->size;
    v.stride = bv->stride != 0 ? bv->stride : elem_bytes;

    if (bv_offset > bin.size() || length > bin.size() - bv_offset ||
        acc_offset > length || v.stride < elem_bytes || v.stride > 252 ||
        elem_bytes > length - acc_offset ||
        v.count - 1 > (length - acc_offset - elem_bytes) / v.stride) {
        throw std::runtime_error("Invalid GLB buffer view or stride");
    }
    v.base = bin.data() + bv_offset + acc_offset;
    return v;
}

// The importer normalizes integer UVs and colors even without the glTF
// normalized flag, and supports unaligned input through memcpy.
float read_component_norm(const std::uint8_t* p, cgltf_component_type comp_type) {
    switch (comp_type) {
        case cgltf_component_type_r_32f: return component<float>(p);
        case cgltf_component_type_r_8u: return static_cast<float>(*p) / 255.0f;
        case cgltf_component_type_r_16u: return static_cast<float>(component<std::uint16_t>(p)) / 65535.0f;
        default: throw std::runtime_error("Unsupported glTF attribute component type");
    }
}

std::uint32_t read_index(const AccessorView& idx_view, std::size_t i) {
    const std::uint8_t* p = idx_view.base + i * idx_view.stride;
    switch (idx_view.component_type) {
        case cgltf_component_type_r_8u: return static_cast<std::uint32_t>(*p);
        case cgltf_component_type_r_16u: return static_cast<std::uint32_t>(component<std::uint16_t>(p));
        case cgltf_component_type_r_32u: return component<std::uint32_t>(p);
        default: throw std::runtime_error("Unsupported glTF index component type");
    }
}

// Preserve the engine's double-precision quaternion normalization.
Mat4 node_local_matrix(const cgltf_node* node) {
    if (node->has_matrix) {
        Mat4 m;
        for (std::size_t i = 0; i < 16; ++i) {
            m.m[i] = node->matrix[i];
        }
        return m;
    }
    Vec3 t{0.0, 0.0, 0.0};
    std::array<double, 4> q{0.0, 0.0, 0.0, 1.0};
    Vec3 s{1.0, 1.0, 1.0};
    if (node->has_translation) {
        t = {node->translation[0], node->translation[1], node->translation[2]};
    }
    if (node->has_rotation) {
        q = {node->rotation[0], node->rotation[1], node->rotation[2], node->rotation[3]};
    }
    if (node->has_scale) {
        s = {node->scale[0], node->scale[1], node->scale[2]};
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

// cgltf v1.15 returns raw JSON string tokens. Decode escaped labels once,
// including UTF-16 surrogate pairs, using FORZERO's JSON string semantics.
// Only the selected label goes through this path, never the GLB document.
std::string decoded_label(const char* token) {
    if (!std::strchr(token, '\\')) return token;
    const auto label = parse_json(std::string("\"") + token + "\"");
    return label.as_string();
}

struct ImportBudget {
    std::set<std::size_t> nodes;
    std::size_t geometry = kMaxGeometryBytes;
    unsigned primitives = 0;
};

void process_node(
    const cgltf_data* data,
    std::span<const std::uint8_t> bin,
    const cgltf_node* node,
    const Mat4& parent_world,
    double uniform_scale,
    std::vector<ExternalSubmesh>& out_submeshes,
    ImportBudget& budget,
    int depth = 0) {
    if (!node || node < data->nodes || static_cast<std::size_t>(node - data->nodes) >= data->nodes_count) {
        throw std::runtime_error("Invalid GLB node pointer");
    }
    const std::size_t node_idx = static_cast<std::size_t>(node - data->nodes);
    if (depth > kMaxNodeDepth || !budget.nodes.insert(node_idx).second) {
        throw std::runtime_error("Invalid or repeated GLB node");
    }
    const Mat4 world = mat4_multiply(parent_world, node_local_matrix(node));

    if (node->mesh) {
        const std::size_t mesh_idx = static_cast<std::size_t>(node->mesh - data->meshes);
        if (mesh_idx < data->meshes_count) {
            const cgltf_mesh& mesh = *node->mesh;
            const std::string mesh_name =
                mesh.name ? decoded_label(mesh.name) : ("mesh_" + std::to_string(mesh_idx));
            const auto nm = normal_matrix_3x3(world);

            for (cgltf_size pi = 0; pi < mesh.primitives_count; ++pi) {
                const cgltf_primitive& prim = mesh.primitives[pi];
                if (prim.type != cgltf_primitive_type_triangles) continue;

                const cgltf_accessor* pos_acc = cgltf_find_accessor(&prim, cgltf_attribute_type_position, 0);
                if (!pos_acc) continue;
                const cgltf_accessor* norm_acc = cgltf_find_accessor(&prim, cgltf_attribute_type_normal, 0);
                const cgltf_accessor* uv_acc = cgltf_find_accessor(&prim, cgltf_attribute_type_texcoord, 0);
                const cgltf_accessor* col_acc = cgltf_find_accessor(&prim, cgltf_attribute_type_color, 0);

                const AccessorView pos_view = resolve_accessor(data, pos_acc, bin);
                const bool has_norm = norm_acc != nullptr;
                const AccessorView norm_view = has_norm ? resolve_accessor(data, norm_acc, bin) : AccessorView{};
                const bool has_uv = uv_acc != nullptr;
                const AccessorView uv_view = has_uv ? resolve_accessor(data, uv_acc, bin) : AccessorView{};
                const bool has_col = col_acc != nullptr;
                const AccessorView col_view = has_col ? resolve_accessor(data, col_acc, bin) : AccessorView{};

                if (pos_view.num_components != 3 || pos_view.component_type != cgltf_component_type_r_32f ||
                    (has_norm && (norm_view.num_components != 3 || norm_view.component_type != cgltf_component_type_r_32f ||
                                  norm_view.count != pos_view.count)) ||
                    (has_uv && (uv_view.num_components != 2 || uv_view.count != pos_view.count)) ||
                    (has_col && ((col_view.num_components != 3 && col_view.num_components != 4) ||
                                 col_view.count != pos_view.count))) {
                    throw std::runtime_error("Unsupported GLB attribute layout");
                }

                float base_lin[3] = {0.82f, 0.82f, 0.82f};
                float roughness = 0.70f;
                float metallic = 0.0f;
                std::string mat_name;

                if (prim.material) {
                    const cgltf_material& mat = *prim.material;
                    if (mat.name) mat_name = decoded_label(mat.name);
                    if (mat.has_pbr_metallic_roughness) {
                        const auto& pbr = mat.pbr_metallic_roughness;
                        base_lin[0] = pbr.base_color_factor[0];
                        base_lin[1] = pbr.base_color_factor[1];
                        base_lin[2] = pbr.base_color_factor[2];
                        metallic = pbr.metallic_factor;
                        roughness = pbr.roughness_factor;
                    }
                }

                std::vector<std::uint32_t> raw_indices;
                if (prim.indices) {
                    const AccessorView idx_view = resolve_accessor(data, prim.indices, bin);
                    if (idx_view.num_components != 1 || idx_view.count > budget.geometry / sizeof(std::uint32_t)) {
                        throw std::runtime_error("Invalid or oversized index buffer");
                    }
                    raw_indices.resize(idx_view.count);
                    for (std::size_t i = 0; i < idx_view.count; ++i) {
                        raw_indices[i] = read_index(idx_view, i);
                        if (raw_indices[i] >= pos_view.count) {
                            throw std::runtime_error("Invalid vertex index");
                        }
                    }
                } else {
                    raw_indices.resize(pos_view.count);
                    for (std::size_t i = 0; i < pos_view.count; ++i) {
                        raw_indices[i] = static_cast<std::uint32_t>(i);
                    }
                }

                const std::size_t bytes =
                    (has_norm ? pos_view.count : raw_indices.size()) * 11 * sizeof(float) +
                    raw_indices.size() * sizeof(std::uint32_t);
                if (bytes > budget.geometry || ++budget.primitives > kMaxPrimitives || raw_indices.size() % 3) {
                    throw std::runtime_error("Invalid or oversized GLB geometry");
                }
                budget.geometry -= bytes;

                auto read_pos = [&](std::size_t vi) -> Vec3 {
                    const std::uint8_t* p = pos_view.base + vi * pos_view.stride;
                    const Vec3 local{component<float>(p), component<float>(p + 4), component<float>(p + 8)};
                    const Vec3 w = mat4_transform_point(world, local);
                    return {w.x * uniform_scale, w.y * uniform_scale, w.z * uniform_scale};
                };

                auto read_col_srgb = [&](std::size_t vi) -> std::array<float, 3> {
                    float r = base_lin[0], g = base_lin[1], b = base_lin[2];
                    if (has_col && vi < col_view.count) {
                        const std::uint8_t* c = col_view.base + vi * col_view.stride;
                        const std::size_t cs = cgltf_component_size(col_view.component_type);
                        r *= read_component_norm(c, col_view.component_type);
                        g *= read_component_norm(c + cs, col_view.component_type);
                        b *= read_component_norm(c + 2 * cs, col_view.component_type);
                    }
                    return {linear_to_srgb(r), linear_to_srgb(g), linear_to_srgb(b)};
                };

                auto read_uv = [&](std::size_t vi) -> std::array<float, 2> {
                    if (!has_uv || vi >= uv_view.count) return {0.0f, 0.0f};
                    const std::uint8_t* u = uv_view.base + vi * uv_view.stride;
                    const auto type = uv_view.component_type;
                    return {read_component_norm(u, type), read_component_norm(u + cgltf_component_size(type), type)};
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
                        const Vec3 n = transform_normal(nm, {component<float>(np), component<float>(np + 4), component<float>(np + 8)});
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
                    // Generate flat per-triangle normals when NORMAL attribute is omitted.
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
                    if (sm.name.size() > 512 ||
                        !std::all_of(sm.vertices.begin(), sm.vertices.end(), [](float v) { return std::isfinite(v); })) {
                        throw std::runtime_error("Invalid GLB vertex data");
                    }
                    out_submeshes.push_back(std::move(sm));
                }
            }
        }
    }

    for (cgltf_size i = 0; i < node->children_count; ++i) {
        process_node(data, bin, node->children[i], world, uniform_scale, out_submeshes, budget, depth + 1);
    }
}

} // namespace

ExternalModel load_glb_model(const std::string& path, double uniform_scale) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Failed to open GLB file: " + path);
    const std::streamsize file_size = ifs.tellg();
    if (file_size < 20 || file_size > static_cast<std::streamsize>(max_model_bytes)) {
        throw std::runtime_error("Invalid GLB file size: " + path);
    }
    ifs.seekg(0, std::ios::beg);

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(file_size));
    if (!ifs.read(reinterpret_cast<char*>(bytes.data()), file_size)) {
        throw std::runtime_error("Failed to read GLB file: " + path);
    }

    return parse_glb_model(bytes, path, uniform_scale);
}

ExternalModel parse_glb_model(
    std::span<const std::uint8_t> bytes,
    const std::string& path,
    double uniform_scale) {
    if (bytes.size() < 20 || bytes.size() > max_model_bytes || !std::isfinite(uniform_scale) || uniform_scale <= 0.0) {
        throw std::runtime_error("Invalid GLB length or scale");
    }
    BinaryReader reader(bytes);
    const auto magic = reader.read<std::uint32_t>();
    const auto version = reader.read<std::uint32_t>();
    const auto length = reader.read<std::uint32_t>();
    if (magic != kGlbMagic || version != 2 || length != bytes.size()) {
        throw std::runtime_error("Invalid glTF 2.0 GLB header: " + path);
    }

    bool saw_json = false;
    bool saw_bin = false;
    std::span<const std::uint8_t> bin_chunk;
    while (reader.remaining() >= 8) {
        const auto chunk_len = reader.read<std::uint32_t>();
        const auto chunk_type = reader.read<std::uint32_t>();
        if (chunk_len > reader.remaining()) {
            throw std::runtime_error("Truncated GLB chunk in: " + path);
        }
        const auto chunk = reader.take(chunk_len);
        if (chunk_type == kChunkJson && !saw_json) {
            if (chunk_len > kMaxJsonBytes) throw std::runtime_error("Excessive GLB metadata");
            saw_json = true;
        } else if (chunk_type == kChunkBin && !saw_bin) {
            bin_chunk = chunk;
            saw_bin = true;
        }
    }
    if (!saw_json) throw std::runtime_error("GLB missing JSON chunk: " + path);

    // Parse strictly from memory using cgltf with external file I/O hard-disabled.
    cgltf_options options{};
    options.type = cgltf_file_type_glb;
    options.file.read = &reject_file_read;
    options.file.release = &noop_file_release;

    CgltfGuard guard;
    const cgltf_result pr = cgltf_parse(&options, bytes.data(), bytes.size(), &guard.data);
    if (pr != cgltf_result_success || !guard.data) {
        throw std::runtime_error("Failed to parse GLB with cgltf (code " + std::to_string(static_cast<int>(pr)) + "): " + path);
    }
    const cgltf_data* data = guard.data;

    // Enforce single embedded BIN buffer without external or data URI before validation or traversal.
    if (data->buffers_count != 1 || data->buffers[0].uri != nullptr || data->buffers[0].size > bin_chunk.size()) {
        throw std::runtime_error("Expected a single embedded GLB buffer");
    }

    const cgltf_result vr = cgltf_validate(guard.data);
    if (vr != cgltf_result_success) {
        throw std::runtime_error("GLB failed cgltf validation (code " + std::to_string(static_cast<int>(vr)) + "): " + path);
    }

    // Bind embedded BIN chunk directly; never call cgltf_load_buffers.
    guard.data->buffers[0].data = const_cast<std::uint8_t*>(bin_chunk.data());
    guard.data->buffers[0].data_free_method = cgltf_data_free_method_none;

    ImportBudget budget;
    ExternalModel model;
    model.path = path;

    if (data->scenes_count > 0) {
        const cgltf_scene* scene = data->scene ? data->scene : &data->scenes[0];
        for (cgltf_size i = 0; i < scene->nodes_count; ++i) {
            process_node(data, bin_chunk, scene->nodes[i], mat4_identity(), uniform_scale, model.submeshes, budget);
        }
    } else if (data->nodes_count > 0) {
        std::set<std::size_t> children;
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            for (cgltf_size c = 0; c < data->nodes[i].children_count; ++c) {
                children.insert(static_cast<std::size_t>(data->nodes[i].children[c] - data->nodes));
            }
        }
        for (cgltf_size i = 0; i < data->nodes_count; ++i) {
            if (!children.contains(i)) {
                process_node(data, bin_chunk, &data->nodes[i], mat4_identity(), uniform_scale, model.submeshes, budget);
            }
        }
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

    // Center XZ and ground bottom to y = 0.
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
