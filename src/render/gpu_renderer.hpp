#pragma once

#include "race/time_trial.hpp"
#include "engine/view_history.hpp"
#include "gpu/post.hpp"
#ifdef FORZERO_FSR31
#include "fsr31/fsr31.hpp"
#include "gpu/object_velocity.hpp"
#endif
#include "gpu/device.hpp"
#include "gpu/dynamic.hpp"
#include "gpu/indexed_draw.hpp"
#include "gpu/reflection.hpp"
#include "gpu/scene.hpp"
#include "gpu/shadow.hpp"
#include "gpu/light_field.hpp"
#include "gpu/caster.hpp"
#include "gpu/surface.hpp"
#include "render/camera.hpp"
#include "render/gate_mesh.hpp"
#include "render/traffic.hpp"
#include "render/gltf_loader.hpp"
#include "render/graphics.hpp"
#include "render/hud_overlay.hpp"
#include "render/map_extras.hpp"
#include "render/mesh_pack.hpp"
#include "render/radiance_grid.hpp"
#include "render/transfer_cache.hpp"
#include "render/rider_pose_builder.hpp"
#include "render/skin_mesh.hpp"
#include "render/tire_effects.hpp"
#include "sim/rider.hpp"
#include "sim/ride_sky.hpp"
#include "platform/memory_stats.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace forzero {

class MeshUpload;

enum class GpuProfileMode { Off, SingleFence, PerStage, SplitAO };
using PresentModeChoice = gpu::PresentMode;
enum class WeatherKind { Day, Sunset, Night, Rain };

WeatherKind parse_weather_kind(const std::string& name);
const char* weather_kind_name(WeatherKind w);

struct FrameGpuStats {
    bool rendered = false;
    double swapchain_wait_ms = 0.0;
    double second_acquire_ms = 0.0; // Included in swapchain_wait_ms.
    bool direct_generation = false;
    double limbs_upload_ms = 0.0;
    double indirect_ms = 0.0;
    double shadow_ms = 0.0;
    double reflect_ms = 0.0;
    double scene_pre_wet_ms = 0.0;
    double wet_capture_ms = 0.0;
    double scene_post_wet_ms = 0.0;
    double rain_ms = 0.0;
    double ssao_ms = 0.0;
    double ssao_raw_ms = 0.0, ssao_blur_ms = 0.0;
    double bloom_ms = 0.0;
    double tone_ms = 0.0;
    double fxaa_ms = 0.0;
    double final_blit_ms = 0.0;
    double total_gpu_ms = 0.0;
    std::uint32_t draw_calls_shadow = 0;
    std::uint32_t draw_calls_main = 0;
    std::uint32_t tris_shadow = 0;
    std::uint32_t tris_main = 0;
    bool reflect_executed = false;
    bool reflect_refreshed = false;
    std::uint32_t reflected_sign_faces = 0;
    std::uint32_t reflect_draws = 0, reflect_tris = 0;
    std::uint32_t prop_instances_drawn = 0;
    std::uint32_t glyphs = 0, font_bytes = 0, gate_bytes = 0;
    bool gates_reused = false;
    std::uint32_t prop_grown_buffers = 0;
    double font_wait_ms = 0;
    bool field_refresh = false, shadow_refresh = false;
    std::uint32_t field_draws = 0, field_tris = 0;
    std::uint32_t sign_draws = 0, sign_tris = 0;
    // Submitted logical payload, independent of physical GPU memory traffic.
    std::uint64_t history_bytes = 0;
    std::uint32_t transfer_bytes = 0;
    bool history_reused = false;
};

struct ModelUploadStats {
    static constexpr std::size_t page_limit = 1024u * 1024u;
    std::size_t packs = 0, parts = 0, submissions = 0, bytes = 0;
    std::size_t peak_staging_bytes = 0;
};

struct MapUploadStats {
    ProcessMemoryStats overlap;
    std::size_t old_bytes=0, staging_bytes=0, geometry_bytes=0, signs_bytes=0, cover_bytes=0;
    double textures_ms=0, finish_ms=0, retire_ms=0, active_ms=0;
    unsigned upload_frames=0;
    std::size_t page_bytes=0, moved_bytes=0, upload_blocks=0;
    double last_upload_ms=0;
};

struct GpuSubmesh {
    std::string name;
    std::uint32_t material_id = 0;
    std::uint32_t index_count = 0;
    SDL_GPUBuffer* vertex_buffer = nullptr;
    SDL_GPUBuffer* index_buffer = nullptr;
    float roughness = 0.65f;
    float metallic = 0.0f;
    bool back_cull = false;
    bool short_indices = false;
    SDL_GPUBuffer* attributes = nullptr;
    Vec3 aabb_min{0.0, 0.0, 0.0};
    Vec3 aabb_max{0.0, 0.0, 0.0};
    std::vector<MeshChunk> chunks;
    gpu::IndexedGroups<Vec3> groups;
};

struct GpuPropProto {
    std::string name;
    bool casts_shadow = false;
    bool is_foliage = false;
    bool is_avenue = false;
    float radius = 1.0f;
    float bottom = 0.0f;
    float top = 1.0f;
    SDL_GPUBuffer* vb = nullptr;
    SDL_GPUBuffer* ib = nullptr;
    std::uint32_t index_count = 0;
    SDL_GPUBuffer* far_vb = nullptr;
    SDL_GPUBuffer* far_ib = nullptr;
    std::uint32_t far_index_count = 0;
    std::vector<PropInstanceData> instances;
};

struct GpuSignGroup {
    SDL_GPUTexture* texture = nullptr;
    GpuSubmesh mesh;
};

struct WaterPatchBounds {
    Vec3 lo{0.0, 0.0, 0.0};
    Vec3 hi{0.0, 0.0, 0.0};
};

struct ExternalInstance {
    Vec3 position{0.0, 0.0, 0.0};
    double yaw = 0.0;
    bool visible = true;
};

struct RenderFrameInput {
    // Core frame view and player state (required)
    const CameraFrame* cam = nullptr;
    const Rider* rider = nullptr;
    WeatherKind weather = WeatherKind::Day;
    double time_sec = 0.0;

    // Output & profiling
    std::string capture_bmp_path{};
    GpuProfileMode profile_mode = GpuProfileMode::Off;

    // Rider presentation & dynamic world actors
    const float* bike_paint_rgb = nullptr;
    double brake_pitch = 0.0;
    const SupportMotion* rider_motion = nullptr;
    const GhostPose* ghost = nullptr;
    const StreetActors* street = nullptr;
    const std::vector<TrafficDraw>* traffic = nullptr;
    const ExternalInstance* external = nullptr;

    // Environment, effects, course overlays & HUD
    const SkySample* sky = nullptr;
    const TireEffectsState* tire_effects = nullptr;
    const WakePair* wake = nullptr;
    const std::vector<RouteGate>* gates = nullptr;
    int active_gate_index = -1;
    bool workshop_mode = false;
    const std::vector<RoadArrow>* arrows = nullptr;
    const std::vector<HudVertex>* hud_verts = nullptr;
    const GaragePreview* garage_preview = nullptr;
    unsigned view_key=0;
    bool reset_history=false;
    bool pause_generation=false;
    std::uint64_t rider_generation=0, ghost_generation=0;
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
        bool enable_shadow_cache = false, const SignPack* signs = nullptr, const PropPack* roadside = nullptr,
        RadianceGrid* light = nullptr);
    void load_traffic_pack(const MeshPack& pack);
    void set_arcade(const VenueSession* session);
    void set_rider_skin(SkinPtr skin) { rider_skin_ = std::move(skin); }
    void update_grips(const Rider& rider,double dt) { grip_feedback_.update(rider,dt); }
    void set_first_person(bool enabled,BikeStyle style={}) { first_person_=enabled; grip_style_=style; }
    void shutdown();

    void set_external_model(const ExternalModel& model);
    void clear_external_model();
    void invalidate_shadows() { shadows_.invalidate(); }
    void load_vehicle_pack(VehicleId vehicle, const MeshPack& pack);
    bool has_vehicle_pack(VehicleId vehicle) const;
    void set_bicycle_style(const MeshPack& pack,Vec3 grip);
    void set_trail_style(const MeshPack& pack);

    // Until installation this owns only new resources. Cancelling a load or
    // rejecting a room revision destroys it without touching the live scene.
    class StagedMap {
        friend class GpuRenderer;
        explicit StagedMap(GpuRenderer& renderer,std::size_t page_bytes);
        GpuRenderer& owner;
        std::vector<std::vector<std::uint32_t>> generated;
        gpu::Scene::Candidate candidate;
        const auto& keep(std::vector<std::uint32_t>&& indices) {
            return generated.emplace_back(std::move(indices));
        }
        std::vector<GpuSubmesh> meshes,puddles;
        std::vector<GpuPropProto> props;
        std::vector<GpuSignGroup> signs;
        std::vector<WaterPatchBounds> water;
        std::vector<Vec3> lamps;
        SDL_GPUTexture* cover=nullptr;
        std::size_t cover_bytes=0;
        bool wet=false;
        float level=.017f;
    public:
        bool advance(MapUploadStats* measurement,bool blocking=false);
        StagedMap(const StagedMap&)=delete;
        StagedMap& operator=(const StagedMap&)=delete;
    };
    // During an async switch, the request owns the source arrays exclusively.
    // Install or destroy every staged request before shutdown or device recreation.
    std::unique_ptr<StagedMap> stage_map(MeshPack& pack,PropPack* props,const SignPack* signs,
                                         MapUploadStats* measurement,
                                         bool inject_upload_fail,std::size_t page_bytes);
    void install_map(std::unique_ptr<StagedMap> next,const MeshPack& pack,RadianceGrid& light,
                     MapUploadStats* measurement=nullptr);
    // Atomically replaces static map meshes, lamp sites, radiance grid, and optional props/signs.
    double replace_map_meshes(
        const MeshPack& pack,
        bool inject_upload_fail = false,
        const PropPack* props = nullptr,
        const SignPack* signs = nullptr,
        RadianceGrid* prepared_light = nullptr, MapUploadStats* measurement = nullptr);
    std::size_t gpu_static_mesh_bytes() const;
    ModelUploadStats model_uploads() const { return model_uploads_; }
    std::size_t uploaded_arrow_count() const { return uploaded_arrows_.size(); }

    double calibrate_fence_overhead_ms();

    FrameGpuStats render_frame(const RenderFrameInput& input);

    std::string driver_name() const;
    std::string device_name() const;
    std::string active_present_mode_name() const { return gpu_.present_name(); }
    std::string hdr_format_name() const { return hdr_format_name_; }
    bool shadow_cache_enabled() const { return shadow_cache_enabled_; }
    // Decode the offline contact sheet on demand. Only the renderer uploads it.
    bool prepare_ui_views();
    void configure(RenderChoice choice);
    RenderChoice choice() const { return choice_; }
    bool fsr_available() const { return post_.supports_fsr() && !fsr_failed_; }
    bool fsr31_available() const {
#ifdef FORZERO_FSR31
        return fsr31_available_;
#else
        return false;
#endif
    }
    bool fsr31_active() const {
#ifdef FORZERO_FSR31
        return fsr31_active_;
#else
        return false;
#endif
    }
    bool generation_available() const { return fsr31_available() && !generation_failed_; }
    bool generation_active() const { return generation_active_; }
    std::uint64_t generated_frames() const { return generated_frames_; }
    bool fsr_active() const { return fsr31_active() || post_.fsr_active(); }
    bool temporal_available() const { return post_.supports_history() && !history_failed_; }
    bool temporal_supported() const { return post_.supports_history(); }
    void set_transfer_storage(const std::filesystem::path& root) { transfer_jobs_.set_storage(root); }
    void trim_transfer_jobs() { transfer_jobs_.trim(); }
    void adopt_transfer_on_camera_cut(double speed);
    bool transfer_pending() const { return transfer_jobs_.pending(); }
    bool transfer_prepared() const { return transfer_jobs_.prepared(); }
    bool transfer_active() const { return transfer_tex_ && transfer_ && transfer_->valid(); }
    bool transfer_ready() const { return transfer_active() && light_field_.volume_valid(); }
    bool has_radiance_grid() const { return radiance_grid_.valid(); }
    bool transfer_resource_failed() const { return transfer_resource_failed_; }
    auto transfer_status() const { return transfer_ ? transfer_->status() : TransferCache::Status::Missing; }
    std::uint32_t display_width() const { return display_w_; }
    std::uint32_t display_height() const { return display_h_; }
    std::uint32_t last_width() const { return target_w_; }
    std::uint32_t last_height() const { return target_h_; }

private:
    template<class Pack,class Props>
    std::unique_ptr<StagedMap> stage_resources(Pack& pack,Props* props,const SignPack* signs,
                                               MapUploadStats* measurement,bool fail,std::size_t page_bytes);
    RenderChoice choice_;
    RenderBudget budget_ = render_budget(choice_.quality);
    std::uint32_t display_w_ = 0, display_h_ = 0;
    static constexpr std::uint32_t kCloudTexSize = 1024;
    static constexpr std::uint32_t kCanopyEdge = 512;
    static constexpr std::uint32_t kProbeEdge = 256;
    static constexpr std::uint32_t kRadEdge = 256;

    SDL_Window* window_ = nullptr;
    gpu::Device gpu_;
    std::optional<gpu::Scene> map_scene_;
    ModelUploadStats model_uploads_;
    SDL_GPUDevice* device_ = nullptr; // Borrowed from gpu_ until shutdown.
    SDL_GPUTextureFormat hdr_format_ = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    std::string hdr_format_name_ = "RGBA16F";

    bool shadow_cache_enabled_ = true;
    int lighting_key_ = -1;
    gpu::ShadowMaps shadows_;
    Mat4 cached_far_light_vp_;

    // Water & planar reflection cache
    bool has_water_ = false;
    float water_level_ = 0.017f;
    std::vector<WaterPatchBounds> water_chunks_;
    gpu::PlanarReflection reflection_;
    Mat4 reflection_camera_vp_;
    std::array<float,4> reflection_uv_bounds_{};

    // Ground cover
    float cover_origin_x_ = 0.0f;
    float cover_origin_z_ = 0.0f;
    float cover_inv_size_ = 0.0f;
    std::size_t cover_bytes_ = 0;

    // Indirect lighting state (lighting-field + radiance-volume)
    RadianceGrid radiance_grid_;
    std::uint32_t map_generation_ = 0;
    std::string reference_map_, reference_revision_;
    std::uint32_t reference_crc_=0;
    TransferQueue transfer_jobs_;
    std::optional<TransferCache> transfer_;
    bool transfer_resource_failed_=false;
    SDL_GPUTexture* transfer_tex_=nullptr;
    void refresh_transfer();
    void create_transfer_texture();
    gpu::LightField light_field_;
    float canopy_domain_[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // xyz = origin, w = 1/256

    // Pipelines
    SDL_GPUGraphicsPipeline* cloud_bake_pipeline_ = nullptr;
    enum class MaterialVariant { Opaque, Solid, Terrain, Road, WetRoad, Foliage, Depth };
    static bool uses_prepass(MaterialVariant variant) {
        return variant==MaterialVariant::Solid || variant==MaterialVariant::Foliage || variant==MaterialVariant::WetRoad;
    }
    // The depth-only shaders and layouts are independent of lighting.
    gpu::SurfacePipeline depth_surfaces_[2][2]{};
    gpu::SurfacePipeline prop_depth_pipeline_;
    struct ScenePipelines {
        SDL_GPUGraphicsPipeline* sky_pipeline_ = nullptr;
        gpu::SurfacePipeline surfaces_[int(MaterialVariant::Depth)][2][2]{};
        gpu::SurfacePipeline world_cull_pipeline_;
        gpu::SurfacePipeline world_nocull_pipeline_;
        gpu::SurfacePipeline mirror_[2]{};
        gpu::SurfacePipeline prop_visible_pipeline_;
        SDL_GPUGraphicsPipeline* label_pipeline_ = nullptr;
        gpu::SurfacePipeline ghost_pipeline_;
    } scene_pipelines_[2];
    gpu::CasterPipeline map_shadow_pipeline_;
    SDL_GPUGraphicsPipeline* map_field_pipeline_ = nullptr;
    gpu::CasterPipeline shadow_pipeline_;
    gpu::CasterPipeline prop_shadow_pipeline_;
    SDL_GPUGraphicsPipeline* field_depth_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* prop_field_depth_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* field_gather_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* rad_inject_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* rad_cached_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* rad_transfer_pipeline_ = nullptr;
    gpu::SurfacePipeline rain_pipeline_;
    gpu::SurfacePipeline mote_pipeline_;
    gpu::SurfacePipeline puddle_pipeline_;
    gpu::SurfacePipeline tire_track_pipeline_;
    gpu::SurfacePipeline tire_particle_pipeline_;
    gpu::SurfacePipeline wake_pipeline_;
    gpu::SurfacePipeline glow_pipeline_;
    gpu::PostProcess post_;
#ifdef FORZERO_FSR31
    gpu::Fsr31 fsr31_;
    gpu::FrameGeneration generation_;
    SDL_GPUTexture* generation_color_=nullptr;
    Uint32 generation_w_=0,generation_h_=0;
    Uint64 generation_last_=0;
    bool generation_seeded_=false,fsr31_targets_=false;
    gpu::VelocityPass velocity_;
    gpu::ObjectVelocity object_velocity_;
    gpu::DynamicBuffer alternate_player_;
    std::vector<std::uint32_t> previous_body_indices_;
    std::size_t previous_body_size_=0;
    bool alternate_submitted_=false;
    gpu::SurfacePipeline rain_response_,shadow_velocity_;
    Vec3 previous_rider_{};
    double previous_heading_=0;
    std::uint64_t previous_rider_generation_=0;
    bool previous_shadow_=false;
    Mat4 fsr31_previous_{};
    bool fsr31_available_=false,fsr31_active_=false,fsr31_reported_=false;
#endif
    bool generation_active_=false,generation_failed_=false;
    std::uint64_t generated_frames_=0;
    bool fsr_failed_=false;
    bool history_failed_=false, history_reported_=false;
    std::string history_pipeline_error_;
    view_history::Frame previous_frame_{};
    gpu::SurfacePipeline hud_swapchain_pipeline_;
    gpu::SurfacePipeline hud_capture_pipeline_;
    gpu::SurfacePipeline garage_pipeline_;
    SDL_GPUTexture *garage_color_=nullptr, *garage_depth_=nullptr;
    Uint32 garage_w_=0, garage_h_=0;
    void draw_garage(SDL_GPUCommandBuffer*,const GaragePreview*);
    void release_garage() noexcept;

    // Persistent textures
    SDL_GPUTexture* font_tex_ = nullptr;
    using UiSurface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>;
    std::future<UiSurface> views_decode_;
    SDL_GPUTexture* views_tex_ = nullptr;
    bool views_failed_ = false;
    unsigned font_generation_ = 0, font_version_ = 0;
    SDL_GPUTexture* cloud_density_tex_ = nullptr;
    SDL_GPUTexture* ground_noise_tex_ = nullptr;
    SDL_GPUTexture* default_cover_tex_ = nullptr;
    SDL_GPUTexture* default_zero_tex_ = nullptr;
    SDL_GPUTexture* ground_cover_tex_ = nullptr;

    // Samplers
    SDL_GPUSampler* shadow_cmp_sampler_ = nullptr;
    SDL_GPUSampler* nearest_sampler_ = nullptr;
    SDL_GPUSampler* linear_sampler_ = nullptr;
    SDL_GPUSampler* label_sampler_ = nullptr;
    SDL_GPUSampler* linear_mip_sampler_ = nullptr;
    SDL_GPUSampler* repeat_linear_sampler_ = nullptr;

    std::uint32_t target_w_ = 0, target_h_ = 0;
    std::uint32_t reflect_w_ = 0, reflect_h_ = 0;



    RiderPackLayout rider_layout_;
    RiderPoseBuilder rider_pose_builder_;
    RiderDrawList rider_draw_list_;

    // Draw metadata only. Map buffers and textures are borrowed from map_scene_.
    std::vector<GpuSubmesh> static_meshes_;
    gpu::IndexedDrawList main_draws_;
    std::vector<GpuSubmesh> puddle_meshes_;
    std::vector<GpuPropProto> prop_protos_;
    struct PropDrawSpan {
        std::size_t proto_idx;
        bool is_far;
        std::uint32_t first_instance, count;
    };
    struct PropScratch {
        std::vector<PropInstanceData> instances;
        std::vector<PropDrawSpan> main, far_shadow, near_shadow, field;
    } prop_scratch_;
    std::vector<GpuSignGroup> sign_groups_;
    std::unordered_map<std::string, GpuSubmesh> bike_meshes_, player_bike_;
    std::unordered_map<std::string, GpuSubmesh> trail_meshes_, player_trail_;
    void replace_vehicle_meshes(const MeshPack& pack, decltype(player_trail_)& dest,
                                std::string_view stock_prefix = {});
    std::vector<GpuSubmesh> traffic_meshes_;
    std::vector<GpuSubmesh> external_meshes_;
    std::vector<Vec3> lamp_sites_;

    SkinPtr rider_skin_;
    gpu::SurfacePipeline arcade_pipeline_;
    GpuSubmesh arcade_room_;
    RiderLimbsMesh arcade_torso_, arcade_head_, arcade_cast_;
    double arcade_time_ = -1;
    bool arcade_second_ = false;
    void draw_arcade(SDL_GPUCommandBuffer* cmd);
    GripFeedback grip_feedback_;
    bool first_person_=false;
    BikeStyle grip_style_{};
    gpu::DynamicBuffer player_mesh_, ghost_mesh_, peer_meshes_[RiderDrawList::kMaxStreetRiders];
    gpu::DynamicBuffer gate_mesh_, hud_mesh_, prop_instances_, track_mesh_, particle_mesh_, wake_mesh_;
    gpu::DynamicUpload dynamic_upload_;
    std::uint32_t gate_uploaded_indices_ = 0;
    std::vector<GateDraw> visible_gates_, uploaded_gates_;
    std::vector<RoadArrow> uploaded_arrows_;

    void ensure_targets(std::uint32_t w, std::uint32_t h);
    void invalidate_dynamic_uploads() noexcept;
    GpuSubmesh upload_buffers(GpuSubmesh out,const void* vertices,std::uint32_t v_bytes,
                              const void* indices,std::uint32_t i_bytes,MeshUpload* batch);
    GpuSubmesh upload_buffers(GpuSubmesh out,const void* vertices,std::uint32_t v_bytes,
                              const void* indices,std::uint32_t i_bytes,StagedMap* next);
    template<class Batch=MeshUpload>
    GpuSubmesh upload_mesh_buffers(
        const std::string& name,
        std::uint32_t material_id,
        const std::vector<float>& vertices,
        const std::vector<std::uint32_t>& indices,
        const std::vector<MeshChunk>& prebuilt_chunks,
        bool back_cull,
        bool spatial_chunk,
        float roughness = 0.65f,
        float metallic = 0.0f,
        Batch* batch = nullptr);
    SDL_GPUTexture* upload_sign_array_texture(const SignGroupData& g,gpu::Scene::Candidate& candidate);
    void release_external_meshes();
    void release_buffers(std::vector<GpuSubmesh>& meshes);
    SDL_GPUTexture* upload_rgba8_texture(std::uint32_t w, std::uint32_t h, const std::uint8_t* pixels,
                                         MeshUpload* batch=nullptr);
    SDL_GPUTexture* upload_r8_texture(std::uint32_t w, std::uint32_t h, const std::uint8_t* pixels,
                                      double* wait_ms=nullptr,MeshUpload* batch=nullptr);
    double submit_and_wait_ms(SDL_GPUCommandBuffer* cmd, bool* submissions_ok=nullptr);
};

} // namespace forzero
