#include "render/gpu_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace forzero {

namespace {

struct SkyUBO {
    float forward[4];
    float right[4];
    float up[4];
    float sun[4];
    float sky_low[4];
    float sky_high[4];
    float cloud_color[4];
    float sun_glow[4];
    float params[4]; // tanHalfFovX, tanHalfFovY, storm, timeSec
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
    float eye[4];         // xyz = eye, w = timeSec
    float sun[4];         // xyz = sunDir, w = isDaylight
    float sun_color[4];   // rgb
    float fill_low[4];    // rgb
    float fill_high[4];   // rgb
    float fog_color[4];   // rgb, w = fogHeight
    float sun_scatter[4]; // rgb, w = hasWetScene
    float params[4];      // fogDensity, wetness, unused, materialId
    float rider_pos[4];   // xyz = rider pos, w = contactShadowStrength
    float rider_fwd[4];   // xyz = rider forward, w = 0
    float mat_props[4];   // roughness, metallic, shadowBias, shadowStrength
};

struct RainUBO {
    float vp[16];
    float eye_time[4]; // xyz = eye, w = timeSec
};

struct PostUBO {
    float params[4]; // exposure, invWidth, invHeight, fxaaEnabled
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
    float roughness,
    float metallic) {
    const std::uint32_t v_bytes = static_cast<std::uint32_t>(vertices.size() * sizeof(float));
    const std::uint32_t i_bytes = static_cast<std::uint32_t>(indices.size() * sizeof(std::uint32_t));

    SDL_GPUBufferCreateInfo vb_info{};
    vb_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    vb_info.size = v_bytes;
    SDL_GPUBuffer* vb = SDL_CreateGPUBuffer(device_, &vb_info);

    SDL_GPUBufferCreateInfo ib_info{};
    ib_info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
    ib_info.size = i_bytes;
    SDL_GPUBuffer* ib = SDL_CreateGPUBuffer(device_, &ib_info);

    if (!vb || !ib) throw std::runtime_error(std::string("SDL_CreateGPUBuffer failed: ") + SDL_GetError());

    SDL_GPUTransferBufferCreateInfo tb_info{};
    tb_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tb_info.size = v_bytes + i_bytes;
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(device_, &tb_info);
    if (!tb) throw std::runtime_error(std::string("SDL_CreateGPUTransferBuffer failed: ") + SDL_GetError());

    void* mapped = SDL_MapGPUTransferBuffer(device_, tb, false);
    std::memcpy(mapped, vertices.data(), v_bytes);
    std::memcpy(static_cast<char*>(mapped) + v_bytes, indices.data(), i_bytes);
    SDL_UnmapGPUTransferBuffer(device_, tb);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);

    SDL_GPUTransferBufferLocation src_v{tb, 0};
    SDL_GPUBufferRegion dst_v{vb, 0, v_bytes};
    SDL_UploadToGPUBuffer(copy, &src_v, &dst_v, false);

    SDL_GPUTransferBufferLocation src_i{tb, v_bytes};
    SDL_GPUBufferRegion dst_i{ib, 0, i_bytes};
    SDL_UploadToGPUBuffer(copy, &src_i, &dst_i, false);

    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(device_, tb);

    return {name, material_id, static_cast<std::uint32_t>(indices.size()), vb, ib, roughness, metallic};
}

void GpuRenderer::init(SDL_Window* window, const std::string& shader_dir, const MeshPack& pack) {
    window_ = window;
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr);
    if (!device_) {
        throw std::runtime_error(std::string("SDL_CreateGPUDevice (SPIR-V) failed: ") + SDL_GetError());
    }
    if (!SDL_ClaimWindowForGPUDevice(device_, window_)) {
        throw std::runtime_error(std::string("SDL_ClaimWindowForGPUDevice failed: ") + SDL_GetError());
    }

    const auto sdir = std::filesystem::path(shader_dir);
    SDL_GPUShader* sky_vs    = load_shader((sdir / "sky.vert.spv").string(),    SDL_GPU_SHADERSTAGE_VERTEX,   0, 0);
    SDL_GPUShader* sky_fs    = load_shader((sdir / "sky.frag.spv").string(),    SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
    SDL_GPUShader* world_vs  = load_shader((sdir / "world.vert.spv").string(),  SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* world_fs  = load_shader((sdir / "world.frag.spv").string(),  SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* shadow_vs = load_shader((sdir / "shadow.vert.spv").string(), SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* shadow_fs = load_shader((sdir / "shadow.frag.spv").string(), SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* rain_vs   = load_shader((sdir / "rain.vert.spv").string(),   SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* rain_fs   = load_shader((sdir / "rain.frag.spv").string(),   SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* post_vs   = load_shader((sdir / "post.vert.spv").string(),   SDL_GPU_SHADERSTAGE_VERTEX,   0, 0);
    SDL_GPUShader* post_fs   = load_shader((sdir / "post.frag.spv").string(),   SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);

    SDL_GPUColorTargetDescription hdr_desc{};
    hdr_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;

    SDL_GPUColorTargetDescription hdr_blend_desc{};
    hdr_blend_desc.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    hdr_blend_desc.blend_state.enable_blend = true;
    hdr_blend_desc.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    hdr_blend_desc.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    hdr_blend_desc.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    hdr_blend_desc.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    hdr_blend_desc.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    hdr_blend_desc.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    SDL_GPUColorTargetDescription ldr_desc{};
    ldr_desc.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    SDL_GPUVertexBufferDescription vb_desc{};
    vb_desc.slot = 0;
    vb_desc.pitch = 11 * sizeof(float);
    vb_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attrs[4]{};
    attrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0};
    attrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 3 * sizeof(float)};
    attrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 6 * sizeof(float)};
    attrs[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 9 * sizeof(float)};

    // 1. Sky pipeline (HDR)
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

    // 2. Shadow depth-only pipeline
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
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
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
        shadow_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!shadow_pipeline_) throw std::runtime_error(std::string("Shadow pipeline failed: ") + SDL_GetError());
    }

    // 3. World pipeline (HDR)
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
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &hdr_desc;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        world_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!world_pipeline_) throw std::runtime_error(std::string("World pipeline failed: ") + SDL_GetError());
    }

    // 4. 3D Rain streaks pipeline (HDR, LINELIST, alpha blend, depth test without depth write)
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = rain_vs;
        pi.fragment_shader = rain_fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_LINELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &hdr_blend_desc;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = false;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        rain_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!rain_pipeline_) throw std::runtime_error(std::string("Rain pipeline failed: ") + SDL_GetError());
    }

    // 5. Post-process AgX + FXAA pipeline (HDR -> R8G8B8A8_UNORM)
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = post_vs;
        pi.fragment_shader = post_fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &ldr_desc;
        pi.target_info.has_depth_stencil_target = false;
        post_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!post_pipeline_) throw std::runtime_error(std::string("Post pipeline failed: ") + SDL_GetError());
    }

    SDL_ReleaseGPUShader(device_, sky_vs);
    SDL_ReleaseGPUShader(device_, sky_fs);
    SDL_ReleaseGPUShader(device_, world_vs);
    SDL_ReleaseGPUShader(device_, world_fs);
    SDL_ReleaseGPUShader(device_, shadow_vs);
    SDL_ReleaseGPUShader(device_, shadow_fs);
    SDL_ReleaseGPUShader(device_, rain_vs);
    SDL_ReleaseGPUShader(device_, rain_fs);
    SDL_ReleaseGPUShader(device_, post_vs);
    SDL_ReleaseGPUShader(device_, post_fs);

    // Shadow depth texture & samplers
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
        if (!shadow_target_) {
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
        GpuSubmesh gpu_sm = upload_mesh_buffers(sm.name, sm.material_id, sm.vertices, sm.indices);
        if (sm.name.rfind("bike_", 0) == 0) {
            bike_meshes_[sm.name] = gpu_sm;
        } else {
            static_meshes_.push_back(gpu_sm);
        }
    }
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
            upload_mesh_buffers(sm.name, 6u, sm.vertices, sm.indices, sm.roughness, sm.metallic));
    }
}

void GpuRenderer::clear_external_model() {
    if (!device_) return;
    SDL_WaitForGPUIdle(device_);
    release_external_meshes();
}

void GpuRenderer::ensure_targets(std::uint32_t w, std::uint32_t h) {
    if (hdr_target_ && wet_scene_ && color_target_ && depth_target_ && target_w_ == w && target_h_ == h) return;
    if (hdr_target_)   { SDL_ReleaseGPUTexture(device_, hdr_target_);   hdr_target_ = nullptr; }
    if (wet_scene_)    { SDL_ReleaseGPUTexture(device_, wet_scene_);    wet_scene_ = nullptr; }
    if (color_target_) { SDL_ReleaseGPUTexture(device_, color_target_); color_target_ = nullptr; }
    if (depth_target_) { SDL_ReleaseGPUTexture(device_, depth_target_); depth_target_ = nullptr; }

    SDL_GPUTextureCreateInfo hi{};
    hi.type = SDL_GPU_TEXTURETYPE_2D;
    hi.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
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

    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = w;
    ci.height = h;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    color_target_ = SDL_CreateGPUTexture(device_, &ci);

    SDL_GPUTextureCreateInfo di{};
    di.type = SDL_GPU_TEXTURETYPE_2D;
    di.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    di.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    di.width = w;
    di.height = h;
    di.layer_count_or_depth = 1;
    di.num_levels = 1;
    depth_target_ = SDL_CreateGPUTexture(device_, &di);

    if (!hdr_target_ || !wet_scene_ || !color_target_ || !depth_target_) {
        throw std::runtime_error(std::string("Failed to create GPU render targets: ") + SDL_GetError());
    }
    target_w_ = w;
    target_h_ = h;
}

void GpuRenderer::ensure_limb_buffers(std::uint32_t v_bytes, std::uint32_t i_bytes) {
    if (v_bytes > limb_vb_cap_) {
        if (limb_vb_) SDL_ReleaseGPUBuffer(device_, limb_vb_);
        limb_vb_cap_ = std::max(v_bytes, 256u * 1024u);
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        bi.size = limb_vb_cap_;
        limb_vb_ = SDL_CreateGPUBuffer(device_, &bi);
    }
    if (i_bytes > limb_ib_cap_) {
        if (limb_ib_) SDL_ReleaseGPUBuffer(device_, limb_ib_);
        limb_ib_cap_ = std::max(i_bytes, 64u * 1024u);
        SDL_GPUBufferCreateInfo bi{};
        bi.usage = SDL_GPU_BUFFERUSAGE_INDEX;
        bi.size = limb_ib_cap_;
        limb_ib_ = SDL_CreateGPUBuffer(device_, &bi);
    }
    const std::uint32_t total = v_bytes + i_bytes;
    if (total > limb_tb_cap_) {
        if (limb_tb_) SDL_ReleaseGPUTransferBuffer(device_, limb_tb_);
        limb_tb_cap_ = std::max(total, 320u * 1024u);
        SDL_GPUTransferBufferCreateInfo ti{};
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = limb_tb_cap_;
        limb_tb_ = SDL_CreateGPUTransferBuffer(device_, &ti);
    }
}

void GpuRenderer::render_frame(
    const CameraFrame& cam,
    const Rider& rider,
    bool is_rain,
    double time_sec,
    const ExternalInstance* external,
    const std::string& capture_bmp_path) {
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    if (!cmd) return;

    SDL_GPUTexture* swapchain = nullptr;
    std::uint32_t sw_w = 0, sw_h = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window_, &swapchain, &sw_w, &sw_h) || !swapchain || sw_w == 0 || sw_h == 0) {
        SDL_CancelGPUCommandBuffer(cmd);
        return;
    }

    ensure_targets(sw_w, sw_h);

    // Compute bicycle & articulated rider limbs pose
    const double pitch = rider.has_terrain_contact ? rider.terrain_contact.pitch : 0.0;
    const Vec3 rpos = {rider.position.x, rider.position.y + 0.004, rider.position.z};
    const Mat4 root = mat4_placement(rpos, rider.lean, -rider.heading, pitch);
    const double turn = -0.253 * rider.steering;
    const double spin = -rider.travel / bike_tyre_radius_;
    const Mat4 fork = mat4_placement(bike_pivot_, 0.0, turn, 0.0);
    const Mat4 steer = mat4_multiply(fork, mat4_placement({-bike_pivot_.x, -bike_pivot_.y, -bike_pivot_.z}));
    const Vec3 front_hub = mat4_transform_point(steer, bike_front_);

    const RiderLimbsMesh& limbs = limbs_builder_.build(rider, steer);
    const Mat4 body_world = mat4_multiply(root, limbs.body_pose);

    const std::uint32_t limb_v_bytes = static_cast<std::uint32_t>(limbs.vertices.size() * sizeof(float));
    const std::uint32_t limb_i_bytes = static_cast<std::uint32_t>(limbs.indices.size() * sizeof(std::uint32_t));
    if (limb_v_bytes > 0 && limb_i_bytes > 0) {
        ensure_limb_buffers(limb_v_bytes, limb_i_bytes);
        void* mapped = SDL_MapGPUTransferBuffer(device_, limb_tb_, true);
        std::memcpy(mapped, limbs.vertices.data(), limb_v_bytes);
        std::memcpy(static_cast<char*>(mapped) + limb_v_bytes, limbs.indices.data(), limb_i_bytes);
        SDL_UnmapGPUTransferBuffer(device_, limb_tb_);

        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation src_v{limb_tb_, 0};
        SDL_GPUBufferRegion dst_v{limb_vb_, 0, limb_v_bytes};
        SDL_UploadToGPUBuffer(copy, &src_v, &dst_v, true);
        SDL_GPUTransferBufferLocation src_i{limb_tb_, limb_v_bytes};
        SDL_GPUBufferRegion dst_i{limb_ib_, 0, limb_i_bytes};
        SDL_UploadToGPUBuffer(copy, &src_i, &dst_i, true);
        SDL_EndGPUCopyPass(copy);
    }

    // FORZERO-6 calibrated palettes (src/render/atmosphere.js lines 95-108)
    float sun_dir[3] = {is_rain ? 0.36f : -0.55f, is_rain ? 0.74f : 0.63f, is_rain ? 0.56f : 0.54f};
    normalize3(sun_dir);

    const Mat4 light_vp = compute_light_vp(rider.position, sun_dir, 34.0, kShadowMapSize);
    const Mat4 ident = mat4_identity();
    const bool draw_external = (external && external->visible && !external_meshes_.empty());
    const Mat4 ext_model = draw_external ? mat4_placement(external->position, 0.0, external->yaw, 0.0) : ident;

    // -------------------------------------------------------------------------
    // Pass 1: Directional Shadow Map Depth Pass
    // -------------------------------------------------------------------------
    {
        SDL_GPUDepthStencilTargetInfo sdepth{};
        sdepth.texture = shadow_target_;
        sdepth.load_op = SDL_GPU_LOADOP_CLEAR;
        sdepth.store_op = SDL_GPU_STOREOP_STORE;
        sdepth.clear_depth = 1.0f;

        SDL_GPURenderPass* spass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &sdepth);
        SDL_BindGPUGraphicsPipeline(spass, shadow_pipeline_);

        ShadowUBO subo{};
        std::memcpy(subo.light_vp, light_vp.m.data(), sizeof(subo.light_vp));

        auto draw_shadow = [&](SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count, const Mat4& model) {
            std::memcpy(subo.model, model.m.data(), sizeof(subo.model));
            SDL_PushGPUVertexUniformData(cmd, 0, &subo, sizeof(subo));
            SDL_GPUBufferBinding vbb{vb, 0};
            SDL_GPUBufferBinding ibb{ib, 0};
            SDL_BindGPUVertexBuffers(spass, 0, &vbb, 1);
            SDL_BindGPUIndexBuffer(spass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_DrawGPUIndexedPrimitives(spass, idx_count, 1, 0, 0, 0);
        };

        for (const auto& m : static_meshes_) {
            if (m.material_id == 4) continue;
            draw_shadow(m.vertex_buffer, m.index_buffer, m.index_count, ident);
        }
        if (auto it = bike_meshes_.find("bike_frame"); it != bike_meshes_.end()) {
            draw_shadow(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, root);
        }
        if (auto it = bike_meshes_.find("bike_body"); it != bike_meshes_.end()) {
            draw_shadow(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, body_world);
        }
        if (auto it = bike_meshes_.find("bike_steering"); it != bike_meshes_.end()) {
            draw_shadow(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, mat4_multiply(root, fork));
        }
        if (auto it = bike_meshes_.find("bike_fork_lower"); it != bike_meshes_.end()) {
            draw_shadow(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, mat4_multiply(root, fork));
        }
        if (auto it = bike_meshes_.find("bike_wheel"); it != bike_meshes_.end()) {
            draw_shadow(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, mat4_multiply(root, mat4_placement(bike_rear_, 0.0, 0.0, spin)));
            draw_shadow(it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, mat4_multiply(root, mat4_placement(front_hub, 0.0, turn, spin)));
        }
        if (limb_vb_ && limb_ib_ && !limbs.indices.empty()) {
            draw_shadow(limb_vb_, limb_ib_, static_cast<std::uint32_t>(limbs.indices.size()), root);
        }
        if (draw_external) {
            for (const auto& m : external_meshes_) {
                draw_shadow(m.vertex_buffer, m.index_buffer, m.index_count, ext_model);
            }
        }
        SDL_EndGPURenderPass(spass);
    }

    // Prepare HDR Sky & World UBOs (FORZERO-6 calibrated atmosphere)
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
        sky.params[2] = 0.85f; // storm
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
    frag.sun_scatter[3] = 0.0f; // hasWetScene (enabled on wet road pass)
    frag.rider_pos[0] = static_cast<float>(rider.position.x);
    frag.rider_pos[1] = static_cast<float>(rider.position.y);
    frag.rider_pos[2] = static_cast<float>(rider.position.z);
    frag.rider_pos[3] = 1.0f;
    frag.rider_fwd[0] = static_cast<float>(std::cos(rider.heading));
    frag.rider_fwd[1] = 0.0f;
    frag.rider_fwd[2] = static_cast<float>(std::sin(rider.heading));
    frag.rider_fwd[3] = 0.0f;

    VertUBO vubo{};
    std::memcpy(vubo.vp, cam.vp.m.data(), sizeof(vubo.vp));
    std::memcpy(vubo.light_vp, light_vp.m.data(), sizeof(vubo.light_vp));

    SDL_GPUTextureSamplerBinding world_samplers[2] = {
        {shadow_target_, shadow_sampler_},
        {wet_scene_, linear_sampler_},
    };

    auto draw_world_mesh = [&](SDL_GPURenderPass* pass, SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count,
                               std::uint32_t mat_id, float rough, float metal, float has_wet, const Mat4& model) {
        std::memcpy(vubo.model, model.m.data(), sizeof(vubo.model));
        frag.params[3] = static_cast<float>(mat_id);
        frag.mat_props[0] = rough;
        frag.mat_props[1] = metal;
        frag.sun_scatter[3] = has_wet;
        SDL_PushGPUVertexUniformData(cmd, 0, &vubo, sizeof(vubo));
        SDL_PushGPUFragmentUniformData(cmd, 0, &frag, sizeof(frag));
        SDL_GPUBufferBinding vbb{vb, 0};
        SDL_GPUBufferBinding ibb{ib, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
        SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_DrawGPUIndexedPrimitives(pass, idx_count, 1, 0, 0, 0);
    };

    auto draw_dynamic_actors = [&](SDL_GPURenderPass* pass) {
        if (auto it = bike_meshes_.find("bike_frame"); it != bike_meshes_.end()) {
            draw_world_mesh(pass, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, 0.45f, 0.0f, 0.0f, root);
        }
        if (auto it = bike_meshes_.find("bike_body"); it != bike_meshes_.end()) {
            draw_world_mesh(pass, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, 0.55f, 0.0f, 0.0f, body_world);
        }
        if (auto it = bike_meshes_.find("bike_steering"); it != bike_meshes_.end()) {
            draw_world_mesh(pass, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, 0.45f, 0.0f, 0.0f, mat4_multiply(root, fork));
        }
        if (auto it = bike_meshes_.find("bike_fork_lower"); it != bike_meshes_.end()) {
            draw_world_mesh(pass, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, 0.45f, 0.0f, 0.0f, mat4_multiply(root, fork));
        }
        if (auto it = bike_meshes_.find("bike_wheel"); it != bike_meshes_.end()) {
            draw_world_mesh(pass, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, 0.65f, 0.0f, 0.0f, mat4_multiply(root, mat4_placement(bike_rear_, 0.0, 0.0, spin)));
            draw_world_mesh(pass, it->second.vertex_buffer, it->second.index_buffer, it->second.index_count, 5, 0.65f, 0.0f, 0.0f, mat4_multiply(root, mat4_placement(front_hub, 0.0, turn, spin)));
        }
        if (limb_vb_ && limb_ib_ && !limbs.indices.empty()) {
            draw_world_mesh(pass, limb_vb_, limb_ib_, static_cast<std::uint32_t>(limbs.indices.size()), 5, 0.55f, 0.0f, 0.0f, root);
        }
        if (draw_external) {
            for (const auto& m : external_meshes_) {
                draw_world_mesh(pass, m.vertex_buffer, m.index_buffer, m.index_count, 6, m.roughness, m.metallic, 0.0f, ext_model);
            }
        }
    };

    // -------------------------------------------------------------------------
    // Pass 2: HDR Scene (with Quarter-Res Wet-Road Capture in Rain)
    // -------------------------------------------------------------------------
    if (is_rain) {
        // Pass 2a: Sky + static world EXCEPT road -> hdr_target_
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

        SDL_GPURenderPass* pass_a = SDL_BeginGPURenderPass(cmd, &hdr_ct, 1, &d_ct);
        SDL_BindGPUGraphicsPipeline(pass_a, sky_pipeline_);
        SDL_PushGPUFragmentUniformData(cmd, 0, &sky, sizeof(sky));
        SDL_DrawGPUPrimitives(pass_a, 3, 1, 0, 0);

        SDL_BindGPUGraphicsPipeline(pass_a, world_pipeline_);
        SDL_BindGPUFragmentSamplers(pass_a, 0, world_samplers, 2);
        for (const auto& m : static_meshes_) {
            if (m.material_id == 2) continue; // Defer road until wet_scene_ is captured
            draw_world_mesh(pass_a, m.vertex_buffer, m.index_buffer, m.index_count, m.material_id, m.roughness, m.metallic, 0.0f, ident);
        }
        SDL_EndGPURenderPass(pass_a);

        // Capture quarter-resolution scene for wet-road reflections (FORZERO-6 wet-view.js)
        SDL_GPUBlitInfo wet_blit{};
        wet_blit.source.texture = hdr_target_;
        wet_blit.source.w = target_w_;
        wet_blit.source.h = target_h_;
        wet_blit.destination.texture = wet_scene_;
        wet_blit.destination.w = wet_w_;
        wet_blit.destination.h = wet_h_;
        wet_blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        wet_blit.filter = SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(cmd, &wet_blit);

        // Pass 2b: Resume HDR + Depth -> Wet Road + Rider/Bike/GLB + 3D Rain Streaks
        hdr_ct.load_op = SDL_GPU_LOADOP_LOAD;
        d_ct.load_op = SDL_GPU_LOADOP_LOAD;
        d_ct.store_op = SDL_GPU_STOREOP_DONT_CARE;

        SDL_GPURenderPass* pass_b = SDL_BeginGPURenderPass(cmd, &hdr_ct, 1, &d_ct);
        SDL_BindGPUGraphicsPipeline(pass_b, world_pipeline_);
        SDL_BindGPUFragmentSamplers(pass_b, 0, world_samplers, 2);
        for (const auto& m : static_meshes_) {
            if (m.material_id != 2) continue;
            draw_world_mesh(pass_b, m.vertex_buffer, m.index_buffer, m.index_count, m.material_id, m.roughness, m.metallic, 1.0f, ident);
        }
        draw_dynamic_actors(pass_b);

        // 3D falling rain streaks (900 streaks = 1800 vertices)
        SDL_BindGPUGraphicsPipeline(pass_b, rain_pipeline_);
        RainUBO rubo{};
        std::memcpy(rubo.vp, cam.vp.m.data(), sizeof(rubo.vp));
        rubo.eye_time[0] = static_cast<float>(cam.eye.x);
        rubo.eye_time[1] = static_cast<float>(cam.eye.y);
        rubo.eye_time[2] = static_cast<float>(cam.eye.z);
        rubo.eye_time[3] = static_cast<float>(time_sec);
        SDL_PushGPUVertexUniformData(cmd, 0, &rubo, sizeof(rubo));
        SDL_DrawGPUPrimitives(pass_b, 1800, 1, 0, 0);

        SDL_EndGPURenderPass(pass_b);
    } else {
        SDL_GPUColorTargetInfo hdr_ct{};
        hdr_ct.texture = hdr_target_;
        hdr_ct.load_op = SDL_GPU_LOADOP_CLEAR;
        hdr_ct.store_op = SDL_GPU_STOREOP_STORE;
        hdr_ct.clear_color = {0.2f, 0.4f, 0.6f, 1.0f};

        SDL_GPUDepthStencilTargetInfo d_ct{};
        d_ct.texture = depth_target_;
        d_ct.load_op = SDL_GPU_LOADOP_CLEAR;
        d_ct.store_op = SDL_GPU_STOREOP_DONT_CARE;
        d_ct.clear_depth = 1.0f;

        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &hdr_ct, 1, &d_ct);
        SDL_BindGPUGraphicsPipeline(pass, sky_pipeline_);
        SDL_PushGPUFragmentUniformData(cmd, 0, &sky, sizeof(sky));
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);

        SDL_BindGPUGraphicsPipeline(pass, world_pipeline_);
        SDL_BindGPUFragmentSamplers(pass, 0, world_samplers, 2);
        for (const auto& m : static_meshes_) {
            draw_world_mesh(pass, m.vertex_buffer, m.index_buffer, m.index_count, m.material_id, m.roughness, m.metallic, 0.0f, ident);
        }
        draw_dynamic_actors(pass);
        SDL_EndGPURenderPass(pass);
    }

    // -------------------------------------------------------------------------
    // Pass 3: Post-Process (FORZERO-6 AgX Tone Map + FXAA -> color_target_)
    // -------------------------------------------------------------------------
    {
        SDL_GPUColorTargetInfo ldr_ct{};
        ldr_ct.texture = color_target_;
        ldr_ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
        ldr_ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPURenderPass* post_pass = SDL_BeginGPURenderPass(cmd, &ldr_ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(post_pass, post_pipeline_);
        SDL_GPUTextureSamplerBinding src_bind{hdr_target_, linear_sampler_};
        SDL_BindGPUFragmentSamplers(post_pass, 0, &src_bind, 1);

        PostUBO pubo{};
        pubo.params[0] = is_rain ? 1.12f : 1.04f; // FORZERO-6 calibrated exposure
        pubo.params[1] = 1.0f / static_cast<float>(target_w_);
        pubo.params[2] = 1.0f / static_cast<float>(target_h_);
        pubo.params[3] = 1.0f; // FXAA enabled
        SDL_PushGPUFragmentUniformData(cmd, 0, &pubo, sizeof(pubo));
        SDL_DrawGPUPrimitives(post_pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(post_pass);
    }

    // Blit post-processed color target -> swapchain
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

    if (!capture_bmp_path.empty()) {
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

        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        SDL_WaitForGPUFences(device_, true, &fence, 1);
        SDL_ReleaseGPUFence(device_, fence);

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
    } else {
        SDL_SubmitGPUCommandBuffer(cmd);
    }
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
    release_external_meshes();
    if (limb_vb_) { SDL_ReleaseGPUBuffer(device_, limb_vb_); limb_vb_ = nullptr; }
    if (limb_ib_) { SDL_ReleaseGPUBuffer(device_, limb_ib_); limb_ib_ = nullptr; }
    if (limb_tb_) { SDL_ReleaseGPUTransferBuffer(device_, limb_tb_); limb_tb_ = nullptr; }
    limb_vb_cap_ = limb_ib_cap_ = limb_tb_cap_ = 0;

    if (hdr_target_)      { SDL_ReleaseGPUTexture(device_, hdr_target_);      hdr_target_ = nullptr; }
    if (wet_scene_)       { SDL_ReleaseGPUTexture(device_, wet_scene_);       wet_scene_ = nullptr; }
    if (color_target_)    { SDL_ReleaseGPUTexture(device_, color_target_);    color_target_ = nullptr; }
    if (depth_target_)    { SDL_ReleaseGPUTexture(device_, depth_target_);    depth_target_ = nullptr; }
    if (shadow_target_)   { SDL_ReleaseGPUTexture(device_, shadow_target_);   shadow_target_ = nullptr; }
    if (shadow_sampler_)  { SDL_ReleaseGPUSampler(device_, shadow_sampler_);  shadow_sampler_ = nullptr; }
    if (linear_sampler_)  { SDL_ReleaseGPUSampler(device_, linear_sampler_);  linear_sampler_ = nullptr; }
    if (sky_pipeline_)    { SDL_ReleaseGPUGraphicsPipeline(device_, sky_pipeline_);    sky_pipeline_ = nullptr; }
    if (world_pipeline_)  { SDL_ReleaseGPUGraphicsPipeline(device_, world_pipeline_);  world_pipeline_ = nullptr; }
    if (shadow_pipeline_) { SDL_ReleaseGPUGraphicsPipeline(device_, shadow_pipeline_); shadow_pipeline_ = nullptr; }
    if (rain_pipeline_)   { SDL_ReleaseGPUGraphicsPipeline(device_, rain_pipeline_);   rain_pipeline_ = nullptr; }
    if (post_pipeline_)   { SDL_ReleaseGPUGraphicsPipeline(device_, post_pipeline_);   post_pipeline_ = nullptr; }
    if (window_) SDL_ReleaseWindowFromGPUDevice(device_, window_);
    SDL_DestroyGPUDevice(device_);
    device_ = nullptr;
    window_ = nullptr;
}

} // namespace forzero
