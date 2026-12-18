#pragma once

#include "render/camera.hpp"
#include "render/gltf_loader.hpp"
#include "render/mesh_pack.hpp"
#include "render/rider_limbs.hpp"
#include "sim/rider.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace forzero {

struct GpuSubmesh {
    std::string name;
    std::uint32_t material_id = 0;
    std::uint32_t index_count = 0;
    SDL_GPUBuffer* vertex_buffer = nullptr;
    SDL_GPUBuffer* index_buffer = nullptr;
    float roughness = 0.65f;
    float metallic = 0.0f;
};

struct ExternalInstance {
    Vec3 position{0.0, 0.0, 0.0};
    double yaw = 0.0;
    bool visible = true;
};

class GpuRenderer {
public:
    GpuRenderer() = default;
    ~GpuRenderer();

    GpuRenderer(const GpuRenderer&) = delete;
    GpuRenderer& operator=(const GpuRenderer&) = delete;

    void init(SDL_Window* window, const std::string& shader_dir, const MeshPack& pack, bool prefer_low_power = false);
    void shutdown();

    void set_external_model(const ExternalModel& model);
    void clear_external_model();

    void render_frame(
        const CameraFrame& cam,
        const Rider& rider,
        bool is_rain,
        double time_sec,
        const ExternalInstance* external = nullptr,
        const std::string& capture_bmp_path = "");

    std::string driver_name() const;
    std::uint32_t last_width() const { return target_w_; }
    std::uint32_t last_height() const { return target_h_; }

private:
    static constexpr std::uint32_t kShadowMapSize = 2048;

    SDL_Window* window_ = nullptr;
    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUGraphicsPipeline* sky_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* world_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* shadow_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* rain_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* glow_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* ssao_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* ssao_blur_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* post_pipeline_ = nullptr;

    SDL_GPUTexture* hdr_target_ = nullptr;
    SDL_GPUTexture* wet_scene_ = nullptr;
    SDL_GPUTexture* ssao_raw_ = nullptr;
    SDL_GPUTexture* ssao_blur_ = nullptr;
    SDL_GPUTexture* color_target_ = nullptr;
    SDL_GPUTexture* depth_target_ = nullptr;
    SDL_GPUTexture* shadow_target_ = nullptr;
    SDL_GPUSampler* shadow_sampler_ = nullptr;
    SDL_GPUSampler* linear_sampler_ = nullptr;
    std::uint32_t target_w_ = 0;
    std::uint32_t target_h_ = 0;
    std::uint32_t wet_w_ = 0;
    std::uint32_t wet_h_ = 0;
    std::uint32_t ao_w_ = 0;
    std::uint32_t ao_h_ = 0;

    Vec3 bike_rear_;
    Vec3 bike_front_;
    Vec3 bike_pivot_;
    double bike_tyre_radius_ = 0.347;

    std::vector<GpuSubmesh> static_meshes_;
    std::unordered_map<std::string, GpuSubmesh> bike_meshes_;
    std::vector<GpuSubmesh> external_meshes_;
    std::vector<Vec3> lamp_sites_;

    // Persistent dynamic GPU buffers for articulated rider limbs
    RiderLimbsBuilder limbs_builder_;
    SDL_GPUBuffer* limb_vb_ = nullptr;
    SDL_GPUBuffer* limb_ib_ = nullptr;
    SDL_GPUTransferBuffer* limb_tb_ = nullptr;
    std::uint32_t limb_vb_cap_ = 0;
    std::uint32_t limb_ib_cap_ = 0;
    std::uint32_t limb_tb_cap_ = 0;

    SDL_GPUShader* load_shader(
        const std::string& path,
        SDL_GPUShaderStage stage,
        std::uint32_t num_uniform_buffers,
        std::uint32_t num_samplers = 0);
    void ensure_targets(std::uint32_t w, std::uint32_t h);
    void ensure_limb_buffers(std::uint32_t v_bytes, std::uint32_t i_bytes);
    GpuSubmesh upload_mesh_buffers(
        const std::string& name,
        std::uint32_t material_id,
        const std::vector<float>& vertices,
        const std::vector<std::uint32_t>& indices,
        float roughness = 0.65f,
        float metallic = 0.0f);
    void release_external_meshes();
};

} // namespace forzero
