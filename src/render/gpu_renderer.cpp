#include "render/gpu_renderer.hpp"
#include "render/garage_scene.hpp"
#include "engine/lighting.hpp"
#include "core/json.hpp"
#include "platform/sdl_file.hpp"
#include "render/mesh_upload.hpp"
#include "race/venues.hpp"
#include "race/arcade.hpp"
#include "render/gate_mesh.hpp"
#include "render/ride_font.hpp"
#ifdef SDL_PLATFORM_ANDROID
#include "platform/android_gpu_diagnostics.hpp"
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <type_traits>

namespace forzero {

WeatherKind parse_weather_kind(const std::string& name) {
    if (name == "rain") return WeatherKind::Rain;
    if (name == "sunset") return WeatherKind::Sunset;
    if (name == "night") return WeatherKind::Night;
    return WeatherKind::Day;
}

const char* weather_kind_name(WeatherKind w) {
    switch (w) {
        case WeatherKind::Day: return "day";
        case WeatherKind::Sunset: return "sunset";
        case WeatherKind::Night: return "night";
        case WeatherKind::Rain: return "rain";
    }
    return "day";
}

namespace {

using SteadyClock = std::chrono::steady_clock;

double ms_since(SteadyClock::time_point t0) {
    return std::chrono::duration<double, std::milli>(SteadyClock::now() - t0).count();
}

struct WeatherPalette {
    float sun[3];
    float sun_color[3];
    float fill_low[3];
    float fill_high[3];
    float fog[3];
    float sun_scatter[3];
    float fog_density;
    float fog_height;
    float sky_low[3];
    float sky_high[3];
    float cloud_color[3];
    float cloud_alpha;
    float sun_glow[3];
    float cloud_shadow;
    float exposure;
    float ao_strength;
    float headlight;
    float wetness;
    float storm;
    float noon;
    float lamp_level;
    float bloom_strength;
    float daylight;
    bool rain;
};

void normalize3(float v[3]) {
    const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len > 1e-6f) {
        v[0] /= len; v[1] /= len; v[2] /= len;
    }
}

WeatherPalette get_weather_palette(WeatherKind w) {
    WeatherPalette p{};
    switch (w) {
        case WeatherKind::Day:
            p = {
                {-0.55f, 0.63f, 0.54f},
                {3.52f, 2.87f, 2.14f},
                {0.14f, 0.116f, 0.185f},
                {0.292f, 0.39f, 0.68f},
                {0.217f, 0.57f, 0.865f},
                {1.16f, 1.02f, 0.80f},
                0.0016f, 0.035f,
                {0.94f, 1.88f, 2.30f},
                {0.001f, 0.24f, 0.84f},
                {2.08f, 1.93f, 1.62f}, 0.92f,
                {0.94f, 0.74f, 0.47f},
                0.59f, 1.04f, 0.72f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.09f, true, false
            };
            break;
        case WeatherKind::Sunset:
            p = {
                {0.82f, 0.34f, 0.46f},
                {2.30f, 1.12f, 0.50f},
                {0.14f, 0.14f, 0.24f},
                {0.32f, 0.24f, 0.38f},
                {0.42f, 0.295f, 0.38f},
                {1.45f, 0.66f, 0.26f},
                0.00210f, 0.075f,
                {1.19f, 0.51f, 0.21f},
                {0.11f, 0.16f, 0.34f},
                {1.32f, 0.72f, 0.44f}, 0.62f,
                {1.70f, 0.72f, 0.31f},
                0.20f, 0.98f, 0.48f, 0.15f, 0.0f, 0.0f, 0.0f, 0.38f, 0.09f, false, false
            };
            break;
        case WeatherKind::Night:
            p = {
                {-0.35f, 0.72f, 0.60f},
                {0.17f, 0.24f, 0.42f},
                {0.035f, 0.052f, 0.092f},
                {0.065f, 0.103f, 0.21f},
                {0.025f, 0.040f, 0.078f},
                {0.15f, 0.21f, 0.38f},
                0.0028f, 0.055f,
                {0.047f, 0.086f, 0.163f},
                {0.010f, 0.020f, 0.048f},
                {0.12f, 0.16f, 0.25f}, 0.36f,
                {0.14f, 0.20f, 0.35f},
                0.08f, 1.21f, 0.42f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.14f, false, false
            };
            break;
        case WeatherKind::Rain:
            p = {
                {0.36f, 0.74f, 0.56f},
                {0.62f, 0.495f, 0.387f},
                {0.061f, 0.099f, 0.163f},
                {0.234f, 0.354f, 0.51f},
                {0.19f, 0.32f, 0.458f},
                {0.94f, 0.61f, 0.43f},
                0.00335f, 0.092f,
                {1.34f, 0.91f, 0.68f},
                {0.041f, 0.099f, 0.206f},
                {0.32f, 0.48f, 0.65f}, 0.96f,
                {0.94f, 0.61f, 0.39f},
                0.04f, 1.12f, 0.56f, 0.29f, 1.0f, 1.0f, 0.0f, 0.88f, 0.09f, false, true
            };
            break;
    }
    normalize3(p.sun);
    return p;
}

#include "sky_lighting.inl"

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
        make_plane(r3[0] + r0[0], r3[1] + r0[1], r3[2] + r0[2], r3[3] + r0[3]),
        make_plane(r3[0] - r0[0], r3[1] - r0[1], r3[2] - r0[2], r3[3] - r0[3]),
        make_plane(r3[0] + r1[0], r3[1] + r1[1], r3[2] + r1[2], r3[3] + r1[3]),
        make_plane(r3[0] - r1[0], r3[1] - r1[1], r3[2] - r1[2], r3[3] - r1[3]),
        make_plane(r2[0],         r2[1],         r2[2],         r2[3]),
        make_plane(r3[0] - r2[0], r3[1] - r2[1], r3[2] - r2[2], r3[3] - r2[3]),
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

// Traffic meshes are rigid. Test the support point of their local box against
// each side plane independently for camera and light. Ignore depth planes so
// depth clamping cannot turn a rejected draw into visible geometry.
bool traffic_intersects_view(const FrustumPlanes& planes,const Mat4& model,const GpuSubmesh& mesh) {
    const auto& lo=mesh.aabb_min;
    const auto& hi=mesh.aabb_max;
    const auto& m=model.m;
    for (int i=0;i<4;++i) {
        const auto& p=planes[i];
        auto project=[&](int j) { return p.a*m[j]+p.b*m[j+1]+p.c*m[j+2]; };
        const double x=project(0), y=project(4), z=project(8);
        if (project(12)+p.d+x*(x>=0 ? hi.x : lo.x)+y*(y>=0 ? hi.y : lo.y)+
            z*(z>=0 ? hi.z : lo.z)<-.05) return false;
    }
    return true;
}

double aabb_horiz_dist_sq(const Vec3& eye, const Vec3& lo, const Vec3& hi) {
    const double dx = eye.x < lo.x ? (lo.x - eye.x) : (eye.x > hi.x ? (eye.x - hi.x) : 0.0);
    const double dz = eye.z < lo.z ? (lo.z - eye.z) : (eye.z > hi.z ? (eye.z - hi.z) : 0.0);
    return dx * dx + dz * dz;
}

bool compute_water_scissor_rect(
    const CameraFrame& cam,
    const FrustumPlanes& frustum,
    const std::vector<WaterPatchBounds>& patches,
    std::uint32_t rw,
    std::uint32_t rh,
    SDL_Rect& out_rect) {
    gpu::ReflectionRegion receivers;
    for (const auto& patch : patches) {
        if (aabb_horiz_dist_sq(cam.eye, patch.lo, patch.hi) >= 160.0 * 160.0) continue;
        if (!aabb_intersects_frustum(frustum, patch.lo, patch.hi)) continue;
        const double y = patch.lo.y;
        receivers.add(cam.vp.m, {{{patch.lo.x,y,patch.lo.z}, {patch.hi.x,y,patch.lo.z},
                                 {patch.hi.x,y,patch.hi.z}, {patch.lo.x,y,patch.hi.z}}});
    }
    return receivers.scissor(rw,rh,.045,4,out_rect);
}

void collect_water_patches(const std::vector<float>& v, const std::vector<std::uint32_t>& ix, std::vector<WaterPatchBounds>& out,
                           std::map<float,double>& area) {
    if (v.size() < 11u || ix.size() < 3u) return;
    // Do not merge distant elevations in the same horizontal tile.
    std::map<std::tuple<int,int,float>,WaterPatchBounds> cells;
    for (std::size_t i = 0; i + 2u < ix.size(); i += 3u) {
        const float* a = &v[static_cast<std::size_t>(ix[i]) * 11u];
        const float* b = &v[static_cast<std::size_t>(ix[i + 1u]) * 11u];
        const float* c = &v[static_cast<std::size_t>(ix[i + 2u]) * 11u];
        // A mirror must lie on a real surface. Different water levels can
        // share a material and a mesh, including in imported scenes.
        if (a[1]==b[1] && a[1]==c[1]) {
            const double twice_area=std::abs(double(b[0]-a[0])*(c[2]-a[2])-double(b[2]-a[2])*(c[0]-a[0]));
            if (twice_area>0) area[a[1]]+=twice_area;
        }
        const int gx = static_cast<int>(std::floor((a[0] + b[0] + c[0]) / (3.0 * 48.0)));
        const int gz = static_cast<int>(std::floor((a[2] + b[2] + c[2]) / (3.0 * 48.0)));
        auto [it, inserted] = cells.try_emplace({gx,gz,a[1]});
        if (inserted) {
            it->second.lo = {1e9, 1e9, 1e9};
            it->second.hi = {-1e9, -1e9, -1e9};
        }
        const float* pts[3] = {a, b, c};
        for (const float* p : pts) {
            it->second.lo.x = std::min(it->second.lo.x, static_cast<double>(p[0]));
            it->second.lo.y = std::min(it->second.lo.y, static_cast<double>(p[1]));
            it->second.lo.z = std::min(it->second.lo.z, static_cast<double>(p[2]));
            it->second.hi.x = std::max(it->second.hi.x, static_cast<double>(p[0]));
            it->second.hi.y = std::max(it->second.hi.y, static_cast<double>(p[1]));
            it->second.hi.z = std::max(it->second.hi.z, static_cast<double>(p[2]));
        }
    }
    out.reserve(out.size()+cells.size());
    for (const auto& [_, bounds] : cells) out.push_back(bounds);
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
    float params2[4];
    float cloud_domain[4];
    std::array<float,4> deck;
    float observer[4];
};

struct ShadowUBO {
    float light_vp[16];
    float model[16];
    std::array<float, 4> tyre;
};

struct VertUBO {
    float vp[16];
    float model[16];
    float far_light_vp[16];
    float near_light_vp[16];
    float vert_params[4];
    float grid[4];
    float eye[4];
    float wind[4];
    std::array<float, 4> tyre;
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
    float head_pos[4];
    float screen_size[4];
    std::array<float,4> surface_domain;
    float mat_props[4];
    float light_site[6][4];
    float light_rgb[6][4];
    float street_bounds[4];
    float light_meta[4];
    float paint_tint[4];
    float canopy_domain[4];
    std::array<float,4> deck;
    float air[4]; // horizon, threshold, shadow, extinction
    lighting::Surface surface, leaves;
    float rear_contact[4], front_contact[4];
    float blockers[5][4];
};

lighting::Material material_kind(unsigned id) {
    using M=lighting::Material;
    switch (id) {
    case 0: return M::Masonry;
    case 2: case 10: return M::Road;
    case 3: return M::Foliage;
    case 4: return M::Water;
    case 5: case 13: return M::Vehicle;
    default: return M::None; // Keep imported PBR data and special passes intact.
    }
}

#include "lighting_capture.inl"
#include "temporal_view.inl"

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
    float wind[4];
};

struct MoteUBO {
    float vp[16];
    float eye_time[4];
    float right[4];
    float up[4];
};

struct PuddleFragUBO {
    float eye[4];
    float sun[4];
    float fill_low[4];
    float fill_high[4];
    float fog_color[4];
    float sun_scatter[4];
};

struct FieldGatherUBO {
    float sun[4];
    float key[4];
    float sky[4];
};

struct RadInjectUBO {
    float sun[4];
    float key[4];
    float sky[4];
    float params[4];
};

struct TrackUBO {
    float vp[16];
    float eye_clock[4];
};

struct ParticleUBO {
    float vp[16];
    float right[4];
    float up[4];
    float eye[4];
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
    float filters[4];
};

void bind_mesh_indices(SDL_GPURenderPass* pass, const GpuSubmesh& mesh) {
    SDL_GPUBufferBinding vb{mesh.vertex_buffer,0}, ib{mesh.index_buffer,0};
    SDL_BindGPUVertexBuffers(pass,0,&vb,1);
    SDL_BindGPUIndexBuffer(pass,&ib,mesh.short_indices ? SDL_GPU_INDEXELEMENTSIZE_16BIT : SDL_GPU_INDEXELEMENTSIZE_32BIT);
}

struct DrawIndexed {
    SDL_GPURenderPass* pass;
    std::uint32_t& calls;
    std::uint32_t& triangles;
    void operator()(gpu::IndexedDraw draw) const {
        SDL_DrawGPUIndexedPrimitives(pass,draw.count,1,draw.first,static_cast<Sint32>(draw.base),0);
        ++calls;
        triangles+=draw.count/3;
    }
};

double lod_distance_sq(const GpuSubmesh& mesh) {
    if (mesh.material_id==0u) return 162.0*162.0;
    if (mesh.material_id==1u) return 196.0*196.0;
    return 1e18;
}

Mat4 compute_light_vp(const Vec3& center, const float sun_dir[3], double radius, double dist, double far_plane, std::uint32_t shadow_size) {
    const Vec3 sun_v{sun_dir[0], sun_dir[1], sun_dir[2]};
    const Vec3 eye{
        center.x + sun_v.x * dist,
        center.y + sun_v.y * dist,
        center.z + sun_v.z * dist,
    };
    Mat4 view = mat4_look_at(eye, center, {0.0, 1.0, 0.0});
    if (shadow_size > 0u) {
        const double texel_world = (2.0 * radius) / static_cast<double>(shadow_size);
        view.m[12] = static_cast<float>(std::round(static_cast<double>(view.m[12]) / texel_world) * texel_world);
        view.m[13] = static_cast<float>(std::round(static_cast<double>(view.m[13]) / texel_world) * texel_world);
    }
    const Mat4 proj = mat4_ortho_zo(-radius, radius, -radius, radius, 0.1, far_plane);
    return mat4_multiply(proj, view);
}

bool prop_intersects_frustum(const FrustumPlanes& planes, const PropInstanceData& inst, float radius, float bottom, float top) {
    const double lo_y = static_cast<double>(inst.y) + static_cast<double>(bottom * inst.scale) - 0.001;
    const double hi_y = static_cast<double>(inst.y) + static_cast<double>(top * inst.scale) + 0.001;
    const double r = static_cast<double>(radius * inst.scale) + 0.001;
    for (const auto& p : planes) {
        const double py = (p.b > 0.0) ? hi_y : lo_y;
        if (p.a * inst.x + p.c * inst.z + p.b * py + p.d + (std::abs(p.a) + std::abs(p.c)) * r < -0.001) {
            return false;
        }
    }
    return true;
}

std::uint32_t mip_levels_for(std::uint32_t w, std::uint32_t h) {
    return 1u + static_cast<std::uint32_t>(std::floor(std::log2(static_cast<double>(std::max(w, h)))));
}

BikePartFlags inspect_bike_parts(const std::unordered_map<std::string, GpuSubmesh>& meshes) {
    BikePartFlags f{};
    f.frame = meshes.contains("bike_frame");
    f.steering = meshes.contains("bike_steering");
    f.fork_lower = meshes.contains("bike_fork_lower");
    f.wheel = meshes.contains("bike_wheel");
    f.rear_wheel = meshes.contains("bike_rear_wheel");
    f.front_wheel = meshes.contains("bike_front_wheel");
    f.rear_rotor = meshes.contains("bike_rear_rotor");
    f.front_rotor = meshes.contains("bike_front_rotor");
    f.ring = meshes.contains("bike_ring");
    f.cassette = meshes.contains("bike_cassette");
    f.chain = meshes.contains("bike_chain");
    return f;
}

// A model pack owns its vertex and index arrays until finish. Batch only
// immutable parts, without extending the lifetime of a temporary mesh.
template<class Parts, class Emit>
void upload_model(SDL_GPUDevice* device, ModelUploadStats& stats, const Parts& parts,
                  Emit emit, std::string_view prefix = {}) {
    std::size_t bytes = 0, count = 0;
    for (const auto& part : parts) {
        if (!part.name.starts_with(prefix)) continue;
        bytes += part.vertices.size() * sizeof(float) + part.indices.size() * sizeof(std::uint32_t);
        ++count;
    }
    if (!count) return;
    // Bound temporary staging for models independently of the larger map pages.
    const auto page = std::min(bytes, ModelUploadStats::page_limit);
    if (!page) throw std::invalid_argument("Empty model data");
    MeshUpload batch(device, page);
    for (const auto& part : parts) {
        if (part.name.starts_with(prefix)) emit(part, batch);
    }
    if (batch.block_count() != 1 + (bytes - 1) / page)
        throw std::logic_error("Incomplete model upload plan");
    // Model installation already waits. Reuse one staging page per pack.
    batch.finish_serial();
    stats.peak_staging_bytes = std::max(stats.peak_staging_bytes, batch.staging_bytes());
    ++stats.packs;
    stats.parts += count;
    stats.submissions += batch.block_count();
    stats.bytes += bytes;
}

} // namespace

GpuRenderer::~GpuRenderer() {
    shutdown();
}

double GpuRenderer::submit_and_wait_ms(SDL_GPUCommandBuffer* cmd, bool* submissions_ok) {
    const auto t0 = SteadyClock::now();
    if (!gpu_.submit_and_wait(cmd)) {
        previous_frame_ = {};
        post_.invalidate();
        invalidate_dynamic_uploads();
        light_field_.invalidate();
        reflection_.invalidate();
        shadows_.invalidate();
        if (submissions_ok) *submissions_ok = false;
        else throw std::runtime_error(std::string("GPU submission: ") + SDL_GetError());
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

template<class Batch>
GpuSubmesh GpuRenderer::upload_mesh_buffers(
    const std::string& name,
    std::uint32_t material_id,
    const std::vector<float>& vertices,
    const std::vector<std::uint32_t>& indices,
    const std::vector<MeshChunk>& prebuilt_chunks,
    bool back_cull,
    bool spatial_chunk,
    float roughness,
    float metallic,
    Batch* batch) {
    SubmeshData temp;
    const std::vector<std::uint32_t>* idx_ptr = &indices;
    const std::vector<MeshChunk>* chunk_ptr = &prebuilt_chunks;

    if (prebuilt_chunks.empty() && spatial_chunk && indices.size() >= MeshUpload::chunk_threshold) {
        temp.name = name;
        temp.material_id = material_id;
        temp.vertex_count = static_cast<std::uint32_t>(vertices.size() / 11);
        temp.index_count = static_cast<std::uint32_t>(indices.size());
        temp.vertices = vertices;
        temp.indices = indices;
        prepare_mesh_chunks(temp, 48.0);
        idx_ptr = batch ? &batch->keep(std::move(temp.indices)) : &temp.indices;
        chunk_ptr = &temp.chunks;
    }

    const std::uint32_t v_bytes = static_cast<std::uint32_t>(vertices.size() * sizeof(float));
    const std::uint32_t i_bytes = static_cast<std::uint32_t>(idx_ptr->size() * sizeof(std::uint32_t));

    GpuSubmesh out;
    out.name = name;
    out.material_id = material_id;
    out.index_count = static_cast<std::uint32_t>(idx_ptr->size());
    out.roughness = roughness;
    out.metallic = metallic;
    out.back_cull = back_cull;
    compute_mesh_aabb(vertices, out.aabb_min, out.aabb_max, material_id == 11u ? 15u : 11u);
    if (chunk_ptr == &temp.chunks) out.chunks = std::move(temp.chunks);
    else out.chunks = *chunk_ptr;
    return upload_buffers(std::move(out),vertices.data(),v_bytes,idx_ptr->data(),i_bytes,batch);
}

GpuSubmesh GpuRenderer::upload_buffers(GpuSubmesh out,const void* vertices,std::uint32_t v_bytes,
                                        const void* indices,std::uint32_t i_bytes,StagedMap* next) {
    out.vertex_buffer=next->candidate.buffer(SDL_GPU_BUFFERUSAGE_VERTEX,vertices,v_bytes);
    out.index_buffer=next->candidate.buffer(SDL_GPU_BUFFERUSAGE_INDEX,indices,i_bytes);
    return out;
}

GpuSubmesh GpuRenderer::upload_buffers(GpuSubmesh out,const void* vertices,std::uint32_t v_bytes,
                                        const void* indices,std::uint32_t i_bytes,MeshUpload* batch) {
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

    try {
        std::optional<MeshUpload> single;
        if(!batch) batch=&single.emplace(device_,std::size_t(v_bytes)+i_bytes);
        batch->write(vb,vertices,v_bytes);
        batch->write(ib,indices,i_bytes);
        if(single) single->finish();
    } catch (...) {
        SDL_ReleaseGPUBuffer(device_, vb);
        SDL_ReleaseGPUBuffer(device_, ib);
        throw;
    }

    out.vertex_buffer=vb;
    out.index_buffer=ib;
    return out;
}

SDL_GPUTexture* GpuRenderer::upload_r8_texture(std::uint32_t w,std::uint32_t h,const std::uint8_t* pixels,
                                              double* wait_ms,MeshUpload* batch) {
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = w;
    ti.height = h;
    ti.layer_count_or_depth = 1;
    ti.num_levels = 1;
    SDL_GPUTexture* tex = SDL_CreateGPUTexture(device_, &ti);
    if (!tex) throw std::runtime_error(std::string("Failed to create R8 texture: ") + SDL_GetError());
    if(batch) {
        try { batch->texture(tex,pixels,w,h,1,1,false); }
        catch(...) { SDL_ReleaseGPUTexture(device_,tex); throw; }
        return tex;
    }

    // Preserve the font diagnostic's submit-to-fence interval.
    auto release_tex = [this](SDL_GPUTexture* t) { SDL_ReleaseGPUTexture(device_, t); };
    std::unique_ptr<SDL_GPUTexture, decltype(release_tex)> texture(tex, release_tex);
    const SDL_GPUTransferBufferCreateInfo tbi{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, w*h, 0};
    auto release_tb = [this](SDL_GPUTransferBuffer* t) { SDL_ReleaseGPUTransferBuffer(device_, t); };
    std::unique_ptr<SDL_GPUTransferBuffer, decltype(release_tb)> tb(
        SDL_CreateGPUTransferBuffer(device_, &tbi), release_tb);
    if (!tb) throw std::runtime_error(std::string("R8 transfer buffer: ") + SDL_GetError());
    void* mapped = SDL_MapGPUTransferBuffer(device_, tb.get(), false);
    if (!mapped) throw std::runtime_error(std::string("R8 transfer mapping: ") + SDL_GetError());
    std::memcpy(mapped, pixels, tbi.size);
    SDL_UnmapGPUTransferBuffer(device_, tb.get());

    auto* cmd = SDL_AcquireGPUCommandBuffer(device_);
    if (!cmd) throw std::runtime_error(std::string("R8 commands: ") + SDL_GetError());
    auto* cp = SDL_BeginGPUCopyPass(cmd);
    if (!cp) {
        SDL_CancelGPUCommandBuffer(cmd);
        throw std::runtime_error("Cannot begin R8 copy pass");
    }
    const SDL_GPUTextureTransferInfo src{tb.get(), 0, w, h};
    const SDL_GPUTextureRegion dst{tex, 0, 0, 0, 0, 0, w, h, 1};
    SDL_UploadToGPUTexture(cp, &src, &dst, false);
    SDL_EndGPUCopyPass(cp);
    const auto wait = submit_and_wait_ms(cmd);
    if (wait_ms) *wait_ms = wait;
    return texture.release();
}

void GpuRenderer::release_garage() noexcept {
    if(garage_color_) SDL_ReleaseGPUTexture(device_,garage_color_);
    if(garage_depth_) SDL_ReleaseGPUTexture(device_,garage_depth_);
    garage_color_=garage_depth_=nullptr;
    garage_w_=garage_h_=0;
}

void GpuRenderer::draw_garage(SDL_GPUCommandBuffer* cmd,const GaragePreview* preview) {
    if(!preview || !preview->model || !preview->width || !preview->height) {
        release_garage();
        return;
    }
    if(preview->width!=garage_w_ || preview->height!=garage_h_) {
        release_garage();
        SDL_GPUTextureCreateInfo info{};
        info.type=SDL_GPU_TEXTURETYPE_2D;
        info.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width=preview->width;
        info.height=preview->height;
        info.layer_count_or_depth=info.num_levels=1;
        info.sample_count=SDL_GPU_SAMPLECOUNT_1;
        garage_color_=SDL_CreateGPUTexture(device_,&info);
        info.format=SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        info.usage=SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        garage_depth_=SDL_CreateGPUTexture(device_,&info);
        if(!garage_color_ || !garage_depth_) {
            release_garage();
            throw std::runtime_error(std::string("Garage targets: ")+SDL_GetError());
        }
        garage_w_=info.width;
        garage_h_=info.height;
    }

    const bool trail=preview->vehicle==VehicleId::Trail;
    const auto& meshes=trail ? (rider_layout_.has_player_trail_style ? player_trail_ : trail_meshes_)
                             : (rider_layout_.has_player_bike_style ? player_bike_ : bike_meshes_);
    gpu::SurfacePass pass;
    pass.begin(cmd,{garage_color_,garage_depth_,{},0.f,SDL_GPU_LOADOP_CLEAR,SDL_GPU_STOREOP_DONT_CARE});
    pass.bind(garage_pipeline_);
    struct Studio {
        std::array<float,16> projection;
        std::array<float,4> mount, paint, rotation;
    };
    const float c=std::cos(preview->angle), s=std::sin(preview->angle);
    for(const auto& part:preview->model->parts) {
        const auto it=meshes.find(part.name);
        if(it==meshes.end() || it->second.index_count!=part.indices)
            throw std::runtime_error("Garage hardware mismatch: "+part.name);
        const auto& m=it->second;
        const bool painted=part.name.ends_with("_frame") || part.name.ends_with("_steering");
        const float material=part.name.ends_with("_wheel") ? 2.f : painted ? 0.f : 1.f;
        const Studio u{preview->projection,
                       {float(part.mount.x),float(part.mount.y),float(part.mount.z),material},
                       preview->paint,{c,s,trail?.317f:.347f,part.name=="bike_frame"?1.f:0.f}};
        pass.uniforms(&u,sizeof(u));
        const auto size=m.short_indices ? SDL_GPU_INDEXELEMENTSIZE_16BIT : SDL_GPU_INDEXELEMENTSIZE_32BIT;
        pass.draw({m.vertex_buffer,m.index_buffer,size},gpu::IndexedDraw{0,m.index_count,0});
    }
}

bool GpuRenderer::prepare_ui_views() {
    if(views_tex_ || views_failed_) return views_tex_!=nullptr;
    try {
        if(!views_decode_.valid()) {
            views_decode_=std::async(std::launch::async,[] {
                UiSurface png(sdl_file::load_png("assets/ui/views.png"),SDL_DestroySurface);
                if(!png) throw std::runtime_error(std::string("Cannot load UI views: ")+SDL_GetError());
                if(png->w!=2048 || png->h!=576) throw std::runtime_error("Invalid UI view dimensions");
                if(png->format==SDL_PIXELFORMAT_RGBA32) return png;
                return UiSurface(SDL_ConvertSurface(png.get(),SDL_PIXELFORMAT_RGBA32),SDL_DestroySurface);
            });
        }
        if(views_decode_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return false;
        const auto pixels=views_decode_.get();
        if(!pixels || pixels->pitch!=pixels->w*4) throw std::runtime_error("Invalid UI pixels");
        views_tex_=upload_rgba8_texture(pixels->w,pixels->h,static_cast<const std::uint8_t*>(pixels->pixels));
    } catch(const std::exception& e) {
        SDL_Log("UI photos unavailable: %s",e.what());
        views_failed_=true;
    }
    return views_tex_!=nullptr;
}

SDL_GPUTexture* GpuRenderer::upload_rgba8_texture(std::uint32_t w, std::uint32_t h, const std::uint8_t* pixels, MeshUpload* batch) {
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = w;
    ti.height = h;
    ti.layer_count_or_depth = 1;
    ti.num_levels = 1;
    SDL_GPUTexture* tex = SDL_CreateGPUTexture(device_, &ti);
    if (!tex) throw std::runtime_error(std::string("Failed to create RGBA8 texture: ") + SDL_GetError());

    try {
        std::optional<MeshUpload> single;
        if (!batch) batch = &single.emplace(device_, std::size_t(w) * h * 4u);
        batch->texture(tex, pixels, w, h, 1, 4, false);
        if (single) single->finish();
    } catch (...) {
        SDL_ReleaseGPUTexture(device_, tex);
        throw;
    }
    return tex;
}

SDL_GPUTexture* GpuRenderer::upload_sign_array_texture(const SignGroupData& g,gpu::Scene::Candidate& candidate) {
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    ti.format = g.is_mask ? SDL_GPU_TEXTUREFORMAT_R8_UNORM : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    ti.width = g.width;
    ti.height = g.height;
    ti.layer_count_or_depth = g.layer_count;
    ti.num_levels = mip_levels_for(g.width, g.height);
    return candidate.texture_rows(ti,&g,[](const void* source,std::uint8_t* out,Uint32 first,Uint32 count) {
        static_cast<const SignGroupData*>(source)->copy_rows(out,first,count);
    });
}

void GpuRenderer::init(
    SDL_Window* window,
    const std::string& shader_dir,
    const MeshPack& pack,
    bool prefer_low_power,
    PresentModeChoice present_mode,
    bool enable_shadow_cache, const SignPack* signs, const PropPack* roadside,RadianceGrid* light) {
#ifdef SDL_PLATFORM_ANDROID
    try {
#endif
#ifdef FORZERO_FSR31
    fsr31_available_=fsr31_.open(gpu_,window,present_mode,prefer_low_power);
    if (!fsr31_available_) {
        SDL_Log("FSR 3.1 unavailable, using standard device: %s",SDL_GetError());
        gpu_.open(window,present_mode,prefer_low_power);
    }
#else
    gpu_.open(window, present_mode, prefer_low_power);
#endif
#ifdef SDL_PLATFORM_ANDROID
    } catch (const std::runtime_error& e) {
        throw std::runtime_error(android_gpu::startup_error("初始化图形设备", e.what()));
    }
#endif
    device_ = gpu_.get();
    map_scene_.emplace(device_);
    model_uploads_ = {};
    window_ = window;
    shadow_cache_enabled_ = enable_shadow_cache;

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
    auto spv = [&](const char* name) { return sdir / name; };
    // Keep shader ownership local to pipeline construction, including partial failures.
    auto release_shader = [this](SDL_GPUShader* sh) { SDL_ReleaseGPUShader(device_, sh); };
    using Shader = std::unique_ptr<SDL_GPUShader, decltype(release_shader)>;
    std::vector<Shader> shaders;
    auto load_shader = [&](const std::filesystem::path& path, SDL_GPUShaderStage stage,
                           unsigned uniforms, unsigned samplers, unsigned storage = 0) {
        Shader shader(gpu_.load_shader(path, stage, uniforms, samplers, storage), release_shader);
        shaders.push_back(std::move(shader));
        return shaders.back().get();
    };

    SDL_GPUShader* post_vs             = load_shader(spv("post.vert.spv"),             SDL_GPU_SHADERSTAGE_VERTEX,   0, 0);
#ifdef FORZERO_FSR31
    if (fsr31_available_) {
        try {
            auto* frag=load_shader(spv("velocity.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,1);
            if (!velocity_.create(device_,post_vs,frag)) throw std::runtime_error(SDL_GetError());
            auto* vert=load_shader(spv("object_velocity.vert.spv"),SDL_GPU_SHADERSTAGE_VERTEX,1,0);
            auto* pixel=load_shader(spv("object_velocity.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,0,0);
            object_velocity_.create(device_,vert,pixel,11*sizeof(float));
        } catch (const std::exception& e) {
            SDL_Log("FSR 3.1 velocity pipelines unavailable: %s",e.what());
            fsr31_available_=false;
        }
    }
#endif
    SDL_GPUShader* cloud_bake_fs       = load_shader(spv("cloud_bake.frag.spv"),       SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
    SDL_GPUShader* sky_vs              = load_shader(spv("sky.vert.spv"),              SDL_GPU_SHADERSTAGE_VERTEX,   0, 0);
    SDL_GPUShader* sky_fs              = load_shader(spv("lit_sky.frag.spv"),              SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    auto* base_sky_fs=load_shader(spv("sky.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,1);
    SDL_GPUShader* world_vs            = load_shader(spv("world.vert.spv"),            SDL_GPU_SHADERSTAGE_VERTEX,   1, 1);
    auto* map_vs=load_shader(spv("map.vert.spv"),SDL_GPU_SHADERSTAGE_VERTEX,1,1,1);
    auto* map_field_vs=load_shader(spv("map_field.vert.spv"),SDL_GPU_SHADERSTAGE_VERTEX,1,0,1);
    SDL_GPUShader* prop_vs             = load_shader(spv("prop.vert.spv"),             SDL_GPU_SHADERSTAGE_VERTEX,   1, 1);
    SDL_GPUShader* label_vs            = load_shader(spv("label.vert.spv"),            SDL_GPU_SHADERSTAGE_VERTEX,   1, 1);
    SDL_GPUShader* opaque_fs           = load_shader(spv("lit_opaque.frag.spv"),           SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 10);
    auto* base_opaque_fs=load_shader(spv("opaque.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,9);
    SDL_GPUShader* world_fs            = load_shader(spv("lit_world.frag.spv"),            SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 10);
    auto* base_world_fs=load_shader(spv("world.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,9);
    SDL_GPUShader* prop_fs             = load_shader(spv("prop.frag.spv"),             SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 10);
    auto* prop_depth_fs=load_shader(spv("prop_depth.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,0,0);
    auto* base_prop_fs=load_shader(spv("base_prop.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,9);
    SDL_GPUShader* label_fs            = load_shader(spv("lit_label.frag.spv"),            SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 11);
    auto* base_label_fs=load_shader(spv("label.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,10);
    SDL_GPUShader* shadow_vs           = load_shader(spv("shadow.vert.spv"),           SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* prop_shadow_vs      = load_shader(spv("prop_shadow.vert.spv"),      SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* shadow_fs           = load_shader(spv("shadow.frag.spv"),           SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* field_depth_vs      = load_shader(spv("field_depth.vert.spv"),      SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* prop_field_depth_vs = load_shader(spv("prop_field_depth.vert.spv"), SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* field_depth_fs      = load_shader(spv("field_depth.frag.spv"),      SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* field_gather_fs     = load_shader(spv("field_gather.frag.spv"),     SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* rad_inject_fs       = load_shader(spv("rad_inject.frag.spv"),       SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    auto* rad_cached_fs=load_shader(spv("rad_cached.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,3);
    SDL_GPUShader* rad_transfer_fs     = load_shader(spv("rad_transfer.frag.spv"),     SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* rain_vs             = load_shader(spv("rain.vert.spv"),             SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* rain_fs             = load_shader(spv("rain.frag.spv"),             SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
#ifdef FORZERO_FSR31
    if (fsr31_available_) {
        try {
            auto* mask=load_shader(spv("rain_response.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,0,0);
            gpu::SurfacePipelineInfo info{rain_vs,mask,{},SDL_GPU_TEXTUREFORMAT_R8_UNORM,
                                          SDL_GPU_TEXTUREFORMAT_D32_FLOAT,gpu::SurfaceMode::Transparent};
            info.primitive=SDL_GPU_PRIMITIVETYPE_LINELIST;
            rain_response_.create(device_,info);
        } catch (const std::exception& e) {
            SDL_Log("FSR 3.1 optional rain mask unavailable: %s",e.what());
        }
        try {
            auto* correction=load_shader(spv("shadow_velocity.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,2);
            shadow_velocity_.create(device_,{post_vs,correction,{},SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT,
                                              SDL_GPU_TEXTUREFORMAT_INVALID,gpu::SurfaceMode::Overlay});
        } catch (const std::exception& e) {
            SDL_Log("FSR 3.1 optional shadow velocity unavailable: %s",e.what());
        }
    }
#endif
    SDL_GPUShader* mote_vs             = load_shader(spv("mote.vert.spv"),             SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* mote_fs             = load_shader(spv("mote.frag.spv"),             SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* puddle_vs           = load_shader(spv("puddle.vert.spv"),           SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* puddle_fs           = load_shader(spv("puddle.frag.spv"),           SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
    SDL_GPUShader* tire_track_vs       = load_shader(spv("tire_track.vert.spv"),       SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* tire_track_fs       = load_shader(spv("tire_track.frag.spv"),       SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* tire_particle_vs    = load_shader(spv("tire_particle.vert.spv"),    SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* tire_particle_fs    = load_shader(spv("tire_particle.frag.spv"),    SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
    SDL_GPUShader* wake_vs             = load_shader(spv("wake.vert.spv"),             SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* wake_fs             = load_shader(spv("wake.frag.spv"),             SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* glow_vs             = load_shader(spv("glow.vert.spv"),             SDL_GPU_SHADERSTAGE_VERTEX,   1, 0);
    SDL_GPUShader* glow_fs             = load_shader(spv("glow.frag.spv"),             SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    SDL_GPUShader* ssao_fs             = load_shader(spv("ssao.frag.spv"),             SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    SDL_GPUShader* ssao_blur_fs        = load_shader(spv("ssao_blur.frag.spv"),        SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* bloom_pre_fs        = load_shader(spv("bloom_prefilter.frag.spv"),  SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    SDL_GPUShader* bloom_down_fs       = load_shader(spv("bloom_down.frag.spv"),       SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 3);
    SDL_GPUShader* bloom_up_fs         = load_shader(spv("bloom_up.frag.spv"),         SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* tone_fs             = load_shader(spv("tone.frag.spv"),             SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 4);
    SDL_GPUShader* fxaa_fs             = load_shader(spv("fxaa.frag.spv"),             SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    auto* arcade_vs = load_shader(spv("arcade.vert.spv"), SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    auto* arcade_fs = load_shader(spv("arcade.frag.spv"), SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
    SDL_GPUShader* hud_vs              = load_shader(spv("hud.vert.spv"),              SDL_GPU_SHADERSTAGE_VERTEX,   0, 0);
    SDL_GPUShader* hud_fs              = load_shader(spv("hud.frag.spv"),              SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 2);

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

    SDL_GPUColorTargetDescription ao_desc{};
    ao_desc.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;

    SDL_GPUColorTargetDescription ldr_desc{};
    ldr_desc.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    SDL_GPUColorTargetDescription sw_desc{};
    sw_desc.format = gpu_.output_format();
    // The same format and blend state need only one pipeline, even for captures.
    const bool separate_capture = sw_desc.format != ldr_desc.format;

    SDL_GPUVertexBufferDescription vb_desc{};
    vb_desc.slot = 0;
    vb_desc.pitch = 11 * sizeof(float);
    vb_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attrs[4]{};
    attrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0};
    attrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 3 * sizeof(float)};
    attrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 6 * sizeof(float)};
    attrs[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 9 * sizeof(float)};
    const SDL_GPUVertexBufferDescription map_vb{0,16,SDL_GPU_VERTEXINPUTRATE_VERTEX,0};
    const SDL_GPUVertexAttribute map_attrs[]{attrs[0],{1,0,SDL_GPU_VERTEXELEMENTFORMAT_UINT,12}};
    auto map_layout=[&](SDL_GPUGraphicsPipelineCreateInfo pi,SDL_GPUShader* shader) {
        pi.vertex_shader=shader;
        pi.vertex_input_state.vertex_buffer_descriptions=&map_vb;
        pi.vertex_input_state.vertex_attributes=map_attrs;
        pi.vertex_input_state.num_vertex_attributes=2;
        auto* result=SDL_CreateGPUGraphicsPipeline(device_,&pi);
        if(!result) throw std::runtime_error(std::string("Baked geometry pipeline: ")+SDL_GetError());
        return result;
    };

    SDL_GPUVertexBufferDescription prop_vb_descs[2]{};
    prop_vb_descs[0] = vb_desc;
    prop_vb_descs[1] = {1, sizeof(PropInstanceData), SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};

    SDL_GPUVertexAttribute prop_attrs[6]{};
    prop_attrs[0] = attrs[0];
    prop_attrs[1] = attrs[1];
    prop_attrs[2] = attrs[2];
    prop_attrs[3] = attrs[3];
    prop_attrs[4] = {4, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0};
    prop_attrs[5] = {5, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 4 * sizeof(float)};

    SDL_GPUVertexBufferDescription label_vb_desc{};
    label_vb_desc.slot = 0;
    label_vb_desc.pitch = 15 * sizeof(float);
    label_vb_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute label_attrs[5]{};
    label_attrs[0] = attrs[0];
    label_attrs[1] = attrs[1];
    label_attrs[2] = attrs[2];
    label_attrs[3] = attrs[3];
    label_attrs[4] = {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 11 * sizeof(float)};

    auto make_fullscreen = [&](SDL_GPUShader* vs, SDL_GPUShader* fs, const SDL_GPUColorTargetDescription* cts, std::uint32_t num_cts, bool with_depth, const char* label) {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = vs;
        pi.fragment_shader = fs;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = num_cts;
        pi.target_info.color_target_descriptions = cts;
        pi.target_info.has_depth_stencil_target = with_depth;
        if (with_depth) pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        // Sky vertices lie on the far plane. Let the depth buffer mask covered
        // pixels before the cloud shader runs, including the reflection view.
        pi.depth_stencil_state.enable_depth_test = with_depth;
        if (with_depth) pi.depth_stencil_state.compare_op=SDL_GPU_COMPAREOP_EQUAL;
        pi.depth_stencil_state.enable_depth_write = false;
        SDL_GPUGraphicsPipeline* p = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!p) throw std::runtime_error(std::string(label) + " pipeline failed: " + SDL_GetError());
        return p;
    };

    cloud_bake_pipeline_ = make_fullscreen(post_vs, cloud_bake_fs, &ao_desc, 1, false, "CloudBake");


    // Depth casters read position only, including on packed map meshes.
    {
        constexpr float constant_bias=1.8f, slope_bias=2.5f;
        shadow_pipeline_.create(device_,{shadow_vs,shadow_fs,{&vb_desc,1,attrs,1},constant_bias,slope_bias});
        map_shadow_pipeline_.create(device_,{shadow_vs,shadow_fs,{&map_vb,1,map_attrs,1},constant_bias,slope_bias});
        prop_shadow_pipeline_.create(device_,{prop_shadow_vs,shadow_fs,{prop_vb_descs,2,prop_attrs,6},
                                               constant_bias,slope_bias});
    }

    // Indirect lighting field depth & gather + radiance volume passes
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = field_depth_vs;
        pi.fragment_shader = field_depth_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = &vb_desc;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = attrs;
        pi.vertex_input_state.num_vertex_attributes = 4;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &ldr_desc;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        field_depth_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        map_field_pipeline_=map_layout(pi,map_field_vs);

        pi.vertex_shader = prop_field_depth_vs;
        pi.vertex_input_state.vertex_buffer_descriptions = prop_vb_descs;
        pi.vertex_input_state.num_vertex_buffers = 2;
        pi.vertex_input_state.vertex_attributes = prop_attrs;
        pi.vertex_input_state.num_vertex_attributes = 6;
        prop_field_depth_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!field_depth_pipeline_ || !prop_field_depth_pipeline_) {
            throw std::runtime_error(std::string("FieldDepth pipelines failed: ") + SDL_GetError());
        }
    }
    field_gather_pipeline_ = make_fullscreen(post_vs, field_gather_fs, &ldr_desc, 1, false, "FieldGather");
    SDL_GPUColorTargetDescription rad_mrt[2] = {ldr_desc, ldr_desc};
    rad_inject_pipeline_ = make_fullscreen(post_vs, rad_inject_fs, rad_mrt, 2, false, "RadInject");
    rad_cached_pipeline_ = make_fullscreen(post_vs,rad_cached_fs,rad_mrt,2,false,"RadCached");
    rad_transfer_pipeline_ = make_fullscreen(post_vs, rad_transfer_fs, &ldr_desc, 1, false, "RadTransfer");

    // Keep the baseline SPIR-V and its texture layout when effects are off.
    for (bool extra:{false,true}) {
        auto& scene=scene_pipelines_[extra];
        scene.sky_pipeline_ = make_fullscreen(sky_vs, extra ? sky_fs : base_sky_fs, &hdr_desc, 1, true, "Sky");
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = world_vs;
        pi.fragment_shader = extra ? world_fs : base_world_fs;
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
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER;

        gpu::SurfacePipelineInfo actor{world_vs,pi.fragment_shader,pi.vertex_input_state,
            hdr_format_,SDL_GPU_TEXTUREFORMAT_D32_FLOAT};
        scene.world_nocull_pipeline_.create(device_,actor);
        actor.cull=SDL_GPU_CULLMODE_BACK;
        scene.world_cull_pipeline_.create(device_,actor);
        auto* mirror_fs=load_shader(spv(extra ? "lit_mirror.frag.spv" : "mirror.frag.spv"),
                                    SDL_GPU_SHADERSTAGE_FRAGMENT,1,extra ? 10 : 9);
        scene.mirror_[0].create(device_,{world_vs,mirror_fs,pi.vertex_input_state,hdr_format_,
                                         SDL_GPU_TEXTUREFORMAT_D32_FLOAT});
        scene.mirror_[1].create(device_,{map_vs,mirror_fs,{&map_vb,1,map_attrs,2},hdr_format_,
                                         SDL_GPU_TEXTUREFORMAT_D32_FLOAT});

        auto make_surface = [&](MaterialVariant variant, SDL_GPUShader* shader) {
            // Keep clip coordinates bit-identical across depth and colour.
            const auto mode = variant==MaterialVariant::Depth ? gpu::SurfaceMode::Depth :
                uses_prepass(variant) ? gpu::SurfaceMode::Equal : gpu::SurfaceMode::Opaque;
            for (int back=0;back<2;++back) {
                const auto cull=back ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
                auto& layouts=variant==MaterialVariant::Depth ? depth_surfaces_[back]
                                                               : scene.surfaces_[int(variant)][back];
                layouts[0].create(device_,{world_vs,shader,pi.vertex_input_state,hdr_format_,
                                            SDL_GPU_TEXTUREFORMAT_D32_FLOAT,mode,cull});
                layouts[1].create(device_,{map_vs,shader,{&map_vb,1,map_attrs,2},hdr_format_,
                                            SDL_GPU_TEXTUREFORMAT_D32_FLOAT,mode,cull});
            }
        };
        if (!extra) make_surface(MaterialVariant::Depth,shadow_fs);
        make_surface(MaterialVariant::Opaque,extra ? opaque_fs : base_opaque_fs);
        // Same UBO, sampler bindings and lighting equations as the generic
        // shader. Specialize only the material, never weather or map content.
        constexpr MaterialVariant materials[]{MaterialVariant::Solid,MaterialVariant::Terrain,
                                              MaterialVariant::Road,MaterialVariant::Foliage};
        for (unsigned id=0;id<std::size(materials);++id) {
            const auto file=(extra ? "lit_surface" : "surface")+std::to_string(id)+".frag.spv";
            auto* shader=load_shader(spv(file.c_str()),SDL_GPU_SHADERSTAGE_FRAGMENT,1,extra?10:9);
            make_surface(materials[id],shader);
            if (materials[id]==MaterialVariant::Road) make_surface(MaterialVariant::WetRoad,shader);
        }

        if (!extra) {
            // Arcade uses a separate forward projection and clears to 1.
            arcade_pipeline_.create(device_,{arcade_vs,arcade_fs,{&vb_desc,1,attrs,3},ldr_desc.format,
                SDL_GPU_TEXTUREFORMAT_D32_FLOAT,gpu::SurfaceMode::Opaque,SDL_GPU_CULLMODE_NONE,SDL_GPU_COMPAREOP_LESS});
        }
        actor.mode=gpu::SurfaceMode::Transparent;
        actor.cull=SDL_GPU_CULLMODE_NONE;
        scene.ghost_pipeline_.create(device_,actor);
        pi.target_info.color_target_descriptions = &hdr_alpha_desc;
        pi.depth_stencil_state.enable_depth_write = false;

        // Use the same vertex shader for both passes, including wind and LOD.
        const SDL_GPUVertexInputState prop_layout{prop_vb_descs,2,prop_attrs,6};
        if (!extra) prop_depth_pipeline_.create(device_,{prop_vs,prop_depth_fs,prop_layout,hdr_format_,
                                                  SDL_GPU_TEXTUREFORMAT_D32_FLOAT,gpu::SurfaceMode::Depth});
        scene.prop_visible_pipeline_.create(device_,{prop_vs,extra ? prop_fs : base_prop_fs,prop_layout,hdr_format_,
                                                    SDL_GPU_TEXTUREFORMAT_D32_FLOAT,gpu::SurfaceMode::Equal});

        // Labels (signs)
        pi.target_info.color_target_descriptions = &hdr_desc;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.vertex_shader = label_vs;
        pi.fragment_shader = extra ? label_fs : base_label_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = &label_vb_desc;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = label_attrs;
        pi.vertex_input_state.num_vertex_attributes = 5;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        scene.label_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        if (!scene.label_pipeline_) {
            throw std::runtime_error(std::string("World/label pipelines failed: ") + SDL_GetError());
        }
    }

    // Effects share depth-tested, read-only depth and explicit blend modes.
    {
        auto effect=[&](gpu::SurfacePipeline& pipeline, SDL_GPUShader* vs, SDL_GPUShader* fs,
                        SDL_GPUVertexInputState layout={},
                        SDL_GPUPrimitiveType topology=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
                        gpu::SurfaceMode mode=gpu::SurfaceMode::Transparent) {
            gpu::SurfacePipelineInfo info{vs,fs,layout,hdr_format_,SDL_GPU_TEXTUREFORMAT_D32_FLOAT,mode};
            info.primitive=topology;
            pipeline.create(device_,info);
        };
        effect(rain_pipeline_,rain_vs,rain_fs,{},SDL_GPU_PRIMITIVETYPE_LINELIST);
        effect(mote_pipeline_,mote_vs,mote_fs);
        effect(glow_pipeline_,glow_vs,glow_fs,{},SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,gpu::SurfaceMode::Additive);
        effect(puddle_pipeline_,puddle_vs,puddle_fs,{&vb_desc,1,attrs,4});

        SDL_GPUVertexBufferDescription inst48_desc{0, 48, SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};
        SDL_GPUVertexAttribute inst48_attrs[3] = {
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0},
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16},
            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32},
        };
        effect(tire_track_pipeline_,tire_track_vs,tire_track_fs,{&inst48_desc,1,inst48_attrs,3});
        effect(tire_particle_pipeline_,tire_particle_vs,tire_particle_fs,{&inst48_desc,1,inst48_attrs,3});
        SDL_GPUVertexBufferDescription wake_vb_desc{0,12,SDL_GPU_VERTEXINPUTRATE_VERTEX,0};
        SDL_GPUVertexAttribute wake_attr{0,0,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,0};
        effect(wake_pipeline_,wake_vs,wake_fs,{&wake_vb_desc,1,&wake_attr,1},SDL_GPU_PRIMITIVETYPE_LINELIST);
    }

    // Post-processing pipelines
    history_failed_=history_reported_=false;
    history_pipeline_error_.clear();
    SDL_GPUShader* temporal=nullptr;
    if (SDL_GPUTextureSupportsFormat(device_,SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
            SDL_GPU_TEXTURETYPE_2D,SDL_GPU_TEXTUREUSAGE_COLOR_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
        try {
            temporal=load_shader(spv("temporal.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,3);
        } catch(const std::runtime_error& e) {
            history_pipeline_error_=e.what();
        }
    }
    auto* motion=load_shader(spv("motion.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,1);
    SDL_GPUShader *easu=nullptr,*rcas=nullptr;
    fsr_failed_=false;
    try {
        easu=load_shader(spv("easu.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,1);
        rcas=load_shader(spv("rcas.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,1);
    } catch(const std::runtime_error& e) {
        SDL_Log("FSR 1 shaders unavailable: %s",e.what());
    }
    post_.create(device_,{post_vs,ssao_fs,ssao_blur_fs,bloom_pre_fs,bloom_down_fs,bloom_up_fs,
                           tone_fs,fxaa_fs,motion,temporal,easu,rcas},hdr_format_,sw_desc.format);
    if (easu && rcas && !post_.supports_fsr()) SDL_Log("FSR 1 pipelines unavailable: %s",SDL_GetError());
    if (temporal && !post_.supports_history()) history_pipeline_error_=SDL_GetError();

    // A depth-tested vehicle scene is composited by the HUD's image slot.
    auto* garage_vs=load_shader(spv("garage.vert.spv"),SDL_GPU_SHADERSTAGE_VERTEX,1,0);
    auto* garage_fs=load_shader(spv("garage.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,0,0);
    garage_pipeline_.create(device_,{garage_vs,garage_fs,{&vb_desc,1,attrs,3},
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,SDL_GPU_TEXTUREFORMAT_D32_FLOAT});

    // HUD pipelines
    {
        SDL_GPUVertexBufferDescription hvb{0, sizeof(HudVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        SDL_GPUVertexAttribute hattrs[3] = {
            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 6 * sizeof(float)},
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 0},
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 2 * sizeof(float)},
        };
        gpu::SurfacePipelineInfo overlay{hud_vs,hud_fs,{&hvb,1,hattrs,3},
            sw_desc.format,SDL_GPU_TEXTUREFORMAT_INVALID,gpu::SurfaceMode::Overlay};
        hud_swapchain_pipeline_.create(device_,overlay);
        if (separate_capture) {
            overlay.color=ldr_desc.format;
            hud_capture_pipeline_.create(device_,overlay);
        }
    }

    shaders.clear();

    // Persistent targets & samplers
    {
        configure(choice_);

        light_field_.resize(device_,{kCanopyEdge,kProbeEdge,kRadEdge});

        SDL_GPUTextureCreateInfo cld{};
        cld.type = SDL_GPU_TEXTURETYPE_2D;
        cld.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        cld.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        cld.width = kCloudTexSize; cld.height = kCloudTexSize;
        cld.layer_count_or_depth = 1;
        cld.num_levels = 1;
        cloud_density_tex_ = SDL_CreateGPUTexture(device_, &cld);

        SDL_GPUSamplerCreateInfo cs{};
        cs.min_filter = SDL_GPU_FILTER_LINEAR;
        cs.mag_filter = SDL_GPU_FILTER_LINEAR;
        cs.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        cs.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        cs.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        cs.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        cs.enable_compare = true;
        cs.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        shadow_cmp_sampler_ = SDL_CreateGPUSampler(device_, &cs);

        SDL_GPUSamplerCreateInfo ns{};
        ns.min_filter = SDL_GPU_FILTER_NEAREST;
        ns.mag_filter = SDL_GPU_FILTER_NEAREST;
        ns.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        ns.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ns.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ns.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        nearest_sampler_ = SDL_CreateGPUSampler(device_, &ns);

        SDL_GPUSamplerCreateInfo ls{};
        ls.min_filter = SDL_GPU_FILTER_LINEAR;
        ls.mag_filter = SDL_GPU_FILTER_LINEAR;
        ls.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        ls.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ls.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ls.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        linear_sampler_ = SDL_CreateGPUSampler(device_, &ls);

        SDL_GPUSamplerCreateInfo lms = ls;
        lms.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        lms.max_lod = 16.0f;
        linear_mip_sampler_ = SDL_CreateGPUSampler(device_, &lms);
        lms.enable_anisotropy = true;
        lms.max_anisotropy = 8.f;
        label_sampler_ = SDL_CreateGPUSampler(device_, &lms);

        SDL_GPUSamplerCreateInfo rs = ls;
        rs.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        rs.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        rs.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        repeat_linear_sampler_ = SDL_CreateGPUSampler(device_, &rs);

        if (!shadows_.far_target() || !shadows_.near_target() || !cloud_density_tex_ ||
            !shadow_cmp_sampler_ || !nearest_sampler_ || !linear_sampler_ ||
            !linear_mip_sampler_ || !repeat_linear_sampler_) {
            throw std::runtime_error(std::string("Failed to create persistent GPU resources: ") + SDL_GetError());
        }

        // Bake 1024x1024 R8 cloud density texture once
        {
            SDL_GPUCommandBuffer* bcmd = SDL_AcquireGPUCommandBuffer(device_);
            SDL_GPUColorTargetInfo ct{};
            ct.texture = cloud_density_tex_;
            ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
            ct.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* bpass = SDL_BeginGPURenderPass(bcmd, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(bpass, cloud_bake_pipeline_);
            const float domain[4] = {-4.0f, -14.0f, 26.0f, 35.0f};
            SDL_PushGPUFragmentUniformData(bcmd, 0, domain, sizeof(domain));
            SDL_DrawGPUPrimitives(bpass, 3, 1, 0, 0);
            SDL_EndGPURenderPass(bpass);
            submit_and_wait_ms(bcmd);
        }

        // Exact FORZERO-6 groundNoiseTexture(): 512x512 R8 with randomSource(73041)
        constexpr std::uint32_t kNoiseSize = 512u;
        std::vector<std::uint8_t> noise_pixels(kNoiseSize * kNoiseSize);
        std::uint32_t seed = 73041u;
        for (std::uint8_t& px : noise_pixels) {
            seed = seed * 1664525u + 1013904223u;
            px = static_cast<std::uint8_t>(seed >> 24);
        }
        // One page for the noise field, the padded cover byte and a transparent RGBA pixel.
        MeshUpload defaults(device_, noise_pixels.size() + 8);
        ground_noise_tex_ = upload_r8_texture(kNoiseSize, kNoiseSize, noise_pixels.data(), nullptr, &defaults);

        const std::uint8_t neutral_cover = 128u;
        default_cover_tex_ = upload_r8_texture(1u, 1u, &neutral_cover, nullptr, &defaults);

        const std::uint8_t zero_px[4] = {0u, 0u, 0u, 0u};
        default_zero_tex_ = upload_rgba8_texture(1u, 1u, zero_px, &defaults);
        defaults.finish();

    }

    rider_layout_.bike.rear = {pack.rear[0], pack.rear[1], pack.rear[2]};
    rider_layout_.bike.front = {pack.front[0], pack.front[1], pack.front[2]};
    rider_layout_.bike.pivot = {pack.pivot[0], pack.pivot[1], pack.pivot[2]};
    rider_layout_.bike.tyre_radius = pack.tyre_radius;

    for (const auto& sm : pack.submeshes) {
        if (sm.name == "bike_body") rider_layout_.bike_body = {{}, sm.vertices, sm.indices};
    }
    replace_vehicle_meshes(pack, bike_meshes_, "bike_");
    rider_layout_.stock_bike_parts = inspect_bike_parts(bike_meshes_);
    replace_map_meshes(pack, false, roadside, signs,light);
}

void GpuRenderer::set_bicycle_style(const MeshPack& pack,Vec3 grip) {
    replace_vehicle_meshes(pack,player_bike_);
    ++rider_layout_.style_revision;
    rider_layout_.has_player_bike_style = true;
    rider_layout_.player_bike_empty = player_bike_.empty();
    rider_layout_.bike_grip = grip;
    rider_layout_.player_bike_parts = inspect_bike_parts(player_bike_);
}

void GpuRenderer::set_trail_style(const MeshPack& pack) {
    replace_vehicle_meshes(pack,player_trail_);
    ++rider_layout_.style_revision;
    rider_layout_.has_player_trail_style = !player_trail_.empty();
}

void GpuRenderer::replace_vehicle_meshes(const MeshPack& pack, decltype(player_trail_)& dest,
                                         std::string_view stock_prefix) {
    decltype(player_bike_) next;
    std::vector<GpuSubmesh> superseded;
    auto release=[&] {
        release_buffers(superseded);
        for (auto& [_,m]:next) {
            if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_,m.vertex_buffer);
            if (m.index_buffer) SDL_ReleaseGPUBuffer(device_,m.index_buffer);
        }
    };
    try {
        upload_model(device_, model_uploads_, pack.submeshes, [&](const auto& sm, MeshUpload& batch) {
            auto [it, inserted] = next.try_emplace(sm.name);
            // Keep the original last-part-wins rule. Earlier destinations
            // are still referenced by the batch until its final submission.
            if (!inserted) {
                superseded.push_back(std::move(it->second));
                it->second = {};
            }
            const bool cull = (sm.flags & SubmeshData::kFlagBackCull) != 0u;
            it->second = stock_prefix.empty()
                ? upload_mesh_buffers(sm.name,5,sm.vertices,sm.indices,{},false,false,.65f,0.f,&batch)
                : upload_mesh_buffers(sm.name,sm.material_id,sm.vertices,sm.indices,sm.chunks,cull,false,.65f,0.f,&batch);
        }, stock_prefix);
    } catch (...) { release(); throw; }
    dest.swap(next);
    release();
}

void GpuRenderer::load_traffic_pack(const MeshPack& pack) {
    std::vector<GpuSubmesh> next;
    next.reserve(pack.submeshes.size());
    try {
        upload_model(device_, model_uploads_, pack.submeshes, [&](const auto& sm, MeshUpload& batch) {
            next.push_back(upload_mesh_buffers(sm.name,13,sm.vertices,sm.indices,{},false,false,.65f,0.f,&batch));
        });
    } catch (...) {
        release_buffers(next);
        throw;
    }
    traffic_meshes_.swap(next);
    release_buffers(next);
}

void GpuRenderer::load_vehicle_pack(VehicleId vehicle, const MeshPack& pack) {
    if (!device_) throw std::runtime_error("GpuRenderer not initialized");
    if (vehicle != VehicleId::Trail) return;
    auto require_mesh = [&](const std::string& name) {
        const auto* mesh = pack.find(name);
        if (!mesh || !mesh->vertex_count || !mesh->index_count)
            throw std::runtime_error("Missing " + name + ". Run node tools/export-vehicles.mjs");
    };
    if (pack.map_id != "vehicle-trail" || pack.map_revision != "2" || pack.find("trail_body"))
        throw std::runtime_error("Obsolete trail rider. Run node tools/export-vehicles.mjs");
    for (auto name : {"trail_frame", "trail_steering", "trail_fork_lower", "trail_swing", "trail_wheel"})
        require_mesh(name);
    for (int i = 0; i <= 5; ++i) require_mesh("trail_rider_" + std::to_string(i));
    decltype(rider_layout_.trail_bodies) bodies{};
    for (int i = 0; i <= 5; ++i) {
        const auto& sm = *pack.find(trail_rider_mesh_name(i));
        const auto& rest = bodies[0];
        if (i && (sm.vertices.size() != rest.vertices.size() || sm.indices != rest.indices)) {
            // Unknown topology can still use the original static foot poses.
            bodies = {};
            break;
        }
        bodies[i] = {{}, sm.vertices, sm.indices};
    }
    replace_vehicle_meshes(pack, trail_meshes_, "trail_");
    rider_layout_.trail_bodies = std::move(bodies);
    rider_layout_.trail.rear = {pack.rear[0], pack.rear[1], pack.rear[2]};
    rider_layout_.trail.front = {pack.front[0], pack.front[1], pack.front[2]};
    rider_layout_.trail.pivot = {pack.pivot[0], pack.pivot[1], pack.pivot[2]};
    rider_layout_.trail.swing_pivot = kTrailSwingPivot;
    rider_layout_.trail.tyre_radius = pack.tyre_radius > 0.0f ? pack.tyre_radius : kTrailTyreRadius;
    rider_layout_.has_trail_pack = true;
}

bool GpuRenderer::has_vehicle_pack(VehicleId vehicle) const {
    return (vehicle == VehicleId::Trail) ? rider_layout_.has_trail_pack : !bike_meshes_.empty();
}

void GpuRenderer::release_buffers(std::vector<GpuSubmesh>& meshes) {
    for (auto& m:meshes) {
        if (m.attributes) SDL_ReleaseGPUBuffer(device_,m.attributes);
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_,m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_,m.index_buffer);
    }
    meshes.clear();
}

GpuRenderer::StagedMap::StagedMap(GpuRenderer& renderer,std::size_t page_bytes)
    :owner(renderer),candidate(*renderer.map_scene_,page_bytes) {}

bool GpuRenderer::StagedMap::advance(MapUploadStats* measurement,bool blocking) {
    if(candidate.ready()) return true;
    const auto start=SteadyClock::now();
    const bool done=candidate.advance(blocking,MeshUpload::map_slots(candidate.block_count()));
    if(measurement) {
        ++measurement->upload_frames;
        measurement->finish_ms+=ms_since(start);
        measurement->staging_bytes=candidate.staging_bytes();
        measurement->upload_blocks=candidate.block_count();
        if(done) measurement->overlap=query_process_memory(owner.device_name());
    }
    if(done) {
        candidate.release_staging();
        generated.clear();
    }
    return done;
}

double GpuRenderer::replace_map_meshes(
    const MeshPack& pack,bool inject_upload_fail,const PropPack* props,const SignPack* signs,
    RadianceGrid* prepared_light,MapUploadStats* measurement) {
    const auto t0=SteadyClock::now();
    std::optional<RadianceGrid> initial;
    if(!prepared_light) prepared_light=&initial.emplace(RadianceGrid::prepare(pack));
    const PropPack empty_props;
    const SignPack empty_signs;
    const auto page=MeshUpload::map_page_bytes(pack,props?*props:empty_props,signs?*signs:empty_signs,true);
    auto next=stage_resources(pack,props,signs,measurement,inject_upload_fail,page);
    next->advance(measurement,true);
    install_map(std::move(next),pack,*prepared_light,measurement);
    return ms_since(t0);
}

std::unique_ptr<GpuRenderer::StagedMap> GpuRenderer::stage_map(
    MeshPack& pack,PropPack* props,const SignPack* signs,MapUploadStats* measurement,
    bool inject_upload_fail,std::size_t page_bytes) {
    return stage_resources(pack,props,signs,measurement,inject_upload_fail,page_bytes);
}

template<class Pack,class Props>
std::unique_ptr<GpuRenderer::StagedMap> GpuRenderer::stage_resources(
    Pack& pack,Props* props,const SignPack* signs,MapUploadStats* measurement,
    bool inject_upload_fail,std::size_t page_bytes) {
    using Clock=std::chrono::steady_clock;
    if(!device_) throw std::runtime_error("GpuRenderer not initialized");
    // Submit on the render thread. The previous scene stays drawable while
    // this request owns all of the new resources.
    if(!page_bytes) page_bytes=MeshUpload::page_limit;
    if(measurement) measurement->page_bytes=page_bytes;
    auto next=std::unique_ptr<StagedMap>(new StagedMap(*this,page_bytes));
    // Borrowed startup packs remain intact. Only immutable arrays that
    // never back an upload span can transfer to a staged scene.
    auto stage_array=[&](auto& dest,auto& src) {
        if constexpr(std::is_const_v<Pack>) {
            dest=src;
        } else {
            if(measurement) measurement->moved_bytes+=src.size()*sizeof(*src.data());
            dest=std::move(src);
        }
    };
    stage_array(next->lamps,pack.lamp_sites);
    auto& staged=next->meshes;
    auto& staged_puddles=next->puddles;
    auto& staged_props=next->props;
    auto& staged_signs=next->signs;
    staged.reserve(pack.submeshes.size());
    staged_puddles.reserve(pack.submeshes.size());
    {
        auto& batch=next->candidate;
        auto upload=[&](const std::string& name, std::uint32_t material,
                        const std::vector<float>& vertices,const std::vector<std::uint32_t>& indices,
                        const std::vector<MeshChunk>& chunks,bool cull,bool spatial) {
            return upload_mesh_buffers(name,material,vertices,indices,chunks,cull,spatial,.65f,0.f,next.get());
        };
        std::map<float,double> water_area;
        std::size_t uploaded_static = 0;
        for (auto& sm : pack.submeshes) {
            if (MeshUpload::vehicle_mesh(sm)) continue;
            const bool back_cull = (sm.flags & SubmeshData::kFlagBackCull) != 0u;
            if (sm.material_id == 12u) {
                staged_puddles.push_back(upload(
                    sm.name, sm.material_id, sm.vertices, sm.indices, {}, false, false));
                continue;
            }
            const bool spatial_chunk = MeshUpload::spatial_mesh(sm.material_id);
            if(sm.view.owner) {
                const auto& v=sm.view;
                GpuSubmesh m;
                m.name=sm.name;
                m.material_id=sm.material_id;
                m.index_count=sm.index_count;
                m.back_cull=back_cull;
                m.short_indices=v.short_indices;
                m.aabb_min=v.lo;
                m.aabb_max=v.hi;
                stage_array(m.chunks,sm.chunks);
                staged.push_back(upload_buffers(std::move(m),v.vertices.data(),Uint32(v.vertices.size()),
                                                v.indices.data(),Uint32(v.indices.size()),next.get()));
                if(!v.attributes.empty()) {
                    auto& uploaded=staged.back();
                    uploaded.attributes=batch.buffer(SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
                                                     v.attributes.data(),v.attributes.size());
                }
            } else {
                staged.push_back(upload(
                    sm.name, sm.material_id, sm.vertices, sm.indices, sm.chunks, back_cull, spatial_chunk));
            }
            staged.back().groups.build(staged.back().chunks);
            if (sm.material_id == 4u && sm.vertex_count > 0u) {
                if (!next->wet) {
                    next->level=sm.vertices[1];
                    next->wet = true;
                }
                collect_water_patches(sm.vertices, sm.indices, next->water, water_area);
            }
            ++uploaded_static;
            if (inject_upload_fail && uploaded_static == 1u) {
                (void)batch.advance(true);
                throw std::runtime_error("Injected GPU upload failure after partial submesh upload");
            }
        }
        if (!water_area.empty()) {
            next->level=std::max_element(water_area.begin(),water_area.end(),
                [](const auto& a,const auto& b) { return a.second<b.second; })->first;
            // Only receivers in the fragment shader's one-centimetre band
            // can sample the mirror. Keep boundary and sloping faces.
            std::erase_if(next->water,[plane=next->level](const WaterPatchBounds& patch) {
                return patch.lo.y>plane+.0101 || patch.hi.y<plane-.0101;
            });
        }
        if(measurement) measurement->geometry_bytes+=batch.bytes();
        if (pack.cover_size > 0u &&
            pack.cover_pixels.size() == static_cast<std::size_t>(pack.cover_size) * static_cast<std::size_t>(pack.cover_size)) {
            const auto start=Clock::now();
            const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D,SDL_GPU_TEXTUREFORMAT_R8_UNORM,
                SDL_GPU_TEXTUREUSAGE_SAMPLER,pack.cover_size,pack.cover_size,1,1,SDL_GPU_SAMPLECOUNT_1,0};
            next->cover=batch.texture(info,pack.cover_pixels.data());
            next->cover_bytes=pack.cover_pixels.size();
            if(measurement) {
                measurement->textures_ms+=ms_since(start);
                measurement->cover_bytes=next->cover_bytes;
            }
        }
        if (props != nullptr) {
            staged_props.reserve(props->prototypes.size());
            for (auto& proto : props->prototypes) {
                auto& gp = staged_props.emplace_back();
                gp.name = proto.name;
                gp.casts_shadow = (proto.flags & PropPrototypeData::kFlagCastsShadow) != 0u;
                gp.is_foliage = (proto.flags & PropPrototypeData::kFlagIsFoliage) != 0u;
                gp.is_avenue = (proto.flags & PropPrototypeData::kFlagIsAvenue) != 0u;
                gp.radius = proto.radius;
                gp.bottom = proto.bottom;
                gp.top = proto.top;
                stage_array(gp.instances,proto.instances);
                GpuSubmesh main_m = upload(proto.name, 0u, proto.vertices, proto.indices, {}, false, false);
                gp.vb = main_m.vertex_buffer;
                gp.ib = main_m.index_buffer;
                gp.index_count = main_m.index_count;
                if (!proto.far_vertices.empty() && !proto.far_indices.empty()) {
                    GpuSubmesh far_m = upload(proto.name + "_far", 0u, proto.far_vertices, proto.far_indices, {}, false, false);
                    gp.far_vb = far_m.vertex_buffer;
                    gp.far_ib = far_m.index_buffer;
                    gp.far_index_count = far_m.index_count;
                }
            }
        }
        if (signs != nullptr) {
            const auto before_signs=batch.bytes();
            staged_signs.reserve(signs->groups.size());
            for (const auto& sg : signs->groups) {
                // FZSG packs adjacent quads by texture, not by position. A single
                // texture can serve signs on opposite sides of the city.
                if (sg.vertices.size() % 60 != 0 || sg.indices.size() != sg.vertices.size() / 10) {
                    throw std::runtime_error("Incomplete sign quads");
                }
                auto& gg = staged_signs.emplace_back();
                const auto start=Clock::now();
                gg.texture = upload_sign_array_texture(sg,batch);
                if(measurement) measurement->textures_ms+=ms_since(start);
                gg.mesh = upload("labels", 11u, sg.vertices, sg.indices, {}, false, false);
                gg.mesh.chunks.resize(sg.indices.size() / 6);
                for (std::size_t i = 0; i < gg.mesh.chunks.size(); ++i) {
                    auto& face = gg.mesh.chunks[i];
                    face.first_index = static_cast<std::uint32_t>(i * 6);
                    face.index_count = 6;
                    // Loose packs need not number a quad's corners consecutively.
                    std::array<float,18> corners;
                    for (std::size_t j=0; j<6; ++j) {
                        const auto index=sg.indices[i*6+j];
                        if (index>=sg.vertices.size()/15) throw std::runtime_error("Invalid sign corner");
                        std::copy_n(sg.vertices.data()+std::size_t(index)*15,3,corners.data()+j*3);
                    }
                    compute_mesh_aabb(corners, face.aabb_min, face.aabb_max, 3u);
                }
                gg.mesh.groups.build(gg.mesh.chunks);
            }
            if(measurement) measurement->signs_bytes+=batch.bytes()-before_signs;
        }
        // Cover large, expensive surfaces first. The terrain extends under all
        // roads, and the horizon should only fill distant uncovered pixels.
        auto order=[](std::uint32_t mat) {
            switch(mat) {
            case 2: case 10: return 0;
            case 1: return 2;
            case 4: return 3;
            case 7: return 4;
            default: return 1;
            }
        };
        std::stable_sort(staged.begin(),staged.end(),[&](const GpuSubmesh& a,const GpuSubmesh& b) {
            return order(a.material_id)<order(b.material_id);
        });
    }
    return next;
}

void GpuRenderer::install_map(std::unique_ptr<StagedMap> next,const MeshPack& pack,
                              RadianceGrid& light,MapUploadStats* measurement) {
    if(!next || !map_scene_ || &next->owner!=this) throw std::runtime_error("Invalid GPU map owner");
    auto id=pack.map_id, revision=pack.map_revision;
    const auto retire=SteadyClock::now();
    if(measurement) measurement->old_bytes=gpu_static_mesh_bytes();
    static_assert(std::is_nothrow_move_assignable_v<RadianceGrid>);
    map_scene_->install(next->candidate);
    static_meshes_.swap(next->meshes);
    reference_map_.swap(id);
    reference_revision_.swap(revision);
    puddle_meshes_.swap(next->puddles);
    prop_protos_.swap(next->props);
    prop_scratch_={};
    main_draws_={};
    uploaded_gates_.clear();
    uploaded_arrows_.clear();
    gate_uploaded_indices_=0;
    sign_groups_.swap(next->signs);
    water_chunks_.swap(next->water);
    lamp_sites_.swap(next->lamps);
    ground_cover_tex_=next->cover;
    cover_bytes_=next->cover_bytes;
    cover_origin_x_=ground_cover_tex_?pack.cover_origin_x:0.f;
    cover_origin_z_=ground_cover_tex_?pack.cover_origin_z:0.f;
    cover_inv_size_=ground_cover_tex_?1.f/float(pack.cover_size):0.f;
    radiance_grid_=std::move(light);
    reference_crc_=pack.crc32;
    refresh_transfer();
    has_water_=next->wet;
    water_level_=next->level;
    shadows_.invalidate();
    if (!has_water_) reflection_.reset();
    else reflection_.invalidate();
    light_field_.invalidate();
    ++map_generation_;
    next.reset();
    if(measurement) measurement->retire_ms=ms_since(retire);
}

std::size_t GpuRenderer::gpu_static_mesh_bytes() const {
    // The existing performance log reports ground cover separately.
    const auto meshes=map_scene_ ? map_scene_->bytes()-cover_bytes_ : 0;
    return meshes+(transfer_tex_ ? kRadEdge*kRadEdge*4u : 0);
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
    std::vector<GpuSubmesh> next;
    next.reserve(model.submeshes.size());
    try {
        upload_model(device_, model_uploads_, model.submeshes, [&](const auto& sm, MeshUpload& batch) {
            next.push_back(upload_mesh_buffers(sm.name,6u,sm.vertices,sm.indices,{},true,false,sm.roughness,sm.metallic,&batch));
        });
    } catch(...) {
        for (auto& part:next) {
            SDL_ReleaseGPUBuffer(device_,part.vertex_buffer);
            SDL_ReleaseGPUBuffer(device_,part.index_buffer);
        }
        throw;
    }
    release_external_meshes();
    external_meshes_=std::move(next);
    shadows_.invalidate();
}

void GpuRenderer::clear_external_model() {
    if (!device_) return;
    SDL_WaitForGPUIdle(device_);
    release_external_meshes();
    shadows_.invalidate();
}

void GpuRenderer::configure(RenderChoice choice) {
    const RenderBudget next=choice.budget();
    shadows_.resize(device_, next.near_shadow, next.far_shadow);
    if (budget_.mirror_scale!=next.mirror_scale || budget_.mirror_edge!=next.mirror_edge ||
        budget_.full_bloom!=next.full_bloom || budget_.ao_step!=next.ao_step) {
        target_w_=0;
    }
    if (choice_.details()!=choice.details() || choice_.sky_lighting!=choice.sky_lighting ||
        choice_.surface_response!=choice.surface_response) {
        light_field_.invalidate_volume();
        reflection_.invalidate();
        lighting_key_=-1;
    }
    const bool transfer_changed=choice_.transfer_lighting!=choice.transfer_lighting || budget_.volume!=next.volume;
    budget_=next;
    if (choice_!=choice) {
        previous_frame_={};
        post_.invalidate();
    }
    if (!choice.temporal) post_.enable_history(false);
    if (choice.fsr!=choice_.fsr || choice.scale!=choice_.scale ||
        choice.fsr_algorithm!=choice_.fsr_algorithm) fsr_failed_=false;
    if (choice.frame_generation!=choice_.frame_generation) {
        generation_failed_=generation_active_=false;
    }
    choice_=choice;
    if (transfer_changed) refresh_transfer();
}

void GpuRenderer::refresh_transfer() {
    light_field_.invalidate_volume();
    transfer_resource_failed_=false;
    if (transfer_tex_) SDL_ReleaseGPUTexture(device_,transfer_tex_);
    transfer_tex_=nullptr;
    transfer_jobs_.cancel();
    transfer_.reset();
    reflection_.invalidate();
    if (!choice_.transfer_lighting || !budget_.volume || !radiance_grid_.valid()) return;
    try {
        transfer_jobs_.load(transfer_.emplace(),reference_map_,reference_revision_,reference_crc_,radiance_grid_);
    } catch(const std::exception& error) {
        transfer_resource_failed_=true;
        SDL_Log("Transfer cache unavailable: %s",error.what());
        return;
    }
    if (!transfer_->valid()) {
        SDL_Log("Transfer cache inactive (status=%d)",int(transfer_->status()));
        return;
    }
    create_transfer_texture();
}

void GpuRenderer::adopt_transfer_on_camera_cut(double speed) {
    if(!choice_.transfer_lighting || !budget_.volume || !transfer_ || transfer_tex_ ||
       !transfer_jobs_.adopt_on_cut(*transfer_,reference_map_,reference_revision_,reference_crc_,speed)) return;
    create_transfer_texture();
    if (!transfer_tex_) return;
    light_field_.invalidate_volume();
    reflection_.invalidate();
    SDL_Log("Transfer cache adopted on camera cut");
}

void GpuRenderer::create_transfer_texture() {
    SDL_GPUTextureCreateInfo info{};
    info.type=SDL_GPU_TEXTURETYPE_2D;
    info.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width=info.height=kRadEdge;
    info.layer_count_or_depth=info.num_levels=1;
    transfer_tex_=SDL_CreateGPUTexture(device_,&info);
    if (!transfer_tex_) {
        transfer_resource_failed_=true;
        SDL_Log("Transfer texture unavailable: %s",SDL_GetError());
        transfer_.reset();
    } else {
        SDL_Log("Transfer cache ready: %s",reference_map_.c_str());
    }
}

void GpuRenderer::ensure_targets(std::uint32_t w, std::uint32_t h) {
    const bool bloom=choice_.details().bloom;
    const auto* last=post_.targets().color;
    const auto& post_targets=post_.resize({w,h,unsigned(budget_.ao_step),bloom,bloom && budget_.full_bloom});
    if (last==post_targets.color && target_w_==w && target_h_==h) return;
    previous_frame_={};
    const double r_scale = std::min(budget_.mirror_scale, budget_.mirror_edge / static_cast<double>(std::max(w, h)));
    reflect_w_ = std::max(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(w) * r_scale)));
    reflect_h_ = std::max(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(h) * r_scale)));

    target_w_ = w;
    target_h_ = h;
    reflection_.invalidate();
}

void GpuRenderer::invalidate_dynamic_uploads() noexcept {
    // A recorded copy is not reusable when its command buffer is abandoned.
    // Repeat the append-only font patches and rebuild the visible gate mesh.
    font_version_ = 0;
    uploaded_gates_.clear();
    uploaded_arrows_.clear();
    gate_uploaded_indices_ = 0;
}

#include "render/arcade_pass.inl"

FrameGpuStats GpuRenderer::render_frame(const RenderFrameInput& input) {
    FrameGpuStats stats{};
    if (!input.cam || !input.rider) {
        throw std::invalid_argument("RenderFrameInput requires cam and rider");
    }
    view_history::begin_frame(previous_frame_,input.view_key,map_generation_,input.reset_history || arcade_time_>=0);
#ifdef FORZERO_FSR31
    CameraFrame cam=*input.cam;
    const auto& unjitteredVP=input.cam->vp;
#else
    const CameraFrame& cam = *input.cam;
#endif
    const Rider& rider = *input.rider;
    if (transfer_jobs_.pending()) transfer_jobs_.advance(rider.position,rider.heading,rider.speed);
    const WeatherKind weather = input.weather;
    const double time_sec = input.time_sec;
    const ExternalInstance* external = input.external;
    const std::string& capture_bmp_path = input.capture_bmp_path;
    const bool capture_requested = !capture_bmp_path.empty();
    std::filesystem::path capture_path;
    std::u8string capture_file;
    if (capture_requested) {
        capture_path = std::filesystem::absolute(capture_bmp_path);
        std::filesystem::create_directories(capture_path.parent_path());
        capture_file = capture_path.u8string();
    }
    const GpuProfileMode profile_mode = input.profile_mode;
    const std::vector<RouteGate>* gates = input.gates;
    const int active_gate_index = input.active_gate_index;
    const bool workshop_mode = input.workshop_mode;
    const std::vector<HudVertex>* hud_verts = input.hud_verts;
    const TireEffectsState* tire_effects = input.tire_effects;
    const WakePair* wake = input.wake;
    const std::vector<TrafficDraw>* traffic = input.traffic;
    const SkySample* environment = input.sky;
    static const std::vector<RoadArrow> kEmptyArrows;
    const std::vector<RoadArrow>& arrows = input.arrows ? *input.arrows : kEmptyArrows;
    const bool split_ao = profile_mode == GpuProfileMode::SplitAO;
    const bool per_stage = profile_mode == GpuProfileMode::PerStage || split_ao;
    WeatherPalette wp = environment ? ride_palette(*environment) : get_weather_palette(weather);
    lighting::Atmosphere atmosphere;
    if (choice_.sky_lighting && environment) {
        const auto& s=*environment;
        lighting::Sky sky;
        sky.sun_height=wp.sun[1];
        sky.daylight=1-wp.lamp_level;
        sky.cloud=s.cloud;
        sky.precipitation=s.rain;
        sky.visibility_m=3200.f/(1+1.8f*s.cloud+2.2f*s.rain+11.f*s.mist);
        sky.seconds=time_sec;
        atmosphere=lighting::evaluate(&sky);
        advect_clouds(atmosphere,s,time_sec);
        for (int i=0;i<3;++i) {
            wp.sun_color[i]*=atmosphere.direct;
            wp.fill_high[i]*=atmosphere.diffuse;
            wp.sky_low[i]=std::lerp(wp.sky_low[i],wp.fog[i],atmosphere.horizon*.6f);
        }
    }
    const int key = environment ? environment->light_key() : -1;
    const bool relight = key != lighting_key_;
    int pix_w = 1280, pix_h = 720;
    SDL_GetWindowSizeInPixels(window_, &pix_w, &pix_h);
    if (pix_w <= 0 || pix_h <= 0) {
        if (gpu_.offscreen()) throw std::runtime_error("Invalid offscreen dimensions");
        return stats;
    }

    SDL_GPUCommandBuffer* cmd = nullptr;
    SDL_GPUTexture* drawable = nullptr;
    std::uint32_t sw_w = static_cast<std::uint32_t>(pix_w);
    std::uint32_t sw_h = static_cast<std::uint32_t>(pix_h);

    const bool offscreen = gpu_.offscreen();
    const auto begin_output=[&] {
        return gpu_.acquire_output(cmd,drawable,sw_w,sw_h,stats.swapchain_wait_ms);
    };
    // A completed pass is only reusable if its command buffer reaches the
    // queue. On unwinding, close scoped passes first. SDL requires submission
    // once a swapchain image was acquired, even for an incomplete frame.
    const auto abandon_output = [&](SDL_GPUCommandBuffer* pending) noexcept {
        previous_frame_ = {};
        post_.invalidate();
        invalidate_dynamic_uploads();
        light_field_.invalidate();
        reflection_.abort();
        shadows_.invalidate();
        if (!offscreen && drawable) SDL_SubmitGPUCommandBuffer(pending);
        else SDL_CancelGPUCommandBuffer(pending);
    };
    if (!per_stage && !begin_output()) return stats;
    std::unique_ptr<SDL_GPUCommandBuffer,decltype(abandon_output)> output_commands(cmd,abandon_output);

    display_w_=sw_w;
    display_h_=sw_h;
    ensure_targets(choice_.scene_edge(sw_w),choice_.scene_edge(sw_h));
    const bool scaled=target_w_!=sw_w || target_h_!=sw_h;
    const auto request=choice_.fsr==FsrMode::Off ? gpu::Upscaler::None :
        choice_.fsr_algorithm==FsrAlgorithm::Fsr31 ? gpu::Upscaler::Fsr31 : gpu::Upscaler::Fsr1;
    auto backend=gpu::select_upscaler(request,scaled,fsr_available(),
                                      fsr31_available() && !per_stage && arcade_time_<0);
#ifdef FORZERO_FSR31
    bool use31=backend==gpu::Upscaler::Fsr31;
    if (use31) fsr31_targets_=true;
    if (use31 && post_.fsr_active()) post_.disable_fsr();
    if (use31 && (!velocity_.resize(target_w_,target_h_) ||
                  !fsr31_.prepare(target_w_,target_h_,sw_w,sw_h))) {
        SDL_Log("FSR 3.1 allocation failed, using legacy scaling: %s",SDL_GetError());
        fsr31_available_=use31=false;
        backend=gpu::select_upscaler(request,scaled,fsr_available(),false);
    }
    bool generate=choice_.frame_generation && generation_available() && !input.pause_generation &&
                  !per_stage && arcade_time_<0 && !input.garage_preview;
    const auto disable_generation=[&](const char* reason) {
        SDL_Log("Frame generation unavailable, keeping real frames: %s",reason);
        generation_failed_=true;
        generate=false;
    };
    if (generate && ((!use31 && !velocity_.resize(target_w_,target_h_)) ||
                     !generation_.prepare(gpu_,target_w_,target_h_,sw_w,sw_h)))
        disable_generation(SDL_GetError());
    // Metal's FSR 3.1 output is already display-size, opaque RGBA8 with
    // shader-read usage. The plain output pass would only copy it. Borrow
    // it for both submits, before the HUD, on the same tracked Metal queue.
#if defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_MACOS)
    const bool direct_generation=generate && use31;
#else
    constexpr bool direct_generation=false;
#endif
    if (direct_generation && generation_color_) {
        SDL_ReleaseGPUTexture(device_,generation_color_);
        generation_color_=nullptr;
        generation_seeded_=false;
    }
    if (generate && !direct_generation && (!generation_color_ || generation_w_!=sw_w || generation_h_!=sw_h)) {
        if (generation_color_) SDL_ReleaseGPUTexture(device_,generation_color_);
        SDL_GPUTextureCreateInfo t{};
        t.type=SDL_GPU_TEXTURETYPE_2D;
        t.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        t.usage=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER;
        t.width=generation_w_=sw_w; t.height=generation_h_=sw_h;
        t.layer_count_or_depth=t.num_levels=1;
        generation_color_=SDL_CreateGPUTexture(device_,&t);
        generation_seeded_=false;
        if (!generation_color_) disable_generation(SDL_GetError());
    }
    if (!generate) {
        generation_seeded_=generation_active_=false;
        generation_last_=0;
        if (!choice_.frame_generation || generation_failed_) {
            generation_.reset();
            if (generation_color_) SDL_ReleaseGPUTexture(device_,generation_color_);
            generation_color_=nullptr;
        }
    }
    if (!use31 && !generate && velocity_.texture()) {
        velocity_.release_target();
        object_velocity_.invalidate();
    }
    if (!use31 && fsr31_targets_) {
        fsr31_targets_=false;
        fsr31_.release();
        SDL_Log("FSR 3.1 targets released");
        fsr31_reported_=false;
    }
    if (use31!=fsr31_active_) previous_frame_={};
    struct UpscaleGuard {
        gpu::Fsr31& fsr;
        gpu::ObjectVelocity& objects;
        bool& active;
        gpu::FrameGeneration& fg;
        bool& seeded;
        bool committed=false;
        ~UpscaleGuard() {
            if (!committed) { fsr.finish(false); fg.finish(false); objects.invalidate(); active=seeded=false; }
        }
    } upscale_guard{fsr31_,object_velocity_,fsr31_active_,generation_,generation_seeded_};
#else
    constexpr bool use31=false,generate=false;
#endif
    if (backend==gpu::Upscaler::Fsr1) {
        if (!post_.prepare_fsr(sw_w,sw_h,float(choice_.sharpness)/100.f)) {
            fsr_failed_=true;
            SDL_Log("FSR 1 textures unavailable, using ordinary scaling: %s",SDL_GetError());
        }
    } else if (post_.fsr_active()) post_.disable_fsr();
    const auto& post_targets=post_.targets();
    auto* hdr_target_=post_targets.color;
    auto* depth_target_=post_targets.depth;
    auto* wet_scene_=post_targets.wet;
    auto* tone_target_=post_targets.tone;
    auto* display_source=tone_target_;
    // Also cover failures after submission (mapping or saving a capture),
    // when the command guard has already released ownership.
    struct HistoryGuard {
        gpu::PostProcess& post;
        bool committed=false;
        ~HistoryGuard() { if (!committed) post.invalidate(); }
    } history_guard{post_};
    view_history::Frame pending_frame{};
    std::optional<float> reflection_plane;
    if (choice_.temporal && !post_.supports_history() && !history_failed_) {
        SDL_Log("Temporal history unavailable: %s", history_pipeline_error_.empty()
                ? "RGBA16F render and sampling unsupported" : history_pipeline_error_.c_str());
        history_failed_=true;
    }
    bool temporal=!use31 && choice_.temporal && temporal_available() && arcade_time_<0;
#ifdef FORZERO_FSR31
    gpu::PixelJitter jitter{};
    bool reuse31=false;
    bool rain_mask=false,stable_body=false,track_shadow=false,shadow_motion=false;
    SDL_GPUBuffer* previous_body=nullptr;
    Uint32 object_draws=0;
    gpu::Fsr31Frame generation_frame{};
    if (use31 || generate) {
        if (use31) post_.enable_history(false);
        pending_frame={input.view_key,map_generation_,target_w_,target_h_,time_sec,
            {cam.eye.x,cam.eye.y,cam.eye.z},{cam.back.x,cam.back.y,cam.back.z},input.reset_history};
        reuse31=(use31 ? fsr31_active_ : generation_seeded_) && view_history::reusable(previous_frame_,pending_frame);
        if (use31) {
            jitter=fsr31_.jitter(reuse31);
            gpu::jitter_projection(cam.vp.m,target_w_,target_h_,jitter);
        }
    }
#endif
    bool history_reused=false;
    bool submissions_ok=true;
    std::uint32_t transfer_bytes=0;
    std::uint64_t history_bytes=0;
    static const bool history_probe=[] {
        const auto* v=SDL_getenv("FZ_HISTORY_PROBE");
        return v && std::strcmp(v,"1")==0;
    }();
    if (temporal && !post_.enable_history(true)) {
        history_failed_=true;
        temporal=false;
        SDL_Log("Temporal history unavailable: %s",SDL_GetError());
    }
    if (!temporal && !use31) {
        if (!generate) previous_frame_={};
        post_.invalidate();
    }

    const bool extra=choice_.sky_lighting || choice_.surface_response || transfer_active();
    const auto& scene=scene_pipelines_[extra];
    const unsigned scene_samplers=extra?10u:9u;

    // Keep the source spans alive through flush_dynamic. One normal-frame
    // mapping covers HUD, player, ghost, gates, tracks, particles, wake,
    // props and one mesh per peer. Split timing keeps its original fences.
    std::array<gpu::DynamicWrite,8 + RiderDrawList::kMaxStreetRiders> writes;
    std::size_t write_count = 0;
    std::vector<gpu::DynamicRect> patches;
    gpu::DynamicMask mask;
    auto queue_dynamic = [&](gpu::DynamicWrite write) {
        writes.at(write_count++) = write;
    };
    auto flush_dynamic = [&]() -> double {
        if (!write_count) return 0;
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(abandon_output)> staged(
            per_stage ? SDL_AcquireGPUCommandBuffer(device_) : nullptr,abandon_output);
        dynamic_upload_.record(device_,per_stage ? staged.get() : cmd,{writes.data(),write_count},mask);
        write_count = 0;
        mask = {};
        return per_stage ? submit_and_wait_ms(staged.release()) : 0;
    };
    auto bytes = [](const auto& data) { return std::as_bytes(std::span{data}); };

    std::uint32_t hud_vert_count = 0;
    if (hud_verts != nullptr && !hud_verts->empty()) {
        hud_vert_count = static_cast<std::uint32_t>(hud_verts->size());
        const auto& font=ride_font_sheet();
        if (!font_tex_ || font.generation!=font_generation_ || font.version()<font_version_) {
            auto* replacement=upload_r8_texture(font.side,font.side,font.mask.data(),&stats.font_wait_ms);
            if(font_tex_) SDL_ReleaseGPUTexture(device_,font_tex_);
            font_tex_=replacement;
            stats.glyphs=font.version();
            stats.font_bytes=font.side*font.side;
        } else if (font.version()!=font_version_) {
            const auto rows=font.changes_since(font_version_);
            patches.reserve(rows.size());
            for (auto r:rows) {
                patches.push_back({r.x,r.y,r.w,r.h});
                stats.font_bytes+=r.w*r.h;
            }
            const auto side=static_cast<Uint32>(font.side);
            mask={font_tex_,side,side,font.mask,patches};
            stats.glyphs=font.version()-font_version_;
        }
        queue_dynamic({&hud_mesh_,bytes(*hud_verts)});
        if (per_stage || arcade_time_>=0) flush_dynamic();
        font_generation_=font.generation;
        font_version_=font.version();
    }

    // The arcade owns the full frame. Share the depth buffer and the final FXAA/HUD pass.
    if (arcade_time_>=0) {
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(abandon_output)> staged(
            per_stage ? SDL_AcquireGPUCommandBuffer(device_) : nullptr,abandon_output);
        draw_arcade(per_stage ? staged.get() : cmd);
        if (per_stage) stats.scene_pre_wet_ms=submit_and_wait_ms(staged.release());
    } else {
    // Unified rider/vehicle pose & draw list (player, street riders, timed ghost, first-person grips)
    RiderSceneInput scene_input{};
    scene_input.rider = &rider;
    scene_input.cam = &cam;
    scene_input.player_skin = rider_skin_.get();
    scene_input.bike_paint_rgb = input.bike_paint_rgb;
    scene_input.brake_pitch = input.brake_pitch;
    scene_input.motion = input.rider_motion;
    scene_input.first_person = first_person_;
    scene_input.grip_style = grip_style_;
    scene_input.grip_feedback = &grip_feedback_;
    scene_input.ghost = input.ghost;
    scene_input.rider_generation = input.rider_generation;
    scene_input.ghost_generation = input.ghost_generation;
    scene_input.street = input.street;
    rider_pose_builder_.build(scene_input, rider_layout_, rider_draw_list_);

    const auto& body = rider_draw_list_.player_limbs;
    const auto& grips = rider_draw_list_.player_grips;
    // Keep the previous GPU stream alive through the velocity draw. Only stock
    // builders have a stable emission order, and a change in topology breaks it.
    auto* current_player=&player_mesh_;
#ifdef FORZERO_FSR31
    stable_body=(use31 || generate) && !rider_draw_list_.draw_grips &&
        !rider_draw_list_.player_hidden && !body.indices.empty() &&
        !(rider_skin_ && (rider_draw_list_.player_is_trail ? rider_skin_->trail : rider_skin_->bike));
    track_shadow=(use31 || generate) && shadow_velocity_.get() && !first_person_ &&
        !rider_draw_list_.player_hidden && !rider.airtime && wp.sun[1]>.35f && wp.daylight>.5f && wp.wetness<.1f;
    if (stable_body && !alternate_submitted_) current_player=&alternate_player_;
    if (stable_body && reuse31 && previous_body_size_==body.vertices.size() &&
        previous_body_indices_==body.indices)
        previous_body=(alternate_submitted_ ? alternate_player_ : player_mesh_).vertices();
#endif
    gpu::DynamicWrite player{current_player,bytes(body.vertices),bytes(body.indices)};
    if (rider_draw_list_.draw_grips) {
        player.extra_vertices=bytes(grips.vertices);
        player.extra_indices=bytes(grips.indices);
    }
    if (!player.indices.empty() || !player.extra_indices.empty()) {
        queue_dynamic(player);
        if (per_stage) stats.limbs_upload_ms = flush_dynamic();
    }

    for (std::size_t i=0; i<rider_draw_list_.street_count; ++i) {
        const auto& mesh = rider_draw_list_.street_limbs.at(i);
        if (!mesh.vertices.empty() && !mesh.indices.empty())
            queue_dynamic({&peer_meshes_[i],bytes(mesh.vertices),bytes(mesh.indices)});
    }
    if (per_stage) stats.limbs_upload_ms += flush_dynamic();

    const auto& ghost = rider_draw_list_.ghost_limbs;
    if (rider_draw_list_.ghost_visible && !ghost.vertices.empty() && !ghost.indices.empty()) {
        queue_dynamic({&ghost_mesh_,bytes(ghost.vertices),bytes(ghost.indices)});
        if (per_stage) flush_dynamic();
    }

    struct ResolvedRiderDraw {
        SDL_GPUBuffer* vb = nullptr;
        SDL_GPUBuffer* ib = nullptr;
        std::uint32_t index_count = 0;
        bool back_cull = false;
    };
    auto resolve_rider_draw = [&](const RiderDrawItem& item) -> ResolvedRiderDraw {
        if (item.dynamic_slot != RiderDynamicSlot::None) {
            switch (item.dynamic_slot) {
                case RiderDynamicSlot::PlayerLimbs:
                    return {current_player->vertices(), current_player->indices(), static_cast<std::uint32_t>(body.indices.size()), false};
                case RiderDynamicSlot::GhostLimbs:
                    return {ghost_mesh_.vertices(), ghost_mesh_.indices(), static_cast<std::uint32_t>(ghost.indices.size()), false};
                case RiderDynamicSlot::StreetPeer0:
                case RiderDynamicSlot::StreetPeer1:
                case RiderDynamicSlot::StreetPeer2: {
                    const auto i=unsigned(item.dynamic_slot)-unsigned(RiderDynamicSlot::StreetPeer0);
                    return {peer_meshes_[i].vertices(), peer_meshes_[i].indices(),
                            static_cast<std::uint32_t>(rider_draw_list_.street_limbs[i].indices.size()), false};
                }
                default:
                    return {};
            }
        }
        if (!item.part_name) return {};
        const auto& bank = [&]() -> const std::unordered_map<std::string, GpuSubmesh>& {
            switch (item.bank) {
                case RiderMeshBank::PlayerBike: return player_bike_;
                case RiderMeshBank::StockTrail: return trail_meshes_;
                case RiderMeshBank::PlayerTrail: return player_trail_;
                case RiderMeshBank::StockBike:
                default: return bike_meshes_;
            }
        }();
        const auto it = bank.find(item.part_name);
        if (it == bank.end()) return {};
        return {it->second.vertex_buffer, it->second.index_buffer, it->second.index_count,
                item.use_mesh_cull && it->second.back_cull};
    };

    const FrustumPlanes cam_frustum = extract_frustum_planes_zo(input.cam->vp);
    // Route gates upload
    std::vector<float> gv;
    std::vector<std::uint32_t> gi;
    std::uint32_t gate_idx_count = 0;
    // An explicitly guided road uses direction arrows without race arches.
    if ((gates && !gates->empty()) || !arrows.empty()) {
        visible_gates_.clear();
        const int count = gates ? static_cast<int>(gates->size()) : 0;
        int first=workshop_mode?0:std::max(0,active_gate_index);
        if(first>0 && first<=count) {
            // Timing advances at the rider. A trailing camera still needs
            // to pass under that arch, now without its target highlight.
            const auto& last=(*gates)[first-1];
            auto ahead=[&](Vec3 p) {
                return (p.x-last.pos.x)*last.forward.x+(p.z-last.pos.z)*last.forward.z;
            };
            const double lateral=(rider.position.x-last.pos.x)*last.side.x+
                                 (rider.position.z-last.pos.z)*last.side.z;
            if(ahead(cam.eye)<0 && ahead(rider.position)>=-.25 && std::abs(lateral)<last.half_width+1. &&
               std::abs(rider.position.y-last.pos.y-last.rise)<3.) --first;
        }
        for (int i=first; i<count; ++i) {
            const auto& gate = (*gates)[i];
            const auto p = gate.pos;
            // A shared start/finish must not blend two arches at the same position.
            if (!workshop_mode && active_gate_index == 0 && i == count - 1 &&
                std::hypot(p.x - gates->front().pos.x, p.z - gates->front().pos.z) < .001) continue;
            const double r = gate.half_width + .5;
            const double dy = std::max(std::abs(gate.left_dy), std::abs(gate.right_dy)) * 1.2;
            if (!aabb_intersects_frustum(cam_frustum, {p.x-r, p.y+gate.rise-dy-1, p.z-r},
                                         {p.x+r, p.y+gate.rise+dy+6, p.z+r})) continue;
            // Later laps reuse the same physical arches. Keep the first visible occurrence.
            if (!workshop_mode && std::any_of(visible_gates_.begin(),visible_gates_.end(),[&](const GateDraw& entry){
                const auto q=entry.gate.pos;
                return std::abs(q.x-p.x)<.001 && std::abs(q.z-p.z)<.001 &&
                       std::abs(q.y+entry.gate.rise-p.y-gate.rise)<.001;
            })) continue;
            visible_gates_.push_back({gate,i==0 || i==count-1,i==active_gate_index,workshop_mode,i==count-1});
        }
        if (visible_gates_==uploaded_gates_ && arrows==uploaded_arrows_) {
            gate_idx_count=gate_uploaded_indices_;
            stats.gates_reused=gate_idx_count>0;
        } else if (!visible_gates_.empty() || !arrows.empty()) {
            for(const auto& arrow:arrows) append_road_arrow(arrow,gv,gi);
            for(const auto& g:visible_gates_)
                append_gate_mesh(g.gate,g.terminal,g.active,g.workshop,gv,gi,g.finish);
            gate_idx_count = static_cast<std::uint32_t>(gi.size());
            stats.gate_bytes=static_cast<std::uint32_t>(bytes(gv).size()+bytes(gi).size());
            queue_dynamic({&gate_mesh_,bytes(gv),bytes(gi)});
            if (per_stage) flush_dynamic();
            uploaded_gates_=visible_gates_;
            uploaded_arrows_=arrows;
            gate_uploaded_indices_=gate_idx_count;
        }
    }

    // Tire tracks, tire particles, wake lines upload
    std::uint32_t track_count = 0;
    std::uint32_t particle_count = 0;
    bool draw_wake = false;
    if (tire_effects != nullptr) {
        if (tire_effects->has_marks()) {
            track_count = static_cast<std::uint32_t>(tire_effects->mark_count());
            queue_dynamic({&track_mesh_,std::as_bytes(std::span{tire_effects->marks()}.first(track_count))});
            if (per_stage) flush_dynamic();
        }
        const auto& pts = tire_effects->active_particles();
        if (!pts.empty()) {
            particle_count = static_cast<std::uint32_t>(pts.size());
            queue_dynamic({&particle_mesh_,bytes(pts)});
            if (per_stage) flush_dynamic();
        }
    }
    float wverts[30];
    if (wake != nullptr && wake->active) {
        const double dx = wake->front.x - wake->rear.x;
        const double dz = wake->front.z - wake->rear.z;
        const double len = std::max(0.01, std::hypot(dx, dz));
        int k = 0;
        for (int lane = -2; lane <= 2; ++lane) {
            const double ph = std::fmod(time_sec * 1.7 + static_cast<double>(lane + 2) * 0.19, 1.0);
            const double ts[2] = {ph * 0.76, ph * 0.76 + 0.21};
            for (double t : ts) {
                const double spread = static_cast<double>(lane) * mix(0.21, 0.11, t);
                wverts[k++] = static_cast<float>(mix(wake->rear.x, wake->front.x, t) - dz / len * spread);
                wverts[k++] = static_cast<float>(mix(wake->rear.y, wake->front.y, t) + 0.05 * std::abs(lane));
                wverts[k++] = static_cast<float>(mix(wake->rear.z, wake->front.z, t) + dx / len * spread);
            }
        }
        queue_dynamic({&wake_mesh_,bytes(wverts)});
        if (per_stage) flush_dynamic();
        draw_wake = true;
    }

    // Shadow & camera frusta
    const double cam_fwd_len = std::max(std::hypot(cam.back.x, cam.back.z), 1e-6);
    const double cam_fwd_x = -cam.back.x / cam_fwd_len;
    const double cam_fwd_z = -cam.back.z / cam_fwd_len;
    const Vec3 far_center{rider.position.x + cam_fwd_x * 42.0, rider.position.y, rider.position.z + cam_fwd_z * 42.0};
    const Vec3 near_center{rider.position.x + cam_fwd_x * 7.0, rider.position.y + 0.5, rider.position.z + cam_fwd_z * 7.0};

    const gpu::FarShadowRequest far_request{
        far_center.x, far_center.z, 10.0, static_cast<std::uint64_t>(weather), shadow_cache_enabled_, relight};
    const bool refresh_far_shadow = shadows_.needs_far_update(far_request);
    const bool resume_far = shadows_.can_resume_far(far_request);
    const Mat4 far_light_vp = refresh_far_shadow && !resume_far
        ? compute_light_vp(far_center, wp.sun, 145.0, 320.0, 720.0, budget_.far_shadow)
        : cached_far_light_vp_;
    const Mat4 near_light_vp = compute_light_vp(near_center, wp.sun, 22.0, 260.0, 353.0, budget_.near_shadow);

    const auto far_light_frustum = refresh_far_shadow ? extract_frustum_planes_zo(far_light_vp) : FrustumPlanes{};
    const FrustumPlanes near_light_frustum = extract_frustum_planes_zo(near_light_vp);

    // Check indirect lighting-field & radiance-volume refresh conditions
    constexpr float kFieldRecenterMeters=52.f;
    constexpr int kHeightSnap=RadianceGrid::kHeightSnap;
    const bool need_canopy = !light_field_.valid() ||
        std::abs(canopy_domain_[0] - static_cast<float>(cam.eye.x)) > kFieldRecenterMeters ||
        std::abs(canopy_domain_[2] - static_cast<float>(cam.eye.z)) > kFieldRecenterMeters ||
        std::abs((canopy_domain_[1] - 16.0f) - static_cast<float>(cam.eye.y)) > 40.0f;
    stats.field_refresh=need_canopy;
    stats.shadow_refresh=refresh_far_shadow;
    if (need_canopy) {
        canopy_domain_[0] = static_cast<float>(std::round(cam.eye.x / 64.0) * 64.0);
        canopy_domain_[1] = static_cast<float>(std::round(cam.eye.y / 64.0) * 64.0 + 16.0);
        canopy_domain_[2] = static_cast<float>(std::round(cam.eye.z / 64.0) * 64.0);
        canopy_domain_[3] = 1.0f / 256.0f;
    }
    const int want_rx = static_cast<int>(std::lround(canopy_domain_[0])) - (RadianceGrid::kWidth * RadianceGrid::kCell) / 2;
    const int want_rz = static_cast<int>(std::lround(canopy_domain_[2])) - (RadianceGrid::kWidth * RadianceGrid::kCell) / 2;
    const int want_ry = static_cast<int>(std::lround(cam.eye.y / kHeightSnap) * kHeightSnap) - (RadianceGrid::kSlices * RadianceGrid::kCell) / 2;
    const gpu::FieldRequest field_request{map_generation_,static_cast<std::uint64_t>(weather),
        {want_rx,want_ry,want_rz},need_canopy,relight,budget_.volume && radiance_grid_.valid(),
        transfer_active() ? transfer_tex_ : nullptr};
    const auto update_field=light_field_.plan(field_request);

    // Cull roadside props for main, far_shadow, near_shadow, and canopy field
    // Commands refer only to GPU offsets. Retain the CPU capacity until a
    // successful map replacement, but recompute every pass's visibility.
    auto& [prop_upload,prop_main_spans,prop_far_sh_spans,prop_near_sh_spans,prop_field_spans]=prop_scratch_;
    prop_upload.clear();
    prop_main_spans.clear();
    prop_far_sh_spans.clear();
    prop_near_sh_spans.clear();
    prop_field_spans.clear();
    const auto capacities=[&] {
        return std::array{prop_upload.capacity(),prop_main_spans.capacity(),prop_far_sh_spans.capacity(),
                          prop_near_sh_spans.capacity(),prop_field_spans.capacity()};
    };
    const auto prior_capacity=capacities();
    // FORZERO-6 display-resolution.js standard, with full placement density.
    const float kPropFadeEnd = budget_.fade_end;
    const float kPropFadeStart = choice_.motion_filter ?
        std::max(0.f,budget_.fade_start-.35f*(kPropFadeEnd-budget_.fade_start)) : budget_.fade_start;
    if (!prop_protos_.empty()) {
        constexpr double kStreetEnd = 434.0;
        constexpr double kCanopyBeginSq = 324.0 * 324.0;
        constexpr double kCanopyEndSq = 412.0 * 412.0;
        // The near tree layout has an unused phase channel. Evaluate the
        // breeze per tree rather than per vertex, tapering before the LOD blend.
        auto crown_instance = [&](PropInstanceData inst, double distance_sq) {
            inst.flag=3.f;
            inst.phase=0.f;
            if (distance_sq<110.*110.) {
                const double fade=std::clamp((110.*110.-distance_sq)/(110.*110.-55.*55.),0.,1.);
                const double phase=inst.x*.18+inst.z*.12+inst.yaw;
                inst.phase=float(fade*(.72*std::sin(1.32*time_sec+phase)+.28*std::sin(2.45*time_sec-phase)));
            }
            return inst;
        };
        for (std::size_t pi = 0; pi < prop_protos_.size(); ++pi) {
            const auto& proto = prop_protos_[pi];
            // Main pass (near)
            std::uint32_t first = static_cast<std::uint32_t>(prop_upload.size());
            std::uint32_t kept = 0;
            for (const auto& inst : proto.instances) {
                const double dx = inst.x - cam.eye.x;
                const double dz = inst.z - cam.eye.z;
                const double d2 = dx * dx + dz * dz;
                if (inst.flag <= 1.0f || inst.flag == 2.0f) {
                    const double reach = (inst.flag == 2.0f ? kStreetEnd : kPropFadeEnd) + proto.radius * inst.scale;
                    if (d2 > reach * reach) continue;
                }
                if (proto.is_avenue && d2 >= kCanopyEndSq) continue;
                if (!prop_intersects_frustum(cam_frustum, inst, proto.radius, proto.bottom, proto.top)) continue;
                prop_upload.push_back(proto.is_avenue ? crown_instance(inst,d2) : inst);
                ++kept;
            }
            if (kept > 0) {
                prop_main_spans.push_back({pi, false, first, kept});
                stats.prop_instances_drawn += kept;
            }
            // Main pass (far canopy envelope for Wuhan avenue trees)
            if (proto.is_avenue && proto.far_vb && proto.far_ib) {
                first = static_cast<std::uint32_t>(prop_upload.size());
                kept = 0;
                for (const auto& inst : proto.instances) {
                    const double dx = inst.x - cam.eye.x;
                    const double dz = inst.z - cam.eye.z;
                    if (dx * dx + dz * dz <= kCanopyBeginSq) continue;
                    if (!prop_intersects_frustum(cam_frustum, inst, proto.radius + 1.0f, proto.bottom, proto.top + 1.0f)) continue;
                    PropInstanceData out = inst;
                    out.flag = 4.0f;
                    prop_upload.push_back(out);
                    ++kept;
                }
                if (kept > 0) {
                    prop_main_spans.push_back({pi, true, first, kept});
                    stats.prop_instances_drawn += kept;
                }
            }
            if (proto.casts_shadow && refresh_far_shadow) {
                first = static_cast<std::uint32_t>(prop_upload.size());
                kept = 0;
                for (const auto& inst : proto.instances) {
                    if (inst.flag <= 1.0f) continue; // Only street furniture and city silhouettes cast far shadows.
                    if (!prop_intersects_frustum(far_light_frustum, inst, proto.radius, proto.bottom, proto.top)) continue;
                    prop_upload.push_back(inst);
                    ++kept;
                }
                if (kept > 0) prop_far_sh_spans.push_back({pi, false, first, kept});
            }
            if (proto.casts_shadow) {
                first = static_cast<std::uint32_t>(prop_upload.size());
                kept = 0;
                for (const auto& inst : proto.instances) {
                    if (!prop_intersects_frustum(near_light_frustum, inst, proto.radius, proto.bottom, proto.top)) continue;
                    if (proto.is_avenue) {
                        const double dx=inst.x-cam.eye.x, dz=inst.z-cam.eye.z;
                        prop_upload.push_back(crown_instance(inst,dx*dx+dz*dz));
                    } else prop_upload.push_back(inst);
                    ++kept;
                }
                if (kept > 0) prop_near_sh_spans.push_back({pi, false, first, kept});
            }
            if (proto.casts_shadow && need_canopy) {
                first = static_cast<std::uint32_t>(prop_upload.size());
                kept = 0;
                for (const auto& inst : proto.instances) {
                    if (std::abs(inst.x - canopy_domain_[0]) > 140.0f || std::abs(inst.z - canopy_domain_[2]) > 140.0f) continue;
                    prop_upload.push_back(inst);
                    ++kept;
                }
                if (kept > 0) prop_field_spans.push_back({pi, false, first, kept});
            }
        }
        if (!prop_upload.empty()) queue_dynamic({&prop_instances_,bytes(prop_upload)});
    }
    flush_dynamic();
    auto* prop_inst_vb_ = prop_instances_.vertices();
    auto* gate_vb_ = gate_mesh_.vertices();
    auto* gate_ib_ = gate_mesh_.indices();
    auto* limb_vb_ = current_player->vertices();
    auto* limb_ib_ = current_player->indices();
    auto* track_vb_ = track_mesh_.vertices();
    auto* particle_vb_ = particle_mesh_.vertices();
    auto* wake_vb_ = wake_mesh_.vertices();

    const auto current_capacity=capacities();
    for (std::size_t i=0;i<current_capacity.size();++i)
        stats.prop_grown_buffers+=(current_capacity[i]>prior_capacity[i]);

    const Mat4 ident = mat4_identity();
    const bool draw_external = (external && external->visible && !external_meshes_.empty());
    const Mat4 ext_model = draw_external ? mat4_placement(external->position, 0.0, external->yaw, 0.0) : ident;

    // -------------------------------------------------------------------------
    // Pass 0: Indirect Lighting Field (canopy + floor + irradiance) & Radiance Volume
    // -------------------------------------------------------------------------
    if (update_field.gather || update_field.inject) {
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(&SDL_CancelGPUCommandBuffer)> staged(
            per_stage ? SDL_AcquireGPUCommandBuffer(device_) : nullptr,SDL_CancelGPUCommandBuffer);
        SDL_GPUCommandBuffer* c = per_stage ? staged.get() : cmd;
        auto draw_field=[&](SDL_GPURenderPass* cp,bool canopy) {
            // The field is an orthographic XZ projection. Y is clamped by
            // field_depth.vert, so neither camera nor height culling is safe.
            const double half_span=.5/canopy_domain_[3];
            auto intersects=[&](Vec3 lo,Vec3 hi) {
                return lo.x<=canopy_domain_[0]+half_span && hi.x>=canopy_domain_[0]-half_span &&
                       lo.z<=canopy_domain_[2]+half_span && hi.z>=canopy_domain_[2]-half_span;
            };
            auto field=[&](SDL_GPURenderPass* pass,const GpuSubmesh& mesh) {
                if(!intersects(mesh.aabb_min,mesh.aabb_max)) return;
                SDL_BindGPUGraphicsPipeline(pass,mesh.attributes?map_field_pipeline_:field_depth_pipeline_);
                if(mesh.attributes) SDL_BindGPUVertexStorageBuffers(pass,0,&mesh.attributes,1);
                bind_mesh_indices(pass,mesh);
                gpu::IndexedRuns runs{DrawIndexed{pass,stats.field_draws,stats.field_tris}};
                if(mesh.chunks.empty()) runs.append(0,mesh.index_count);
                // The original pass submitted both the base triangles and
                // the appended proxy geometry, in this order.
                for(const auto& ch:mesh.chunks)
                    if(intersects(ch.aabb_min,ch.aabb_max)) runs.append(ch.first_index,ch.index_count,ch.base_vertex);
                for(const auto& ch:mesh.chunks)
                    if(ch.far_index_count && intersects(ch.aabb_min,ch.aabb_max))
                        runs.append(ch.far_first_index,ch.far_index_count,ch.base_vertex);
                runs.flush();
            };
            SDL_PushGPUVertexUniformData(c, 0, canopy_domain_, sizeof(canopy_domain_));
            if (!canopy) {
                for (const auto& m : static_meshes_) {
                    if (m.material_id != 1u && m.material_id != 2u && m.material_id != 4u && m.material_id != 10u) continue;
                    field(cp,m);
                }
                return;
            }
            for (const auto& m : static_meshes_) {
                if (m.material_id != 0u && m.material_id != 3u) continue;
                field(cp,m);
            }
            if (!prop_field_spans.empty() && prop_inst_vb_) {
                SDL_BindGPUGraphicsPipeline(cp, prop_field_depth_pipeline_);
                SDL_PushGPUVertexUniformData(c, 0, canopy_domain_, sizeof(canopy_domain_));
                for (const auto& sp : prop_field_spans) {
                    const auto& pr = prop_protos_[sp.proto_idx];
                    SDL_GPUBufferBinding vbbs[2] = {{pr.vb, 0}, {prop_inst_vb_, 0}};
                    SDL_GPUBufferBinding ibb{pr.ib, 0};
                    SDL_BindGPUVertexBuffers(cp, 0, vbbs, 2);
                    SDL_BindGPUIndexBuffer(cp, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
                    SDL_DrawGPUIndexedPrimitives(cp, pr.index_count, sp.count, 0, 0, sp.first_instance);
                }
            }
        };
        FieldGatherUBO fg{};
        RadInjectUBO ru{};
        for (int i=0;i<3;++i) {
            fg.sun[i]=ru.sun[i]=wp.sun[i];
            fg.key[i]=ru.key[i]=wp.sun_color[i];
            fg.sky[i]=ru.sky[i]=wp.fill_high[i];
        }
        ru.params[0]=canopy_domain_[1]-static_cast<float>(want_ry);
        ru.params[1]=std::max(wp.headlight,0.34f*wp.wetness);
        ru.params[2]=std::max(wp.headlight,0.88f*wp.wetness);
        const gpu::FieldBindings bindings{linear_sampler_,nearest_sampler_,field_gather_pipeline_,
            rad_inject_pipeline_,rad_transfer_pipeline_,{&fg,sizeof(fg)},{&ru,sizeof(ru)},
            rad_cached_pipeline_};
        auto grid=[&](std::uint8_t* data) { radiance_grid_.extract(want_rx,want_ry,want_rz,data); };
        auto visibility=[&](std::uint8_t* data) { transfer_->extract(want_rx,want_ry,want_rz,data); };
        if (!light_field_.record(c,field_request,bindings,{std::ref(draw_field),std::ref(grid),std::ref(visibility)})) {
            SDL_Log("Transfer visibility staging unavailable");
            transfer_resource_failed_=true;
            SDL_ReleaseGPUTexture(device_,transfer_tex_);
            transfer_tex_=nullptr;
            transfer_.reset();
        } else if (update_field.upload && field_request.visibility) {
            transfer_bytes=kRadEdge*kRadEdge*4u;
        }
        if (per_stage) stats.indirect_ms = submit_and_wait_ms(staged.release());
    }

    // Local Lights (exact FORZERO-6 local-lights.js)
    GlowUBO glow{};
    std::memcpy(glow.vp, cam.vp.m.data(), sizeof(glow.vp));
    glow.eye[0] = static_cast<float>(cam.eye.x); glow.eye[1] = static_cast<float>(cam.eye.y); glow.eye[2] = static_cast<float>(cam.eye.z);
    glow.right[0] = static_cast<float>(cam.right.x); glow.right[1] = static_cast<float>(cam.right.y); glow.right[2] = static_cast<float>(cam.right.z);
    glow.up[0] = static_cast<float>(cam.up.x); glow.up[1] = static_cast<float>(cam.up.y); glow.up[2] = static_cast<float>(cam.up.z);

    int street_count = 0, glow_count = 0;
    float bounds_min_x = 1e9f, bounds_min_z = 1e9f, bounds_max_x = -1e9f, bounds_max_z = -1e9f;
    if (wp.lamp_level > 0.001f && !lamp_sites_.empty()) {
        constexpr double kLampRange = 13.5; // radius 9.5 + transition 4.0
        constexpr double kLampRangeSq = kLampRange * kLampRange;
        struct NearLamp { Vec3 pos; double d2; };
        // Keep the same full sort (including equal-distance ties). Only dense
        // clusters need heap storage; ordinary night rides use the stack.
        std::array<NearLamp,16> local;
        std::size_t used=0;
        std::vector<NearLamp> overflow;
        for (const auto& s : lamp_sites_) {
            const double dx = s.x - rider.position.x;
            const double dz = s.z - rider.position.z;
            const double d2 = dx * dx + dz * dz;
            if (!(d2 < kLampRangeSq)) continue;
            if (used<local.size()) local[used++]={s,d2};
            else {
                if (overflow.empty()) overflow.assign(local.begin(),local.end());
                overflow.push_back({s,d2});
            }
        }
        auto near_lamps=overflow.empty() ? std::span<NearLamp>(local.data(),used) : std::span<NearLamp>(overflow);
        std::sort(near_lamps.begin(), near_lamps.end(), [](const NearLamp& a, const NearLamp& b) { return a.d2 < b.d2; });
        street_count = std::min(4, static_cast<int>(near_lamps.size()));
        for (int i = 0; i < street_count; ++i) {
            const auto& nl = near_lamps[static_cast<std::size_t>(i)];
            const float strength = static_cast<float>(clamp((kLampRange - std::sqrt(nl.d2)) / 4.0, 0.0, 1.0)) * wp.lamp_level;
            glow.light_site[i][0] = static_cast<float>(nl.pos.x);
            glow.light_site[i][1] = static_cast<float>(nl.pos.y);
            glow.light_site[i][2] = static_cast<float>(nl.pos.z);
            glow.light_rgb[i][0] = 1.38f * strength;
            glow.light_rgb[i][1] = 0.76f * strength;
            glow.light_rgb[i][2] = 0.33f * strength;
            glow.light_lens[i][3] = 0.14f;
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
    const float brake_k = static_cast<float>(clamp(std::max(rider.brake, rider.brake_deceleration / 6.0), 0.0, 1.0));
    if (wp.lamp_level > 0.01f && glow_count < 6) {
        const Vec3 front_lamp = rider_draw_list_.front_lamp_world;
        glow.light_site[glow_count][0] = static_cast<float>(front_lamp.x);
        glow.light_site[glow_count][1] = static_cast<float>(front_lamp.y);
        glow.light_site[glow_count][2] = static_cast<float>(front_lamp.z);
        glow.light_rgb[glow_count][0] = 3.1f * wp.lamp_level;
        glow.light_rgb[glow_count][1] = 2.9f * wp.lamp_level;
        glow.light_rgb[glow_count][2] = 2.35f * wp.lamp_level;
        glow.light_lens[glow_count][0] = static_cast<float>(fwd_dir.x);
        glow.light_lens[glow_count][2] = static_cast<float>(fwd_dir.z);
        glow.light_lens[glow_count][3] = 0.072f;
        ++glow_count;
    }
    // Keep the brake cue on the lens, below the old HDR bloom peak.
    // Blend linearly so small changes in deceleration do not amplify the glow.
    const float rear_strength = .38f * wp.lamp_level + .58f * brake_k;
    if (rear_strength > 0.01f && glow_count < 6) {
        const Vec3 rear_lamp = rider_draw_list_.rear_lamp_world;
        glow.light_site[glow_count][0] = static_cast<float>(rear_lamp.x);
        glow.light_site[glow_count][1] = static_cast<float>(rear_lamp.y);
        glow.light_site[glow_count][2] = static_cast<float>(rear_lamp.z);
        glow.light_rgb[glow_count][0] = rear_strength;
        glow.light_rgb[glow_count][1] = .048f * rear_strength;
        glow.light_rgb[glow_count][2] = .025f * rear_strength;
        glow.light_lens[glow_count][0] = static_cast<float>(-fwd_dir.x);
        glow.light_lens[glow_count][2] = static_cast<float>(-fwd_dir.z);
        glow.light_lens[glow_count][3] = 0.036f;
        ++glow_count;
    }

    struct MirrorView {
        FrustumPlanes frustum;
        gpu::ReflectionClip clip;
    };
    // world.frag clips the mirror 7 mm above the plane. Keep crossing
    // geometry on that path, including 16 mm bob, 9 mm sway and roundoff.
    constexpr double mirror_height_margin = .05;
    auto draw_mirror_indices = [&](SDL_GPURenderPass* pass, const GpuSubmesh& m, const MirrorView& mirror,
                                    bool allow_lod, double max_dist_sq,
                                    std::uint32_t& draw_calls, std::uint32_t& tris, auto bind) {
        // The range test and LOD decision share the current block's distance.
        const bool limited = max_dist_sq < 1e17;
        double distance_sq = 0;
        auto visible = [&](const auto& part) {
            if (part.aabb_max.y < water_level_ - mirror_height_margin) return false;
            if (limited || allow_lod) distance_sq = aabb_horiz_dist_sq(cam.eye,part.aabb_min,part.aabb_max);
            if (limited && distance_sq > max_dist_sq) return false;
            return mirror.clip.intersects(part.aabb_min,part.aabb_max) &&
                   aabb_intersects_frustum(mirror.frustum,part.aabb_min,part.aabb_max);
        };
        if (m.chunks.empty() && limited && !visible(m)) return;
        const auto lod_sq=lod_distance_sq(m);
        auto distant = [&](const MeshChunk&) { return allow_lod && distance_sq > lod_sq; };
        // Reflections often cover only a narrow strip. Avoid material
        // uploads and descriptor changes when all ranges are rejected.
        const auto draw=DrawIndexed{pass,draw_calls,tris};
        bool bound=false;
        gpu::indexed_draws(m.index_count,m.chunks,visible,distant,[&](gpu::IndexedDraw range) {
            if (!bound) {
                bind();
                bind_mesh_indices(pass,m);
                bound=true;
            }
            draw(range);
        },m.groups);
    };

    // -------------------------------------------------------------------------
    // Pass 1: 2-Cascade Directional Shadow Maps (Far cached + Near per frame)
    // -------------------------------------------------------------------------
    ShadowUBO subo{};
    auto count_casters = [&](const gpu::CasterPass& pass) {
        stats.draw_calls_shadow += pass.stats().calls;
        stats.tris_shadow += pass.stats().triangles;
    };
    enum class Casters { All, Buildings, Remaining };
    auto draw_shadow_static = [&](gpu::CasterPass& pass, const Mat4& vp_mat, const FrustumPlanes& frustum,
                                  const std::vector<PropDrawSpan>& pspans, Casters group=Casters::All) {
        std::memcpy(subo.light_vp, vp_mat.m.data(), sizeof(subo.light_vp));
        std::memcpy(subo.model, ident.m.data(), sizeof(subo.model));
        pass.uniforms(&subo,sizeof(subo));
        for (const auto& m : static_meshes_) {
            if (m.material_id == 4u || m.material_id == 7u) continue;
            if (group!=Casters::All && (m.material_id==0u)!=(group==Casters::Buildings)) continue;
            const auto& pipeline = m.attributes ? map_shadow_pipeline_ : shadow_pipeline_;
            const auto size = m.short_indices ? SDL_GPU_INDEXELEMENTSIZE_16BIT : SDL_GPU_INDEXELEMENTSIZE_32BIT;
            const gpu::SurfaceMesh mesh{m.vertex_buffer,m.index_buffer,size};
            gpu::indexed_draws(m.index_count,m.chunks,
                [&](const auto& ch) { return aabb_intersects_frustum(frustum,ch.aabb_min,ch.aabb_max); },
                [](const MeshChunk&) { return false; },
                [&](gpu::IndexedDraw range) { pass.draw(pipeline,mesh,range); },m.groups);
        }
        if (group==Casters::Buildings || !prop_inst_vb_ || pspans.empty()) return;
        struct PropShadow { std::array<float,16> vp; std::array<float,4> wind; };
        PropShadow props{vp_mat.m,{}};
        if (environment) props.wind={float(environment->wind.x),float(environment->wind.z),0,0};
        pass.uniforms(&props,sizeof(props));
        for (const auto& sp : pspans) {
            const auto& pr = prop_protos_[sp.proto_idx];
            const gpu::SurfaceMesh mesh{pr.vb,pr.ib,SDL_GPU_INDEXELEMENTSIZE_32BIT,nullptr,prop_inst_vb_};
            pass.draw(prop_shadow_pipeline_,mesh,{0,pr.index_count,0},sp.count,sp.first_instance);
        }
    };
    {
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(abandon_output)> shadow_commands(
            per_stage ? SDL_AcquireGPUCommandBuffer(device_) : nullptr,abandon_output);
        SDL_GPUCommandBuffer* c = per_stage ? shadow_commands.get() : cmd;
        auto draw_shadow_dynamic = [&](gpu::CasterPass& pass) {
            // The near light matrix was set by the static pass above.
            auto draw_one = [&](SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count, const Mat4& model) {
                std::memcpy(subo.model, model.m.data(), sizeof(subo.model));
                pass.uniforms(&subo,sizeof(subo));
                pass.draw(shadow_pipeline_,{vb,ib},{0,idx_count,0});
            };
            if (traffic) for (const auto& item:*traffic) {
                if (item.mesh<2 || item.opacity<.5f) continue;
                const auto& m=traffic_meshes_.at(item.mesh);
                if (!traffic_intersects_view(near_light_frustum,item.model,m)) continue;
                draw_one(m.vertex_buffer,m.index_buffer,m.index_count,item.model);
            }
            for (const auto& item : rider_draw_list_.opaque_draws) {
                if (!item.shadow_pass) continue;
                const auto resolved = resolve_rider_draw(item);
                if (resolved.vb && resolved.ib && resolved.index_count > 0) {
                    subo.tyre = item.tyre;
                    draw_one(resolved.vb, resolved.ib, resolved.index_count, item.model);
                }
            }
            subo.tyre = {};
            if (draw_external) {
                for (const auto& m : external_meshes_) draw_one(m.vertex_buffer, m.index_buffer, m.index_count, ext_model);
            }
        };

        try {
            if (refresh_far_shadow) {
                gpu::CasterPass far_pass(c,resume_far ? shadows_.resume_far(c,far_request) :
                                                      shadows_.begin_far(c,far_request));
                draw_shadow_static(far_pass, far_light_vp, far_light_frustum, prop_far_sh_spans,
                                   resume_far ? Casters::Remaining : Casters::All);
                count_casters(far_pass);
                shadows_.end();
                cached_far_light_vp_ = far_light_vp;
            }
            gpu::CasterPass near_pass(c,shadows_.begin_near(c));
            draw_shadow_static(near_pass, near_light_vp, near_light_frustum, prop_near_sh_spans);
            draw_shadow_dynamic(near_pass);
            count_casters(near_pass);
            shadows_.end();
        } catch (...) {
            shadows_.abort();
            throw;
        }
        if (per_stage) stats.shadow_ms = submit_and_wait_ms(shadow_commands.release());
    }

    // Prepare Sky, Vert & Frag UBOs
    const Vec3 front_lamp_world = rider_draw_list_.front_lamp_world;

    SkyUBO sky{};
    sky.forward[0] = static_cast<float>(-cam.back.x); sky.forward[1] = static_cast<float>(-cam.back.y); sky.forward[2] = static_cast<float>(-cam.back.z); sky.forward[3] = 0.0f;
    sky.right[0] = static_cast<float>(cam.right.x); sky.right[1] = static_cast<float>(cam.right.y); sky.right[2] = static_cast<float>(cam.right.z);
    sky.up[0] = static_cast<float>(cam.up.x); sky.up[1] = static_cast<float>(cam.up.y); sky.up[2] = static_cast<float>(cam.up.z);
    sky.sun[0] = wp.sun[0]; sky.sun[1] = wp.sun[1]; sky.sun[2] = wp.sun[2];
    std::memcpy(sky.sky_low, wp.sky_low, 12);
    std::memcpy(sky.sky_high, wp.sky_high, 12);
    std::memcpy(sky.cloud_color, wp.cloud_color, 12);
    std::memcpy(sky.sun_glow, wp.sun_glow, 12);
    sky.params[0] = static_cast<float>(cam.tan_half_fov_x);
    sky.params[1] = static_cast<float>(cam.tan_half_fov_y);
#ifdef FORZERO_FSR31
    if (use31) for (int i=0;i<3;++i) {
        sky.forward[i]-=sky.right[i]*sky.params[0]*(2*jitter.x/target_w_);
        sky.forward[i]+=sky.up[i]*sky.params[1]*(2*jitter.y/target_h_);
    }
#endif
    sky.params[2] = wp.storm;
    sky.params[3] = static_cast<float>(time_sec);
    sky.params2[0] = wp.cloud_alpha;
    sky.params2[1] = wp.noon;
    sky.params2[2] = wp.daylight;
    sky.params2[3] = wp.lamp_level;
    sky.cloud_domain[0] = -4.0f; sky.cloud_domain[1] = -14.0f; sky.cloud_domain[2] = 26.0f; sky.cloud_domain[3] = 35.0f;
    sky.deck=atmosphere.projection;
    sky.observer[0]=float(cam.eye.x); sky.observer[1]=float(cam.eye.y);
    sky.observer[2]=float(cam.eye.z); sky.observer[3]=atmosphere.threshold;

    // Water reflection visibility test
    SDL_Rect refl_scissor{0, 0, static_cast<int>(reflect_w_), static_cast<int>(reflect_h_)};
    const bool water_visible = has_water_ && compute_water_scissor_rect(cam, cam_frustum, water_chunks_, reflect_w_, reflect_h_, refl_scissor);
    const gpu::ReflectionView reflected_view{
        {cam.eye.x,cam.eye.y,cam.eye.z}, {-cam.back.x,-cam.back.y,-cam.back.z},
        time_sec,(std::uint64_t(std::uint32_t(key))<<32) | std::uint32_t(weather)};
    if (water_visible) reflection_plane=water_level_;
    if (water_visible) reflection_.resize(device_,hdr_format_,reflect_w_,reflect_h_);
    const bool refresh_reflection = water_visible && (relight ||
        reflection_.needs_update(reflected_view,{budget_.mirror_interval,0.35,0.9996}));

    FragUBO frag{};
    std::memcpy(frag.vp, cam.vp.m.data(), sizeof(frag.vp));
    frag.eye[0] = static_cast<float>(cam.eye.x); frag.eye[1] = static_cast<float>(cam.eye.y); frag.eye[2] = static_cast<float>(cam.eye.z); frag.eye[3] = static_cast<float>(time_sec);
    frag.sun[0] = wp.sun[0]; frag.sun[1] = wp.sun[1]; frag.sun[2] = wp.sun[2]; frag.sun[3] = wp.daylight;
    frag.sun_color[0] = wp.sun_color[0]; frag.sun_color[1] = wp.sun_color[1]; frag.sun_color[2] = wp.sun_color[2]; frag.sun_color[3] = wp.cloud_shadow;
    frag.fill_low[0] = wp.fill_low[0]; frag.fill_low[1] = wp.fill_low[1]; frag.fill_low[2] = wp.fill_low[2]; frag.fill_low[3] = wp.headlight;
    frag.fill_high[0] = wp.fill_high[0]; frag.fill_high[1] = wp.fill_high[1]; frag.fill_high[2] = wp.fill_high[2]; frag.fill_high[3] = water_level_;
    frag.fog_color[0] = wp.fog[0]; frag.fog_color[1] = wp.fog[1]; frag.fog_color[2] = wp.fog[2]; frag.fog_color[3] = wp.fog_height;
    frag.sun_scatter[0] = wp.sun_scatter[0]; frag.sun_scatter[1] = wp.sun_scatter[1]; frag.sun_scatter[2] = wp.sun_scatter[2]; frag.sun_scatter[3] = 0.0f;
    frag.params[0] = wp.fog_density; frag.params[1] = wp.wetness; frag.params[2] = water_visible ? 2.0f : 0.0f;
    frag.mat_props[2] = choice_.details().shadows==GraphicsMode::Ultra ? 1.f : 0.f; frag.mat_props[3] = 1.0f;
    frag.rider_pos[0] = static_cast<float>(rider.position.x); frag.rider_pos[1] = static_cast<float>(rider.position.y); frag.rider_pos[2] = static_cast<float>(rider.position.z); frag.rider_pos[3] = 1.0f;
    frag.rider_fwd[0] = static_cast<float>(fwd_dir.x); frag.rider_fwd[1] = 0.0f; frag.rider_fwd[2] = static_cast<float>(fwd_dir.z);
    frag.head_pos[0] = static_cast<float>(front_lamp_world.x); frag.head_pos[1] = static_cast<float>(front_lamp_world.y); frag.head_pos[2] = static_cast<float>(front_lamp_world.z);
    frag.screen_size[0] = static_cast<float>(target_w_); frag.screen_size[1] = static_cast<float>(target_h_);
    frag.surface_domain = {cover_origin_x_,cover_origin_z_,cover_inv_size_,0};
    std::memcpy(frag.light_site, glow.light_site, sizeof(frag.light_site));
    std::memcpy(frag.light_rgb, glow.light_rgb, sizeof(frag.light_rgb));
    frag.street_bounds[0] = bounds_min_x; frag.street_bounds[1] = bounds_min_z; frag.street_bounds[2] = bounds_max_x; frag.street_bounds[3] = bounds_max_z;
    frag.light_meta[0] = static_cast<float>(street_count);
    frag.light_meta[1] = environment ? environment->rain : wp.wetness;
    std::memcpy(frag.canopy_domain, canopy_domain_, sizeof(frag.canopy_domain));
    if (!light_field_.valid()) frag.canopy_domain[3] = 0.0f;
    frag.deck=atmosphere.projection;
    frag.air[0]=atmosphere.horizon;
    frag.air[1]=atmosphere.threshold;
    frag.air[2]=atmosphere.shadow;
    frag.air[3]=atmosphere.extinction;
    if (transfer_active()) {
        // A bounded dynamic correction at the receiver avoids voxelising
        // traffic on every frame. Only the diffuse fill is attenuated.
        unsigned count=0;
        auto add_blocker=[&](Vec3 p,float radius) {
            if (count>=std::size(frag.blockers)) return;
            auto& b=frag.blockers[count++];
            b[0]=float(p.x); b[1]=float(p.y); b[2]=float(p.z); b[3]=radius;
        };
        if (!rider_draw_list_.player_hidden && !rider.airtime) add_blocker(rider.position,.7f);
        if (traffic) for (const auto& item:*traffic) {
            if (count==std::size(frag.blockers)) break;
            const auto& m=traffic_meshes_.at(item.mesh);
            const auto& lo=m.aabb_min;
            const auto& hi=m.aabb_max;
            const double radius=.5*std::max(hi.x-lo.x,hi.z-lo.z);
            if (radius<.55 || item.opacity<.5) continue;
            auto center=mat4_transform_point(item.model,{.5*(hi.x+lo.x),lo.y,.5*(hi.z+lo.z)});
            if (std::hypot(center.x-cam.eye.x,center.z-cam.eye.z)<24)
                add_blocker(center,float(std::min(2.5,radius)));
        }
        frag.light_meta[2]=float(count);
    }
    auto select_material=[&](FragUBO& target,unsigned id) {
        target.params[3]=float(id);
        if (choice_.surface_response)
            target.surface=lighting::response(material_kind(id),wp.wetness);
    };
    if (choice_.surface_response) {
        frag.leaves=lighting::response(lighting::Material::Foliage,wp.wetness);
        const auto& pose=rider_draw_list_;
        const auto& rig=pose.player_is_trail ? rider_layout_.trail : rider_layout_.bike;
        const auto& ground=rider.terrain_contact;
        auto contact=[&](Vec3 hub,float (&slot)[4],bool supported,double lift,double gap) {
            const auto p=mat4_transform_point(pose.player_root,hub);
            slot[0]=float(p.x); slot[1]=float(p.y-rig.tyre_radius); slot[2]=float(p.z);
            slot[3]=lighting::wheel_shadow(!pose.player_hidden && !rider.airtime && supported,lift,gap);
        };
        const auto front=mat4_transform_point(pose.player_fork,
            {rig.front.x-rig.pivot.x,rig.front.y-rig.pivot.y,rig.front.z-rig.pivot.z});
        contact(front,frag.front_contact,!rider.has_terrain_contact || ground.front,rider.front_lift,ground.front_gap);
        contact(rig.rear,frag.rear_contact,!rider.has_terrain_contact || ground.rear,rider.rear_lift,ground.rear_gap);
        frag.rider_pos[3]=std::max(frag.rear_contact[3],frag.front_contact[3]);
    }

    VertUBO vubo{};
    std::memcpy(vubo.vp, cam.vp.m.data(), sizeof(vubo.vp));
    std::memcpy(vubo.far_light_vp, far_light_vp.m.data(), sizeof(vubo.far_light_vp));
    std::memcpy(vubo.near_light_vp, near_light_vp.m.data(), sizeof(vubo.near_light_vp));
    vubo.vert_params[0] = static_cast<float>(time_sec);
    vubo.vert_params[1] = 0.0f;
    vubo.vert_params[2] = kPropFadeStart;
    vubo.vert_params[3] = kPropFadeEnd;
    vubo.grid[0] = static_cast<float>(want_rx);
    vubo.grid[1] = static_cast<float>(want_ry);
    vubo.grid[2] = static_cast<float>(want_rz);
    vubo.grid[3] = light_field_.volume_valid() ? 1.0f : 0.0f;
    if (light_field_.volume_valid() && transfer_active()) {
        // Largest camera-centred box contained in every valid snapped grid.
        // Height snaps independently of the canopy's vertical reference.
        constexpr float horizontal=RadianceGrid::kWidth*.5f-kFieldRecenterMeters/RadianceGrid::kCell;
        constexpr float vertical=RadianceGrid::kSlices*.5f-.5f*kHeightSnap/RadianceGrid::kCell;
        static_assert(horizontal>3.f && vertical>3.f);
        vubo.wind[2]=frag.screen_size[2]=horizontal;
        vubo.wind[3]=frag.screen_size[3]=vertical;
    }
    if(environment) {
        vubo.wind[0]=float(environment->wind.x);
        vubo.wind[1]=float(environment->wind.z);
        if (choice_.sky_lighting) {
            frag.rider_fwd[3]=vubo.wind[0];
            frag.head_pos[3]=vubo.wind[1];
            frag.light_meta[3]=float(environment->mist);
        }
    }
    vubo.eye[0] = static_cast<float>(cam.eye.x); vubo.eye[1] = static_cast<float>(cam.eye.y); vubo.eye[2] = static_cast<float>(cam.eye.z);

    SDL_GPUTexture* active_cover_tex = ground_cover_tex_ ? ground_cover_tex_ : default_cover_tex_;
    SDL_GPUTexture* active_canopy = light_field_.valid() ? light_field_.canopy() : default_zero_tex_;
    SDL_GPUTexture* active_irr = light_field_.valid() ? light_field_.irradiance() : default_zero_tex_;
    SDL_GPUTexture* active_floor = light_field_.valid() ? light_field_.floor() : default_zero_tex_;
    SDL_GPUTextureSamplerBinding vol_vert_bind{light_field_.volume_valid() ? light_field_.volume() : default_zero_tex_, linear_sampler_};
    SDL_GPUTextureSamplerBinding sky_samp{cloud_density_tex_, linear_sampler_};

    SDL_GPUTextureSamplerBinding world_samplers[10] = {
        {shadows_.far_target(), shadow_cmp_sampler_},
        {shadows_.near_target(), shadow_cmp_sampler_},
        {wet_scene_, linear_sampler_},
        {water_visible ? reflection_.target() : default_cover_tex_, linear_sampler_},
        {ground_noise_tex_, repeat_linear_sampler_},
        {active_cover_tex, linear_sampler_},
        {active_canopy, linear_mip_sampler_},
        {active_irr, linear_sampler_},
        {active_floor, linear_sampler_},
        sky_samp,
    };
    SDL_GPUTextureSamplerBinding reflect_samplers[10] = {
        {shadows_.far_target(), shadow_cmp_sampler_},
        {shadows_.near_target(), shadow_cmp_sampler_},
        {wet_scene_, linear_sampler_},
        {default_cover_tex_, linear_sampler_},
        {ground_noise_tex_, repeat_linear_sampler_},
        {active_cover_tex, linear_sampler_},
        {active_canopy, linear_mip_sampler_},
        {active_irr, linear_sampler_},
        {active_floor, linear_sampler_},
        sky_samp,
    };

    // FORZERO-6 scene-upload.js and webgl-renderer.js use only shadow
    // casters, labels within 275 m, and the unrestricted horizon in water.
    constexpr double mirror_range_sq = 275.0 * 275.0;
    auto draw_signs = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass,
                          VertUBO& vert, FragUBO& surface, const MirrorView* mirror) {
        if (sign_groups_.empty()) return;
        SDL_BindGPUGraphicsPipeline(pass, scene.label_pipeline_);
        SDL_BindGPUVertexSamplers(pass, 0, &vol_vert_bind, 1);
        std::memcpy(vert.model, ident.m.data(), sizeof(vert.model));
        vert.vert_params[1] = 0.0f;
        select_material(surface,11);
        surface.mat_props[0] = 0.55f; surface.mat_props[1] = 0.0f;
        surface.sun_scatter[3] = 0.0f;
        std::fill_n(surface.paint_tint, 4, 0.0f);
        SDL_PushGPUVertexUniformData(c, 0, &vert, sizeof(vert));
        SDL_PushGPUFragmentUniformData(c, 0, &surface, sizeof(surface));
        SDL_GPUTextureSamplerBinding sbs[11];
        std::copy_n(mirror ? reflect_samplers : world_samplers, scene_samplers, sbs);
        for (const auto& sg : sign_groups_) {
            sbs[scene_samplers] = {sg.texture, label_sampler_ ? label_sampler_ : linear_mip_sampler_};
            const auto bind_label=[&] { SDL_BindGPUFragmentSamplers(pass, 0, sbs, scene_samplers+1); };
            if (mirror) {
                const auto before=stats.reflect_tris;
                draw_mirror_indices(pass,sg.mesh,*mirror,false,mirror_range_sq,stats.reflect_draws,stats.reflect_tris,bind_label);
                stats.reflected_sign_faces += (stats.reflect_tris-before) / 2;
                continue;
            }
            // Trim rejected ends without splitting the batch or reordering
            // overlapping labels. Each face owns exactly six indices.
            const auto& faces=sg.mesh.chunks;
            auto visible=[&](const auto& face) {
                return aabb_intersects_frustum(cam_frustum,face.aabb_min,face.aabb_max);
            };
            const auto first=std::find_if(faces.begin(),faces.end(),visible);
            if (first==faces.end()) continue;
            auto last=faces.end()-1;
            while(last!=first && !visible(*last)) --last;
            const auto count=last->first_index+last->index_count-first->first_index;
            bind_label();
            SDL_GPUBufferBinding vbb{sg.mesh.vertex_buffer, 0};
            SDL_GPUBufferBinding ibb{sg.mesh.index_buffer, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
            SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_DrawGPUIndexedPrimitives(pass, count, 1, first->first_index, 0, 0);
            ++stats.draw_calls_main;
            stats.tris_main += count / 3;
            ++stats.sign_draws;
            stats.sign_tris+=count/3;
        }
    };

    // -------------------------------------------------------------------------
    // Pass 1b: Planar Water Reflection Pass (frustum-culled, throttled, scissored)
    // -------------------------------------------------------------------------
    if (water_visible) stats.reflect_executed = true;
    if (refresh_reflection) {
        stats.reflect_refreshed = true;
        // In split diagnostics the output commands have not been acquired
        // yet. Guard this recording separately until submission.
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(abandon_output)> reflection_commands(
            per_stage ? SDL_AcquireGPUCommandBuffer(device_) : nullptr,abandon_output);
        auto* c=per_stage ? reflection_commands.get() : cmd;
        Mat4 refl_mat = mat4_identity();
        refl_mat.m[5] = -1.0f;
        refl_mat.m[13] = 2.0f * water_level_;
        const Mat4 reflected_vp = mat4_multiply(cam.vp, refl_mat);
        // world.vert uses |sway| <= 1.45 and wind weight <= .0148.
        // Allow extra space for that displacement and matrix rounding.
        const double padding=.15+.016*std::hypot(vubo.wind[0],vubo.wind[1]);
        const MirrorView mirror{extract_frustum_planes_zo(reflected_vp),
            {reflected_vp.m,reflect_w_,reflect_h_,refl_scissor,padding}};
        auto* rpass=reflection_.begin(c,reflected_view,refl_scissor,{.15f,.25f,.35f,1.f});

        VertUBO rvubo = vubo;
        std::memcpy(rvubo.vp, reflected_vp.m.data(), sizeof(rvubo.vp));
        std::memcpy(rvubo.model, ident.m.data(), sizeof(rvubo.model));
        FragUBO rfrag = frag;
        std::memcpy(rfrag.vp, reflected_vp.m.data(), sizeof(rfrag.vp));
        rfrag.eye[1] = 2.0f * water_level_ - static_cast<float>(cam.eye.y);
        rfrag.params[2] = 5.0f;
        rfrag.sun_scatter[3] = 0.0f;
        rfrag.light_meta[0] = 0.0f;
        rfrag.screen_size[0] = static_cast<float>(reflect_w_);
        rfrag.screen_size[1] = static_cast<float>(reflect_h_);

        SDL_GPUGraphicsPipeline* mirror_pipeline=nullptr;
        for (const auto& m : static_meshes_) {
            if (m.material_id != 0u && m.material_id != 3u && m.material_id != 7u) continue;
            const auto bind_mirror=[&] {
                auto* want=scene.mirror_[m.attributes ? 1 : 0].get();
                if(mirror_pipeline!=want) {
                    SDL_BindGPUGraphicsPipeline(rpass,want);
                    SDL_BindGPUVertexSamplers(rpass,0,&vol_vert_bind,1);
                    SDL_BindGPUFragmentSamplers(rpass,0,reflect_samplers,scene_samplers);
                    mirror_pipeline=want;
                }
                if(m.attributes) SDL_BindGPUVertexStorageBuffers(rpass,0,&m.attributes,1);
                rvubo.vert_params[1] = (m.material_id == 3u) ? 1.0f : 0.0f;
                select_material(rfrag,m.material_id);
                rfrag.mat_props[0] = m.roughness; rfrag.mat_props[1] = m.metallic;
                rfrag.paint_tint[0] = rfrag.paint_tint[1] = rfrag.paint_tint[2] = rfrag.paint_tint[3] = 0.0f;
                SDL_PushGPUVertexUniformData(c, 0, &rvubo, sizeof(rvubo));
                SDL_PushGPUFragmentUniformData(c, 0, &rfrag, sizeof(rfrag));
            };
            draw_mirror_indices(rpass,m,mirror,true,m.material_id==7u ? 1e18 : mirror_range_sq,
                                stats.reflect_draws,stats.reflect_tris,bind_mirror);
        }
        SkyUBO rsky = sky;
        rsky.observer[1]=rfrag.eye[1];
        rsky.forward[3] = 1.0f;
        SDL_BindGPUGraphicsPipeline(rpass, scene.sky_pipeline_);
        SDL_BindGPUFragmentSamplers(rpass, 0, &sky_samp, 1);
        SDL_PushGPUFragmentUniformData(c, 0, &rsky, sizeof(rsky));
        SDL_DrawGPUPrimitives(rpass, 3, 1, 0, 0);

        draw_signs(c, rpass, rvubo, rfrag, &mirror);
        reflection_.end();
        // Cache the unmirrored camera (including jitter) with the texels it
        // actually rendered. Keep bilinear taps inside the old scissor.
        reflection_camera_vp_ = cam.vp;
        const auto& r = refl_scissor;
        reflection_uv_bounds_ = {(r.x+.5f)/reflect_w_, (r.y+.5f)/reflect_h_,
                                 (r.x+r.w-.5f)/reflect_w_, (r.y+r.h-.5f)/reflect_h_};
        if (per_stage) stats.reflect_ms = submit_and_wait_ms(reflection_commands.release());
    }

    // Depth and colour use the same camera, geometry and LOD, even across
    // the wet-road scene copy. Never reuse this list for another view.
    main_draws_.clear();
    for (const auto& m : static_meshes_) {
        const auto lod_sq=lod_distance_sq(m);
        main_draws_.add(m.index_count,m.chunks,
            [&](const auto& ch) { return aabb_intersects_frustum(cam_frustum,ch.aabb_min,ch.aabb_max); },
            [&](const MeshChunk& ch) { return aabb_horiz_dist_sq(cam.eye,ch.aabb_min,ch.aabb_max) > lod_sq; },m.groups);
    }

    gpu::SurfacePass surface_pass;
    const gpu::SurfaceSamplers depth_samplers{{&vol_vert_bind,1}};
    const gpu::SurfaceSamplers color_samplers{depth_samplers.vertex,{world_samplers,scene_samplers}};
    auto bind_surface = [&](const gpu::SurfacePipeline& pipeline, bool depth_only) {
        if (!surface_pass.bound(pipeline))
            surface_pass.bind(pipeline,depth_only ? depth_samplers : color_samplers);
        if (depth_only) surface_pass.uniforms(&vubo,sizeof(vubo));
        else if (frag.params[3]==4.f && water_visible && !refresh_reflection) {
            // Keep the current projection for wet roads and the cover
            // domain for terrain. Only this water draw uses the cached view.
            FragUBO water = frag;
            water.params[2] = float(2 | 8); // hasReflect | reproject
            std::memcpy(water.vp,reflection_camera_vp_.m.data(),sizeof(water.vp));
            water.surface_domain = reflection_uv_bounds_;
            surface_pass.uniforms(&vubo,sizeof(vubo),&water,sizeof(water));
        } else surface_pass.uniforms(&vubo,sizeof(vubo),&frag,sizeof(frag));
    };
    auto count_surface = [&](gpu::SurfaceDrawStats draws) {
        stats.draw_calls_main += draws.calls;
        stats.tris_main += draws.triangles;
    };
    auto draw_static_submesh = [&](std::size_t index, MaterialVariant variant) {
        const auto draws = main_draws_[index];
        if (draws.empty()) return;
        const auto& m = static_meshes_[index];
        const bool depth_only = variant==MaterialVariant::Depth;
        std::memcpy(vubo.model, ident.m.data(), sizeof(vubo.model));
        vubo.vert_params[1] = (m.material_id == 3u) ? 1.0f : 0.0f;
        if (!depth_only) {
            select_material(frag,m.material_id);
            frag.mat_props[0] = m.roughness; frag.mat_props[1] = m.metallic;
            frag.sun_scatter[3] = variant==MaterialVariant::WetRoad ? 1.f : 0.f;
            frag.paint_tint[0] = frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
        }
        const auto& pipelines=depth_only ? depth_surfaces_ : scene.surfaces_[int(variant)];
        bind_surface(pipelines[m.back_cull?1:0][m.attributes?1:0],depth_only);
        const auto index_size=m.short_indices ? SDL_GPU_INDEXELEMENTSIZE_16BIT : SDL_GPU_INDEXELEMENTSIZE_32BIT;
        count_surface(surface_pass.draw({m.vertex_buffer,m.index_buffer,index_size,m.attributes},draws));
    };

    auto draw_props = [&](bool depth_only) {
        if (prop_main_spans.empty() || !prop_inst_vb_) return;
        std::memcpy(vubo.model, ident.m.data(), sizeof(vubo.model));
        vubo.vert_params[1] = 0.0f;
        if (!depth_only) {
            select_material(frag,0);
            frag.mat_props[0] = 0.65f; frag.mat_props[1] = 0.0f;
            frag.sun_scatter[3] = 0.0f;
            frag.paint_tint[0] = frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
        }
        bind_surface(depth_only ? prop_depth_pipeline_ : scene.prop_visible_pipeline_,depth_only);
        for (const auto& sp : prop_main_spans) {
            const auto& pr = prop_protos_[sp.proto_idx];
            SDL_GPUBuffer* vb = sp.is_far ? pr.far_vb : pr.vb;
            SDL_GPUBuffer* ib = sp.is_far ? pr.far_ib : pr.ib;
            const std::uint32_t ic = sp.is_far ? pr.far_index_count : pr.index_count;
            const gpu::SurfaceMesh mesh{vb,ib,SDL_GPU_INDEXELEMENTSIZE_32BIT,nullptr,prop_inst_vb_};
            count_surface(surface_pass.draw(mesh,gpu::IndexedDraw{0,ic,0},sp.count,sp.first_instance));
        }
    };

    // Reserve depth for overlapping buildings, foliage and props. Other
    // surfaces can shade directly, except wet roads that need the scene copy.
    const bool wet_surface = wp.wetness > .01f;
    auto color_pass=[wet_surface](const GpuSubmesh& m) {
        switch (m.material_id) {
        case 0: return MaterialVariant::Solid;
        case 1: return MaterialVariant::Terrain;
        case 2: return wet_surface ? MaterialVariant::WetRoad : MaterialVariant::Road;
        case 3: return MaterialVariant::Foliage;
        default: return MaterialVariant::Opaque;
        }
    };
    auto draw_depth = [&]() {
        const auto grid_weight=vubo.grid[3];
        vubo.grid[3]=0; // No indirect light sampling in the depth pass.
        draw_props(true);
        for (std::size_t i=0; i<static_meshes_.size(); ++i)
            if (uses_prepass(color_pass(static_meshes_[i]))) draw_static_submesh(i,MaterialVariant::Depth);
        vubo.grid[3]=grid_weight;
    };
    auto draw_surfaces = [&]() {
        for (std::size_t i=0; i<static_meshes_.size(); ++i) {
            auto mode=color_pass(static_meshes_[i]);
            if (mode!=MaterialVariant::WetRoad) draw_static_submesh(i,mode);
        }
    };

    auto draw_puddles = [&]() {
        if (wp.wetness <= .1f || puddle_meshes_.empty()) return;
        surface_pass.bind(puddle_pipeline_);
        PuddleFragUBO pf{};
        pf.eye[0] = static_cast<float>(cam.eye.x); pf.eye[1] = static_cast<float>(cam.eye.y); pf.eye[2] = static_cast<float>(cam.eye.z); pf.eye[3] = static_cast<float>(time_sec);
        pf.sun[0] = wp.sun[0]; pf.sun[1] = wp.sun[1]; pf.sun[2] = wp.sun[2]; pf.sun[3] = frag.light_meta[1];
        pf.fill_low[0] = wp.fill_low[0]; pf.fill_low[1] = wp.fill_low[1]; pf.fill_low[2] = wp.fill_low[2]; pf.fill_low[3] = wp.fog_density;
        pf.fill_high[0] = wp.fill_high[0]; pf.fill_high[1] = wp.fill_high[1]; pf.fill_high[2] = wp.fill_high[2]; pf.fill_high[3] = wp.wetness;
        pf.fog_color[0] = wp.fog[0]; pf.fog_color[1] = wp.fog[1]; pf.fog_color[2] = wp.fog[2]; pf.fog_color[3] = wp.fog_height;
        pf.sun_scatter[0] = wp.sun_scatter[0]; pf.sun_scatter[1] = wp.sun_scatter[1]; pf.sun_scatter[2] = wp.sun_scatter[2];
        pf.sun_scatter[3] = choice_.surface_response ? 1.f : 0.f;
        surface_pass.uniforms(cam.vp.m.data(),sizeof(cam.vp.m),&pf,sizeof(pf));
        for (const auto& pm : puddle_meshes_) {
            count_surface(surface_pass.draw({pm.vertex_buffer,pm.index_buffer},gpu::IndexedDraw{0,pm.index_count,0}));
        }
    };

    auto draw_dynamic_one = [&](SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count,
                                std::uint32_t mat_id, bool cull, float rough, float metal, const gpu::MotionInput& motion,
                                const float* paint_rgb = nullptr, std::uint32_t first=0, std::uint32_t base=0) {
        const auto& pipeline = cull ? scene.world_cull_pipeline_ : scene.world_nocull_pipeline_;
        if (!surface_pass.bound(pipeline)) surface_pass.bind(pipeline,color_samplers);
        surface_pass.transform(motion,vubo.model);
        vubo.vert_params[1] = 0.0f;
        select_material(frag,mat_id);
        frag.mat_props[0] = rough; frag.mat_props[1] = metal;
        frag.sun_scatter[3] = 0.0f;
        if (paint_rgb) {
            frag.paint_tint[0] = paint_rgb[0]; frag.paint_tint[1] = paint_rgb[1]; frag.paint_tint[2] = paint_rgb[2]; frag.paint_tint[3] = 1.0f;
        } else {
            frag.paint_tint[0] = frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
        }
        surface_pass.uniforms(&vubo,sizeof(vubo),&frag,sizeof(frag));
        count_surface(surface_pass.draw({vb,ib},gpu::IndexedDraw{first,idx_count,base}));
    };

    auto draw_dynamic_actors = [&]() {
        if (traffic) for (const auto& item:*traffic) {
            const auto& m=traffic_meshes_.at(item.mesh);
            if (!traffic_intersects_view(cam_frustum,item.model,m)) continue;
            const float traffic_params[3]{item.opacity,item.brake,float(item.paint)};
            draw_dynamic_one(m.vertex_buffer,m.index_buffer,m.index_count,13,false,
                             item.spoke_cos,item.spoke_sin,gpu::motion_input(item.part,item.model.m),traffic_params);
        }
        for (const auto& item : rider_draw_list_.opaque_draws) {
            if (!item.main_pass) continue;
            const auto resolved = resolve_rider_draw(item);
            if (resolved.vb && resolved.ib && resolved.index_count > 0) {
                vubo.tyre = item.tyre;
                draw_dynamic_one(resolved.vb, resolved.ib, resolved.index_count,
                                 5, resolved.back_cull, item.roughness, 0.0f, gpu::motion_input(item.part,item.model.m),
                                 item.has_paint ? item.paint_rgb : nullptr);
            }
        }
        vubo.tyre = {};
        if (draw_external) {
            for (const auto& m : external_meshes_) draw_dynamic_one(m.vertex_buffer, m.index_buffer, m.index_count, 6, m.back_cull, m.roughness, m.metallic, gpu::motion_input({},ext_model.m));
        }
    };

    auto draw_ghost_and_gates = [&]() {
        if (!rider_draw_list_.ghost_visible && gate_idx_count == 0) return;
        surface_pass.bind(scene.ghost_pipeline_,color_samplers);
        auto emit_one = [&](SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count, float mat_id, const gpu::MotionInput& motion) {
            surface_pass.transform(motion,vubo.model);
            vubo.vert_params[1] = mat_id == 9.f ? -1.f : 0.f; // gates and route arrows
            frag.params[3] = mat_id;
            frag.sun_scatter[3] = 0.0f;
            frag.paint_tint[0] = mat_id == 8.f ? rider_draw_list_.ghost_opacity : 0.f;
            frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
            surface_pass.uniforms(&vubo,sizeof(vubo),&frag,sizeof(frag));
            surface_pass.draw({vb,ib},gpu::IndexedDraw{0,idx_count,0});
        };
        if (gate_idx_count > 0 && gate_vb_ && gate_ib_) emit_one(gate_vb_, gate_ib_, gate_idx_count, 9.0f, gpu::motion_input({},ident.m));
        if (rider_draw_list_.ghost_visible) {
            for (const auto& item : rider_draw_list_.ghost_draws) {
                const auto resolved = resolve_rider_draw(item);
                if (resolved.vb && resolved.ib && resolved.index_count > 0) {
                    emit_one(resolved.vb, resolved.ib, resolved.index_count, 8.0f, gpu::motion_input(item.part,item.model.m));
                }
            }
        }
    };

    auto draw_tire_and_wake = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (track_count > 0 && track_vb_ && tire_effects) {
            TrackUBO tu{};
            std::memcpy(tu.vp, cam.vp.m.data(), sizeof(tu.vp));
            tu.eye_clock[0] = static_cast<float>(cam.eye.x); tu.eye_clock[1] = static_cast<float>(cam.eye.y); tu.eye_clock[2] = static_cast<float>(cam.eye.z);
            tu.eye_clock[3] = static_cast<float>(tire_effects->clock());
            gpu::record_primitives(c,pass,tire_track_pipeline_,{6,track_count,track_vb_,&tu,sizeof(tu)});
        }
        if (particle_count > 0 && particle_vb_) {
            ParticleUBO pu{};
            std::memcpy(pu.vp, cam.vp.m.data(), sizeof(pu.vp));
            pu.right[0] = static_cast<float>(cam.right.x); pu.right[1] = static_cast<float>(cam.right.y); pu.right[2] = static_cast<float>(cam.right.z);
            pu.up[0] = static_cast<float>(cam.up.x); pu.up[1] = static_cast<float>(cam.up.y); pu.up[2] = static_cast<float>(cam.up.z);
            pu.eye[0] = static_cast<float>(cam.eye.x); pu.eye[1] = static_cast<float>(cam.eye.y); pu.eye[2] = static_cast<float>(cam.eye.z);
            const float pfill[4] = {
                static_cast<float>(clamp(wp.fill_high[0] * 1.5 + wp.sun_color[0] * 0.36, 0.12, 1.25)),
                static_cast<float>(clamp(wp.fill_high[1] * 1.5 + wp.sun_color[1] * 0.36, 0.12, 1.25)),
                static_cast<float>(clamp(wp.fill_high[2] * 1.5 + wp.sun_color[2] * 0.36, 0.12, 1.25)),
                1.0f,
            };
            gpu::record_primitives(c,pass,tire_particle_pipeline_,
                {6,particle_count,particle_vb_,&pu,sizeof(pu),pfill,sizeof(pfill)});
        }
        if (draw_wake && wake_vb_) {
            gpu::record_primitives(c,pass,wake_pipeline_,{10,1,wake_vb_,cam.vp.m.data(),sizeof(cam.vp.m)});
        }
    };

    auto draw_lamp_glows = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (glow_count <= 0) return;
        gpu::record_primitives(c,pass,glow_pipeline_,
            {6,static_cast<std::uint32_t>(glow_count),nullptr,&glow,sizeof(glow)});
    };

    RainUBO rubo{};
    const float precipitation = environment ? environment->rain : float(wp.rain);
    const auto rain_vertices=precipitation>.001f ? std::uint32_t(736*precipitation)*2 : 0u;
    auto draw_rain_or_motes = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (rider_draw_list_.draw_grips && limb_vb_ && limb_ib_) {
            SDL_GPUViewport viewport{0, 0, float(target_w_), float(target_h_), .9f, 1.f};
            SDL_SetGPUViewport(pass, &viewport);
            draw_dynamic_one(limb_vb_, limb_ib_,
                static_cast<std::uint32_t>(rider_draw_list_.player_grips.indices.size()),
                5, false, .55f, 0, gpu::motion_input(rider_draw_list_.grip_part,rider_draw_list_.grip_model.m), nullptr,
                static_cast<std::uint32_t>(rider_draw_list_.player_limbs.indices.size()),
                static_cast<std::uint32_t>(rider_draw_list_.player_limbs.vertices.size() / 11));
            viewport.min_depth = 0;
            SDL_SetGPUViewport(pass, &viewport);
        }
        if (precipitation > .001f) {
            std::memcpy(rubo.vp, cam.vp.m.data(), sizeof(rubo.vp));
            rubo.wind[0]=vubo.wind[0];
            rubo.wind[1]=vubo.wind[1];
            rubo.eye_time[0] = static_cast<float>(cam.eye.x); rubo.eye_time[1] = static_cast<float>(cam.eye.y); rubo.eye_time[2] = static_cast<float>(cam.eye.z); rubo.eye_time[3] = static_cast<float>(time_sec);
            gpu::record_primitives(c,pass,rain_pipeline_,
                {rain_vertices,1,nullptr,&rubo,sizeof(rubo)});
        } else if (choice_.air_motes && wp.headlight < 0.5f) {
            MoteUBO mubo{};
            std::memcpy(mubo.vp, cam.vp.m.data(), sizeof(mubo.vp));
            mubo.eye_time[0] = static_cast<float>(cam.eye.x); mubo.eye_time[1] = static_cast<float>(cam.eye.y); mubo.eye_time[2] = static_cast<float>(cam.eye.z); mubo.eye_time[3] = static_cast<float>(time_sec);
            mubo.right[0] = static_cast<float>(cam.right.x); mubo.right[1] = static_cast<float>(cam.right.y); mubo.right[2] = static_cast<float>(cam.right.z);
            mubo.right[3] = static_cast<float>(cam.tan_half_fov_y / std::max(1.0, static_cast<double>(target_h_)));
            mubo.up[0] = static_cast<float>(cam.up.x); mubo.up[1] = static_cast<float>(cam.up.y); mubo.up[2] = static_cast<float>(cam.up.z);
            gpu::record_primitives(c,pass,mote_pipeline_,{220*6,1,nullptr,&mubo,sizeof(mubo)});
        }
    };

    // -------------------------------------------------------------------------
    // Pass 2: HDR Scene
    // -------------------------------------------------------------------------
    auto draw_sky=[&](SDL_GPUCommandBuffer* c,SDL_GPURenderPass* pass) {
        SDL_BindGPUGraphicsPipeline(pass,scene.sky_pipeline_);
        SDL_BindGPUFragmentSamplers(pass,0,&sky_samp,1);
        SDL_PushGPUFragmentUniformData(c,0,&sky,sizeof(sky));
        SDL_DrawGPUPrimitives(pass,3,1,0,0);
    };
    gpu::SurfaceTargets targets{hdr_target_,depth_target_,
        wet_surface ? SDL_FColor{0.15f,0.22f,0.30f,1.f} : SDL_FColor{0.2f,0.4f,0.6f,1.f}};
    if (wet_surface) {
        {
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            surface_pass.begin(c,targets);
            draw_depth();
            draw_surfaces();
            draw_props(false);
            draw_sky(c,surface_pass.native());
            surface_pass.end();
            if (per_stage) stats.scene_pre_wet_ms = submit_and_wait_ms(c);
        }
        {
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUBlitInfo wb{};
            wb.source.texture = hdr_target_; wb.source.w = target_w_; wb.source.h = target_h_;
            wb.destination.texture = wet_scene_; wb.destination.w = post_targets.wet_width; wb.destination.h = post_targets.wet_height;
            wb.load_op = SDL_GPU_LOADOP_DONT_CARE; wb.filter = SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(c, &wb);
            if (per_stage) stats.wet_capture_ms = submit_and_wait_ms(c);
        }
        targets.load = SDL_GPU_LOADOP_LOAD;
        {
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            surface_pass.begin(c,targets);
            for (std::size_t i=0; i<static_meshes_.size(); ++i) {
                if (static_meshes_[i].material_id != 2u) continue;
                draw_static_submesh(i,MaterialVariant::WetRoad);
            }
            draw_puddles();
            draw_signs(c, surface_pass.native(), vubo, frag, nullptr);
            draw_dynamic_actors();
            draw_ghost_and_gates();
            auto* pass_b=surface_pass.native();
            draw_tire_and_wake(c, pass_b);
            draw_lamp_glows(c, pass_b);
            if (!per_stage) draw_rain_or_motes(c, pass_b);
            surface_pass.end();
            if (per_stage) stats.scene_post_wet_ms = submit_and_wait_ms(c);
        }
        if (per_stage) {
            SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(device_);
            surface_pass.begin(c,targets);
            draw_rain_or_motes(c,surface_pass.native());
            surface_pass.end();
            stats.rain_ms = submit_and_wait_ms(c);
        }
    } else {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        surface_pass.begin(c,targets);
        // Opt-in diagnostic only. Force identical draw lists with either full
        // coverage or a 1x1 scissor. Extra submissions include wait overhead.
        const char* probe = per_stage ? SDL_getenv("FZ_SCENE_PROBE") : nullptr;
        const bool clipped = probe && std::strcmp(probe, "geometry") == 0;
        const bool split = clipped || (probe && std::strcmp(probe, "full") == 0);
        const SDL_Rect pixel{0,0,1,1};
        if (clipped) SDL_SetGPUScissor(surface_pass.native(), &pixel);
        std::array<double,6> times{};
        auto checkpoint = [&](int i) {
            if (!split) return;
            surface_pass.end();
            times[i] = submit_and_wait_ms(c);
            stats.scene_pre_wet_ms += times[i];
            c = SDL_AcquireGPUCommandBuffer(device_);
            targets.load = SDL_GPU_LOADOP_LOAD;
            surface_pass.begin(c,targets);
            if (clipped) SDL_SetGPUScissor(surface_pass.native(), &pixel);
        };
        draw_depth();
        checkpoint(0);
        draw_surfaces();
        checkpoint(1);
        draw_props(false);
        checkpoint(2);
        draw_sky(c,surface_pass.native());
        checkpoint(3);
        draw_signs(c,surface_pass.native(),vubo,frag,nullptr);
        checkpoint(4);
        draw_dynamic_actors();
        draw_ghost_and_gates();
        auto* pass=surface_pass.native();
        draw_tire_and_wake(c, pass);
        draw_lamp_glows(c, pass);
        draw_rain_or_motes(c, pass);
        surface_pass.end();
        if (per_stage) {
            times[5] = submit_and_wait_ms(c);
            stats.scene_pre_wet_ms += times[5];
            if (split) std::fprintf(stderr,
                "[SCENE] probe=%s depth=%.4f static=%.4f props=%.4f sky=%.4f signs=%.4f dynamicFx=%.4f\n",
                probe, times[0], times[1], times[2], times[3], times[4], times[5]);
        }
    }

    // -------------------------------------------------------------------------
    // Pass 3: Reduced Depth SSAO + Bilateral Blur
    // -------------------------------------------------------------------------
    if (budget_.ao_step) {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        {
            SDL_GPUTextureSamplerBinding db{depth_target_,nearest_sampler_};
            SsaoUBO subo{};
            subo.clip_tan[0] = static_cast<float>(cam.near_z); subo.clip_tan[1] = static_cast<float>(cam.far_z);
            subo.clip_tan[2] = static_cast<float>(cam.tan_half_fov_x); subo.clip_tan[3] = static_cast<float>(cam.tan_half_fov_y);
            subo.step_info[0] = 1.0f / static_cast<float>(target_w_); subo.step_info[1] = 1.0f / static_cast<float>(target_h_);
            subo.step_info[2]=float(budget_.ao_step);
            post_.record(c,gpu::PostStage::Occlusion,post_targets.occlusion,{&db,1},gpu::PostUniform(subo));
        }
        if (split_ao) {
            stats.ssao_raw_ms = submit_and_wait_ms(c);
            c = SDL_AcquireGPUCommandBuffer(device_);
            if (!c) throw std::runtime_error(std::string("SSAO filter commands: ") + SDL_GetError());
        }
        {
            SDL_GPUTextureSamplerBinding bbs[]={{post_targets.occlusion,linear_sampler_},{depth_target_,nearest_sampler_}};
            BlurUBO bubo{};
            bubo.params[0] = static_cast<float>(cam.near_z); bubo.params[1] = static_cast<float>(cam.far_z);
            bubo.params[2] = float(budget_.ao_step);
            post_.record(c,gpu::PostStage::Filter,post_targets.filtered,bbs,gpu::PostUniform(bubo));
        }
        if (split_ao) {
            stats.ssao_blur_ms = submit_and_wait_ms(c);
            stats.ssao_ms = stats.ssao_raw_ms + stats.ssao_blur_ms;
        } else if (per_stage) stats.ssao_ms = submit_and_wait_ms(c);
    }

    // -------------------------------------------------------------------------
    // Pass 3b: Restrained Dual Kawase Bloom (FORZERO-6 post-process.js)
    // -------------------------------------------------------------------------
    if (choice_.details().bloom) {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        auto bloom_down = [&](SDL_GPUTexture* src, SDL_GPUTexture* dst, std::uint32_t sw, std::uint32_t sh) {
            SDL_GPUTextureSamplerBinding inputs[]={{src,linear_sampler_},{depth_target_,nearest_sampler_},
                {shadows_.far_target(),shadow_cmp_sampler_}};
            struct {
                float texel[4],eye[4],forward[4],right[4],up[4],sun[4],scatter[4],light_vp[16];
            } u{{1.f/float(sw),1.f/float(sh),float(cam.near_z),float(cam.far_z)},
                {float(cam.eye.x),float(cam.eye.y),float(cam.eye.z),0}, {},{},{},{},{},{}};
            // The second reduction carries the already integrated light.
            const float low=std::clamp((.615f-wp.sun[1])*4.f,0.f,1.f);
            const float clear=(1.f-wp.storm)*(1.f-wp.lamp_level);
            if(src==post_targets.near && low>0 && clear>0) {
                for(int i=0;i<3;++i) {
                    u.forward[i]=sky.forward[i];
                    u.right[i]=sky.right[i]*sky.params[0];
                    u.up[i]=sky.up[i]*sky.params[1];
                    u.sun[i]=wp.sun[i];
                    u.scatter[i]=wp.sun_scatter[i];
                }
                const float mist=environment?environment->mist:0.f;
                u.sun[3]=(2.f+2.6f*mist)*low*clear*clear;
                std::memcpy(u.light_vp,far_light_vp.m.data(),sizeof(u.light_vp));
            }
            post_.record(c,gpu::PostStage::Down,dst,inputs,gpu::PostUniform(u));
        };
        auto bloom_up = [&](SDL_GPUTexture* src, SDL_GPUTexture* detail, SDL_GPUTexture* dst, std::uint32_t sw, std::uint32_t sh, float blend) {
            SDL_GPUTextureSamplerBinding bs[2] = {{src, linear_sampler_}, {detail, linear_sampler_}};
            const float u[4] = {1.0f / static_cast<float>(sw), 1.0f / static_cast<float>(sh), blend, 0.0f};
            post_.record(c,gpu::PostStage::Up,dst,bs,gpu::PostUniform(u));
        };
        // Prefilter
        {
            SDL_GPUTextureSamplerBinding b{hdr_target_, linear_sampler_};
            const float u[8] = {1.0f / static_cast<float>(target_w_), 1.0f / static_cast<float>(target_h_), 0.0f, 0.0f, 1.35f, 0.35f, 0.0f, 0.0f};
            post_.record(c,gpu::PostStage::Prefilter,post_targets.near,{&b,1},gpu::PostUniform(u));
        }
        if (budget_.full_bloom) {
            bloom_down(post_targets.near, post_targets.mid, post_targets.w4, post_targets.h4);
            bloom_down(post_targets.mid, post_targets.far, post_targets.w8, post_targets.h8);
            bloom_up(post_targets.far, post_targets.mid, post_targets.up_mid, post_targets.w16, post_targets.h16, 0.55f);
            bloom_up(post_targets.up_mid, post_targets.near, post_targets.up_near, post_targets.w8, post_targets.h8, 0.52f);
        }
        if (per_stage) stats.bloom_ms = submit_and_wait_ms(c);
    }

    // -------------------------------------------------------------------------
    // Pass 4a: AgX + Bloom + far focus Tone Pass -> tone_target_
    // -------------------------------------------------------------------------
    {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        SDL_GPUTextureSamplerBinding tbinds[4] = {
            {hdr_target_, linear_sampler_},
            {budget_.ao_step ? post_targets.filtered : default_zero_tex_, linear_sampler_},
            {budget_.full_bloom ? post_targets.up_near : choice_.details().bloom ? post_targets.near : default_zero_tex_, linear_sampler_},
            {depth_target_, nearest_sampler_},
        };
        ToneUBO tubo{};
        tubo.params[0] = wp.exposure;
        tubo.params[1] = choice_.details().bloom ? wp.bloom_strength : 0.f;
        tubo.params[2] = static_cast<float>(cam.near_z);
        tubo.params[3] = static_cast<float>(cam.far_z);
        tubo.ao_params[0] = budget_.ao_step ? wp.ao_strength : 0.f;
        tubo.ao_params[1] = budget_.far_focus ? wp.daylight : 0.f;
        post_.record(c,gpu::PostStage::Tone,tone_target_,tbinds,gpu::PostUniform(tubo));
#ifdef FORZERO_FSR31
        if (use31 || generate) {
            try {
                auto axis=[](Vec3 v,double scale=1.) {
                    return std::array<float,3>{float(v.x*scale),float(v.y*scale),float(v.z*scale)};
                };
                gpu::VelocityFrame vf{fsr31_previous_.m,axis(cam.eye),axis(cam.right,cam.tan_half_fov_x),
                    axis(cam.up,cam.tan_half_fov_y),axis(cam.back,-1.),float(cam.near_z),float(cam.far_z),jitter,reuse31};
                gpu::VelocityLayer shadow_layer{};
                ShadowMotion shadow;
                SDL_GPUTextureSamplerBinding samples[]={{depth_target_,nearest_sampler_},
                                                        {shadows_.near_target(),nearest_sampler_}};
                if (track_shadow && reuse31 && previous_shadow_ && previous_rider_generation_==input.rider_generation &&
                    shadow.prepare(vf,cam.vp,near_light_vp,wp.sun,rider.position,rider.heading,
                                   previous_rider_,previous_heading_,target_w_,target_h_,shadow_layer.area)) {
                    shadow_layer.pipeline=&shadow_velocity_;
                    shadow_layer.draw={3,1,nullptr,nullptr,0,&shadow,sizeof(shadow),{{},samples}};
                    shadow_motion=true;
                }
                auto* velocity_texture=velocity_.record(c,depth_target_,nearest_sampler_,vf,
                                                         shadow_motion ? &shadow_layer : nullptr);
                if (!velocity_texture) throw std::runtime_error(SDL_GetError());
                object_velocity_.begin(c,velocity_texture,depth_target_,cam.vp.m,unjitteredVP.m,
                                       target_w_,target_h_,reuse31);
#include "object_velocity.inl"
                object_draws=object_velocity_.end();
                SDL_GPUTexture* reactive=nullptr;
                if (use31 && rain_vertices && rain_response_.get()) {
                    reactive=fsr31_.reactive_target();
                    if (!reactive) throw std::runtime_error(SDL_GetError());
                    SDL_GPUColorTargetInfo mask{};
                    mask.texture=reactive;
                    mask.load_op=SDL_GPU_LOADOP_CLEAR;
                    mask.store_op=SDL_GPU_STOREOP_STORE;
                    SDL_GPUDepthStencilTargetInfo depth{};
                    depth.texture=depth_target_;
                    depth.load_op=SDL_GPU_LOADOP_LOAD;
                    depth.store_op=SDL_GPU_STOREOP_STORE;
                    auto* pass=SDL_BeginGPURenderPass(c,&mask,1,&depth);
                    if (!pass) throw std::runtime_error(SDL_GetError());
                    gpu::record_primitives(c,pass,rain_response_,{rain_vertices,1,nullptr,&rubo,sizeof(rubo)});
                    SDL_EndGPURenderPass(pass);
                    rain_mask=true;
                }
                const float elapsed=reuse31 ? float((time_sec-previous_frame_.seconds)*1000.) : 16.67f;
                generation_frame={tone_target_,depth_target_,velocity_texture,jitter,
                    vf.near_z,vf.far_z,float(2*std::atan(cam.tan_half_fov_y)),elapsed,
                    float(choice_.sharpness)/100.f,!reuse31,reactive};
                if (use31) {
                    auto* result=fsr31_.record(c,generation_frame);
                    if (!result) throw std::runtime_error(SDL_GetError());
                    display_source=result;
                }
            } catch (const std::exception& e) {
                if (generate) disable_generation(e.what());
                if (use31) {
                    SDL_Log("FSR 3.1 dispatch failed, reverting to ordinary scaling: %s",e.what());
                    fsr31_available_=use31=false;
                }
                pending_frame={};
            }
        }
#endif
        if (temporal) {
            const view_history::Frame current{
                input.view_key,map_generation_,target_w_,target_h_,time_sec,
                {cam.eye.x,cam.eye.y,cam.eye.z},{cam.back.x,cam.back.y,cam.back.z},input.reset_history};
            const bool reuse=post_.reusable() && view_history::reusable(previous_frame_,current);
            auto parameters=temporal_parameters(cam,Mat4{post_.previous()},reuse);
            history_reused=reuse;
            parameters.forward[3]=history_probe ? 1.f : 0.f;
            auto& moving=parameters.moving;
            auto rider_mask=[&](Vec3 p) {
                mask_actor(moving,cam.vp,{p.x-1.4,p.y-.3,p.z-1.4},{p.x+1.4,p.y+2.25,p.z+1.4},.012f);
            };
            if (!rider_draw_list_.player_hidden) {
                if (!first_person_) rider_mask(rider.position);
                else moving.cover(0,.62f,1,1);
            }
            if (input.street) for (const auto& other:input.street->riders) rider_mask(other.position);
            if (input.ghost) rider_mask(input.ghost->position);
            if (traffic) for (const auto& item:*traffic) {
                const auto& mesh=traffic_meshes_.at(item.mesh);
                mask_actor(moving,mat4_multiply(cam.vp,item.model),mesh.aabb_min,mesh.aabb_max,.012f);
            }
            for (int i=street_count;i<glow_count;++i) {
                const auto* site=glow.light_site[i];
                const Vec3 point{site[0],site[1],site[2]};
                mask_actor(moving,cam.vp,point,point,.04f);
            }
            auto* write=post_.resolve(c,nearest_sampler_,gpu::PostUniform(parameters),cam.vp.m,reuse);
            history_bytes=std::uint64_t(target_w_)*target_h_*8u; // One RGBA16F target, including seed frames.
            if (reuse || history_probe) display_source=write;
            pending_frame=current;
        }
        if (per_stage) stats.tone_ms = submit_and_wait_ms(c);
    }

    // With a live mirror there may be no cheap frame to move a whole
    // cascade into. After the last reader, start the next static map on
    // the same D32 target. The next outdoor frame must finish or clear it
    // before sampling. The original 10 m cache limit remains a hard bound.
    auto early=far_request;
    early.threshold-=.5;
    if (refresh_reflection && !refresh_far_shadow && budget_.far_shadow>=3072 &&
        shadows_.needs_far_update(early)) {
        const auto vp=compute_light_vp(far_center,wp.sun,145.0,320.0,720.0,budget_.far_shadow);
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(abandon_output)> staged(
            per_stage ? SDL_AcquireGPUCommandBuffer(device_) : nullptr,abandon_output);
        auto* c=per_stage ? staged.get() : cmd;
        try {
            gpu::CasterPass partial(c,shadows_.prepare_far(c,far_request));
            draw_shadow_static(partial,vp,extract_frustum_planes_zo(vp),prop_far_sh_spans,Casters::Buildings);
            count_casters(partial);
            shadows_.end();
            cached_far_light_vp_=vp;
            stats.shadow_refresh=true;
        } catch (...) {
            shadows_.abort();
            throw;
        }
        if (per_stage) stats.shadow_ms+=submit_and_wait_ms(staged.release());
    }

    // A skipped drawable or an arcade frame did not update outdoor
    // lighting. Keep the previous key until these passes are recorded.
    lighting_key_ = key;
    } // End outdoor frame

    // -------------------------------------------------------------------------
    // Pass 4b: AA, optional spatial upscale, then native-resolution HUD.
    if (per_stage) {
        if (!begin_output()) { post_.invalidate(); previous_frame_={}; return stats; }
        output_commands.reset(cmd);
    }

    const float upscale=post_.fsr_active()?0.f:std::clamp(4.f*(1.f-float(target_w_)/float(sw_w)),0.f,1.f);
    // Ease the isolated-pixel filter in with road speed. A stopped rider
    // keeps fine spokes and window frames, with full coverage by 36 km/h.
    const float travel=std::clamp((float(std::abs(rider.speed))-1.f)/9.f,0.f,1.f);
    const float spatial=choice_.motion_filter && arcade_time_<0 ?
        .625f+.375f*travel*travel*(3.f-2.f*travel) : 0.f;
    FxaaUBO fubo{{1.f/float(target_w_),1.f/float(target_h_),float(choice_.details().fxaa),upscale},
                 {display_source!=tone_target_?1.f:0.f,spatial}};
    if (use31) fubo={{1.f/float(sw_w),1.f/float(sw_h),0,0},{0,0}};
    const bool motion=fubo.filters[0]>0 || fubo.filters[1]>0;
    if (history_probe && display_source!=tone_target_) {
        fubo.params[2]=fubo.params[3]=fubo.filters[1]=0;
    }
    if(input.garage_preview || garage_color_) draw_garage(cmd,input.garage_preview);
    auto* hud_vb_ = hud_mesh_.vertices();
    const bool capture_pipeline=capture_requested && gpu_.output_format()!=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    const auto scene_pass=[&](SDL_GPUTexture* target,bool rgba) {
        const SDL_GPUTextureSamplerBinding source{display_source,linear_sampler_};
        return post_.fsr_active()
            ? post_.fsr_output(cmd,target,source,gpu::PostUniform(fubo),motion,rgba)
            : post_.output(cmd,target,source,gpu::PostUniform(fubo),motion,rgba);
    };
    // The two outputs share the current native-resolution UI. Neither the
    // glyph layer nor the instruments enter the optical-flow history.
    const auto compose=[&](SDL_GPUTexture* target,SDL_GPUTexture* completed) {
        const FxaaUBO plain{{1.f/float(sw_w),1.f/float(sw_h),0,0},{0,0}};
        auto* fpass=completed
            ? post_.output(cmd,target,{completed,linear_sampler_},gpu::PostUniform(plain),false,capture_requested)
            : scene_pass(target,capture_requested);
        if (hud_vert_count > 0 && hud_vb_) {
            auto* image=garage_color_ ? garage_color_ : views_tex_;
            SDL_GPUTextureSamplerBinding images[]{{font_tex_,linear_sampler_},{image?image:default_zero_tex_,linear_sampler_}};
            gpu::record_primitives(cmd,fpass,capture_pipeline?hud_capture_pipeline_:hud_swapchain_pipeline_,
                {hud_vert_count,1,hud_vb_,nullptr,0,nullptr,0,{{},images}});
        }
        SDL_EndGPURenderPass(fpass);
    };
    const auto save_capture=[&](gpu::Capture& image,const std::u8string& path) {
        auto* pixels=const_cast<void*>(image.pixels());
        SDL_Surface* surf=SDL_CreateSurfaceFrom(int(sw_w),int(sw_h),SDL_PIXELFORMAT_RGBA32,pixels,int(sw_w*4u));
        const bool saved=surf && SDL_SaveBMP(surf,reinterpret_cast<const char*>(path.c_str()));
        const std::string error=saved ? "" : SDL_GetError();
        if (surf) SDL_DestroySurface(surf);
        if (!saved) throw std::runtime_error("Saving "+capture_bmp_path+": "+error);
    };
    SDL_GPUTexture* completed=nullptr;
#ifdef FORZERO_FSR31
    bool generated=false;
    Uint64 real_deadline=0;
    if (generate) {
        if (direct_generation) {
            completed=display_source;
            stats.direct_generation=true;
        } else {
            SDL_EndGPURenderPass(scene_pass(generation_color_,true));
            completed=generation_color_;
        }
        generation_frame.color=completed;
        generation_frame.reset=generation_frame.reset || !generation_seeded_;
        auto* middle=generation_.record(cmd,generation_frame);
        if (!middle) {
            disable_generation(SDL_GetError());
            generation_.finish(false);
        } else if (!generation_frame.reset) {
            gpu::Capture middle_capture;
            auto* target=capture_requested ? middle_capture.prepare(device_,drawable,sw_w,sw_h,offscreen) : drawable;
            compose(target,middle);
            if (capture_requested) middle_capture.download(cmd);
            // Present in chronological order on SDL's own queue. Only the
            // real frame advances gameplay, histories and the frame limiter.
            const auto start=SDL_GetTicksNS();
            const bool wait=offscreen || capture_requested || profile_mode==GpuProfileMode::SingleFence;
            if (wait) stats.total_gpu_ms=submit_and_wait_ms(output_commands.release(),&submissions_ok);
            else submissions_ok=SDL_SubmitGPUCommandBuffer(output_commands.release());
            if (!submissions_ok) {
                previous_frame_={};
                invalidate_dynamic_uploads();
                light_field_.invalidate();
                reflection_.invalidate();
                shadows_.invalidate();
                if (offscreen || capture_requested) throw std::runtime_error(std::string("Frame generation submit: ")+SDL_GetError());
                return stats;
            }
            if (capture_requested) {
                const auto name=u8"fg-"+capture_path.filename().u8string();
                save_capture(middle_capture,(capture_path.parent_path()/name).u8string());
            }
            ++generated_frames_;
            const auto width=sw_w,height=sw_h;
            const double prior_wait=stats.swapchain_wait_ms;
            if (!begin_output()) { previous_frame_={}; return stats; }
            output_commands.reset(cmd);
            stats.second_acquire_ms=stats.swapchain_wait_ms;
            stats.swapchain_wait_ms+=prior_wait;
            if (sw_w!=width || sw_h!=height) {
                // A resize between presents must not reuse old-size history.
                SDL_GPUBlitInfo b{};
                b.source.texture=completed; b.source.w=width; b.source.h=height;
                b.destination.texture=drawable; b.destination.w=sw_w; b.destination.h=sw_h;
                b.load_op=SDL_GPU_LOADOP_DONT_CARE; b.filter=SDL_GPU_FILTER_LINEAR;
                SDL_BlitGPUTexture(cmd,&b);
                SDL_SubmitGPUCommandBuffer(output_commands.release());
                previous_frame_={};
                return stats;
            }
            // FIFO already paces both presents. Extra sleeping here can
            // miss a refresh and stall the next simulation frame.
            if (!offscreen && !capture_requested && generation_last_ && std::strcmp(gpu_.present_name(),"vsync"))
                real_deadline=start+std::clamp<Uint64>((start-generation_last_)/2,1000000,25000000);
            generation_last_=start;
            generated=true;
        } else {
            generation_last_=SDL_GetTicksNS();
        }
    }
#endif
    gpu::Capture capture;
    auto* output=capture_requested ? capture.prepare(device_,drawable,sw_w,sw_h,offscreen) : drawable;
    compose(output,completed);
#ifdef FORZERO_FSR31
    if (real_deadline) {
        const auto now=SDL_GetTicksNS();
        if (now<real_deadline) SDL_DelayPrecise(real_deadline-now);
    }
#endif
    if (!capture_requested) {
        if (per_stage) {
            stats.fxaa_ms = submit_and_wait_ms(output_commands.release(),&submissions_ok);
            stats.total_gpu_ms = stats.limbs_upload_ms + stats.indirect_ms + stats.shadow_ms + stats.reflect_ms +
                                 stats.scene_pre_wet_ms + stats.wet_capture_ms + stats.scene_post_wet_ms + stats.rain_ms +
                                 stats.ssao_ms + stats.bloom_ms + stats.tone_ms + stats.fxaa_ms + stats.final_blit_ms;
        } else if (offscreen || profile_mode == GpuProfileMode::SingleFence) {
            // With no presentation queue, wait here to bound in-flight GPU work.
            stats.total_gpu_ms += submit_and_wait_ms(output_commands.release(),&submissions_ok);
        } else {
            submissions_ok=SDL_SubmitGPUCommandBuffer(output_commands.release());
        }
    } else {
        capture.download(cmd);
        const double wait_ms = submit_and_wait_ms(output_commands.release(),&submissions_ok);
        if (per_stage) stats.fxaa_ms = wait_ms;
        else if (profile_mode == GpuProfileMode::SingleFence) stats.total_gpu_ms += wait_ms;

        if (!submissions_ok) throw std::runtime_error(std::string("Capture submission: ")+SDL_GetError());
        save_capture(capture,capture_file);
        const auto* reference=SDL_getenv("FZ_LIGHTING_REFERENCE");
        if (arcade_time_<0 && reference && std::strcmp(reference,"1")==0)
            write_lighting_capture(capture_path,reference_map_,reference_revision_,cam,sw_w,sw_h,
                                   wp,atmosphere,choice_,environment,time_sec,reference_crc_,transfer_active(),
                                   temporal,history_reused,history_probe,reflection_plane);
    }

    if (!submissions_ok) {
        previous_frame_ = {};
        post_.invalidate();
        invalidate_dynamic_uploads();
        light_field_.invalidate();
        reflection_.invalidate();
        shadows_.invalidate();
        if (offscreen) throw std::runtime_error(std::string("Offscreen submission: ") + SDL_GetError());
        return stats;
    }
    post_.finish(true);
#ifdef FORZERO_FSR31
    if (generate) generation_.finish(true);
    if (generated && !generation_active_)
        SDL_Log("FSR frame generation active: %ux%u -> %ux%u, separate HUD, %s",
                target_w_,target_h_,sw_w,sw_h,offscreen ? "offscreen" : "SDL present");
    generation_active_=generated;
    generation_seeded_=generate;
    if (use31 || generate) {
        object_velocity_.commit();
        previous_shadow_=track_shadow;
        previous_rider_=rider.position;
        previous_heading_=rider.heading;
        previous_rider_generation_=input.rider_generation;
        if (stable_body) {
            alternate_submitted_=!alternate_submitted_;
            previous_body_size_=rider_draw_list_.player_limbs.vertices.size();
            previous_body_indices_.swap(rider_draw_list_.player_limbs.indices);
        } else previous_body_size_=0;
        fsr31_previous_=unjitteredVP;
        fsr31_active_=use31;
        upscale_guard.committed=true;
    }
    if (use31) {
        fsr31_.finish(true);
        if (reuse31 && !fsr31_reported_) {
            SDL_Log("FSR 3.1 active: %ux%u -> %ux%u, object draws=%u, rain mask=%d, previous body=%d, shadow motion=%d",
                    target_w_,target_h_,sw_w,sw_h,object_draws,int(rain_mask),int(previous_body!=nullptr),int(shadow_motion));
            fsr31_reported_=true;
        }
    }
#endif
    history_guard.committed=true;
    previous_frame_=pending_frame;
    stats.transfer_bytes=transfer_bytes;
    stats.history_bytes=history_bytes;
    stats.history_reused=history_reused && !history_probe;
    // Only count a production resolve that bound the previous texture and
    // reached submission. Initial population and the rejection probe do not count.
    if (stats.history_reused && !history_reported_) {
        SDL_Log("Temporal history active: %ux%u",unsigned(target_w_),unsigned(target_h_));
        history_reported_=true;
    }
    stats.rendered = true;
    return stats;
}

std::string GpuRenderer::device_name() const {
#ifdef SDL_PROP_GPU_DEVICE_NAME_STRING
    return SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device_),SDL_PROP_GPU_DEVICE_NAME_STRING,"unknown");
#else
    return "unknown";
#endif
}

std::string GpuRenderer::driver_name() const {
    if (!device_) return "none";
    const char* name = SDL_GetGPUDeviceDriver(device_);
    return name ? name : "unknown";
}

void GpuRenderer::shutdown() {
    if (!device_) return;
    SDL_WaitForGPUIdle(device_);
    static_meshes_.clear();
    main_draws_={};
    puddle_meshes_.clear();
    prop_protos_.clear();
    sign_groups_.clear();
    ground_cover_tex_=nullptr;
    cover_bytes_=0;
    map_scene_.reset();
    release_buffers(traffic_meshes_);
    for (auto& [_, m] : bike_meshes_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_, m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_, m.index_buffer);
    }
    bike_meshes_.clear();
    for (auto& [_, m]:player_bike_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_,m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_,m.index_buffer);
    }
    player_bike_.clear();
    for (auto& [_,m]:player_trail_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_,m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_,m.index_buffer);
    }
    player_trail_.clear();
    for (auto& [_, m] : trail_meshes_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_, m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_, m.index_buffer);
    }
    trail_meshes_.clear();
    rider_layout_ = RiderPackLayout{};
    release_external_meshes();

    auto rel_buf = [&](SDL_GPUBuffer*& b) { if (b) { SDL_ReleaseGPUBuffer(device_, b); b = nullptr; } };
    auto rel_tex = [&](SDL_GPUTexture*& t) { if (t) { SDL_ReleaseGPUTexture(device_, t); t = nullptr; } };
    auto rel_smp = [&](SDL_GPUSampler*& s) { if (s) { SDL_ReleaseGPUSampler(device_, s); s = nullptr; } };
    auto rel_pip = [&](SDL_GPUGraphicsPipeline*& p) { if (p) { SDL_ReleaseGPUGraphicsPipeline(device_, p); p = nullptr; } };

    rel_buf(arcade_room_.vertex_buffer); rel_buf(arcade_room_.index_buffer);
    arcade_pipeline_.reset();
    dynamic_upload_.reset();
    player_mesh_.reset();
    ghost_mesh_.reset();
    for (auto& mesh:peer_meshes_) mesh.reset();
    gate_mesh_.reset();
    hud_mesh_.reset();
    prop_instances_.reset();
    track_mesh_.reset();
    particle_mesh_.reset();
    wake_mesh_.reset();
    invalidate_dynamic_uploads();

#ifdef FORZERO_FSR31
    generation_.reset();
    if (generation_color_) SDL_ReleaseGPUTexture(device_,generation_color_);
    generation_color_=nullptr;
    generation_last_=0;
    generation_active_=generation_failed_=generation_seeded_=false;
    fsr31_.reset();
    rain_response_.reset();
    shadow_velocity_.reset();
    previous_shadow_=false;
    object_velocity_.reset();
    alternate_player_.reset();
    alternate_submitted_=false;
    previous_body_size_=0;
    previous_body_indices_.clear();
    velocity_.reset();
    fsr31_targets_=fsr31_active_=fsr31_available_=fsr31_reported_=false;
#endif
    post_.reset();
    reflection_.reset();
    previous_frame_={};
    shadows_.reset();
    rel_tex(font_tex_);
    if(views_decode_.valid()) views_decode_={};
    rel_tex(views_tex_);
    views_failed_=false;
    font_generation_=font_version_=0;
    rel_tex(cloud_density_tex_); rel_tex(ground_noise_tex_); rel_tex(default_cover_tex_); rel_tex(default_zero_tex_);
    light_field_.reset();
    rel_tex(transfer_tex_);
    transfer_jobs_.cancel();
    transfer_.reset();

    rel_smp(shadow_cmp_sampler_); rel_smp(nearest_sampler_); rel_smp(linear_sampler_);
    rel_smp(label_sampler_); rel_smp(linear_mip_sampler_); rel_smp(repeat_linear_sampler_);

    rel_pip(cloud_bake_pipeline_);
    for (auto& layouts:depth_surfaces_) for (auto& pipeline:layouts) pipeline.reset();
    prop_depth_pipeline_.reset();
    for (auto& scene:scene_pipelines_) {
        rel_pip(scene.sky_pipeline_);
        for (auto& mode:scene.surfaces_) for(auto& layouts:mode) for (auto& pipeline:layouts) pipeline.reset();
        for (auto& pipeline:scene.mirror_) pipeline.reset();
        scene.world_cull_pipeline_.reset(); scene.world_nocull_pipeline_.reset();
        scene.prop_visible_pipeline_.reset();
        rel_pip(scene.label_pipeline_); scene.ghost_pipeline_.reset();
    }
    map_shadow_pipeline_.reset(); rel_pip(map_field_pipeline_);
    shadow_pipeline_.reset(); prop_shadow_pipeline_.reset();
    rel_pip(field_depth_pipeline_); rel_pip(prop_field_depth_pipeline_);
    rel_pip(field_gather_pipeline_); rel_pip(rad_inject_pipeline_); rel_pip(rad_transfer_pipeline_);
    rel_pip(rad_cached_pipeline_);
    rain_pipeline_.reset(); mote_pipeline_.reset(); puddle_pipeline_.reset();
    tire_track_pipeline_.reset(); tire_particle_pipeline_.reset(); wake_pipeline_.reset();
    glow_pipeline_.reset();
    release_garage(); garage_pipeline_.reset();
    hud_swapchain_pipeline_.reset(); hud_capture_pipeline_.reset();

    gpu_.close();
    device_ = nullptr;
    window_ = nullptr;
}

} // namespace forzero
