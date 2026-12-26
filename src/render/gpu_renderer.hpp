#pragma once

#include "race/time_trial.hpp"
#include "engine/view_history.hpp"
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
#include <string>
#include <unordered_map>
#include <vector>

namespace forzero {

class MeshUpload;

enum class GpuProfileMode { Off, SingleFence, PerStage };
enum class PresentModeChoice { Vsync, Immediate, Mailbox };
enum class WeatherKind { Day, Sunset, Night, Rain };

WeatherKind parse_weather_kind(const std::string& name);
const char* weather_kind_name(WeatherKind w);

struct FrameGpuStats {
    bool rendered = false;
    double swapchain_wait_ms = 0.0;
    double limbs_upload_ms = 0.0;
    double indirect_ms = 0.0;
    double shadow_ms = 0.0;
    double reflect_ms = 0.0;
    double scene_pre_wet_ms = 0.0;
    double wet_capture_ms = 0.0;
    double scene_post_wet_ms = 0.0;
    double rain_ms = 0.0;
    double ssao_ms = 0.0;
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
    std::size_t gpu_bytes = 0;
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
    std::size_t gpu_bytes = 0;
};

struct GpuSignGroup {
    SDL_GPUTexture* texture = nullptr;
    GpuSubmesh mesh;
    std::size_t gpu_bytes = 0;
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
    unsigned view_key=0;
    bool reset_history=false;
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
    void invalidate_shadows() {far_shadow_valid_=false;}
    void load_vehicle_pack(VehicleId vehicle, const MeshPack& pack);
    bool has_vehicle_pack(VehicleId vehicle) const;
    void set_bicycle_style(const MeshPack& pack,Vec3 grip);
    void set_trail_style(const MeshPack& pack);

    // Until installation this owns only new resources. Cancelling a load or
    // rejecting a room revision destroys it without touching the live scene.
    class StagedMap {
        friend class GpuRenderer;
        explicit StagedMap(GpuRenderer& renderer,std::size_t page_bytes);
        std::unique_ptr<MeshUpload> transfer;
        GpuRenderer& owner;
        std::vector<GpuSubmesh> meshes,puddles;
        std::vector<GpuPropProto> props;
        std::vector<GpuSignGroup> signs;
        std::vector<WaterPatchBounds> water;
        std::vector<Vec3> lamps;
        SDL_GPUTexture* cover=nullptr;
        bool wet=false;
        float level=.017f;
    public:
        ~StagedMap();
        bool advance(MapUploadStats* measurement,bool blocking=false);
        StagedMap(const StagedMap&)=delete;
        StagedMap& operator=(const StagedMap&)=delete;
    };
    // During an async switch, the request owns the source arrays exclusively.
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
    std::size_t uploaded_arrow_count() const { return uploaded_arrows_.size(); }

    double calibrate_fence_overhead_ms();

    FrameGpuStats render_frame(const RenderFrameInput& input);

    std::string driver_name() const;
    std::string device_name() const;
    std::string active_present_mode_name() const { return active_present_mode_; }
    std::string hdr_format_name() const { return hdr_format_name_; }
    bool shadow_cache_enabled() const { return shadow_cache_enabled_; }
    // Decode the offline contact sheet on demand. Only the renderer uploads it.
    bool prepare_ui_views();
    void configure(RenderChoice choice);
    RenderChoice choice() const { return choice_; }
    bool temporal_available() const { return temporal_pipeline_ && !history_failed_; }
    bool temporal_supported() const { return temporal_pipeline_!=nullptr; }
    bool transfer_active() const { return transfer_tex_ && transfer_.valid(); }
    bool transfer_ready() const { return transfer_active() && rad_valid_; }
    bool has_radiance_grid() const { return radiance_grid_.valid(); }
    bool transfer_resource_failed() const { return transfer_resource_failed_; }
    auto transfer_status() const { return transfer_.status(); }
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
    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUTextureFormat hdr_format_ = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    SDL_GPUTextureFormat swapchain_format_ = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    std::string active_present_mode_ = "vsync";
    std::string hdr_format_name_ = "RGBA16F";

    bool shadow_cache_enabled_ = true;
    int lighting_key_ = -1;
    bool far_shadow_valid_ = false;
    WeatherKind far_shadow_weather_ = WeatherKind::Day;
    Vec3 far_shadow_anchor_{0.0, 0.0, 0.0};
    Mat4 cached_far_light_vp_;

    // Water & planar reflection cache
    bool has_water_ = false;
    float water_level_ = 0.017f;
    std::vector<WaterPatchBounds> water_chunks_;
    bool reflect_valid_ = false;
    WeatherKind reflect_weather_ = WeatherKind::Day;
    double reflect_last_time_ = -1e9;
    Vec3 reflect_last_eye_{0.0, 0.0, 0.0};
    Vec3 reflect_last_fwd_{0.0, 0.0, 1.0};

    // Ground cover
    float cover_origin_x_ = 0.0f;
    float cover_origin_z_ = 0.0f;
    float cover_inv_size_ = 0.0f;

    // Indirect lighting state (lighting-field + radiance-volume)
    RadianceGrid radiance_grid_;
    std::uint32_t map_generation_ = 0;
    std::string reference_map_, reference_revision_;
    std::uint32_t reference_crc_=0;
    TransferCache transfer_;
    bool transfer_resource_failed_=false;
    SDL_GPUTexture* transfer_tex_=nullptr;
    void refresh_transfer();
    std::uint32_t canopy_map_gen_ = 0;
    WeatherKind canopy_weather_ = WeatherKind::Day;
    bool canopy_valid_ = false;
    float canopy_domain_[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // xyz = origin, w = 1/256
    std::uint32_t canopy_rev_ = 0;
    std::uint32_t rad_rev_ = 0;
    std::uint32_t rad_last_canopy_rev_ = 0;
    WeatherKind rad_weather_ = WeatherKind::Day;
    bool rad_valid_ = false;
    bool rad_origin_valid_ = false;
    int rad_origin_x_ = 0;
    int rad_origin_y_ = 0;
    int rad_origin_z_ = 0;
    std::vector<std::uint8_t> rad_staging_;

    // Pipelines
    SDL_GPUGraphicsPipeline* cloud_bake_pipeline_ = nullptr;
    enum class SurfacePass { Opaque, Depth, Visible, Count };
    struct ScenePipelines {
        SDL_GPUGraphicsPipeline* sky_pipeline_ = nullptr;
        SDL_GPUGraphicsPipeline* surfaces_[int(SurfacePass::Count)][2][2]{};
        SDL_GPUGraphicsPipeline* world_cull_pipeline_ = nullptr;
        SDL_GPUGraphicsPipeline* world_nocull_pipeline_ = nullptr;
        SDL_GPUGraphicsPipeline* map_reflect_pipeline_ = nullptr;
        SDL_GPUGraphicsPipeline* prop_depth_pipeline_ = nullptr;
        SDL_GPUGraphicsPipeline* prop_visible_pipeline_ = nullptr;
        SDL_GPUGraphicsPipeline* label_pipeline_ = nullptr;
        SDL_GPUGraphicsPipeline* ghost_pipeline_ = nullptr;
    } scene_pipelines_[2];
    SDL_GPUGraphicsPipeline* map_shadow_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* map_field_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* shadow_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* prop_shadow_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* field_depth_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* prop_field_depth_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* field_gather_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* rad_inject_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* rad_cached_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* rad_transfer_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* rain_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* mote_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* puddle_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* tire_track_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* tire_particle_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* wake_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* glow_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* ssao_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* ssao_blur_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* bloom_prefilter_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* bloom_down_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* bloom_up_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* tone_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* temporal_pipeline_ = nullptr;
    bool history_failed_=false, history_reported_=false;
    std::string history_pipeline_error_;
    SDL_GPUTexture* history_[2]{};
    unsigned history_slot_=0;
    view_history::Frame previous_frame_{};
    Mat4 previous_vp_{};
    SDL_GPUGraphicsPipeline* fxaa_swapchain_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* fxaa_capture_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* motion_swapchain_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* motion_capture_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* hud_swapchain_pipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* hud_capture_pipeline_ = nullptr;

    // Screen-sized & bloom targets
    SDL_GPUTexture* hdr_target_ = nullptr;
    SDL_GPUTexture* wet_scene_ = nullptr;
    SDL_GPUTexture* reflect_target_ = nullptr;
    SDL_GPUTexture* reflect_depth_ = nullptr;
    SDL_GPUTexture* ssao_raw_ = nullptr;
    SDL_GPUTexture* ssao_blur_ = nullptr;
    SDL_GPUTexture* bloom_near_ = nullptr;
    SDL_GPUTexture* bloom_mid_ = nullptr;
    SDL_GPUTexture* bloom_far_ = nullptr;
    SDL_GPUTexture* bloom_up_mid_ = nullptr;
    SDL_GPUTexture* bloom_up_near_ = nullptr;
    SDL_GPUTexture* tone_target_ = nullptr;
    SDL_GPUTexture* depth_target_ = nullptr;

    // Persistent textures
    SDL_GPUTexture* far_shadow_target_ = nullptr;
    SDL_GPUTexture* near_shadow_target_ = nullptr;
    SDL_GPUTexture* font_tex_ = nullptr;
    using UiSurface=std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>;
    std::future<UiSurface> views_decode_;
    SDL_GPUTexture* views_tex_ = nullptr;
    bool views_failed_ = false;
    unsigned font_version_ = 0;
    SDL_GPUTexture* cloud_density_tex_ = nullptr;
    SDL_GPUTexture* ground_noise_tex_ = nullptr;
    SDL_GPUTexture* default_cover_tex_ = nullptr;
    SDL_GPUTexture* default_zero_tex_ = nullptr;
    SDL_GPUTexture* ground_cover_tex_ = nullptr;
    SDL_GPUTexture* canopy_tex_ = nullptr;
    SDL_GPUTexture* canopy_depth_ = nullptr;
    SDL_GPUTexture* floor_tex_ = nullptr;
    SDL_GPUTexture* floor_depth_ = nullptr;
    SDL_GPUTexture* irradiance_tex_ = nullptr;
    SDL_GPUTexture* rad_grid_tex_ = nullptr;
    SDL_GPUTexture* rad_direct_tex_ = nullptr;
    SDL_GPUTexture* rad_diffuse_tex_ = nullptr;
    SDL_GPUTexture* rad_bounce1_tex_ = nullptr;
    SDL_GPUTexture* rad_volume_tex_ = nullptr;
    SDL_GPUTransferBuffer* rad_grid_tb_ = nullptr;

    // Samplers
    SDL_GPUSampler* shadow_cmp_sampler_ = nullptr;
    SDL_GPUSampler* nearest_sampler_ = nullptr;
    SDL_GPUSampler* linear_sampler_ = nullptr;
    SDL_GPUSampler* label_sampler_ = nullptr;
    SDL_GPUSampler* linear_mip_sampler_ = nullptr;
    SDL_GPUSampler* repeat_linear_sampler_ = nullptr;

    std::uint32_t target_w_ = 0, target_h_ = 0;
    std::uint32_t wet_w_ = 0, wet_h_ = 0;
    std::uint32_t reflect_w_ = 0, reflect_h_ = 0;
    std::uint32_t ao_w_ = 0, ao_h_ = 0;
    std::uint32_t bw4_ = 0, bh4_ = 0, bw8_ = 0, bh8_ = 0, bw16_ = 0, bh16_ = 0;

    RiderPackLayout rider_layout_;
    RiderPoseBuilder rider_pose_builder_;
    RiderDrawList rider_draw_list_;

    std::vector<GpuSubmesh> static_meshes_;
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
    void replace_vehicle_meshes(const MeshPack& pack,decltype(player_trail_)& dest);
    std::vector<GpuSubmesh> traffic_meshes_;
    std::vector<GpuSubmesh> external_meshes_;
    std::vector<Vec3> lamp_sites_;

    SkinPtr rider_skin_;
    SDL_GPUGraphicsPipeline* arcade_pipeline_ = nullptr;
    GpuSubmesh arcade_room_;
    RiderLimbsMesh arcade_torso_, arcade_head_, arcade_cast_;
    double arcade_time_ = -1;
    bool arcade_second_ = false;
    void draw_arcade(SDL_GPUCommandBuffer* cmd);
    GripFeedback grip_feedback_;
    bool first_person_=false;
    BikeStyle grip_style_{};
    struct PeerBuffers {
        SDL_GPUBuffer *vb = nullptr, *ib = nullptr;
        SDL_GPUTransferBuffer* tb = nullptr;
        std::uint32_t vc = 0, ic = 0, tc = 0;
    };
    PeerBuffers peers_[RiderDrawList::kMaxStreetRiders]{};
    SDL_GPUBuffer* limb_vb_ = nullptr;
    SDL_GPUBuffer* limb_ib_ = nullptr;
    SDL_GPUTransferBuffer* limb_tb_ = nullptr;
    std::uint32_t limb_vb_cap_ = 0, limb_ib_cap_ = 0, limb_tb_cap_ = 0;

    SDL_GPUBuffer* ghost_limb_vb_ = nullptr;
    SDL_GPUBuffer* ghost_limb_ib_ = nullptr;
    SDL_GPUTransferBuffer* ghost_limb_tb_ = nullptr;
    std::uint32_t ghost_limb_vb_cap_ = 0, ghost_limb_ib_cap_ = 0, ghost_limb_tb_cap_ = 0;

    SDL_GPUBuffer* gate_vb_ = nullptr;
    SDL_GPUBuffer* gate_ib_ = nullptr;
    SDL_GPUTransferBuffer* gate_tb_ = nullptr;
    std::uint32_t gate_vb_cap_ = 0, gate_ib_cap_ = 0, gate_tb_cap_ = 0;
    std::uint32_t gate_uploaded_indices_ = 0;
    std::vector<GateDraw> visible_gates_, uploaded_gates_;
    std::vector<RoadArrow> uploaded_arrows_;

    SDL_GPUBuffer* hud_vb_ = nullptr;
    SDL_GPUTransferBuffer* hud_tb_ = nullptr;
    std::uint32_t hud_vb_cap_ = 0, hud_tb_cap_ = 0;

    SDL_GPUBuffer* prop_inst_vb_ = nullptr;
    SDL_GPUTransferBuffer* prop_inst_tb_ = nullptr;
    std::uint32_t prop_inst_cap_ = 0, prop_inst_tb_cap_ = 0;

    SDL_GPUBuffer* track_vb_ = nullptr;
    SDL_GPUTransferBuffer* track_tb_ = nullptr;
    std::uint32_t track_vb_cap_ = 0, track_tb_cap_ = 0;

    SDL_GPUBuffer* particle_vb_ = nullptr;
    SDL_GPUTransferBuffer* particle_tb_ = nullptr;
    std::uint32_t particle_vb_cap_ = 0, particle_tb_cap_ = 0;

    SDL_GPUBuffer* wake_vb_ = nullptr;
    SDL_GPUTransferBuffer* wake_tb_ = nullptr;

    SDL_GPUShader* load_shader(
        const std::string& path,
        SDL_GPUShaderStage stage,
        std::uint32_t num_uniform_buffers,
        std::uint32_t num_samplers = 0, std::uint32_t storage_buffers = 0);
    void ensure_targets(std::uint32_t w, std::uint32_t h);
    void ensure_dyn_mesh_buffers(
        SDL_GPUBuffer*& vb, SDL_GPUBuffer*& ib, SDL_GPUTransferBuffer*& tb,
        std::uint32_t& vb_cap, std::uint32_t& ib_cap, std::uint32_t& tb_cap,
        std::uint32_t v_bytes, std::uint32_t i_bytes);
    void ensure_dyn_vertex_buffer(
        SDL_GPUBuffer*& vb, SDL_GPUTransferBuffer*& tb,
        std::uint32_t& vb_cap, std::uint32_t& tb_cap,
        std::uint32_t v_bytes, std::uint32_t min_bytes, std::uint32_t extra_upload=0);
    GpuSubmesh upload_buffers(GpuSubmesh out,const void* vertices,std::uint32_t v_bytes,
                              const void* indices,std::uint32_t i_bytes,MeshUpload* batch);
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
        MeshUpload* batch = nullptr);
    SDL_GPUTexture* upload_sign_array_texture(const SignGroupData& g,MeshUpload& batch);
    void release_external_meshes();
    void release_prop_protos(std::vector<GpuPropProto>& protos);
    void release_buffers(std::vector<GpuSubmesh>& meshes);
    void release_sign_groups(std::vector<GpuSignGroup>& groups);
    SDL_GPUTexture* upload_rgba8_texture(std::uint32_t w, std::uint32_t h, const std::uint8_t* pixels);
    SDL_GPUTexture* upload_r8_texture(std::uint32_t w, std::uint32_t h, const std::uint8_t* pixels,
                                      double* wait_ms=nullptr,MeshUpload* batch=nullptr);
    double submit_and_wait_ms(SDL_GPUCommandBuffer* cmd, bool* submissions_ok=nullptr);
};

} // namespace forzero
