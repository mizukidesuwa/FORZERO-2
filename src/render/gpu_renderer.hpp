#pragma once

#include "race/time_trial.hpp"
#include "render/camera.hpp"
#include "render/gltf_loader.hpp"
#include "render/hud_overlay.hpp"
#include "render/mesh_pack.hpp"
#include "render/rider_limbs.hpp"
#include "sim/rider.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace forzero {

enum class GpuProfileMode { Off, SingleFence, PerStage };
enum class PresentModeChoice { Vsync, Immediate, Mailbox };

struct FrameGpuStats {
    bool rendered = false;
    double swapchain_wait_ms = 0.0;
    double limbs_upload_ms = 0.0;
    double shadow_ms = 0.0;
    double scene_pre_wet_ms = 0.0;
    double wet_capture_ms = 0.0;
    double scene_post_wet_ms = 0.0;
    double rain_ms = 0.0;
    double ssao_ms = 0.0;
    double tone_ms = 0.0;
    double fxaa_ms = 0.0;
    double final_blit_ms = 0.0;
    double total_gpu_ms = 0.0;
    std::uint32_t draw_calls_shadow = 0;
    std::uint32_t draw_calls_main = 0;
    std::uint32_t tris_shadow = 0;
    std::uint32_t tris_main = 0;
};

struct GpuSubmesh {
    std::string name;
    std::uint32_t material_id = 0;
    std::uint32_t index_count = 0;
    std::size_t gpu_bytes = 0;
    SDL_GPUBuffer* vertex_buffer = nullptr;
    SDL_GPUBuffer* index_buffer = nullptr;
    float roughness = 0.65f;
    float metallic = 0.0f;
    bool back_cull = false;
    std::vector<MeshChunk> chunks; // Non-empty for spatially chunked static meshes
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

    void init(
        SDL_Window* window,
        const std::string& shader_dir,
        const MeshPack& pack,
        bool prefer_low_power = false,
        PresentModeChoice present_mode = PresentModeChoice::Vsync,
        bool enable_shadow_cache = false);
    void shutdown();

    void set_external_model(const ExternalModel& model);
    void clear_external_model();
    void load_vehicle_pack(VehicleId vehicle, const MeshPack& pack);
    bool has_vehicle_pack(VehicleId vehicle) const;

    // Atomically replaces static map meshes & lamp sites; rolls back partial uploads on failure.
    double replace_map_meshes(const MeshPack& pack, bool inject_upload_fail = false);
    std::size_t gpu_static_mesh_bytes() const;

    double calibrate_fence_overhead_ms();

    FrameGpuStats render_frame(
        const CameraFrame& cam,
        const Rider& rider,
        bool is_rain,
        double time_sec,
        const ExternalInstance* external = nullptr,
        const std::string& capture_bmp_path = "",
        GpuProfileMode profile_mode = GpuProfileMode::Off,
        const GhostPose* ghost = nullptr,
        const std::vector<RouteGate>* gates = nullptr,
        int active_gate_index = -1,
        bool workshop_mode = false,
        const std::vector<HudVertex>* hud_verts = nullptr,
        const float* bike_paint_rgb = nullptr);

    std::string driver_name() const;
    std::string active_present_mode_name() const { return active_present_mode_; }
    std::string hdr_format_name() const { return hdr_format_name_; }
    bool shadow_cache_enabled() const { return shadow_cache_enabled_; }
    std::uint32_t last_width() const { return target_w_; }
    std::uint32_t last_height() const { return target_h_; }

private:
    static constexpr std::uint32_t kShadowMapSize = 2048;

    SDL_Window* window_ = nullptr;
    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUTextureFormat hdr_format_ = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    SDL_GPUTextureFormat swapchain_format_ = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    std::string active_present_mode_ = "vsync";
    std::string hdr_format_name_ = "RGBA16F";
    bool shadow_cache_enabled_ = false;
    bool shadow_cache_valid_ = false;
    bool shadow_cache_rain_ = false;
    Vec3 shadow_anchor_{0.0, 0.0, 0.0};
    Mat4 cached_light_vp_;

    SDL_GPUGraphicsPipeline* sky_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* world_cull_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* world_nocull_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* ghost_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* shadow_cull_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* shadow_nocull_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* rain_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* glow_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* ssao_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* ssao_blur_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* tone_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* fxaa_swapchain_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* fxaa_capture_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* hud_swapchain_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* hud_capture_pipeline_ = nullptr;

    SDL_GPUTexture* hdr_target_ = nullptr;
    SDL_GPUTexture* wet_scene_ = nullptr;
    SDL_GPUTexture* ssao_raw_ = nullptr;
    SDL_GPUTexture* ssao_blur_ = nullptr;
    SDL_GPUTexture* tone_target_ = nullptr;
    SDL_GPUTexture* color_target_ = nullptr; // Used only on BMP capture frames
    SDL_GPUTexture* depth_target_ = nullptr;
    SDL_GPUTexture* shadow_target_ = nullptr;
    SDL_GPUTexture* static_shadow_target_ = nullptr;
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

    Vec3 trail_rear_{-0.68, 0.317, 0.0};
    Vec3 trail_front_{0.751, 0.317, 0.0};
    Vec3 trail_pivot_{0.48, 0.67, 0.0};
    Vec3 trail_swing_pivot_{-0.07, 0.453, 0.0};
    double trail_tyre_radius_ = 0.317;
    bool has_trail_pack_ = false;

    std::vector<GpuSubmesh> static_meshes_;
    std::unordered_map<std::string, GpuSubmesh> bike_meshes_;
    std::unordered_map<std::string, GpuSubmesh> trail_meshes_;
    std::vector<GpuSubmesh> external_meshes_;
    std::vector<Vec3> lamp_sites_;

    RiderLimbsBuilder limbs_builder_;
    RiderLimbsBuilder ghost_limbs_builder_;
    SDL_GPUBuffer* limb_vb_ = nullptr;
    SDL_GPUBuffer* limb_ib_ = nullptr;
    SDL_GPUTransferBuffer* limb_tb_ = nullptr;
    std::uint32_t limb_vb_cap_ = 0;
    std::uint32_t limb_ib_cap_ = 0;
    std::uint32_t limb_tb_cap_ = 0;

    SDL_GPUBuffer* ghost_limb_vb_ = nullptr;
    SDL_GPUBuffer* ghost_limb_ib_ = nullptr;
    SDL_GPUTransferBuffer* ghost_limb_tb_ = nullptr;
    std::uint32_t ghost_limb_vb_cap_ = 0;
    std::uint32_t ghost_limb_ib_cap_ = 0;
    std::uint32_t ghost_limb_tb_cap_ = 0;

    SDL_GPUBuffer* gate_vb_ = nullptr;
    SDL_GPUBuffer* gate_ib_ = nullptr;
    SDL_GPUTransferBuffer* gate_tb_ = nullptr;
    std::uint32_t gate_vb_cap_ = 0;
    std::uint32_t gate_ib_cap_ = 0;
    std::uint32_t gate_tb_cap_ = 0;

    SDL_GPUBuffer* hud_vb_ = nullptr;
    SDL_GPUTransferBuffer* hud_tb_ = nullptr;
    std::uint32_t hud_vb_cap_ = 0;
    std::uint32_t hud_tb_cap_ = 0;

    SDL_GPUShader* load_shader(
        const std::string& path,
        SDL_GPUShaderStage stage,
        std::uint32_t num_uniform_buffers,
        std::uint32_t num_samplers = 0);
    void ensure_targets(std::uint32_t w, std::uint32_t h);
    void ensure_dyn_mesh_buffers(
        SDL_GPUBuffer*& vb, SDL_GPUBuffer*& ib, SDL_GPUTransferBuffer*& tb,
        std::uint32_t& vb_cap, std::uint32_t& ib_cap, std::uint32_t& tb_cap,
        std::uint32_t v_bytes, std::uint32_t i_bytes);
    void ensure_hud_buffers(std::uint32_t v_bytes);
    GpuSubmesh upload_mesh_buffers(
        const std::string& name,
        std::uint32_t material_id,
        const std::vector<float>& vertices,
        const std::vector<std::uint32_t>& indices,
        const std::vector<MeshChunk>& prebuilt_chunks,
        bool back_cull,
        bool spatial_chunk,
        float roughness = 0.65f,
        float metallic = 0.0f);
    void release_external_meshes();
    double submit_and_wait_ms(SDL_GPUCommandBuffer* cmd);
};

} // namespace forzero
