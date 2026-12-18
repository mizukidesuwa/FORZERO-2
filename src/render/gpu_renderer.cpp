#include "render/gpu_renderer.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>

namespace forzero {

namespace {

using SteadyClock = std::chrono::steady_clock;

double ms_since(SteadyClock::time_point t0) {
    return std::chrono::duration<double, std::milli>(SteadyClock::now() - t0).count();
}

void push_gate_box(
    std::vector<float>& verts,
    std::vector<std::uint32_t>& indices,
    const Vec3& center,
    const Vec3& right,
    const Vec3& fwd,
    double half_w,
    double half_h,
    double half_d,
    float r, float g, float b) {
    auto corner = [&](double sx, double sy, double sz) -> Vec3 {
        return {
            center.x + right.x * sx + fwd.x * sz,
            center.y + sy,
            center.z + right.z * sx + fwd.z * sz,
        };
    };
    auto add_face = [&](const Vec3& a, const Vec3& b0, const Vec3& c, const Vec3& d, const Vec3& n) {
        const std::uint32_t base = static_cast<std::uint32_t>(verts.size() / 11);
        const Vec3 ps[4] = {a, b0, c, d};
        for (const auto& p : ps) {
            verts.push_back(static_cast<float>(p.x));
            verts.push_back(static_cast<float>(p.y));
            verts.push_back(static_cast<float>(p.z));
            verts.push_back(static_cast<float>(n.x));
            verts.push_back(static_cast<float>(n.y));
            verts.push_back(static_cast<float>(n.z));
            verts.push_back(r);
            verts.push_back(g);
            verts.push_back(b);
            verts.push_back(0.0f);
            verts.push_back(0.0f);
        }
        indices.push_back(base + 0); indices.push_back(base + 1); indices.push_back(base + 2);
        indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 3);
    };
    const Vec3 p000 = corner(-half_w, -half_h, -half_d);
    const Vec3 p100 = corner( half_w, -half_h, -half_d);
    const Vec3 p110 = corner( half_w,  half_h, -half_d);
    const Vec3 p010 = corner(-half_w,  half_h, -half_d);
    const Vec3 p001 = corner(-half_w, -half_h,  half_d);
    const Vec3 p101 = corner( half_w, -half_h,  half_d);
    const Vec3 p111 = corner( half_w,  half_h,  half_d);
    const Vec3 p011 = corner(-half_w,  half_h,  half_d);
    add_face(p001, p101, p111, p011, fwd);
    add_face(p100, p000, p010, p110, {-fwd.x, 0.0, -fwd.z});
    add_face(p000, p001, p011, p010, {-right.x, 0.0, -right.z});
    add_face(p101, p100, p110, p111, right);
    add_face(p011, p111, p110, p010, {0.0, 1.0, 0.0});
    add_face(p000, p100, p101, p001, {0.0, -1.0, 0.0});
}

void build_gates_geometry(
    const std::vector<RouteGate>& gates,
    int active_idx,
    bool workshop_mode,
    std::vector<float>& out_verts,
    std::vector<std::uint32_t>& out_indices) {
    out_verts.clear();
    out_indices.clear();
    if (gates.empty()) return;
    const int n = static_cast<int>(gates.size());
    for (int i = 0; i < n; ++i) {
        if (!workshop_mode && active_idx >= 0 && i < active_idx) continue;
        const auto& g = gates[static_cast<std::size_t>(i)];
        float r = 0.85f, gr = 0.90f, b = 0.98f;
        if (i == 0 && workshop_mode) { r = 0.25f; gr = 0.95f; b = 0.48f; }
        else if (i == n - 1 && !workshop_mode) { r = 1.0f; gr = 0.34f; b = 0.28f; }
        else if (i == active_idx) { r = 0.20f; gr = 0.94f; b = 1.0f; }
        else if (workshop_mode) { r = 1.0f; gr = 0.82f; b = 0.24f; }

        const double hw = g.half_width;
        const double pylon_h = 4.2;
        const Vec3 left_base{g.pos.x - g.side.x * hw, g.pos.y + pylon_h * 0.5, g.pos.z - g.side.z * hw};
        const Vec3 right_base{g.pos.x + g.side.x * hw, g.pos.y + pylon_h * 0.5, g.pos.z + g.side.z * hw};
        const Vec3 top_bar{g.pos.x, g.pos.y + pylon_h, g.pos.z};
        push_gate_box(out_verts, out_indices, left_base, g.side, g.forward, 0.22, pylon_h * 0.5, 0.22, r, gr, b);
        push_gate_box(out_verts, out_indices, right_base, g.side, g.forward, 0.22, pylon_h * 0.5, 0.22, r, gr, b);
        push_gate_box(out_verts, out_indices, top_bar, g.side, g.forward, hw + 0.22, 0.28, 0.22, r, gr, b);
    }
}

struct Plane {
    double a = 0.0, b = 0.0, c = 0.0, d = 0.0;
};

using FrustumPlanes = std::array<Plane, 6>;

FrustumPlanes extract_frustum_planes_zo(const Mat4& vp) {
    auto r = [&](int row) -> std::array<double, 4> {
        return {vp.m[row], vp.m[4 + row], vp.m[8 + row], vp.m[12 + row]};
    };
    const auto r0 = r(0), r1 = r(1), r2 = r(2), r3 = r(3);
    auto make_plane = [](double a, double b, double c, double d) -> Plane {
        const double len = std::hypot(a, b, c);
        if (len > 1e-12) return {a / len, b / len, c / len, d / len};
        return {a, b, c, d};
    };
    return {
        make_plane(r3[0] + r0[0], r3[1] + r0[1], r3[2] + r0[2], r3[3] + r0[3]), // Left
        make_plane(r3[0] - r0[0], r3[1] - r0[1], r3[2] - r0[2], r3[3] - r0[3]), // Right
        make_plane(r3[0] + r1[0], r3[1] + r1[1], r3[2] + r1[2], r3[3] + r1[3]), // Bottom
        make_plane(r3[0] - r1[0], r3[1] - r1[1], r3[2] - r1[2], r3[3] - r1[3]), // Top
        make_plane(r2[0],         r2[1],         r2[2],         r2[3]),         // Near (z >= 0)
        make_plane(r3[0] - r2[0], r3[1] - r2[1], r3[2] - r2[2], r3[3] - r2[3]), // Far  (z <= w)
    };
}

bool aabb_intersects_frustum(const FrustumPlanes& planes, const Vec3& lo, const Vec3& hi) {
    for (const auto& p : planes) {
        const double px = (p.a >= 0.0) ? hi.x : lo.x;
        const double py = (p.b >= 0.0) ? hi.y : lo.y;
        const double pz = (p.c >= 0.0) ? hi.z : lo.z;
        if (p.a * px + p.b * py + p.c * pz + p.d < -0.05) {
            return false;
        }
    }
    return true;
}

struct SkyUBO {
    float forward[4];
    float right[4];
    float up[4];
    float sun[4];
    float sky_low[4];
    float sky_high[4];
    float cloud_color[4];
    float sun_glow[4];
    float params[4];
};

struct ShadowUBO {
    float light_vp[16];
    float model[16];
};

struct VertUBO {
    float vp[16];
    float model[16];
    float light_vp[16];
};

struct FragUBO {
    float vp[16];
    float eye[4];
    float sun[4];
    float sun_color[4];
    float fill_low[4];
    float fill_high[4];
    float fog_color[4];
    float sun_scatter[4];
    float params[4];
    float rider_pos[4];
    float rider_fwd[4];
    float mat_props[4];
    float light_site[6][4];
    float light_rgb[6][4];
    float street_bounds[4];
    float light_meta[4];
    float paint_tint[4];
};

struct GlowUBO {
    float vp[16];
    float eye[4];
    float right[4];
    float up[4];
    float light_site[6][4];
    float light_rgb[6][4];
    float light_lens[6][4];
};

struct RainUBO {
    float vp[16];
    float eye_time[4];
};

struct SsaoUBO {
    float clip_tan[4];
    float step_info[4];
};

struct BlurUBO {
    float params[4];
};

struct ToneUBO {
    float params[4];
    float ao_params[4];
};

struct FxaaUBO {
    float params[4];
};

std::vector<std::uint8_t> read_binary_file(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Failed to open shader SPIR-V: " + path);
    const std::streamsize sz = ifs.tellg();
    if (sz <= 0) throw std::runtime_error("Empty shader SPIR-V: " + path);
    ifs.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(data.data()), sz)) {
        throw std::runtime_error("Failed to read shader SPIR-V: " + path);
    }
    return data;
}

void normalize3(float v[3]) {
    const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len > 1e-6f) {
        v[0] /= len; v[1] /= len; v[2] /= len;
    }
}

Mat4 compute_light_vp(const Vec3& center, const float sun_dir[3], double half_extent, std::uint32_t shadow_size) {
    const Vec3 sun_v{sun_dir[0], sun_dir[1], sun_dir[2]};
    constexpr double kSunDist = 85.0;
    const Vec3 eye{
        center.x + sun_v.x * kSunDist,
        center.y + sun_v.y * kSunDist,
        center.z + sun_v.z * kSunDist,
    };
    const Mat4 view = mat4_look_at(eye, center, {0.0, 1.0, 0.0});

    const double texel_world = (2.0 * half_extent) / static_cast<double>(shadow_size);
    const Vec3 c_ls = mat4_transform_point(view, center);
    const double snap_x = std::floor(c_ls.x / texel_world) * texel_world;
    const double snap_y = std::floor(c_ls.y / texel_world) * texel_world;
    const double dx = snap_x - c_ls.x;
    const double dy = snap_y - c_ls.y;

    const Mat4 proj = mat4_ortho_zo(
        -half_extent + dx, half_extent + dx,
        -half_extent + dy, half_extent + dy,
        1.0, 190.0);
    return mat4_multiply(proj, view);
}

} // namespace

GpuRenderer::~GpuRenderer() {
    shutdown();
}

double GpuRenderer::submit_and_wait_ms(SDL_GPUCommandBuffer* cmd) {
    const auto t0 = SteadyClock::now();
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence) {
        SDL_WaitForGPUFences(device_, true, &fence, 1);
        SDL_ReleaseGPUFence(device_, fence);
    }
    return ms_since(t0);
}

double GpuRenderer::calibrate_fence_overhead_ms() {
    if (!device_) return 0.0;
    constexpr int kSamples = 20;
    double total = 0.0;
    for (int i = 0; i < kSamples; ++i) {
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
        if (!cmd) continue;
        total += submit_and_wait_ms(cmd);
    }
    return total / static_cast<double>(kSamples);
}

SDL_GPUShader* GpuRenderer::load_shader(
    const std::string& path,
    SDL_GPUShaderStage stage,
    std::uint32_t num_uniform_buffers,
    std::uint32_t num_samplers) {
    auto code = read_binary_file(path);
    SDL_GPUShaderCreateInfo info{};
    info.code_size = code.size();
    info.code = code.data();
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_uniform_buffers = num_uniform_buffers;
    info.num_samplers = num_samplers;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device_, &info);
    if (!shader) {
        throw std::runtime_error("SDL_CreateGPUShader failed for " + path + ": " + SDL_GetError());
    }
    return shader;
}

GpuSubmesh GpuRenderer::upload_mesh_buffers(
    const std::string& name,
    std::uint32_t material_id,
    const std::vector<float>& vertices,
    const std::vector<std::uint32_t>& indices,
    const std::vector<MeshChunk>& prebuilt_chunks,
    bool back_cull,
    bool spatial_chunk,
    float roughness,
    float metallic) {
    SubmeshData temp;
    const std::vector<std::uint32_t>* idx_ptr = &indices;
    const std::vector<MeshChunk>* chunk_ptr = &prebuilt_chunks;

    if (prebuilt_chunks.empty() && spatial_chunk && indices.size() >= 12000) {
        temp.name = name;
        temp.material_id = material_id;
        temp.vertex_count = static_cast<std::uint32_t>(vertices.size() / 11);
        temp.index_count = static_cast<std::uint32_t>(indices.size());
        temp.vertices = vertices;
        temp.indices = indices;
        prepare_mesh_chunks(temp, 48.0);
        idx_ptr = &temp.indices;
        chunk_ptr = &temp.chunks;
    }

    const std::uint32_t v_bytes = static_cast<std::uint32_t>(vertices.size() * sizeof(float));
    const std::uint32_t i_bytes = static_cast<std::uint32_t>(idx_ptr->size() * sizeof(std::uint32_t));

    SDL_GPUBufferCreateInfo vb_info{};
    vb_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    vb_info.size = v_bytes;
    SDL_GPUBuffer* vb = SDL_CreateGPUBuffer(device_, &vb_info);
    if (!vb) throw std::runtime_error(std::string("SDL_CreateGPUBuffer (VB) failed: ") + SDL_GetError());

    SDL_GPUBufferCreateInfo ib_info{};
    ib_info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
    ib_info.size = i_bytes;
    SDL_GPUBuffer* ib = SDL_CreateGPUBuffer(device_, &ib_info);
    if (!ib) {
        SDL_ReleaseGPUBuffer(device_, vb);
        throw std::runtime_error(std::string("SDL_CreateGPUBuffer (IB) failed: ") + SDL_GetError());
    }

    // Cap CPU staging transfer buffer at 16 MiB (e.g. Yuehai road VB is ~43 MiB).
    constexpr std::uint32_t kUploadChunkBytes = 16u * 1024u * 1024u;
    const std::uint32_t tb_size = std::min(kUploadChunkBytes, std::max(v_bytes, i_bytes));
    SDL_GPUTransferBufferCreateInfo tb_info{};
    tb_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tb_info.size = tb_size;
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(device_, &tb_info);
    if (!tb) {
        SDL_ReleaseGPUBuffer(device_, vb);
        SDL_ReleaseGPUBuffer(device_, ib);
        throw std::runtime_error(std::string("SDL_CreateGPUTransferBuffer failed: ") + SDL_GetError());
    }

    auto upload_buffer_chunked = [&](SDL_GPUBuffer* dst, const void* src_bytes, std::uint32_t total_bytes) {
        const auto* ptr = static_cast<const std::uint8_t*>(src_bytes);
        std::uint32_t off = 0;
        while (off < total_bytes) {
            const std::uint32_t chunk = std::min(tb_size, total_bytes - off);
            void* mapped = SDL_MapGPUTransferBuffer(device_, tb, false);
            if (!mapped) {
                throw std::runtime_error(std::string("SDL_MapGPUTransferBuffer failed: ") + SDL_GetError());
            }
            std::memcpy(mapped, ptr + off, chunk);
            SDL_UnmapGPUTransferBuffer(device_, tb);

            SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
            SDL_GPUTransferBufferLocation src_loc{tb, 0};
            SDL_GPUBufferRegion dst_reg{dst, off, chunk};
            SDL_UploadToGPUBuffer(copy, &src_loc, &dst_reg, false);
            SDL_EndGPUCopyPass(copy);

            SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
            if (!fence) {
                throw std::runtime_error(std::string("SDL_SubmitGPUCommandBufferAndAcquireFence failed: ") + SDL_GetError());
            }
            SDL_WaitForGPUFences(device_, true, &fence, 1);
            SDL_ReleaseGPUFence(device_, fence);
            off += chunk;
        }
    };

    try {
        upload_buffer_chunked(vb, vertices.data(), v_bytes);
        upload_buffer_chunked(ib, idx_ptr->data(), i_bytes);
    } catch (...) {
        SDL_ReleaseGPUTransferBuffer(device_, tb);
        SDL_ReleaseGPUBuffer(device_, vb);
        SDL_ReleaseGPUBuffer(device_, ib);
        throw;
    }

    SDL_ReleaseGPUTransferBuffer(device_, tb);

    GpuSubmesh out;
    out.name = name;
    out.material_id = material_id;
    out.index_count = static_cast<std::uint32_t>(idx_ptr->size());
    out.gpu_bytes = static_cast<std::size_t>(v_bytes) + static_cast<std::size_t>(i_bytes);
    out.vertex_buffer = vb;
    out.index_buffer = ib;
    out.roughness = roughness;
    out.metallic = metallic;
    out.back_cull = back_cull;
    out.chunks = *chunk_ptr;
    return out;
}

void GpuRenderer::init(
    SDL_Window* window,
    const std::string& shader_dir,
    const MeshPack& pack,
    bool prefer_low_power,
    PresentModeChoice present_mode,
    bool enable_shadow_cache) {
    window_ = window;
    shadow_cache_enabled_ = enable_shadow_cache;

    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, prefer_low_power);
    device_ = SDL_CreateGPUDeviceWithProperties(props);
    SDL_DestroyProperties(props);
    if (!device_) {
        throw std::runtime_error(std::string("SDL_CreateGPUDeviceWithProperties (SPIR-V) failed: ") + SDL_GetError());
    }
    if (!SDL_ClaimWindowForGPUDevice(device_, window_)) {
        throw std::runtime_error(std::string("SDL_ClaimWindowForGPUDevice failed: ") + SDL_GetError());
    }

    SDL_GPUPresentMode chosen_mode = SDL_GPU_PRESENTMODE_VSYNC;
    active_present_mode_ = "vsync";
    if (present_mode == PresentModeChoice::Immediate &&
        SDL_WindowSupportsGPUPresentMode(device_, window_, SDL_GPU_PRESENTMODE_IMMEDIATE)) {
        chosen_mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
        active_present_mode_ = "immediate";
    } else if (present_mode == PresentModeChoice::Mailbox &&
        SDL_WindowSupportsGPUPresentMode(device_, window_, SDL_GPU_PRESENTMODE_MAILBOX)) {
        chosen_mode = SDL_GPU_PRESENTMODE_MAILBOX;
        active_present_mode_ = "mailbox";
    }
    SDL_SetGPUSwapchainParameters(device_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, chosen_mode);
    swapchain_format_ = SDL_GetGPUSwapchainTextureFormat(device_, window_);

    // Opt #5b: Prefer 32-bit R11G11B10_UFLOAT (half memory bandwidth vs 64-bit RGBA16F)
    if (SDL_GPUTextureSupportsFormat(
            device_,
            SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT,
            SDL_GPU_TEXTURETYPE_2D,
            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
        hdr_format_ = SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT;
        hdr_format_name_ = "R11G11B10F";
    } else {
        hdr_format_ = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        hdr_format_name_ = "RGBA16F";
    }

    const auto sdir = std::filesystem::path(shader_dir);
    SDL_GPUShader* sky_vs       = load_shader((sdir / "sky.vert.spv").string(),       SDL_GPU_SHADERSTAGE_VERTEX,   0, 0);
    SDL_GPUShader* sky_fs       = load_shader((sdir / "sky.frag.spv").string(),       SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
    SDL_GPUShader* world_vs     = load_shader((sdir / "world.vert.spv").string(),     SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* world_fs     = load_shader((sdir / "world.frag.spv").string(),     SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* shadow_vs    = load_shader((sdir / "shadow.vert.spv").string(),    SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* shadow_fs    = load_shader((sdir / "shadow.frag.spv").string(),    SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* rain_vs      = load_shader((sdir / "rain.vert.spv").string(),      SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* rain_fs      = load_shader((sdir / "rain.frag.spv").string(),      SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* glow_vs      = load_shader((sdir / "glow.vert.spv").string(),      SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* glow_fs      = load_shader((sdir / "glow.frag.spv").string(),      SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* post_vs      = load_shader((sdir / "post.vert.spv").string(),      SDL_GPU_SHADERSTAGE_VERTEX,   0, 0);
    SDL_GPUShader* ssao_fs      = load_shader((sdir / "ssao.frag.spv").string(),      SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    SDL_GPUShader* ssao_blur_fs = load_shader((sdir / "ssao_blur.frag.spv").string(), SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* tone_fs      = load_shader((sdir / "tone.frag.spv").string(),      SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* fxaa_fs      = load_shader((sdir / "fxaa.frag.spv").string(),      SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    SDL_GPUShader* hud_vs       = load_shader((sdir / "hud.vert.spv").string(),       SDL_GPU_SHADERSTAGE_VERTEX,   0, 0);
    SDL_GPUShader* hud_fs       = load_shader((sdir / "hud.frag.spv").string(),       SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);

    SDL_GPUColorTargetDescription hdr_desc{};
    hdr_desc.format = hdr_format_;

    SDL_GPUColorTargetDescription hdr_alpha_desc{};
    hdr_alpha_desc.format = hdr_format_;
    hdr_alpha_desc.blend_state.enable_blend = true;
    hdr_alpha_desc.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    hdr_alpha_desc.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    hdr_alpha_desc.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    hdr_alpha_desc.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    hdr_alpha_desc.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    hdr_alpha_desc.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    SDL_GPUColorTargetDescription hdr_add_desc{};
    hdr_add_desc.format = hdr_format_;
    hdr_add_desc.blend_state.enable_blend = true;
    hdr_add_desc.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    hdr_add_desc.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    hdr_add_desc.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    hdr_add_desc.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    hdr_add_desc.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    hdr_add_desc.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    SDL_GPUColorTargetDescription ao_desc{};
    ao_desc.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;

    SDL_GPUColorTargetDescription ldr_desc{};
    ldr_desc.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    SDL_GPUColorTargetDescription sw_desc{};
    sw_desc.format = swapchain_format_;

    SDL_GPUVertexBufferDescription vb_desc{};
    vb_desc.slot = 0;
    vb_desc.pitch = 11 * sizeof(float);
    vb_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attrs[4]{};
    attrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0};
    attrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 3 * sizeof(float)};
    attrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 6 * sizeof(float)};
    attrs[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 9 * sizeof(float)};

    // 1. Sky
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = sky_vs;
        pi.fragment_shader = sky_fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &hdr_desc;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        pi.depth_stencil_state.enable_depth_test = false;
        pi.depth_stencil_state.enable_depth_write = false;
        sky_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!sky_pipeline_) throw std::runtime_error(std::string("Sky pipeline failed: ") + SDL_GetError());
    }

    // 2. Shadow pipelines (CULL_BACK + CULL_NONE)
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = shadow_vs;
        pi.fragment_shader = shadow_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = &vb_desc;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = attrs;
        pi.vertex_input_state.num_vertex_attributes = 4;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        pi.rasterizer_state.enable_depth_bias = true;
        pi.rasterizer_state.depth_bias_constant_factor = 1.5f;
        pi.rasterizer_state.depth_bias_slope_factor = 2.0f;
        pi.target_info.num_color_targets = 0;
        pi.target_info.color_target_descriptions = nullptr;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;

        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
        shadow_cull_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        shadow_nocull_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!shadow_cull_pipeline_ || !shadow_nocull_pipeline_) {
            throw std::runtime_error(std::string("Shadow pipelines failed: ") + SDL_GetError());
        }
    }

    // 3. World pipelines (CULL_BACK + CULL_NONE)
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = world_vs;
        pi.fragment_shader = world_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = &vb_desc;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = attrs;
        pi.vertex_input_state.num_vertex_attributes = 4;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &hdr_desc;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;

        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
        world_cull_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        world_nocull_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        // Alpha-blended, no depth write variant for ghost rider and 3D route gates
        pi.target_info.color_target_descriptions = &hdr_alpha_desc;
        pi.depth_stencil_state.enable_depth_write = false;
        ghost_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!world_cull_pipeline_ || !world_nocull_pipeline_ || !ghost_pipeline_) {
            throw std::runtime_error(std::string("World/ghost pipelines failed: ") + SDL_GetError());
        }
    }

    // 4. Rain
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = rain_vs;
        pi.fragment_shader = rain_fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_LINELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &hdr_alpha_desc;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = false;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        rain_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!rain_pipeline_) throw std::runtime_error(std::string("Rain pipeline failed: ") + SDL_GetError());
    }

    // 5. Lamp Glow
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = glow_vs;
        pi.fragment_shader = glow_fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &hdr_add_desc;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = false;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        glow_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!glow_pipeline_) throw std::runtime_error(std::string("Glow pipeline failed: ") + SDL_GetError());
    }

    // 6. SSAO + Bilateral Blur
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = post_vs;
        pi.fragment_shader = ssao_fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &ao_desc;
        pi.target_info.has_depth_stencil_target = false;
        ssao_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        pi.fragment_shader = ssao_blur_fs;
        ssao_blur_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!ssao_pipeline_ || !ssao_blur_pipeline_) {
            throw std::runtime_error(std::string("SSAO pipelines failed: ") + SDL_GetError());
        }
    }

    // 7. Split AgX+AO Tone Pass (HDR + AO -> RGBA8 tone_target_)
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = post_vs;
        pi.fragment_shader = tone_fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &ldr_desc;
        pi.target_info.has_depth_stencil_target = false;
        tone_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!tone_pipeline_) throw std::runtime_error(std::string("Tone pipeline failed: ") + SDL_GetError());
    }

    // 8. FXAA Pass (Direct-to-Swapchain + RGBA8 Capture variant)
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = post_vs;
        pi.fragment_shader = fxaa_fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &sw_desc;
        pi.target_info.has_depth_stencil_target = false;
        fxaa_swapchain_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        pi.target_info.color_target_descriptions = &ldr_desc;
        fxaa_capture_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!fxaa_swapchain_pipeline_ || !fxaa_capture_pipeline_) {
            throw std::runtime_error(std::string("FXAA pipelines failed: ") + SDL_GetError());
        }
    }

    // 9. Native 2D HUD Overlay (Swapchain + RGBA8 Capture variants)
    {
        SDL_GPUColorTargetDescription sw_alpha{};
        sw_alpha.format = swapchain_format_;
        sw_alpha.blend_state.enable_blend = true;
        sw_alpha.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        sw_alpha.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        sw_alpha.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        sw_alpha.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        sw_alpha.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        sw_alpha.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

        SDL_GPUColorTargetDescription ldr_alpha = sw_alpha;
        ldr_alpha.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

        SDL_GPUVertexBufferDescription hvb{};
        hvb.slot = 0;
        hvb.pitch = sizeof(HudVertex);
        hvb.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

        SDL_GPUVertexAttribute hattrs[2]{};
        hattrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 0};
        hattrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 2 * sizeof(float)};

        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = hud_vs;
        pi.fragment_shader = hud_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = &hvb;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = hattrs;
        pi.vertex_input_state.num_vertex_attributes = 2;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &sw_alpha;
        pi.target_info.has_depth_stencil_target = false;
        hud_swapchain_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        pi.target_info.color_target_descriptions = &ldr_alpha;
        hud_capture_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!hud_swapchain_pipeline_ || !hud_capture_pipeline_) {
            throw std::runtime_error(std::string("HUD pipelines failed: ") + SDL_GetError());
        }
    }

    SDL_ReleaseGPUShader(device_, sky_vs);
    SDL_ReleaseGPUShader(device_, sky_fs);
    SDL_ReleaseGPUShader(device_, world_vs);
    SDL_ReleaseGPUShader(device_, world_fs);
    SDL_ReleaseGPUShader(device_, shadow_vs);
    SDL_ReleaseGPUShader(device_, shadow_fs);
    SDL_ReleaseGPUShader(device_, rain_vs);
    SDL_ReleaseGPUShader(device_, rain_fs);
    SDL_ReleaseGPUShader(device_, glow_vs);
    SDL_ReleaseGPUShader(device_, glow_fs);
    SDL_ReleaseGPUShader(device_, post_vs);
    SDL_ReleaseGPUShader(device_, ssao_fs);
    SDL_ReleaseGPUShader(device_, ssao_blur_fs);
    SDL_ReleaseGPUShader(device_, tone_fs);
    SDL_ReleaseGPUShader(device_, fxaa_fs);
    SDL_ReleaseGPUShader(device_, hud_vs);
    SDL_ReleaseGPUShader(device_, hud_fs);

    // Shadow depth targets & samplers
    {
        SDL_GPUTextureCreateInfo si{};
        si.type = SDL_GPU_TEXTURETYPE_2D;
        si.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        si.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        si.width = kShadowMapSize;
        si.height = kShadowMapSize;
        si.layer_count_or_depth = 1;
        si.num_levels = 1;
        shadow_target_ = SDL_CreateGPUTexture(device_, &si);
        if (shadow_cache_enabled_) {
            static_shadow_target_ = SDL_CreateGPUTexture(device_, &si);
        }
        if (!shadow_target_ || (shadow_cache_enabled_ && !static_shadow_target_)) {
            throw std::runtime_error(std::string("Failed to create shadow map texture: ") + SDL_GetError());
        }

        SDL_GPUSamplerCreateInfo ns{};
        ns.min_filter = SDL_GPU_FILTER_NEAREST;
        ns.mag_filter = SDL_GPU_FILTER_NEAREST;
        ns.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        ns.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ns.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ns.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        shadow_sampler_ = SDL_CreateGPUSampler(device_, &ns);

        SDL_GPUSamplerCreateInfo ls{};
        ls.min_filter = SDL_GPU_FILTER_LINEAR;
        ls.mag_filter = SDL_GPU_FILTER_LINEAR;
        ls.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        ls.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ls.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ls.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        linear_sampler_ = SDL_CreateGPUSampler(device_, &ls);

        if (!shadow_sampler_ || !linear_sampler_) {
            throw std::runtime_error(std::string("Failed to create GPU samplers: ") + SDL_GetError());
        }
    }

    bike_rear_ = {pack.rear[0], pack.rear[1], pack.rear[2]};
    bike_front_ = {pack.front[0], pack.front[1], pack.front[2]};
    bike_pivot_ = {pack.pivot[0], pack.pivot[1], pack.pivot[2]};
    bike_tyre_radius_ = pack.tyre_radius;

    for (const auto& sm : pack.submeshes) {
        if (sm.name.rfind("bike_", 0) != 0) continue;
        const bool back_cull = (sm.flags & SubmeshData::kFlagBackCull) != 0u;
        GpuSubmesh gpu_sm = upload_mesh_buffers(
            sm.name, sm.material_id, sm.vertices, sm.indices, sm.chunks, back_cull, false);
        bike_meshes_[sm.name] = std::move(gpu_sm);
    }
    replace_map_meshes(pack, false);
}

void GpuRenderer::load_vehicle_pack(VehicleId vehicle, const MeshPack& pack) {
    if (!device_) throw std::runtime_error("GpuRenderer not initialized");
    if (vehicle != VehicleId::Trail) return;
    for (auto& [_, m] : trail_meshes_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_, m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_, m.index_buffer);
    }
    trail_meshes_.clear();
    trail_rear_ = {pack.rear[0], pack.rear[1], pack.rear[2]};
    trail_front_ = {pack.front[0], pack.front[1], pack.front[2]};
    trail_pivot_ = {pack.pivot[0], pack.pivot[1], pack.pivot[2]};
    trail_swing_pivot_ = {-0.07, 0.453, 0.0};
    trail_tyre_radius_ = pack.tyre_radius > 0.0f ? pack.tyre_radius : 0.317;
    for (const auto& sm : pack.submeshes) {
        if (sm.name.rfind("trail_", 0) != 0) continue;
        const bool back_cull = (sm.flags & SubmeshData::kFlagBackCull) != 0u;
        GpuSubmesh gpu_sm = upload_mesh_buffers(
            sm.name, sm.material_id, sm.vertices, sm.indices, sm.chunks, back_cull, false);
        trail_meshes_[sm.name] = std::move(gpu_sm);
    }
    has_trail_pack_ = (trail_meshes_.find("trail_frame") != trail_meshes_.end() &&
                       trail_meshes_.find("trail_wheel") != trail_meshes_.end());
}

bool GpuRenderer::has_vehicle_pack(VehicleId vehicle) const {
    return (vehicle == VehicleId::Trail) ? has_trail_pack_ : !bike_meshes_.empty();
}

double GpuRenderer::replace_map_meshes(const MeshPack& pack, bool inject_upload_fail) {
    if (!device_) throw std::runtime_error("GpuRenderer not initialized");
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();

    std::vector<GpuSubmesh> staged;
    staged.reserve(pack.submeshes.size());
    auto release_vec = [&](std::vector<GpuSubmesh>& vec) {
        for (auto& m : vec) {
            if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_, m.vertex_buffer);
            if (m.index_buffer) SDL_ReleaseGPUBuffer(device_, m.index_buffer);
        }
        vec.clear();
    };

    try {
        std::size_t uploaded_static = 0;
        for (const auto& sm : pack.submeshes) {
            if (sm.name.rfind("bike_", 0) == 0) continue;
            const bool back_cull = (sm.flags & SubmeshData::kFlagBackCull) != 0u;
            const bool spatial_chunk = (sm.material_id == 0u || sm.material_id == 1u || sm.material_id == 2u || sm.material_id == 3u);
            staged.push_back(upload_mesh_buffers(
                sm.name, sm.material_id, sm.vertices, sm.indices, sm.chunks, back_cull, spatial_chunk));
            ++uploaded_static;
            if (inject_upload_fail && uploaded_static == 1u) {
                throw std::runtime_error("Injected GPU upload failure after partial submesh upload");
            }
        }
    } catch (...) {
        release_vec(staged);
        throw;
    }

    SDL_WaitForGPUIdle(device_);
    release_vec(static_meshes_);
    static_meshes_ = std::move(staged);
    lamp_sites_ = pack.lamp_sites;
    shadow_cache_valid_ = false;
    const auto t1 = Clock::now();
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

std::size_t GpuRenderer::gpu_static_mesh_bytes() const {
    std::size_t total = 0;
    for (const auto& m : static_meshes_) total += m.gpu_bytes;
    return total;
}

void GpuRenderer::release_external_meshes() {
    if (!device_) return;
    for (auto& m : external_meshes_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_, m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_, m.index_buffer);
    }
    external_meshes_.clear();
}

void GpuRenderer::set_external_model(const ExternalModel& model) {
    if (!device_) return;
    SDL_WaitForGPUIdle(device_);
    release_external_meshes();
    for (const auto& sm : model.submeshes) {
        external_meshes_.push_back(
            upload_mesh_buffers(sm.name, 6u, sm.vertices, sm.indices, {}, true, false, sm.roughness, sm.metallic));
    }
    shadow_cache_valid_ = false;
}

void GpuRenderer::clear_external_model() {
    if (!device_) return;
    SDL_WaitForGPUIdle(device_);
    release_external_meshes();
    shadow_cache_valid_ = false;
}

void GpuRenderer::ensure_targets(std::uint32_t w, std::uint32_t h) {
    if (hdr_target_ && wet_scene_ && ssao_raw_ && ssao_blur_ && tone_target_ && color_target_ && depth_target_ &&
        target_w_ == w && target_h_ == h) {
        return;
    }
    if (hdr_target_)   { SDL_ReleaseGPUTexture(device_, hdr_target_);   hdr_target_ = nullptr; }
    if (wet_scene_)    { SDL_ReleaseGPUTexture(device_, wet_scene_);    wet_scene_ = nullptr; }
    if (ssao_raw_)     { SDL_ReleaseGPUTexture(device_, ssao_raw_);     ssao_raw_ = nullptr; }
    if (ssao_blur_)    { SDL_ReleaseGPUTexture(device_, ssao_blur_);    ssao_blur_ = nullptr; }
    if (tone_target_)  { SDL_ReleaseGPUTexture(device_, tone_target_);  tone_target_ = nullptr; }
    if (color_target_) { SDL_ReleaseGPUTexture(device_, color_target_); color_target_ = nullptr; }
    if (depth_target_) { SDL_ReleaseGPUTexture(device_, depth_target_); depth_target_ = nullptr; }

    SDL_GPUTextureCreateInfo hi{};
    hi.type = SDL_GPU_TEXTURETYPE_2D;
    hi.format = hdr_format_;
    hi.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    hi.width = w;
    hi.height = h;
    hi.layer_count_or_depth = 1;
    hi.num_levels = 1;
    hdr_target_ = SDL_CreateGPUTexture(device_, &hi);

    wet_w_ = std::max(1u, w >> 2);
    wet_h_ = std::max(1u, h >> 2);
    SDL_GPUTextureCreateInfo wi = hi;
    wi.width = wet_w_;
    wi.height = wet_h_;
    wet_scene_ = SDL_CreateGPUTexture(device_, &wi);

    ao_w_ = std::max(1u, w >> 1);
    ao_h_ = std::max(1u, h >> 1);
    SDL_GPUTextureCreateInfo ai{};
    ai.type = SDL_GPU_TEXTURETYPE_2D;
    ai.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
    ai.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ai.width = ao_w_;
    ai.height = ao_h_;
    ai.layer_count_or_depth = 1;
    ai.num_levels = 1;
    ssao_raw_ = SDL_CreateGPUTexture(device_, &ai);
    ssao_blur_ = SDL_CreateGPUTexture(device_, &ai);

    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = w;
    ci.height = h;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    tone_target_ = SDL_CreateGPUTexture(device_, &ci);
    color_target_ = SDL_CreateGPUTexture(device_, &ci);

    SDL_GPUTextureCreateInfo di{};
    di.type = SDL_GPU_TEXTURETYPE_2D;
    di.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    di.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    di.width = w;
    di.height = h;
    di.layer_count_or_depth = 1;
    di.num_levels = 1;
    depth_target_ = SDL_CreateGPUTexture(device_, &di);

    if (!hdr_target_ || !wet_scene_ || !ssao_raw_ || !ssao_blur_ || !tone_target_ || !color_target_ || !depth_target_) {
        throw std::runtime_error(std::string("Failed to create GPU render targets: ") + SDL_GetError());
    }
    target_w_ = w;
    target_h_ = h;
}

void GpuRenderer::ensure_dyn_mesh_buffers(
    SDL_GPUBuffer*& vb, SDL_GPUBuffer*& ib, SDL_GPUTransferBuffer*& tb,
    std::uint32_t& vb_cap, std::uint32_t& ib_cap, std::uint32_t& tb_cap,
    std::uint32_t v_bytes, std::uint32_t i_bytes) {
    if (v_bytes > vb_cap) {
        if (vb) SDL_ReleaseGPUBuffer(device_, vb);
        vb_cap = std::max(v_bytes, 256u * 1024u);
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        bi.size = vb_cap;
        vb = SDL_CreateGPUBuffer(device_, &bi);
    }
    if (i_bytes > ib_cap) {
        if (ib) SDL_ReleaseGPUBuffer(device_, ib);
        ib_cap = std::max(i_bytes, 64u * 1024u);
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_INDEX;
        bi.size = ib_cap;
        ib = SDL_CreateGPUBuffer(device_, &bi);
    }
    const std::uint32_t total = v_bytes + i_bytes;
    if (total > tb_cap) {
        if (tb) SDL_ReleaseGPUTransferBuffer(device_, tb);
        tb_cap = std::max(total, 320u * 1024u);
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = tb_cap;
        tb = SDL_CreateGPUTransferBuffer(device_, &ti);
    }
}

void GpuRenderer::ensure_hud_buffers(std::uint32_t v_bytes) {
    if (v_bytes > hud_vb_cap_) {
        if (hud_vb_) SDL_ReleaseGPUBuffer(device_, hud_vb_);
        hud_vb_cap_ = std::max(v_bytes, 512u * 1024u);
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        bi.size = hud_vb_cap_;
        hud_vb_ = SDL_CreateGPUBuffer(device_, &bi);
    }
    if (v_bytes > hud_tb_cap_) {
        if (hud_tb_) SDL_ReleaseGPUTransferBuffer(device_, hud_tb_);
        hud_tb_cap_ = std::max(v_bytes, 512u * 1024u);
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = hud_tb_cap_;
        hud_tb_ = SDL_CreateGPUTransferBuffer(device_, &ti);
    }
}

FrameGpuStats GpuRenderer::render_frame(
    const CameraFrame& cam,
    const Rider& rider,
    bool is_rain,
    double time_sec,
    const ExternalInstance* external,
    const std::string& capture_bmp_path,
    GpuProfileMode profile_mode,
    const GhostPose* ghost,
    const std::vector<RouteGate>* gates,
    int active_gate_index,
    bool workshop_mode,
    const std::vector<HudVertex>* hud_verts,
    const float* bike_paint_rgb) {
    FrameGpuStats stats{};
    const bool per_stage = (profile_mode == GpuProfileMode::PerStage);

    int pix_w = 1280, pix_h = 720;
    SDL_GetWindowSizeInPixels(window_, &pix_w, &pix_h);
    if (pix_w <= 0 || pix_h <= 0) return stats;

    SDL_GPUCommandBuffer* cmd = nullptr;
    SDL_GPUTexture* swapchain = nullptr;
    std::uint32_t sw_w = static_cast<std::uint32_t>(pix_w);
    std::uint32_t sw_h = static_cast<std::uint32_t>(pix_h);

    if (!per_stage) {
        cmd = SDL_AcquireGPUCommandBuffer(device_);
        if (!cmd) return stats;
        const auto t_sw = SteadyClock::now();
        const bool got_sw = SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window_, &swapchain, &sw_w, &sw_h);
        stats.swapchain_wait_ms = ms_since(t_sw);
        if (!got_sw || !swapchain || sw_w == 0 || sw_h == 0) {
            SDL_CancelGPUCommandBuffer(cmd);
            return stats;
        }
    }

    ensure_targets(sw_w, sw_h);

    // Compute bicycle or trail motorcycle pose
    const bool rider_is_trail = (rider.vehicle == VehicleId::Trail && has_trail_pack_);
    const double pitch = rider.has_terrain_contact ? rider.terrain_contact.pitch : 0.0;
    const Vec3 rpos = {rider.position.x, rider.position.y + 0.004, rider.position.z};
    const Mat4 root = mat4_placement(rpos, rider.lean, -rider.heading, pitch);
    Mat4 trail_chassis = root;
    Mat4 trail_swing = root;
    Mat4 fork, steer, body_world = root;
    Vec3 front_hub{};
    double turn = 0.0, spin = 0.0;
    RiderLimbsMesh limbs;

    auto compute_trail_suspension = [&](const Mat4& base_root, double f_tr, double r_tr, Mat4& out_chassis, Mat4& out_swing) {
        if (f_tr == 0.0 && r_tr == 0.0) {
            out_chassis = base_root;
            out_swing = base_root;
            return;
        }
        const double limit = 0.165 * 0.625;
        const double drop = clamp(r_tr, -limit, limit);
        const double s_pitch = std::atan2(drop - clamp(f_tr, -limit, limit), trail_front_.x - trail_rear_.x);
        const Vec3 axis{trail_rear_.x, trail_rear_.y - drop, 0.0};
        const Mat4 mount = mat4_multiply(mat4_placement(axis, 0.0, 0.0, s_pitch),
                                         mat4_placement({-trail_rear_.x, -trail_rear_.y, 0.0}));
        out_chassis = mat4_multiply(base_root, mount);
        const double x = trail_swing_pivot_.x - trail_rear_.x;
        const double y = trail_swing_pivot_.y - trail_rear_.y;
        const Vec3 mp = mat4_transform_point(mount, trail_swing_pivot_);
        const double u = mp.x - trail_rear_.x;
        const double v = mp.y - trail_rear_.y;
        const double angle = std::atan2(v, u) - std::atan2(y, x);
        Mat4 arm = mat4_placement(trail_rear_, 0.0, 0.0, angle);
        const double base_len = std::hypot(x, y);
        const double ratio = (base_len > 1e-6) ? (std::hypot(u, v) / base_len) : 1.0;
        arm.m[0] *= static_cast<float>(ratio);
        arm.m[1] *= static_cast<float>(ratio);
        arm.m[4] *= static_cast<float>(ratio);
        arm.m[5] *= static_cast<float>(ratio);
        out_swing = mat4_multiply(base_root, mat4_multiply(arm, mat4_placement({-trail_rear_.x, -trail_rear_.y, -trail_rear_.z})));
    };

    if (rider_is_trail) {
        const double f_tr = rider.has_suspension ? rider.suspension.front.travel : 0.0;
        const double r_tr = rider.has_suspension ? rider.suspension.rear.travel : 0.0;
        compute_trail_suspension(root, f_tr, r_tr, trail_chassis, trail_swing);
        turn = -0.25 * rider.steering;
        spin = -rider.travel / trail_tyre_radius_;
        fork = mat4_placement(trail_pivot_, 0.0, turn, 0.0);
        steer = mat4_multiply(fork, mat4_placement({-trail_pivot_.x, -trail_pivot_.y, -trail_pivot_.z}));
        front_hub = mat4_transform_point(steer, trail_front_);
    } else {
        turn = -0.253 * rider.steering;
        spin = -rider.travel / bike_tyre_radius_;
        fork = mat4_placement(bike_pivot_, 0.0, turn, 0.0);
        steer = mat4_multiply(fork, mat4_placement({-bike_pivot_.x, -bike_pivot_.y, -bike_pivot_.z}));
        front_hub = mat4_transform_point(steer, bike_front_);

        limbs = limbs_builder_.build(rider, steer);
        body_world = mat4_multiply(root, limbs.body_pose);

        const std::uint32_t limb_v_bytes = static_cast<std::uint32_t>(limbs.vertices.size() * sizeof(float));
        const std::uint32_t limb_i_bytes = static_cast<std::uint32_t>(limbs.indices.size() * sizeof(std::uint32_t));
        if (limb_v_bytes > 0 && limb_i_bytes > 0) {
            ensure_dyn_mesh_buffers(limb_vb_, limb_ib_, limb_tb_, limb_vb_cap_, limb_ib_cap_, limb_tb_cap_, limb_v_bytes, limb_i_bytes);
            void* mapped = SDL_MapGPUTransferBuffer(device_, limb_tb_, true);
            std::memcpy(mapped, limbs.vertices.data(), limb_v_bytes);
            std::memcpy(static_cast<char*>(mapped) + limb_v_bytes, limbs.indices.data(), limb_i_bytes);
            SDL_UnmapGPUTransferBuffer(device_, limb_tb_);

            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(c);
            SDL_GPUTransferBufferLocation src_v{limb_tb_, 0};
            SDL_GPUBufferRegion dst_v{limb_vb_, 0, limb_v_bytes};
            SDL_UploadToGPUBuffer(copy, &src_v, &dst_v, true);
            SDL_GPUTransferBufferLocation src_i{limb_tb_, limb_v_bytes};
            SDL_GPUBufferRegion dst_i{limb_ib_, 0, limb_i_bytes};
            SDL_UploadToGPUBuffer(copy, &src_i, &dst_i, true);
            SDL_EndGPUCopyPass(copy);
            if (per_stage) stats.limbs_upload_ms = submit_and_wait_ms(c);
        }
    }

    // Optional ghost rider/vehicle pose & upload
    const bool ghost_is_trail = (ghost != nullptr && ghost->vehicle == VehicleId::Trail && has_trail_pack_);
    Mat4 ghost_root, ghost_fork, ghost_steer, ghost_body_world;
    Vec3 ghost_front_hub{};
    double ghost_turn = 0.0, ghost_spin = 0.0;
    std::uint32_t ghost_limb_idx_count = 0;
    if (ghost != nullptr) {
        const Vec3 gpos = {ghost->position.x, ghost->position.y + 0.004, ghost->position.z};
        ghost_root = mat4_placement(gpos, 0.0, -ghost->heading, 0.0);
        if (ghost_is_trail) {
            ghost_turn = -0.25 * ghost->steering;
            ghost_spin = -ghost->travel / trail_tyre_radius_;
            ghost_fork = mat4_placement(trail_pivot_, 0.0, ghost_turn, 0.0);
            ghost_steer = mat4_multiply(ghost_fork, mat4_placement({-trail_pivot_.x, -trail_pivot_.y, -trail_pivot_.z}));
            ghost_front_hub = mat4_transform_point(ghost_steer, trail_front_);
        } else {
            Rider gr{};
            gr.position = ghost->position;
            gr.heading = ghost->heading;
            gr.speed = ghost->speed;
            gr.travel = ghost->travel;
            gr.steering = ghost->steering;
            gr.lean = 0.0;
            ghost_turn = -0.253 * ghost->steering;
            ghost_spin = -ghost->travel / bike_tyre_radius_;
            ghost_fork = mat4_placement(bike_pivot_, 0.0, ghost_turn, 0.0);
            ghost_steer = mat4_multiply(ghost_fork, mat4_placement({-bike_pivot_.x, -bike_pivot_.y, -bike_pivot_.z}));
            ghost_front_hub = mat4_transform_point(ghost_steer, bike_front_);
            const RiderLimbsMesh& glimbs = ghost_limbs_builder_.build(gr, ghost_steer);
            ghost_body_world = mat4_multiply(ghost_root, glimbs.body_pose);
            const std::uint32_t gv_bytes = static_cast<std::uint32_t>(glimbs.vertices.size() * sizeof(float));
            const std::uint32_t gi_bytes = static_cast<std::uint32_t>(glimbs.indices.size() * sizeof(std::uint32_t));
            if (gv_bytes > 0 && gi_bytes > 0) {
                ghost_limb_idx_count = static_cast<std::uint32_t>(glimbs.indices.size());
                ensure_dyn_mesh_buffers(ghost_limb_vb_, ghost_limb_ib_, ghost_limb_tb_,
                                        ghost_limb_vb_cap_, ghost_limb_ib_cap_, ghost_limb_tb_cap_, gv_bytes, gi_bytes);
                void* mapped = SDL_MapGPUTransferBuffer(device_, ghost_limb_tb_, true);
                std::memcpy(mapped, glimbs.vertices.data(), gv_bytes);
                std::memcpy(static_cast<char*>(mapped) + gv_bytes, glimbs.indices.data(), gi_bytes);
                SDL_UnmapGPUTransferBuffer(device_, ghost_limb_tb_);
                SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
                SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(c);
                SDL_GPUTransferBufferLocation sv{ghost_limb_tb_, 0};
                SDL_GPUBufferRegion dv{ghost_limb_vb_, 0, gv_bytes};
                SDL_UploadToGPUBuffer(copy, &sv, &dv, true);
                SDL_GPUTransferBufferLocation si{ghost_limb_tb_, gv_bytes};
                SDL_GPUBufferRegion di{ghost_limb_ib_, 0, gi_bytes};
                SDL_UploadToGPUBuffer(copy, &si, &di, true);
                SDL_EndGPUCopyPass(copy);
                if (per_stage) submit_and_wait_ms(c);
            }
        }
    }

    // Optional 3D route checkpoint gates geometry upload
    std::uint32_t gate_idx_count = 0;
    if (gates != nullptr && !gates->empty()) {
        std::vector<float> gv;
        std::vector<std::uint32_t> gi;
        build_gates_geometry(*gates, active_gate_index, workshop_mode, gv, gi);
        if (!gv.empty() && !gi.empty()) {
            const std::uint32_t gvb = static_cast<std::uint32_t>(gv.size() * sizeof(float));
            const std::uint32_t gib = static_cast<std::uint32_t>(gi.size() * sizeof(std::uint32_t));
            gate_idx_count = static_cast<std::uint32_t>(gi.size());
            ensure_dyn_mesh_buffers(gate_vb_, gate_ib_, gate_tb_, gate_vb_cap_, gate_ib_cap_, gate_tb_cap_, gvb, gib);
            void* mapped = SDL_MapGPUTransferBuffer(device_, gate_tb_, true);
            std::memcpy(mapped, gv.data(), gvb);
            std::memcpy(static_cast<char*>(mapped) + gvb, gi.data(), gib);
            SDL_UnmapGPUTransferBuffer(device_, gate_tb_);
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(c);
            SDL_GPUTransferBufferLocation sv{gate_tb_, 0};
            SDL_GPUBufferRegion dv{gate_vb_, 0, gvb};
            SDL_UploadToGPUBuffer(copy, &sv, &dv, true);
            SDL_GPUTransferBufferLocation si{gate_tb_, gvb};
            SDL_GPUBufferRegion di{gate_ib_, 0, gib};
            SDL_UploadToGPUBuffer(copy, &si, &di, true);
            SDL_EndGPUCopyPass(copy);
            if (per_stage) submit_and_wait_ms(c);
        }
    }

    // Optional 2D HUD overlay upload
    std::uint32_t hud_vert_count = 0;
    if (hud_verts != nullptr && !hud_verts->empty()) {
        const std::uint32_t hvb = static_cast<std::uint32_t>(hud_verts->size() * sizeof(HudVertex));
        hud_vert_count = static_cast<std::uint32_t>(hud_verts->size());
        ensure_hud_buffers(hvb);
        void* mapped = SDL_MapGPUTransferBuffer(device_, hud_tb_, true);
        std::memcpy(mapped, hud_verts->data(), hvb);
        SDL_UnmapGPUTransferBuffer(device_, hud_tb_);
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(c);
        SDL_GPUTransferBufferLocation sv{hud_tb_, 0};
        SDL_GPUBufferRegion dv{hud_vb_, 0, hvb};
        SDL_UploadToGPUBuffer(copy, &sv, &dv, true);
        SDL_EndGPUCopyPass(copy);
        if (per_stage) submit_and_wait_ms(c);
    }

    float sun_dir[3] = {is_rain ? 0.36f : -0.55f, is_rain ? 0.74f : 0.63f, is_rain ? 0.56f : 0.54f};
    normalize3(sun_dir);

    Mat4 light_vp;
    bool refresh_static_shadow = false;
    if (shadow_cache_enabled_) {
        const double moved = std::hypot(rider.position.x - shadow_anchor_.x, rider.position.z - shadow_anchor_.z);
        if (!shadow_cache_valid_ || shadow_cache_rain_ != is_rain || moved > 8.0) {
            shadow_anchor_ = rider.position;
            shadow_cache_rain_ = is_rain;
            cached_light_vp_ = compute_light_vp(shadow_anchor_, sun_dir, 42.0, kShadowMapSize);
            shadow_cache_valid_ = true;
            refresh_static_shadow = true;
        }
        light_vp = cached_light_vp_;
    } else {
        light_vp = compute_light_vp(rider.position, sun_dir, 34.0, kShadowMapSize);
    }

    const FrustumPlanes cam_frustum = extract_frustum_planes_zo(cam.vp);
    const FrustumPlanes light_frustum = extract_frustum_planes_zo(light_vp);

    const Mat4 ident = mat4_identity();
    const bool draw_external = (external && external->visible && !external_meshes_.empty());
    const Mat4 ext_model = draw_external ? mat4_placement(external->position, 0.0, external->yaw, 0.0) : ident;

    // Local Lights selection
    GlowUBO glow{};
    std::memcpy(glow.vp, cam.vp.m.data(), sizeof(glow.vp));
    glow.eye[0] = static_cast<float>(cam.eye.x);
    glow.eye[1] = static_cast<float>(cam.eye.y);
    glow.eye[2] = static_cast<float>(cam.eye.z);
    glow.right[0] = static_cast<float>(cam.right.x);
    glow.right[1] = static_cast<float>(cam.right.y);
    glow.right[2] = static_cast<float>(cam.right.z);
    glow.up[0] = static_cast<float>(cam.up.x);
    glow.up[1] = static_cast<float>(cam.up.y);
    glow.up[2] = static_cast<float>(cam.up.z);

    int street_count = 0;
    int glow_count = 0;
    float bounds_min_x = 1e9f, bounds_min_z = 1e9f, bounds_max_x = -1e9f, bounds_max_z = -1e9f;

    const float rain_light_level = is_rain ? 0.68f : 0.0f;
    if (rain_light_level > 0.001f && !lamp_sites_.empty()) {
        constexpr double kLampRange = 42.0;
        constexpr double kLampRangeSq = kLampRange * kLampRange;
        struct NearLamp { Vec3 pos; double d2; };
        std::vector<NearLamp> near_lamps;
        near_lamps.reserve(8);
        for (const auto& s : lamp_sites_) {
            const double dx = s.x - rider.position.x;
            const double dz = s.z - rider.position.z;
            const double d2 = dx * dx + dz * dz;
            if (d2 < kLampRangeSq) near_lamps.push_back({s, d2});
        }
        std::sort(near_lamps.begin(), near_lamps.end(), [](const NearLamp& a, const NearLamp& b) { return a.d2 < b.d2; });
        street_count = std::min(4, static_cast<int>(near_lamps.size()));
        for (int i = 0; i < street_count; ++i) {
            const auto& nl = near_lamps[static_cast<std::size_t>(i)];
            const float dist = static_cast<float>(std::sqrt(nl.d2));
            const float strength = static_cast<float>(clamp((kLampRange - dist) / 8.0, 0.0, 1.0)) * rain_light_level;
            glow.light_site[i][0] = static_cast<float>(nl.pos.x);
            glow.light_site[i][1] = static_cast<float>(nl.pos.y);
            glow.light_site[i][2] = static_cast<float>(nl.pos.z);
            glow.light_rgb[i][0] = 1.38f * strength;
            glow.light_rgb[i][1] = 0.76f * strength;
            glow.light_rgb[i][2] = 0.33f * strength;
            glow.light_lens[i][3] = 0.16f;
            bounds_min_x = std::min(bounds_min_x, static_cast<float>(nl.pos.x));
            bounds_min_z = std::min(bounds_min_z, static_cast<float>(nl.pos.z));
            bounds_max_x = std::max(bounds_max_x, static_cast<float>(nl.pos.x));
            bounds_max_z = std::max(bounds_max_z, static_cast<float>(nl.pos.z));
        }
        if (street_count > 0) {
            bounds_min_x -= 9.5f; bounds_min_z -= 9.5f;
            bounds_max_x += 9.5f; bounds_max_z += 9.5f;
        }
    }
    glow_count = street_count;

    const Vec3 fwd_dir{std::cos(rider.heading), 0.0, std::sin(rider.heading)};
    const float brake_k = static_cast<float>(clamp(rider.brake, 0.0, 1.0));
    if (rain_light_level > 0.01f && glow_count < 6) {
        const Vec3 front_lamp = rider_is_trail
            ? mat4_transform_point(mat4_multiply(trail_chassis, fork), {0.595 - trail_pivot_.x, 0.822 - trail_pivot_.y, 0.0})
            : mat4_transform_point(root, {0.559, 1.002, 0.0});
        glow.light_site[glow_count][0] = static_cast<float>(front_lamp.x);
        glow.light_site[glow_count][1] = static_cast<float>(front_lamp.y);
        glow.light_site[glow_count][2] = static_cast<float>(front_lamp.z);
        glow.light_rgb[glow_count][0] = 3.1f * rain_light_level;
        glow.light_rgb[glow_count][1] = 2.9f * rain_light_level;
        glow.light_rgb[glow_count][2] = 2.35f * rain_light_level;
        glow.light_lens[glow_count][0] = static_cast<float>(fwd_dir.x);
        glow.light_lens[glow_count][2] = static_cast<float>(fwd_dir.z);
        glow.light_lens[glow_count][3] = 0.072f;
        ++glow_count;
    }
    const float rear_strength = std::max(rain_light_level, brake_k * 0.78f);
    if (rear_strength > 0.01f && glow_count < 6) {
        const Vec3 rear_lamp = rider_is_trail
            ? mat4_transform_point(trail_chassis, {-0.60, 0.662, 0.0})
            : mat4_transform_point(root, {-0.435, 0.872, 0.0});
        glow.light_site[glow_count][0] = static_cast<float>(rear_lamp.x);
        glow.light_site[glow_count][1] = static_cast<float>(rear_lamp.y);
        glow.light_site[glow_count][2] = static_cast<float>(rear_lamp.z);
        glow.light_rgb[glow_count][0] = static_cast<float>(mix(0.95, 4.4, brake_k)) * rear_strength;
        glow.light_rgb[glow_count][1] = static_cast<float>(mix(0.056, 0.19, brake_k)) * rear_strength;
        glow.light_rgb[glow_count][2] = static_cast<float>(mix(0.031, 0.064, brake_k)) * rear_strength;
        glow.light_lens[glow_count][0] = static_cast<float>(-fwd_dir.x);
        glow.light_lens[glow_count][2] = static_cast<float>(-fwd_dir.z);
        glow.light_lens[glow_count][3] = 0.062f;
        ++glow_count;
    }

    // Helper: draw a chunked submesh with frustum culling + contiguous range merging
    auto draw_chunked_indices = [&](SDL_GPURenderPass* pass, const GpuSubmesh& m, const FrustumPlanes& frustum,
                                    std::uint32_t& draw_calls, std::uint32_t& tris) {
        SDL_GPUBufferBinding vbb{m.vertex_buffer, 0};
        SDL_GPUBufferBinding ibb{m.index_buffer, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
        SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);

        if (m.chunks.empty()) {
            SDL_DrawGPUIndexedPrimitives(pass, m.index_count, 1, 0, 0, 0);
            ++draw_calls;
            tris += m.index_count / 3;
            return;
        }

        std::uint32_t run_start = 0;
        std::uint32_t run_count = 0;
        auto flush = [&]() {
            if (run_count > 0) {
                SDL_DrawGPUIndexedPrimitives(pass, run_count, 1, run_start, 0, 0);
                ++draw_calls;
                tris += run_count / 3;
                run_count = 0;
            }
        };
        for (const auto& ch : m.chunks) {
            if (aabb_intersects_frustum(frustum, ch.aabb_min, ch.aabb_max)) {
                if (run_count == 0) {
                    run_start = ch.first_index;
                    run_count = ch.index_count;
                } else if (run_start + run_count == ch.first_index) {
                    run_count += ch.index_count;
                } else {
                    flush();
                    run_start = ch.first_index;
                    run_count = ch.index_count;
                }
            } else {
                flush();
            }
        }
        flush();
    };

    // -------------------------------------------------------------------------
    // Pass 1: Directional Shadow Map Depth Pass (Chunk Frustum Culled + Backface Culled)
    // -------------------------------------------------------------------------
    {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        ShadowUBO subo{};
        std::memcpy(subo.light_vp, light_vp.m.data(), sizeof(subo.light_vp));

        auto draw_shadow_static = [&](SDL_GPURenderPass* spass) {
            SDL_GPUGraphicsPipeline* bound = nullptr;
            std::memcpy(subo.model, ident.m.data(), sizeof(subo.model));
            SDL_PushGPUVertexUniformData(c, 0, &subo, sizeof(subo));
            for (const auto& m : static_meshes_) {
                if (m.material_id == 4 || m.material_id == 7) continue;
                SDL_GPUGraphicsPipeline* want = m.back_cull ? shadow_cull_pipeline_ : shadow_nocull_pipeline_;
                if (want != bound) {
                    SDL_BindGPUGraphicsPipeline(spass, want);
                    bound = want;
                }
                draw_chunked_indices(spass, m, light_frustum, stats.draw_calls_shadow, stats.tris_shadow);
            }
        };

        auto draw_shadow_dynamic = [&](SDL_GPURenderPass* spass) {
            SDL_GPUGraphicsPipeline* bound = nullptr;
            auto draw_one = [&](SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count, bool cull, const Mat4& model) {
                SDL_GPUGraphicsPipeline* want = cull ? shadow_cull_pipeline_ : shadow_nocull_pipeline_;
                if (want != bound) {
                    SDL_BindGPUGraphicsPipeline(spass, want);
                    bound = want;
                }
                std::memcpy(subo.model, model.m.data(), sizeof(subo.model));
                SDL_PushGPUVertexUniformData(c, 0, &subo, sizeof(subo));
                SDL_GPUBufferBinding vbb{vb, 0};
                SDL_GPUBufferBinding ibb{ib, 0};
                SDL_BindGPUVertexBuffers(spass, 0, &vbb, 1);
                SDL_BindGPUIndexBuffer(spass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
                SDL_DrawGPUIndexedPrimitives(spass, idx_count, 1, 0, 0, 0);
                ++stats.draw_calls_shadow;
                stats.tris_shadow += idx_count / 3;
            };

            if (rider_is_trail) {
                if (auto it = trail_meshes_.find("trail_frame"); it != trail_meshes_.end())
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, it->second.back_cull, trail_chassis);
                if (auto it = trail_meshes_.find("trail_body"); it != trail_meshes_.end())
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, it->second.back_cull, trail_chassis);
                if (auto it = trail_meshes_.find("trail_steering"); it != trail_meshes_.end())
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, it->second.back_cull, mat4_multiply(trail_chassis, fork));
                if (auto it = trail_meshes_.find("trail_fork_lower"); it != trail_meshes_.end())
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, it->second.back_cull, mat4_multiply(root, fork));
                if (auto it = trail_meshes_.find("trail_swing"); it != trail_meshes_.end())
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, it->second.back_cull, trail_swing);
                if (auto it = trail_meshes_.find("trail_wheel"); it != trail_meshes_.end()) {
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, false, mat4_multiply(root, mat4_placement(trail_rear_, 0.0, 0.0, spin)));
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, false, mat4_multiply(root, mat4_placement(front_hub, 0.0, turn, spin)));
                }
            } else {
                if (auto it = bike_meshes_.find("bike_frame"); it != bike_meshes_.end()) {
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, it->second.back_cull, root);
                }
                if (auto it = bike_meshes_.find("bike_body"); it != bike_meshes_.end()) {
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, it->second.back_cull, body_world);
                }
                if (auto it = bike_meshes_.find("bike_steering"); it != bike_meshes_.end()) {
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, it->second.back_cull, mat4_multiply(root, fork));
                }
                if (auto it = bike_meshes_.find("bike_fork_lower"); it != bike_meshes_.end()) {
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, it->second.back_cull, mat4_multiply(root, fork));
                }
                if (auto it = bike_meshes_.find("bike_wheel"); it != bike_meshes_.end()) {
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, false, mat4_multiply(root, mat4_placement(bike_rear_, 0.0, 0.0, spin)));
                    draw_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, false, mat4_multiply(root, mat4_placement(front_hub, 0.0, turn, spin)));
                }
                if (limb_vb_ && limb_ib_ && !limbs.indices.empty()) {
                    draw_one(limb_vb_, limb_ib_, static_cast<std::uint32_t>(limbs.indices.size()), false, root);
                }
            }
            if (draw_external) {
                for (const auto& m : external_meshes_) {
                    draw_one(m.vertex_buffer, m.index_buffer, m.index_count, m.back_cull, ext_model);
                }
            }
        };

        if (shadow_cache_enabled_) {
            if (refresh_static_shadow) {
                SDL_GPUDepthStencilTargetInfo sdepth{};
                sdepth.texture = static_shadow_target_;
                sdepth.load_op = SDL_GPU_LOADOP_CLEAR;
                sdepth.store_op = SDL_GPU_STOREOP_STORE;
                sdepth.clear_depth = 1.0f;
                SDL_GPURenderPass* spass = SDL_BeginGPURenderPass(c, nullptr, 0, &sdepth);
                draw_shadow_static(spass);
                SDL_EndGPURenderPass(spass);
            }
            // Copy cached static depth -> shadow_target_ and overlay dynamic rider/bike
            SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(c);
            SDL_GPUTextureLocation src_loc{};
            src_loc.texture = static_shadow_target_;
            SDL_GPUTextureLocation dst_loc{};
            dst_loc.texture = shadow_target_;
            SDL_CopyGPUTextureToTexture(cp, &src_loc, &dst_loc, kShadowMapSize, kShadowMapSize, 1, true);
            SDL_EndGPUCopyPass(cp);

            SDL_GPUDepthStencilTargetInfo ddepth{};
            ddepth.texture = shadow_target_;
            ddepth.load_op = SDL_GPU_LOADOP_LOAD;
            ddepth.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* dpass = SDL_BeginGPURenderPass(c, nullptr, 0, &ddepth);
            draw_shadow_dynamic(dpass);
            SDL_EndGPURenderPass(dpass);
        } else {
            SDL_GPUDepthStencilTargetInfo sdepth{};
            sdepth.texture = shadow_target_;
            sdepth.load_op = SDL_GPU_LOADOP_CLEAR;
            sdepth.store_op = SDL_GPU_STOREOP_STORE;
            sdepth.clear_depth = 1.0f;
            SDL_GPURenderPass* spass = SDL_BeginGPURenderPass(c, nullptr, 0, &sdepth);
            draw_shadow_static(spass);
            draw_shadow_dynamic(spass);
            SDL_EndGPURenderPass(spass);
        }

        if (per_stage) stats.shadow_ms = submit_and_wait_ms(c);
    }

    // Prepare Sky & World UBOs
    SkyUBO sky{};
    sky.forward[0] = static_cast<float>(-cam.back.x);
    sky.forward[1] = static_cast<float>(-cam.back.y);
    sky.forward[2] = static_cast<float>(-cam.back.z);
    sky.right[0] = static_cast<float>(cam.right.x);
    sky.right[1] = static_cast<float>(cam.right.y);
    sky.right[2] = static_cast<float>(cam.right.z);
    sky.up[0] = static_cast<float>(cam.up.x);
    sky.up[1] = static_cast<float>(cam.up.y);
    sky.up[2] = static_cast<float>(cam.up.z);
    sky.sun[0] = sun_dir[0]; sky.sun[1] = sun_dir[1]; sky.sun[2] = sun_dir[2];
    if (is_rain) {
        sky.sky_low[0] = 1.34f; sky.sky_low[1] = 0.91f; sky.sky_low[2] = 0.68f;
        sky.sky_high[0] = 0.041f; sky.sky_high[1] = 0.099f; sky.sky_high[2] = 0.206f;
        sky.cloud_color[0] = 0.32f; sky.cloud_color[1] = 0.48f; sky.cloud_color[2] = 0.65f;
        sky.sun_glow[0] = 0.94f; sky.sun_glow[1] = 0.61f; sky.sun_glow[2] = 0.39f;
        sky.params[2] = 0.85f;
    } else {
        sky.sky_low[0] = 0.94f; sky.sky_low[1] = 1.88f; sky.sky_low[2] = 2.30f;
        sky.sky_high[0] = 0.001f; sky.sky_high[1] = 0.24f; sky.sky_high[2] = 0.84f;
        sky.cloud_color[0] = 2.08f; sky.cloud_color[1] = 1.93f; sky.cloud_color[2] = 1.62f;
        sky.sun_glow[0] = 0.94f; sky.sun_glow[1] = 0.74f; sky.sun_glow[2] = 0.47f;
        sky.params[2] = 0.0f;
    }
    sky.params[0] = static_cast<float>(cam.tan_half_fov_x);
    sky.params[1] = static_cast<float>(cam.tan_half_fov_y);
    sky.params[3] = static_cast<float>(time_sec);

    FragUBO frag{};
    std::memcpy(frag.vp, cam.vp.m.data(), sizeof(frag.vp));
    frag.eye[0] = static_cast<float>(cam.eye.x);
    frag.eye[1] = static_cast<float>(cam.eye.y);
    frag.eye[2] = static_cast<float>(cam.eye.z);
    frag.eye[3] = static_cast<float>(time_sec);
    frag.sun[0] = sun_dir[0]; frag.sun[1] = sun_dir[1]; frag.sun[2] = sun_dir[2];
    frag.sun[3] = is_rain ? 0.0f : 1.0f;
    if (is_rain) {
        frag.sun_color[0] = 0.62f; frag.sun_color[1] = 0.495f; frag.sun_color[2] = 0.387f;
        frag.fill_low[0] = 0.061f; frag.fill_low[1] = 0.099f; frag.fill_low[2] = 0.163f;
        frag.fill_high[0] = 0.234f; frag.fill_high[1] = 0.354f; frag.fill_high[2] = 0.51f;
        frag.fog_color[0] = 0.19f; frag.fog_color[1] = 0.32f; frag.fog_color[2] = 0.458f;
        frag.fog_color[3] = 0.092f;
        frag.sun_scatter[0] = 0.94f; frag.sun_scatter[1] = 0.61f; frag.sun_scatter[2] = 0.43f;
        frag.params[0] = 0.00335f;
        frag.params[1] = 1.0f;
        frag.mat_props[2] = 0.00075f;
        frag.mat_props[3] = 0.85f;
    } else {
        frag.sun_color[0] = 3.52f; frag.sun_color[1] = 2.87f; frag.sun_color[2] = 2.14f;
        frag.fill_low[0] = 0.14f; frag.fill_low[1] = 0.116f; frag.fill_low[2] = 0.185f;
        frag.fill_high[0] = 0.292f; frag.fill_high[1] = 0.39f; frag.fill_high[2] = 0.68f;
        frag.fog_color[0] = 0.217f; frag.fog_color[1] = 0.57f; frag.fog_color[2] = 0.865f;
        frag.fog_color[3] = 0.035f;
        frag.sun_scatter[0] = 1.16f; frag.sun_scatter[1] = 1.02f; frag.sun_scatter[2] = 0.80f;
        frag.params[0] = 0.0016f;
        frag.params[1] = 0.0f;
        frag.mat_props[2] = 0.00075f;
        frag.mat_props[3] = 0.92f;
    }
    frag.sun_scatter[3] = 0.0f;
    frag.rider_pos[0] = static_cast<float>(rider.position.x);
    frag.rider_pos[1] = static_cast<float>(rider.position.y);
    frag.rider_pos[2] = static_cast<float>(rider.position.z);
    frag.rider_pos[3] = 1.0f;
    frag.rider_fwd[0] = static_cast<float>(fwd_dir.x);
    frag.rider_fwd[1] = 0.0f;
    frag.rider_fwd[2] = static_cast<float>(fwd_dir.z);
    std::memcpy(frag.light_site, glow.light_site, sizeof(frag.light_site));
    std::memcpy(frag.light_rgb, glow.light_rgb, sizeof(frag.light_rgb));
    frag.street_bounds[0] = bounds_min_x;
    frag.street_bounds[1] = bounds_min_z;
    frag.street_bounds[2] = bounds_max_x;
    frag.street_bounds[3] = bounds_max_z;
    frag.light_meta[0] = static_cast<float>(street_count);

    VertUBO vubo{};
    std::memcpy(vubo.vp, cam.vp.m.data(), sizeof(vubo.vp));
    std::memcpy(vubo.light_vp, light_vp.m.data(), sizeof(vubo.light_vp));

    SDL_GPUTextureSamplerBinding world_samplers[2] = {
        {shadow_target_, shadow_sampler_},
        {wet_scene_, linear_sampler_},
    };

    auto draw_static_submesh = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SDL_GPUGraphicsPipeline*& bound,
                                   const GpuSubmesh& m, float has_wet) {
        SDL_GPUGraphicsPipeline* want = m.back_cull ? world_cull_pipeline_ : world_nocull_pipeline_;
        if (want != bound) {
            SDL_BindGPUGraphicsPipeline(pass, want);
            SDL_BindGPUFragmentSamplers(pass, 0, world_samplers, 2);
            bound = want;
        }
        std::memcpy(vubo.model, ident.m.data(), sizeof(vubo.model));
        frag.params[3] = static_cast<float>(m.material_id);
        frag.mat_props[0] = m.roughness;
        frag.mat_props[1] = m.metallic;
        frag.sun_scatter[3] = has_wet;
        frag.paint_tint[0] = frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
        SDL_PushGPUVertexUniformData(c, 0, &vubo, sizeof(vubo));
        SDL_PushGPUFragmentUniformData(c, 0, &frag, sizeof(frag));
        draw_chunked_indices(pass, m, cam_frustum, stats.draw_calls_main, stats.tris_main);
    };

    auto draw_dynamic_one = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SDL_GPUGraphicsPipeline*& bound,
                                SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count,
                                std::uint32_t mat_id, bool cull, float rough, float metal, const Mat4& model,
                                const float* paint_rgb = nullptr) {
        SDL_GPUGraphicsPipeline* want = cull ? world_cull_pipeline_ : world_nocull_pipeline_;
        if (want != bound) {
            SDL_BindGPUGraphicsPipeline(pass, want);
            SDL_BindGPUFragmentSamplers(pass, 0, world_samplers, 2);
            bound = want;
        }
        std::memcpy(vubo.model, model.m.data(), sizeof(vubo.model));
        frag.params[3] = static_cast<float>(mat_id);
        frag.mat_props[0] = rough;
        frag.mat_props[1] = metal;
        frag.sun_scatter[3] = 0.0f;
        if (paint_rgb) {
            frag.paint_tint[0] = paint_rgb[0];
            frag.paint_tint[1] = paint_rgb[1];
            frag.paint_tint[2] = paint_rgb[2];
            frag.paint_tint[3] = 1.0f;
        } else {
            frag.paint_tint[0] = frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
        }
        SDL_PushGPUVertexUniformData(c, 0, &vubo, sizeof(vubo));
        SDL_PushGPUFragmentUniformData(c, 0, &frag, sizeof(frag));
        SDL_GPUBufferBinding vbb{vb, 0};
        SDL_GPUBufferBinding ibb{ib, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
        SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_DrawGPUIndexedPrimitives(pass, idx_count, 1, 0, 0, 0);
        ++stats.draw_calls_main;
        stats.tris_main += idx_count / 3;
    };

    auto draw_dynamic_actors = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SDL_GPUGraphicsPipeline*& bound) {
        if (rider_is_trail) {
            if (auto it = trail_meshes_.find("trail_frame"); it != trail_meshes_.end())
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, it->second.back_cull, 0.45f, 0.0f, trail_chassis, nullptr);
            if (auto it = trail_meshes_.find("trail_body"); it != trail_meshes_.end())
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, it->second.back_cull, 0.55f, 0.0f, trail_chassis, nullptr);
            if (auto it = trail_meshes_.find("trail_steering"); it != trail_meshes_.end())
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, it->second.back_cull, 0.45f, 0.0f, mat4_multiply(trail_chassis, fork), nullptr);
            if (auto it = trail_meshes_.find("trail_fork_lower"); it != trail_meshes_.end())
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, it->second.back_cull, 0.45f, 0.0f, mat4_multiply(root, fork), nullptr);
            if (auto it = trail_meshes_.find("trail_swing"); it != trail_meshes_.end())
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, it->second.back_cull, 0.45f, 0.0f, trail_swing, nullptr);
            if (auto it = trail_meshes_.find("trail_wheel"); it != trail_meshes_.end()) {
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, false, 0.65f, 0.0f, mat4_multiply(root, mat4_placement(trail_rear_, 0.0, 0.0, spin)), nullptr);
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, false, 0.65f, 0.0f, mat4_multiply(root, mat4_placement(front_hub, 0.0, turn, spin)), nullptr);
            }
        } else {
            if (auto it = bike_meshes_.find("bike_frame"); it != bike_meshes_.end()) {
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, it->second.back_cull, 0.45f, 0.0f, root, bike_paint_rgb);
            }
            if (auto it = bike_meshes_.find("bike_body"); it != bike_meshes_.end()) {
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, it->second.back_cull, 0.55f, 0.0f, body_world, nullptr);
            }
            if (auto it = bike_meshes_.find("bike_steering"); it != bike_meshes_.end()) {
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, it->second.back_cull, 0.45f, 0.0f, mat4_multiply(root, fork), bike_paint_rgb);
            }
            if (auto it = bike_meshes_.find("bike_fork_lower"); it != bike_meshes_.end()) {
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, it->second.back_cull, 0.45f, 0.0f, mat4_multiply(root, fork), bike_paint_rgb);
            }
            if (auto it = bike_meshes_.find("bike_wheel"); it != bike_meshes_.end()) {
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, false, 0.65f, 0.0f, mat4_multiply(root, mat4_placement(bike_rear_, 0.0, 0.0, spin)), nullptr);
                draw_dynamic_one(c, pass, bound, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, false, 0.65f, 0.0f, mat4_multiply(root, mat4_placement(front_hub, 0.0, turn, spin)), nullptr);
            }
            if (limb_vb_ && limb_ib_ && !limbs.indices.empty()) {
                draw_dynamic_one(c, pass, bound, limb_vb_, limb_ib_, static_cast<std::uint32_t>(limbs.indices.size()), 5, false, 0.55f, 0.0f, root, nullptr);
            }
        }
        if (draw_external) {
            for (const auto& m : external_meshes_) {
                draw_dynamic_one(c, pass, bound, m.vertex_buffer, m.index_buffer, m.index_count, 6, m.back_cull, m.roughness, m.metallic, ext_model, nullptr);
            }
        }
    };

    auto draw_ghost_and_gates = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (ghost == nullptr && gate_idx_count == 0) return;
        SDL_BindGPUGraphicsPipeline(pass, ghost_pipeline_);
        SDL_BindGPUFragmentSamplers(pass, 0, world_samplers, 2);
        auto emit_one = [&](SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count, float mat_id, const Mat4& model) {
            std::memcpy(vubo.model, model.m.data(), sizeof(vubo.model));
            frag.params[3] = mat_id;
            frag.sun_scatter[3] = 0.0f;
            frag.paint_tint[0] = frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
            SDL_PushGPUVertexUniformData(c, 0, &vubo, sizeof(vubo));
            SDL_PushGPUFragmentUniformData(c, 0, &frag, sizeof(frag));
            SDL_GPUBufferBinding vbb{vb, 0};
            SDL_GPUBufferBinding ibb{ib, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
            SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_DrawGPUIndexedPrimitives(pass, idx_count, 1, 0, 0, 0);
        };
        if (gate_idx_count > 0 && gate_vb_ && gate_ib_) {
            emit_one(gate_vb_, gate_ib_, gate_idx_count, 9.0f, ident);
        }
        if (ghost != nullptr) {
            if (ghost_is_trail) {
                if (auto it = trail_meshes_.find("trail_frame"); it != trail_meshes_.end())
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, ghost_root);
                if (auto it = trail_meshes_.find("trail_body"); it != trail_meshes_.end())
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, ghost_root);
                if (auto it = trail_meshes_.find("trail_steering"); it != trail_meshes_.end())
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, mat4_multiply(ghost_root, ghost_fork));
                if (auto it = trail_meshes_.find("trail_fork_lower"); it != trail_meshes_.end())
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, mat4_multiply(ghost_root, ghost_fork));
                if (auto it = trail_meshes_.find("trail_swing"); it != trail_meshes_.end())
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, ghost_root);
                if (auto it = trail_meshes_.find("trail_wheel"); it != trail_meshes_.end()) {
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, mat4_multiply(ghost_root, mat4_placement(trail_rear_, 0.0, 0.0, ghost_spin)));
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, mat4_multiply(ghost_root, mat4_placement(ghost_front_hub, 0.0, ghost_turn, ghost_spin)));
                }
            } else {
                if (auto it = bike_meshes_.find("bike_frame"); it != bike_meshes_.end())
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, ghost_root);
                if (auto it = bike_meshes_.find("bike_body"); it != bike_meshes_.end())
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, ghost_body_world);
                if (auto it = bike_meshes_.find("bike_steering"); it != bike_meshes_.end())
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, mat4_multiply(ghost_root, ghost_steer));
                if (auto it = bike_meshes_.find("bike_fork_lower"); it != bike_meshes_.end())
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, mat4_multiply(ghost_root, ghost_fork));
                if (auto it = bike_meshes_.find("bike_wheel"); it != bike_meshes_.end()) {
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, mat4_multiply(ghost_root, mat4_placement(bike_rear_, 0.0, 0.0, ghost_spin)));
                    emit_one(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 8.0f, mat4_multiply(ghost_root, mat4_placement(ghost_front_hub, 0.0, ghost_turn, ghost_spin)));
                }
                if (ghost_limb_idx_count > 0 && ghost_limb_vb_ && ghost_limb_ib_) {
                    emit_one(ghost_limb_vb_, ghost_limb_ib_, ghost_limb_idx_count, 8.0f, ghost_root);
                }
            }
        }
    };

    auto draw_lamp_glows = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (glow_count <= 0) return;
        SDL_BindGPUGraphicsPipeline(pass, glow_pipeline_);
        SDL_PushGPUVertexUniformData(c, 0, &glow, sizeof(glow));
        SDL_DrawGPUPrimitives(pass, 6, static_cast<std::uint32_t>(glow_count), 0, 0);
    };

    auto draw_rain = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        SDL_BindGPUGraphicsPipeline(pass, rain_pipeline_);
        RainUBO rubo{};
        std::memcpy(rubo.vp, cam.vp.m.data(), sizeof(rubo.vp));
        rubo.eye_time[0] = static_cast<float>(cam.eye.x);
        rubo.eye_time[1] = static_cast<float>(cam.eye.y);
        rubo.eye_time[2] = static_cast<float>(cam.eye.z);
        rubo.eye_time[3] = static_cast<float>(time_sec);
        SDL_PushGPUVertexUniformData(c, 0, &rubo, sizeof(rubo));
        SDL_DrawGPUPrimitives(pass, 1800, 1, 0, 0);
    };

    // -------------------------------------------------------------------------
    // Pass 2: HDR Scene (32-bit R11G11B10F + Chunk Frustum Culling + Backface Culling)
    // -------------------------------------------------------------------------
    if (is_rain) {
        SDL_GPUColorTargetInfo hdr_ct{};
        hdr_ct.texture = hdr_target_;
        hdr_ct.load_op = SDL_GPU_LOADOP_CLEAR;
        hdr_ct.store_op = SDL_GPU_STOREOP_STORE;
        hdr_ct.clear_color = {0.15f, 0.22f, 0.30f, 1.0f};

        SDL_GPUDepthStencilTargetInfo d_ct{};
        d_ct.texture = depth_target_;
        d_ct.load_op = SDL_GPU_LOADOP_CLEAR;
        d_ct.store_op = SDL_GPU_STOREOP_STORE;
        d_ct.clear_depth = 1.0f;

        {
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPURenderPass* pass_a = SDL_BeginGPURenderPass(c, &hdr_ct, 1, &d_ct);
            SDL_BindGPUGraphicsPipeline(pass_a, sky_pipeline_);
            SDL_PushGPUFragmentUniformData(c, 0, &sky, sizeof(sky));
            SDL_DrawGPUPrimitives(pass_a, 3, 1, 0, 0);

            SDL_GPUGraphicsPipeline* bound = nullptr;
            for (const auto& m : static_meshes_) {
                if (m.material_id == 2) continue;
                draw_static_submesh(c, pass_a, bound, m, 0.0f);
            }
            SDL_EndGPURenderPass(pass_a);
            if (per_stage) stats.scene_pre_wet_ms = submit_and_wait_ms(c);
        }

        {
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUBlitInfo wet_blit{};
            wet_blit.source.texture = hdr_target_;
            wet_blit.source.w = target_w_;
            wet_blit.source.h = target_h_;
            wet_blit.destination.texture = wet_scene_;
            wet_blit.destination.w = wet_w_;
            wet_blit.destination.h = wet_h_;
            wet_blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
            wet_blit.filter = SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(c, &wet_blit);
            if (per_stage) stats.wet_capture_ms = submit_and_wait_ms(c);
        }

        hdr_ct.load_op = SDL_GPU_LOADOP_LOAD;
        d_ct.load_op = SDL_GPU_LOADOP_LOAD;
        d_ct.store_op = SDL_GPU_STOREOP_STORE;

        {
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPURenderPass* pass_b = SDL_BeginGPURenderPass(c, &hdr_ct, 1, &d_ct);
            SDL_GPUGraphicsPipeline* bound = nullptr;
            for (const auto& m : static_meshes_) {
                if (m.material_id != 2) continue;
                draw_static_submesh(c, pass_b, bound, m, 1.0f);
            }
            draw_dynamic_actors(c, pass_b, bound);
            draw_ghost_and_gates(c, pass_b);
            draw_lamp_glows(c, pass_b);
            if (!per_stage) draw_rain(c, pass_b);
            SDL_EndGPURenderPass(pass_b);
            if (per_stage) stats.scene_post_wet_ms = submit_and_wait_ms(c);
        }

        if (per_stage) {
            SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(device_);
            SDL_GPURenderPass* rpass = SDL_BeginGPURenderPass(c, &hdr_ct, 1, &d_ct);
            draw_rain(c, rpass);
            SDL_EndGPURenderPass(rpass);
            stats.rain_ms = submit_and_wait_ms(c);
        }
    } else {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        SDL_GPUColorTargetInfo hdr_ct{};
        hdr_ct.texture = hdr_target_;
        hdr_ct.load_op = SDL_GPU_LOADOP_CLEAR;
        hdr_ct.store_op = SDL_GPU_STOREOP_STORE;
        hdr_ct.clear_color = {0.2f, 0.4f, 0.6f, 1.0f};

        SDL_GPUDepthStencilTargetInfo d_ct{};
        d_ct.texture = depth_target_;
        d_ct.load_op = SDL_GPU_LOADOP_CLEAR;
        d_ct.store_op = SDL_GPU_STOREOP_STORE;
        d_ct.clear_depth = 1.0f;

        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &hdr_ct, 1, &d_ct);
        SDL_BindGPUGraphicsPipeline(pass, sky_pipeline_);
        SDL_PushGPUFragmentUniformData(c, 0, &sky, sizeof(sky));
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);

        SDL_GPUGraphicsPipeline* bound = nullptr;
        for (const auto& m : static_meshes_) {
            draw_static_submesh(c, pass, bound, m, 0.0f);
        }
        draw_dynamic_actors(c, pass, bound);
        draw_ghost_and_gates(c, pass);
        draw_lamp_glows(c, pass);
        SDL_EndGPURenderPass(pass);
        if (per_stage) stats.scene_pre_wet_ms = submit_and_wait_ms(c);
    }

    // -------------------------------------------------------------------------
    // Pass 3: Half-Res Depth SSAO + Bilateral Blur
    // -------------------------------------------------------------------------
    {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        {
            SDL_GPUColorTargetInfo ao_ct{};
            ao_ct.texture = ssao_raw_;
            ao_ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
            ao_ct.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPURenderPass* ssao_pass = SDL_BeginGPURenderPass(c, &ao_ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(ssao_pass, ssao_pipeline_);
            SDL_GPUTextureSamplerBinding dbind{depth_target_, shadow_sampler_};
            SDL_BindGPUFragmentSamplers(ssao_pass, 0, &dbind, 1);

            SsaoUBO subo{};
            subo.clip_tan[0] = static_cast<float>(cam.near_z);
            subo.clip_tan[1] = static_cast<float>(cam.far_z);
            subo.clip_tan[2] = static_cast<float>(cam.tan_half_fov_x);
            subo.clip_tan[3] = static_cast<float>(cam.tan_half_fov_y);
            subo.step_info[0] = 1.0f / static_cast<float>(target_w_);
            subo.step_info[1] = 1.0f / static_cast<float>(target_h_);
            SDL_PushGPUFragmentUniformData(c, 0, &subo, sizeof(subo));
            SDL_DrawGPUPrimitives(ssao_pass, 3, 1, 0, 0);
            SDL_EndGPURenderPass(ssao_pass);
        }
        {
            SDL_GPUColorTargetInfo ao_ct{};
            ao_ct.texture = ssao_blur_;
            ao_ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
            ao_ct.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPURenderPass* blur_pass = SDL_BeginGPURenderPass(c, &ao_ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(blur_pass, ssao_blur_pipeline_);
            SDL_GPUTextureSamplerBinding bbinds[2] = {
                {ssao_raw_, linear_sampler_},
                {depth_target_, shadow_sampler_},
            };
            SDL_BindGPUFragmentSamplers(blur_pass, 0, bbinds, 2);

            BlurUBO bubo{};
            bubo.params[0] = static_cast<float>(cam.near_z);
            bubo.params[1] = static_cast<float>(cam.far_z);
            bubo.params[2] = 1.0f / static_cast<float>(ao_w_);
            bubo.params[3] = 1.0f / static_cast<float>(ao_h_);
            SDL_PushGPUFragmentUniformData(c, 0, &bubo, sizeof(bubo));
            SDL_DrawGPUPrimitives(blur_pass, 3, 1, 0, 0);
            SDL_EndGPURenderPass(blur_pass);
        }
        if (per_stage) stats.ssao_ms = submit_and_wait_ms(c);
    }

    // -------------------------------------------------------------------------
    // Pass 4a: Single-Eval AgX + AO Tone Pass -> tone_target_ (RGBA8, luma in .a)
    // -------------------------------------------------------------------------
    {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        SDL_GPUColorTargetInfo tone_ct{};
        tone_ct.texture = tone_target_;
        tone_ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
        tone_ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPURenderPass* tpass = SDL_BeginGPURenderPass(c, &tone_ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(tpass, tone_pipeline_);
        SDL_GPUTextureSamplerBinding tbinds[2] = {
            {hdr_target_, linear_sampler_},
            {ssao_blur_, linear_sampler_},
        };
        SDL_BindGPUFragmentSamplers(tpass, 0, tbinds, 2);

        ToneUBO tubo{};
        tubo.params[0] = is_rain ? 1.12f : 1.04f;
        tubo.ao_params[0] = is_rain ? 0.56f : 0.72f;
        SDL_PushGPUFragmentUniformData(c, 0, &tubo, sizeof(tubo));
        SDL_DrawGPUPrimitives(tpass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(tpass);
        if (per_stage) stats.tone_ms = submit_and_wait_ms(c);
    }

    // -------------------------------------------------------------------------
    // Pass 4b: FXAA Directly into Swapchain (ZERO Final Blit!) or color_target_ on BMP capture
    // -------------------------------------------------------------------------
    if (per_stage) {
        cmd = SDL_AcquireGPUCommandBuffer(device_);
        if (!cmd) return stats;
        const auto t_sw = SteadyClock::now();
        const bool got_sw = SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window_, &swapchain, &sw_w, &sw_h);
        stats.swapchain_wait_ms = ms_since(t_sw);
        if (!got_sw || !swapchain || sw_w == 0 || sw_h == 0) {
            SDL_CancelGPUCommandBuffer(cmd);
            return stats;
        }
    }

    FxaaUBO fubo{};
    fubo.params[0] = 1.0f / static_cast<float>(target_w_);
    fubo.params[1] = 1.0f / static_cast<float>(target_h_);
    fubo.params[2] = 1.0f;

    if (capture_bmp_path.empty()) {
        // Direct FXAA into swapchain: zero final blit!
        SDL_GPUColorTargetInfo sw_ct{};
        sw_ct.texture = swapchain;
        sw_ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
        sw_ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPURenderPass* fpass = SDL_BeginGPURenderPass(cmd, &sw_ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(fpass, fxaa_swapchain_pipeline_);
        SDL_GPUTextureSamplerBinding fbind{tone_target_, linear_sampler_};
        SDL_BindGPUFragmentSamplers(fpass, 0, &fbind, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, &fubo, sizeof(fubo));
        SDL_DrawGPUPrimitives(fpass, 3, 1, 0, 0);
        if (hud_vert_count > 0 && hud_vb_) {
            SDL_BindGPUGraphicsPipeline(fpass, hud_swapchain_pipeline_);
            SDL_GPUBufferBinding hbb{hud_vb_, 0};
            SDL_BindGPUVertexBuffers(fpass, 0, &hbb, 1);
            SDL_DrawGPUPrimitives(fpass, hud_vert_count, 1, 0, 0);
        }
        SDL_EndGPURenderPass(fpass);

        if (per_stage) {
            stats.fxaa_ms = submit_and_wait_ms(cmd);
            stats.final_blit_ms = 0.0;
            stats.total_gpu_ms = stats.limbs_upload_ms + stats.shadow_ms + stats.scene_pre_wet_ms +
                                 stats.wet_capture_ms + stats.scene_post_wet_ms + stats.rain_ms +
                                 stats.ssao_ms + stats.tone_ms + stats.fxaa_ms + stats.final_blit_ms;
        } else if (profile_mode == GpuProfileMode::SingleFence) {
            stats.total_gpu_ms = submit_and_wait_ms(cmd);
        } else {
            SDL_SubmitGPUCommandBuffer(cmd);
        }
    } else {
        // Rare BMP capture frame: FXAA -> color_target_ (RGBA8), blit -> swapchain, download BMP
        SDL_GPUColorTargetInfo cap_ct{};
        cap_ct.texture = color_target_;
        cap_ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
        cap_ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPURenderPass* fpass = SDL_BeginGPURenderPass(cmd, &cap_ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(fpass, fxaa_capture_pipeline_);
        SDL_GPUTextureSamplerBinding fbind{tone_target_, linear_sampler_};
        SDL_BindGPUFragmentSamplers(fpass, 0, &fbind, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, &fubo, sizeof(fubo));
        SDL_DrawGPUPrimitives(fpass, 3, 1, 0, 0);
        if (hud_vert_count > 0 && hud_vb_) {
            SDL_BindGPUGraphicsPipeline(fpass, hud_capture_pipeline_);
            SDL_GPUBufferBinding hbb{hud_vb_, 0};
            SDL_BindGPUVertexBuffers(fpass, 0, &hbb, 1);
            SDL_DrawGPUPrimitives(fpass, hud_vert_count, 1, 0, 0);
        }
        SDL_EndGPURenderPass(fpass);

        SDL_GPUBlitInfo blit{};
        blit.source.texture = color_target_;
        blit.source.w = target_w_;
        blit.source.h = target_h_;
        blit.destination.texture = swapchain;
        blit.destination.w = sw_w;
        blit.destination.h = sw_h;
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        blit.filter = SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(cmd, &blit);

        const std::uint32_t byte_size = target_w_ * target_h_ * 4;
        SDL_GPUTransferBufferCreateInfo tb_info{};
        tb_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        tb_info.size = byte_size;
        SDL_GPUTransferBuffer* dl = SDL_CreateGPUTransferBuffer(device_, &tb_info);

        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion src_reg{};
        src_reg.texture = color_target_;
        src_reg.w = target_w_;
        src_reg.h = target_h_;
        src_reg.d = 1;
        SDL_GPUTextureTransferInfo dst_info{};
        dst_info.transfer_buffer = dl;
        dst_info.offset = 0;
        dst_info.pixels_per_row = target_w_;
        dst_info.rows_per_layer = target_h_;
        SDL_DownloadFromGPUTexture(cp, &src_reg, &dst_info);
        SDL_EndGPUCopyPass(cp);

        const double wait_ms = submit_and_wait_ms(cmd);
        if (per_stage) stats.fxaa_ms = wait_ms;
        else if (profile_mode == GpuProfileMode::SingleFence) stats.total_gpu_ms = wait_ms;

        void* pixels = SDL_MapGPUTransferBuffer(device_, dl, false);
        SDL_Surface* surf = SDL_CreateSurfaceFrom(
            static_cast<int>(target_w_),
            static_cast<int>(target_h_),
            SDL_PIXELFORMAT_RGBA32,
            pixels,
            static_cast<int>(target_w_ * 4));
        if (surf) {
            std::filesystem::create_directories(std::filesystem::path(capture_bmp_path).parent_path());
            SDL_SaveBMP(surf, capture_bmp_path.c_str());
            SDL_DestroySurface(surf);
        }
        SDL_UnmapGPUTransferBuffer(device_, dl);
        SDL_ReleaseGPUTransferBuffer(device_, dl);
    }

    stats.rendered = true;
    return stats;
}

std::string GpuRenderer::driver_name() const {
    if (!device_) return "none";
    const char* name = SDL_GetGPUDeviceDriver(device_);
    return name ? name : "unknown";
}

void GpuRenderer::shutdown() {
    if (!device_) return;
    SDL_WaitForGPUIdle(device_);
    for (auto& m : static_meshes_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_, m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_, m.index_buffer);
    }
    static_meshes_.clear();
    for (auto& [_, m] : bike_meshes_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_, m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_, m.index_buffer);
    }
    bike_meshes_.clear();
    for (auto& [_, m] : trail_meshes_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_, m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_, m.index_buffer);
    }
    trail_meshes_.clear();
    has_trail_pack_ = false;
    release_external_meshes();
    if (limb_vb_) { SDL_ReleaseGPUBuffer(device_, limb_vb_); limb_vb_ = nullptr; }
    if (limb_ib_) { SDL_ReleaseGPUBuffer(device_, limb_ib_); limb_ib_ = nullptr; }
    if (limb_tb_) { SDL_ReleaseGPUTransferBuffer(device_, limb_tb_); limb_tb_ = nullptr; }
    limb_vb_cap_ = limb_ib_cap_ = limb_tb_cap_ = 0;

    if (ghost_limb_vb_) { SDL_ReleaseGPUBuffer(device_, ghost_limb_vb_); ghost_limb_vb_ = nullptr; }
    if (ghost_limb_ib_) { SDL_ReleaseGPUBuffer(device_, ghost_limb_ib_); ghost_limb_ib_ = nullptr; }
    if (ghost_limb_tb_) { SDL_ReleaseGPUTransferBuffer(device_, ghost_limb_tb_); ghost_limb_tb_ = nullptr; }
    ghost_limb_vb_cap_ = ghost_limb_ib_cap_ = ghost_limb_tb_cap_ = 0;

    if (gate_vb_) { SDL_ReleaseGPUBuffer(device_, gate_vb_); gate_vb_ = nullptr; }
    if (gate_ib_) { SDL_ReleaseGPUBuffer(device_, gate_ib_); gate_ib_ = nullptr; }
    if (gate_tb_) { SDL_ReleaseGPUTransferBuffer(device_, gate_tb_); gate_tb_ = nullptr; }
    gate_vb_cap_ = gate_ib_cap_ = gate_tb_cap_ = 0;

    if (hud_vb_) { SDL_ReleaseGPUBuffer(device_, hud_vb_); hud_vb_ = nullptr; }
    if (hud_tb_) { SDL_ReleaseGPUTransferBuffer(device_, hud_tb_); hud_tb_ = nullptr; }
    hud_vb_cap_ = hud_tb_cap_ = 0;

    if (hdr_target_)           { SDL_ReleaseGPUTexture(device_, hdr_target_);           hdr_target_ = nullptr; }
    if (wet_scene_)            { SDL_ReleaseGPUTexture(device_, wet_scene_);            wet_scene_ = nullptr; }
    if (ssao_raw_)             { SDL_ReleaseGPUTexture(device_, ssao_raw_);             ssao_raw_ = nullptr; }
    if (ssao_blur_)            { SDL_ReleaseGPUTexture(device_, ssao_blur_);            ssao_blur_ = nullptr; }
    if (tone_target_)          { SDL_ReleaseGPUTexture(device_, tone_target_);          tone_target_ = nullptr; }
    if (color_target_)         { SDL_ReleaseGPUTexture(device_, color_target_);         color_target_ = nullptr; }
    if (depth_target_)         { SDL_ReleaseGPUTexture(device_, depth_target_);         depth_target_ = nullptr; }
    if (shadow_target_)        { SDL_ReleaseGPUTexture(device_, shadow_target_);        shadow_target_ = nullptr; }
    if (static_shadow_target_) { SDL_ReleaseGPUTexture(device_, static_shadow_target_); static_shadow_target_ = nullptr; }
    if (shadow_sampler_)       { SDL_ReleaseGPUSampler(device_, shadow_sampler_);       shadow_sampler_ = nullptr; }
    if (linear_sampler_)       { SDL_ReleaseGPUSampler(device_, linear_sampler_);       linear_sampler_ = nullptr; }
    if (sky_pipeline_)            { SDL_ReleaseGPUGraphicsPipeline(device_, sky_pipeline_);            sky_pipeline_ = nullptr; }
    if (world_cull_pipeline_)     { SDL_ReleaseGPUGraphicsPipeline(device_, world_cull_pipeline_);     world_cull_pipeline_ = nullptr; }
    if (world_nocull_pipeline_)   { SDL_ReleaseGPUGraphicsPipeline(device_, world_nocull_pipeline_);   world_nocull_pipeline_ = nullptr; }
    if (ghost_pipeline_)          { SDL_ReleaseGPUGraphicsPipeline(device_, ghost_pipeline_);          ghost_pipeline_ = nullptr; }
    if (shadow_cull_pipeline_)    { SDL_ReleaseGPUGraphicsPipeline(device_, shadow_cull_pipeline_);    shadow_cull_pipeline_ = nullptr; }
    if (shadow_nocull_pipeline_)  { SDL_ReleaseGPUGraphicsPipeline(device_, shadow_nocull_pipeline_);  shadow_nocull_pipeline_ = nullptr; }
    if (rain_pipeline_)           { SDL_ReleaseGPUGraphicsPipeline(device_, rain_pipeline_);           rain_pipeline_ = nullptr; }
    if (glow_pipeline_)           { SDL_ReleaseGPUGraphicsPipeline(device_, glow_pipeline_);           glow_pipeline_ = nullptr; }
    if (ssao_pipeline_)           { SDL_ReleaseGPUGraphicsPipeline(device_, ssao_pipeline_);           ssao_pipeline_ = nullptr; }
    if (ssao_blur_pipeline_)      { SDL_ReleaseGPUGraphicsPipeline(device_, ssao_blur_pipeline_);      ssao_blur_pipeline_ = nullptr; }
    if (tone_pipeline_)           { SDL_ReleaseGPUGraphicsPipeline(device_, tone_pipeline_);           tone_pipeline_ = nullptr; }
    if (fxaa_swapchain_pipeline_) { SDL_ReleaseGPUGraphicsPipeline(device_, fxaa_swapchain_pipeline_); fxaa_swapchain_pipeline_ = nullptr; }
    if (fxaa_capture_pipeline_)   { SDL_ReleaseGPUGraphicsPipeline(device_, fxaa_capture_pipeline_);   fxaa_capture_pipeline_ = nullptr; }
    if (hud_swapchain_pipeline_)  { SDL_ReleaseGPUGraphicsPipeline(device_, hud_swapchain_pipeline_);  hud_swapchain_pipeline_ = nullptr; }
    if (hud_capture_pipeline_)    { SDL_ReleaseGPUGraphicsPipeline(device_, hud_capture_pipeline_);    hud_capture_pipeline_ = nullptr; }
    if (window_) SDL_ReleaseWindowFromGPUDevice(device_, window_);
    SDL_DestroyGPUDevice(device_);
    device_ = nullptr;
    window_ = nullptr;
}

} // namespace forzero
