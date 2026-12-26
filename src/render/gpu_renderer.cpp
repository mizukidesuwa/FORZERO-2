#include "render/gpu_renderer.hpp"
#include "engine/lighting.hpp"
#include "core/json.hpp"
#include "core/path_utf8.hpp"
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

double aabb_horiz_dist_sq(const Vec3& eye, const Vec3& lo, const Vec3& hi) {
    const double dx = eye.x < lo.x ? (lo.x - eye.x) : (eye.x > hi.x ? (eye.x - hi.x) : 0.0);
    const double dz = eye.z < lo.z ? (lo.z - eye.z) : (eye.z > hi.z ? (eye.z - hi.z) : 0.0);
    return dx * dx + dz * dz;
}

struct ClipPt {
    double x, y, z, w;
};

ClipPt transform_clip(const Mat4& vp, const Vec3& p) {
    return {
        vp.m[0] * p.x + vp.m[4] * p.y + vp.m[8] * p.z + vp.m[12],
        vp.m[1] * p.x + vp.m[5] * p.y + vp.m[9] * p.z + vp.m[13],
        vp.m[2] * p.x + vp.m[6] * p.y + vp.m[10] * p.z + vp.m[14],
        vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15],
    };
}

bool compute_water_scissor_rect(
    const CameraFrame& cam,
    const FrustumPlanes& frustum,
    const std::vector<WaterPatchBounds>& patches,
    std::uint32_t rw,
    std::uint32_t rh,
    SDL_Rect& out_rect) {
    double left = 1e9, bottom = 1e9, right = -1e9, top = -1e9;
    auto extend = [&](const ClipPt& c) {
        if (c.w <= 1e-5) return;
        const double nx = c.x / c.w;
        const double ny = c.y / c.w;
        left = std::min(left, nx);
        right = std::max(right, nx);
        bottom = std::min(bottom, ny);
        top = std::max(top, ny);
    };
    for (const auto& patch : patches) {
        if (aabb_horiz_dist_sq(cam.eye, patch.lo, patch.hi) >= 160.0 * 160.0) continue;
        if (!aabb_intersects_frustum(frustum, patch.lo, patch.hi)) continue;
        const double y = patch.lo.y;
        const ClipPt corners[4] = {
            transform_clip(cam.vp, {patch.lo.x, y, patch.lo.z}),
            transform_clip(cam.vp, {patch.hi.x, y, patch.lo.z}),
            transform_clip(cam.vp, {patch.hi.x, y, patch.hi.z}),
            transform_clip(cam.vp, {patch.lo.x, y, patch.hi.z}),
        };
        for (int i = 0; i < 4; ++i) {
            const ClipPt& a = corners[i];
            const ClipPt& b = corners[(i + 1) & 3];
            // Reversed camera depth places the near plane at z = w.
            const double da = a.w - a.z;
            const double db = b.w - b.z;
            if (da >= 0.0) extend(a);
            if ((da < 0.0) != (db < 0.0)) {
                const double t = da / (da - db);
                extend({mix(a.x, b.x, t), mix(a.y, b.y, t), mix(a.z, b.z, t), mix(a.w, b.w, t)});
            }
        }
    }
    if (left > right || bottom > top) return false;
    constexpr double kPad = 0.045;
    left = clamp(left - kPad, -1.0, 1.0);
    right = clamp(right + kPad, -1.0, 1.0);
    bottom = clamp(bottom - kPad, -1.0, 1.0);
    top = clamp(top + kPad, -1.0, 1.0);
    if (right <= left || top <= bottom) return false;

    // Vulkan framebuffer Y-down: ndc.y = +1 -> row 0, ndc.y = -1 -> row rh
    const int x0 = std::max(0, static_cast<int>(std::floor((left * 0.5 + 0.5) * rw)) - 4);
    const int x1 = std::min(static_cast<int>(rw), static_cast<int>(std::ceil((right * 0.5 + 0.5) * rw)) + 4);
    const int y0 = std::max(0, static_cast<int>(std::floor((0.5 - top * 0.5) * rh)) - 4);
    const int y1 = std::min(static_cast<int>(rh), static_cast<int>(std::ceil((0.5 - bottom * 0.5) * rh)) + 4);
    if (x1 <= x0 || y1 <= y0) return false;
    out_rect = {x0, y0, x1 - x0, y1 - y0};
    return true;
}

void collect_water_patches(const std::vector<float>& v, const std::vector<std::uint32_t>& ix, std::vector<WaterPatchBounds>& out) {
    out.clear();
    if (v.size() < 11u || ix.size() < 3u) return;
    std::map<std::pair<int, int>, WaterPatchBounds> cells;
    for (std::size_t i = 0; i + 2u < ix.size(); i += 3u) {
        const float* a = &v[static_cast<std::size_t>(ix[i]) * 11u];
        const float* b = &v[static_cast<std::size_t>(ix[i + 1u]) * 11u];
        const float* c = &v[static_cast<std::size_t>(ix[i + 2u]) * 11u];
        const int gx = static_cast<int>(std::floor((a[0] + b[0] + c[0]) / (3.0 * 48.0)));
        const int gz = static_cast<int>(std::floor((a[2] + b[2] + c[2]) / (3.0 * 48.0)));
        auto [it, inserted] = cells.try_emplace({gx, gz});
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
    out.reserve(cells.size());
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
    float cover_domain[4];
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

// Consecutive ranges can share one draw. Gaps (culled blocks or a change
// of LOD) end the run without changing the order of any visible triangle.
struct IndexRuns {
    SDL_GPURenderPass* pass;
    std::uint32_t& calls;
    std::uint32_t& triangles;
    std::uint32_t start=0,count=0,base=0;
    void bind(const GpuSubmesh& mesh) const {
        SDL_GPUBufferBinding vb{mesh.vertex_buffer,0},ib{mesh.index_buffer,0};
        SDL_BindGPUVertexBuffers(pass,0,&vb,1);
        SDL_BindGPUIndexBuffer(pass,&ib,mesh.short_indices?SDL_GPU_INDEXELEMENTSIZE_16BIT:SDL_GPU_INDEXELEMENTSIZE_32BIT);
    }
    void flush() {
        if (!count) return;
        SDL_DrawGPUIndexedPrimitives(pass,count,1,start,static_cast<Sint32>(base),0);
        ++calls;
        triangles+=count/3;
        count=0;
    }
    void append(std::uint32_t first,std::uint32_t length,std::uint32_t vertex=0) {
        if(!length) return;
        if(count && (start+count!=first || base!=vertex)) flush();
        if(!count) { start=first; base=vertex; }
        count+=length;
    }
};

std::vector<std::uint8_t> read_binary_file(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Failed to open shader: " + path);
    const std::streamsize sz = ifs.tellg();
    if (sz <= 0) throw std::runtime_error("Empty shader: " + path);
    ifs.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(sz));
    if (!ifs.read(reinterpret_cast<char*>(data.data()), sz)) {
        throw std::runtime_error("Failed to read shader: " + path);
    }
    return data;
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

} // namespace

GpuRenderer::~GpuRenderer() {
    shutdown();
}

double GpuRenderer::submit_and_wait_ms(SDL_GPUCommandBuffer* cmd, bool* submissions_ok) {
    const auto t0 = SteadyClock::now();
    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    bool completed=false;
    if (fence) {
        completed=SDL_WaitForGPUFences(device_, true, &fence, 1);
        SDL_ReleaseGPUFence(device_, fence);
    }
    if (!completed && submissions_ok) *submissions_ok=false;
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
    std::uint32_t num_samplers,std::uint32_t storage_buffers) {
#ifdef SDL_PLATFORM_IOS
    const auto source=std::filesystem::path(path).replace_extension(".msl").string();
#else
    const auto& source=path;
#endif
    auto code = read_binary_file(source);
    SDL_GPUShaderCreateInfo info{};
    info.code_size = code.size();
    info.code = code.data();
#ifdef SDL_PLATFORM_IOS
    info.entrypoint = "main0";
    info.format = SDL_GPU_SHADERFORMAT_MSL;
#else
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
#endif
    info.stage = stage;
    info.num_uniform_buffers = num_uniform_buffers;
    info.num_samplers = num_samplers;
    info.num_storage_buffers=storage_buffers;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device_, &info);
    if (!shader) {
        throw std::runtime_error("SDL_CreateGPUShader failed for " + source + ": " + SDL_GetError());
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
    float metallic,
    MeshUpload* batch) {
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
    out.chunks = *chunk_ptr;
    return upload_buffers(std::move(out),vertices.data(),v_bytes,idx_ptr->data(),i_bytes,batch);
}

GpuSubmesh GpuRenderer::upload_buffers(GpuSubmesh out,const void* vertices,std::uint32_t v_bytes,
                                        const void* indices,std::uint32_t i_bytes,MeshUpload* batch) {
    out.gpu_bytes=std::size_t(v_bytes)+i_bytes;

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

    const std::uint32_t byte_size = w * h;
    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = byte_size;
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(device_, &tbi);
    if (!tb) {
        SDL_ReleaseGPUTexture(device_, tex);
        throw std::runtime_error(std::string("Failed to create R8 transfer buffer: ") + SDL_GetError());
    }
    void* mapped = SDL_MapGPUTransferBuffer(device_, tb, false);
    if (!mapped) {
        SDL_ReleaseGPUTransferBuffer(device_, tb);
        SDL_ReleaseGPUTexture(device_, tex);
        throw std::runtime_error(std::string("Failed to map R8 transfer buffer: ") + SDL_GetError());
    }
    std::memcpy(mapped, pixels, byte_size);
    SDL_UnmapGPUTransferBuffer(device_, tb);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureTransferInfo src{tb, 0, w, h};
    SDL_GPUTextureRegion dst{};
    dst.texture = tex;
    dst.w = w; dst.h = h; dst.d = 1;
    SDL_UploadToGPUTexture(cp, &src, &dst, false);
    SDL_EndGPUCopyPass(cp);
    const auto wait=submit_and_wait_ms(cmd);
    if (wait_ms) *wait_ms=wait;
    SDL_ReleaseGPUTransferBuffer(device_, tb);
    return tex;
}

bool GpuRenderer::prepare_ui_views() {
    if(views_tex_ || views_failed_) return views_tex_!=nullptr;
    try {
        if(!views_decode_.valid()) {
            views_decode_=std::async(std::launch::async,[] {
                // SDL resolves relative Android paths against internal storage.
                // Use the content directory selected by ClientPaths on every platform.
                const auto path=path_utf8(std::filesystem::absolute("assets/ui/views.png"));
                UiSurface png(SDL_LoadPNG(path.c_str()),SDL_DestroySurface);
                if(!png) throw std::runtime_error(std::string("Cannot load UI views: ")+SDL_GetError());
                if(png->w!=2048 || png->h!=1152) throw std::runtime_error("Invalid UI view dimensions");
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

SDL_GPUTexture* GpuRenderer::upload_rgba8_texture(std::uint32_t w, std::uint32_t h, const std::uint8_t* pixels) {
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

    const std::uint32_t byte_size = w * h * 4u;
    SDL_GPUTransferBufferCreateInfo tbi{};
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = byte_size;
    SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(device_, &tbi);
    void* mapped = SDL_MapGPUTransferBuffer(device_, tb, false);
    std::memcpy(mapped, pixels, byte_size);
    SDL_UnmapGPUTransferBuffer(device_, tb);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureTransferInfo src{tb, 0, w, h};
    SDL_GPUTextureRegion dst{};
    dst.texture = tex;
    dst.w = w; dst.h = h; dst.d = 1;
    SDL_UploadToGPUTexture(cp, &src, &dst, false);
    SDL_EndGPUCopyPass(cp);
    submit_and_wait_ms(cmd);
    SDL_ReleaseGPUTransferBuffer(device_, tb);
    return tex;
}

SDL_GPUTexture* GpuRenderer::upload_sign_array_texture(const SignGroupData& g,MeshUpload& batch) {
    const std::uint32_t bpp = g.is_mask ? 1u : 4u;

    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
    ti.format = g.is_mask ? SDL_GPU_TEXTUREFORMAT_R8_UNORM : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    ti.width = g.width;
    ti.height = g.height;
    ti.layer_count_or_depth = g.layer_count;
    ti.num_levels = mip_levels_for(g.width, g.height);
    SDL_GPUTexture* tex = SDL_CreateGPUTexture(device_, &ti);
    if (!tex) throw std::runtime_error(std::string("Failed to create sign texture array: ") + SDL_GetError());

    try { batch.texture(tex,nullptr,g.width,g.height,g.layer_count,bpp,true,&g); }
    catch(...) { SDL_ReleaseGPUTexture(device_,tex); throw; }
    return tex;
}

void GpuRenderer::init(
    SDL_Window* window,
    const std::string& shader_dir,
    const MeshPack& pack,
    bool prefer_low_power,
    PresentModeChoice present_mode,
    bool enable_shadow_cache, const SignPack* signs, const PropPack* roadside,RadianceGrid* light) {
    window_ = window;
    shadow_cache_enabled_ = enable_shadow_cache;

    SDL_PropertiesID props = SDL_CreateProperties();
#ifdef SDL_PLATFORM_IOS
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, true);
#else
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
#endif
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, prefer_low_power);
#ifdef SDL_PLATFORM_ANDROID
    // None of our SPIR-V modules use ClipDistance. Keep depth clamping and all other defaults.
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false);
#endif
    device_ = SDL_CreateGPUDeviceWithProperties(props);
    SDL_DestroyProperties(props);
    if (!device_) {
#ifdef SDL_PLATFORM_ANDROID
        throw std::runtime_error(android_gpu::startup_error("创建设备", SDL_GetError()));
#else
        throw std::runtime_error(std::string("SDL_CreateGPUDeviceWithProperties failed: ") + SDL_GetError());
#endif
    }
    if (!SDL_ClaimWindowForGPUDevice(device_, window_)) {
#ifdef SDL_PLATFORM_ANDROID
        throw std::runtime_error(android_gpu::startup_error("绑定窗口", SDL_GetError()));
#else
        throw std::runtime_error(std::string("SDL_ClaimWindowForGPUDevice failed: ") + SDL_GetError());
#endif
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
    auto spv = [&](const char* name) { return (sdir / name).string(); };

    SDL_GPUShader* post_vs             = load_shader(spv("post.vert.spv"),             SDL_GPU_SHADERSTAGE_VERTEX,   0, 0);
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
    const SDL_GPUVertexBufferDescription map_vb{0,16,SDL_GPU_VERTEXINPUTRATE_VERTEX,0};
    const SDL_GPUVertexAttribute map_attrs[]{attrs[0],{1,0,SDL_GPU_VERTEXELEMENTFORMAT_UINT,12}};
    auto map_layout=[&](SDL_GPUGraphicsPipelineCreateInfo pi,SDL_GPUShader* shader) {
        pi.vertex_shader=shader;
        pi.vertex_input_state.vertex_buffer_descriptions=&map_vb;
        pi.vertex_input_state.vertex_attributes=map_attrs;
        pi.vertex_input_state.num_vertex_attributes=shader==shadow_vs?1:2;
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


    // Shadows (static + instanced props)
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
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.rasterizer_state.enable_depth_bias = true;
        pi.rasterizer_state.depth_bias_constant_factor = 1.8f;
        pi.rasterizer_state.depth_bias_slope_factor = 2.5f;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        pi.vertex_input_state.num_vertex_attributes=1;
        shadow_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        map_shadow_pipeline_=map_layout(pi,shadow_vs);

        pi.vertex_shader = prop_shadow_vs;
        pi.vertex_input_state.vertex_buffer_descriptions = prop_vb_descs;
        pi.vertex_input_state.num_vertex_buffers = 2;
        pi.vertex_input_state.vertex_attributes = prop_attrs;
        pi.vertex_input_state.num_vertex_attributes = 6;
        prop_shadow_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!shadow_pipeline_ || !prop_shadow_pipeline_) {
            throw std::runtime_error(std::string("Shadow pipelines failed: ") + SDL_GetError());
        }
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
    SDL_ReleaseGPUShader(device_,rad_cached_fs);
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

        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
        scene.world_cull_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        scene.world_nocull_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        scene.map_reflect_pipeline_=map_layout(pi,map_vs);

        auto no_color=hdr_desc;
        no_color.blend_state.enable_color_write_mask=true;
        no_color.blend_state.color_write_mask=0;
        for (auto mode : {SurfacePass::Opaque, SurfacePass::Depth, SurfacePass::Visible}) {
            // Keep clip coordinates bit-identical across depth and colour.
            auto surface=pi;
            surface.fragment_shader=mode==SurfacePass::Depth ? shadow_fs : (extra ? opaque_fs : base_opaque_fs);
            if (mode==SurfacePass::Depth) surface.target_info.color_target_descriptions=&no_color;
            if (mode==SurfacePass::Visible) {
                surface.depth_stencil_state.compare_op=SDL_GPU_COMPAREOP_EQUAL;
                surface.depth_stencil_state.enable_depth_write=false;
            }
            for (int back=0;back<2;++back) {
                surface.rasterizer_state.cull_mode=back?SDL_GPU_CULLMODE_BACK:SDL_GPU_CULLMODE_NONE;
                auto& layouts=scene.surfaces_[int(mode)][back];
                layouts[0]=SDL_CreateGPUGraphicsPipeline(device_,&surface);
                if (!layouts[0]) throw std::runtime_error(std::string("Opaque surface: ")+SDL_GetError());
                layouts[1]=map_layout(surface,map_vs);
            }
        }

        if (!extra) {
            auto stage=pi;
            // Arcade uses a separate forward projection and clears to 1.
            stage.depth_stencil_state.compare_op=SDL_GPU_COMPAREOP_LESS;
            stage.vertex_shader=arcade_vs;
            stage.fragment_shader=arcade_fs;
            stage.vertex_input_state.num_vertex_attributes=3;
            stage.target_info.color_target_descriptions=&ldr_desc;
            arcade_pipeline_=SDL_CreateGPUGraphicsPipeline(device_,&stage);
            SDL_ReleaseGPUShader(device_,arcade_vs);
            SDL_ReleaseGPUShader(device_,arcade_fs);
            if(!arcade_pipeline_)throw std::runtime_error(std::string("Arcade pipeline: ")+SDL_GetError());
        }

        pi.target_info.color_target_descriptions = &hdr_alpha_desc;
        pi.depth_stencil_state.enable_depth_write = false;
        scene.ghost_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        // Props
        pi.vertex_shader = prop_vs;
        pi.fragment_shader = extra ? prop_fs : base_prop_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = prop_vb_descs;
        pi.vertex_input_state.num_vertex_buffers = 2;
        pi.vertex_input_state.vertex_attributes = prop_attrs;
        pi.vertex_input_state.num_vertex_attributes = 6;
        pi.target_info.color_target_descriptions = &hdr_desc;
        pi.depth_stencil_state.enable_depth_write = true;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        // Use the same vertex shader for both passes, including wind and LOD.
        // The colour pass tests the completed depth without changing it.
        auto fill=pi;
        fill.target_info.color_target_descriptions=&no_color;
        fill.fragment_shader=prop_depth_fs;
        scene.prop_depth_pipeline_=SDL_CreateGPUGraphicsPipeline(device_,&fill);
        auto light=pi;
        light.depth_stencil_state.enable_depth_write=false;
        light.depth_stencil_state.compare_op=SDL_GPU_COMPAREOP_EQUAL;
        scene.prop_visible_pipeline_=SDL_CreateGPUGraphicsPipeline(device_,&light);

        // Labels (signs)
        pi.vertex_shader = label_vs;
        pi.fragment_shader = extra ? label_fs : base_label_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = &label_vb_desc;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = label_attrs;
        pi.vertex_input_state.num_vertex_attributes = 5;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        scene.label_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        if (!scene.world_cull_pipeline_ || !scene.world_nocull_pipeline_ || !scene.ghost_pipeline_ ||
            !scene.prop_depth_pipeline_ || !scene.prop_visible_pipeline_ || !scene.label_pipeline_) {
            throw std::runtime_error(std::string("World/prop/label pipelines failed: ") + SDL_GetError());
        }
    }

    // Rain, Motes, Puddles, Tire Tracks, Tire Particles, Wake, Glows
    {
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_LINELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &hdr_alpha_desc;
        pi.target_info.has_depth_stencil_target = true;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        pi.depth_stencil_state.enable_depth_test = true;
        pi.depth_stencil_state.enable_depth_write = false;
        pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER;

        pi.vertex_shader = rain_vs;
        pi.fragment_shader = rain_fs;
        rain_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.vertex_shader = mote_vs;
        pi.fragment_shader = mote_fs;
        mote_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        pi.vertex_shader = glow_vs;
        pi.fragment_shader = glow_fs;
        pi.target_info.color_target_descriptions = &hdr_add_desc;
        glow_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        pi.target_info.color_target_descriptions = &hdr_alpha_desc;
        pi.vertex_shader = puddle_vs;
        pi.fragment_shader = puddle_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = &vb_desc;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = attrs;
        pi.vertex_input_state.num_vertex_attributes = 4;
        puddle_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        SDL_GPUVertexBufferDescription inst48_desc{0, 48, SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};
        SDL_GPUVertexAttribute inst48_attrs[3] = {
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0},
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16},
            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32},
        };
        pi.vertex_input_state.vertex_buffer_descriptions = &inst48_desc;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = inst48_attrs;
        pi.vertex_input_state.num_vertex_attributes = 3;

        pi.vertex_shader = tire_track_vs;
        pi.fragment_shader = tire_track_fs;
        tire_track_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        pi.vertex_shader = tire_particle_vs;
        pi.fragment_shader = tire_particle_fs;
        tire_particle_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        SDL_GPUVertexBufferDescription wake_vb_desc{0, 12, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        SDL_GPUVertexAttribute wake_attr{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0};
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_LINELIST;
        pi.vertex_shader = wake_vs;
        pi.fragment_shader = wake_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = &wake_vb_desc;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = &wake_attr;
        pi.vertex_input_state.num_vertex_attributes = 1;
        wake_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);

        if (!rain_pipeline_ || !mote_pipeline_ || !puddle_pipeline_ ||
            !tire_track_pipeline_ || !tire_particle_pipeline_ || !wake_pipeline_ || !glow_pipeline_) {
            throw std::runtime_error(std::string("Effects pipelines failed: ") + SDL_GetError());
        }
    }

    // Post-processing pipelines
    ssao_pipeline_ = make_fullscreen(post_vs, ssao_fs, &ao_desc, 1, false, "SSAO");
    ssao_blur_pipeline_ = make_fullscreen(post_vs, ssao_blur_fs, &ao_desc, 1, false, "SSAOBlur");
    bloom_prefilter_pipeline_ = make_fullscreen(post_vs, bloom_pre_fs, &hdr_desc, 1, false, "BloomPre");
    bloom_down_pipeline_ = make_fullscreen(post_vs, bloom_down_fs, &hdr_desc, 1, false, "BloomDown");
    bloom_up_pipeline_ = make_fullscreen(post_vs, bloom_up_fs, &hdr_desc, 1, false, "BloomUp");
    tone_pipeline_ = make_fullscreen(post_vs, tone_fs, &ldr_desc, 1, false, "Tone");
    history_failed_=history_reported_=false;
    history_pipeline_error_.clear();
    if (SDL_GPUTextureSupportsFormat(device_,SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT,
            SDL_GPU_TEXTURETYPE_2D,SDL_GPU_TEXTUREUSAGE_COLOR_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER)) {
        auto history_desc=hdr_desc;
        history_desc.format=SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        SDL_GPUShader* temporal=nullptr;
        try {
            temporal=load_shader(spv("temporal.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,3);
            temporal_pipeline_=make_fullscreen(post_vs,temporal,&history_desc,1,false,"Temporal");
        } catch(const std::runtime_error& e) {
            history_pipeline_error_=e.what();
        }
        if (temporal) SDL_ReleaseGPUShader(device_,temporal);
    }
    fxaa_swapchain_pipeline_ = make_fullscreen(post_vs, fxaa_fs, &sw_desc, 1, false, "FXAASwapchain");
    fxaa_capture_pipeline_ = make_fullscreen(post_vs, fxaa_fs, &ldr_desc, 1, false, "FXAACapture");
    auto* motion=load_shader(spv("motion.frag.spv"),SDL_GPU_SHADERSTAGE_FRAGMENT,1,1);
    motion_swapchain_pipeline_=make_fullscreen(post_vs,motion,&sw_desc,1,false,"MotionSwapchain");
    motion_capture_pipeline_=make_fullscreen(post_vs,motion,&ldr_desc,1,false,"MotionCapture");
    SDL_ReleaseGPUShader(device_,motion);

    // HUD pipelines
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

        SDL_GPUVertexBufferDescription hvb{0, sizeof(HudVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        SDL_GPUVertexAttribute hattrs[3] = {
            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 6 * sizeof(float)},
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 0},
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 2 * sizeof(float)},
        };
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = hud_vs;
        pi.fragment_shader = hud_fs;
        pi.vertex_input_state.vertex_buffer_descriptions = &hvb;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = hattrs;
        pi.vertex_input_state.num_vertex_attributes = 3;
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.target_info.num_color_targets = 1;
        pi.target_info.color_target_descriptions = &sw_alpha;
        hud_swapchain_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        pi.target_info.color_target_descriptions = &ldr_alpha;
        hud_capture_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &pi);
        if (!hud_swapchain_pipeline_ || !hud_capture_pipeline_) {
            throw std::runtime_error(std::string("HUD pipelines failed: ") + SDL_GetError());
        }
    }

    // Release shaders immediately after pipeline creation
    for (SDL_GPUShader* sh : {
             post_vs, cloud_bake_fs, sky_vs, sky_fs, world_vs, map_vs, map_field_vs, prop_vs, label_vs,
             base_sky_fs, base_opaque_fs, base_world_fs, base_label_fs,
             opaque_fs, world_fs, prop_fs, base_prop_fs, prop_depth_fs, label_fs, shadow_vs, prop_shadow_vs, shadow_fs,
             field_depth_vs, prop_field_depth_vs, field_depth_fs, field_gather_fs,
             rad_inject_fs, rad_transfer_fs, rain_vs, rain_fs, mote_vs, mote_fs,
             puddle_vs, puddle_fs, tire_track_vs, tire_track_fs, tire_particle_vs, tire_particle_fs,
             wake_vs, wake_fs, glow_vs, glow_fs, ssao_fs, ssao_blur_fs,
             bloom_pre_fs, bloom_down_fs, bloom_up_fs, tone_fs, fxaa_fs, hud_vs, hud_fs}) {
        SDL_ReleaseGPUShader(device_, sh);
    }

    // Persistent targets & samplers
    {
        configure(choice_);

        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.layer_count_or_depth = 1;

        ci.width = kCanopyEdge; ci.height = kCanopyEdge;
        ci.num_levels = mip_levels_for(kCanopyEdge, kCanopyEdge);
        canopy_tex_ = SDL_CreateGPUTexture(device_, &ci);

        ci.num_levels = 1;
        ci.width = kProbeEdge; ci.height = kProbeEdge;
        floor_tex_ = SDL_CreateGPUTexture(device_, &ci);
        irradiance_tex_ = SDL_CreateGPUTexture(device_, &ci);

        ci.width = kRadEdge; ci.height = kRadEdge;
        rad_direct_tex_ = SDL_CreateGPUTexture(device_, &ci);
        rad_diffuse_tex_ = SDL_CreateGPUTexture(device_, &ci);
        rad_bounce1_tex_ = SDL_CreateGPUTexture(device_, &ci);
        rad_volume_tex_ = SDL_CreateGPUTexture(device_, &ci);

        SDL_GPUTextureCreateInfo rgi = ci;
        rgi.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        rad_grid_tex_ = SDL_CreateGPUTexture(device_, &rgi);

        SDL_GPUTextureCreateInfo fdi{};
        fdi.type = SDL_GPU_TEXTURETYPE_2D;
        fdi.format = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
        fdi.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        fdi.layer_count_or_depth = 1;
        fdi.num_levels = 1;
        fdi.width = kCanopyEdge; fdi.height = kCanopyEdge;
        canopy_depth_ = SDL_CreateGPUTexture(device_, &fdi);
        fdi.width = kProbeEdge; fdi.height = kProbeEdge;
        floor_depth_ = SDL_CreateGPUTexture(device_, &fdi);

        SDL_GPUTextureCreateInfo cld{};
        cld.type = SDL_GPU_TEXTURETYPE_2D;
        cld.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        cld.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        cld.width = kCloudTexSize; cld.height = kCloudTexSize;
        cld.layer_count_or_depth = 1;
        cld.num_levels = 1;
        cloud_density_tex_ = SDL_CreateGPUTexture(device_, &cld);

        SDL_GPUTransferBufferCreateInfo rtbi{};
        rtbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        rtbi.size = kRadEdge * kRadEdge * 4u;
        rad_grid_tb_ = SDL_CreateGPUTransferBuffer(device_, &rtbi);
        rad_staging_.assign(kRadEdge * kRadEdge * 4u, 0u);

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

        if (!far_shadow_target_ || !near_shadow_target_ || !cloud_density_tex_ ||
            !canopy_tex_ || !canopy_depth_ || !floor_tex_ || !floor_depth_ || !irradiance_tex_ ||
            !rad_grid_tex_ || !rad_direct_tex_ || !rad_diffuse_tex_ || !rad_bounce1_tex_ || !rad_volume_tex_ ||
            !rad_grid_tb_ || !shadow_cmp_sampler_ || !nearest_sampler_ || !linear_sampler_ ||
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
        ground_noise_tex_ = upload_r8_texture(kNoiseSize, kNoiseSize, noise_pixels.data());

        const std::uint8_t neutral_cover = 128u;
        default_cover_tex_ = upload_r8_texture(1u, 1u, &neutral_cover);

        const std::uint8_t zero_px[4] = {0u, 0u, 0u, 0u};
        default_zero_tex_ = upload_rgba8_texture(1u, 1u, zero_px);

        // Pre-allocate small wake line buffer (10 vertices * 3 floats = 120 bytes)
        SDL_GPUBufferCreateInfo wbi{};
        wbi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        wbi.size = 120u;
        wake_vb_ = SDL_CreateGPUBuffer(device_, &wbi);
        SDL_GPUTransferBufferCreateInfo wtbi{};
        wtbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        wtbi.size = 120u;
        wake_tb_ = SDL_CreateGPUTransferBuffer(device_, &wtbi);
    }

    rider_layout_.bike.rear = {pack.rear[0], pack.rear[1], pack.rear[2]};
    rider_layout_.bike.front = {pack.front[0], pack.front[1], pack.front[2]};
    rider_layout_.bike.pivot = {pack.pivot[0], pack.pivot[1], pack.pivot[2]};
    rider_layout_.bike.tyre_radius = pack.tyre_radius;

    for (const auto& sm : pack.submeshes) {
        if (!MeshUpload::vehicle_mesh(sm)) continue;
        if (sm.name == "bike_body") rider_layout_.bike_body = {{}, sm.vertices, sm.indices};
        const bool back_cull = (sm.flags & SubmeshData::kFlagBackCull) != 0u;
        bike_meshes_[sm.name] = upload_mesh_buffers(
            sm.name, sm.material_id, sm.vertices, sm.indices, sm.chunks, back_cull, false);
    }
    rider_layout_.stock_bike_parts = inspect_bike_parts(bike_meshes_);
    replace_map_meshes(pack, false, roadside, signs,light);
}

void GpuRenderer::set_bicycle_style(const MeshPack& pack,Vec3 grip) {
    replace_vehicle_meshes(pack,player_bike_);
    rider_layout_.has_player_bike_style = true;
    rider_layout_.player_bike_empty = player_bike_.empty();
    rider_layout_.bike_grip = grip;
    rider_layout_.player_bike_parts = inspect_bike_parts(player_bike_);
}

void GpuRenderer::set_trail_style(const MeshPack& pack) {
    replace_vehicle_meshes(pack,player_trail_);
    rider_layout_.has_player_trail_style = !player_trail_.empty();
}

void GpuRenderer::replace_vehicle_meshes(const MeshPack& pack,decltype(player_trail_)& dest) {
    decltype(player_bike_) next;
    auto release=[&] {
        for (auto& [_,m]:next) {
            if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_,m.vertex_buffer);
            if (m.index_buffer) SDL_ReleaseGPUBuffer(device_,m.index_buffer);
        }
    };
    try {
        for (const auto& sm:pack.submeshes) {
            auto& part=next[sm.name];
            part=upload_mesh_buffers(sm.name,5,sm.vertices,sm.indices,{},false,false);
        }
    } catch (...) { release(); throw; }
    dest.swap(next);
    release();
}

void GpuRenderer::load_traffic_pack(const MeshPack& pack) {
    traffic_meshes_.reserve(pack.submeshes.size());
    for (const auto& sm:pack.submeshes) {
        traffic_meshes_.push_back(upload_mesh_buffers(sm.name,13,sm.vertices,sm.indices,{},false,false));
    }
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
    rider_layout_.has_trail_pack = false;
    for (int i = 0; i <= 5; ++i) {
        const auto& sm = *pack.find(trail_rider_mesh_name(i));
        const auto& rest = rider_layout_.trail_bodies[0];
        if (i && (sm.vertices.size() != rest.vertices.size() || sm.indices != rest.indices)) {
            // Unknown topology can still use the original static foot poses.
            rider_layout_.trail_bodies = {};
            break;
        }
        rider_layout_.trail_bodies[i] = {{}, sm.vertices, sm.indices};
    }
    for (auto& [_, m] : trail_meshes_) {
        if (m.vertex_buffer) SDL_ReleaseGPUBuffer(device_, m.vertex_buffer);
        if (m.index_buffer) SDL_ReleaseGPUBuffer(device_, m.index_buffer);
    }
    trail_meshes_.clear();
    rider_layout_.trail.rear = {pack.rear[0], pack.rear[1], pack.rear[2]};
    rider_layout_.trail.front = {pack.front[0], pack.front[1], pack.front[2]};
    rider_layout_.trail.pivot = {pack.pivot[0], pack.pivot[1], pack.pivot[2]};
    rider_layout_.trail.swing_pivot = kTrailSwingPivot;
    rider_layout_.trail.tyre_radius = pack.tyre_radius > 0.0f ? pack.tyre_radius : kTrailTyreRadius;
    for (const auto& sm : pack.submeshes) {
        if (sm.name.rfind("trail_", 0) != 0) continue;
        const bool back_cull = (sm.flags & SubmeshData::kFlagBackCull) != 0u;
        trail_meshes_[sm.name] = upload_mesh_buffers(
            sm.name, sm.material_id, sm.vertices, sm.indices, sm.chunks, back_cull, false);
    }
    rider_layout_.has_trail_pack = true;
}

bool GpuRenderer::has_vehicle_pack(VehicleId vehicle) const {
    return (vehicle == VehicleId::Trail) ? rider_layout_.has_trail_pack : !bike_meshes_.empty();
}

void GpuRenderer::release_prop_protos(std::vector<GpuPropProto>& protos) {
    if (!device_) return;
    for (auto& p : protos) {
        if (p.vb) SDL_ReleaseGPUBuffer(device_, p.vb);
        if (p.ib) SDL_ReleaseGPUBuffer(device_, p.ib);
        if (p.far_vb) SDL_ReleaseGPUBuffer(device_, p.far_vb);
        if (p.far_ib) SDL_ReleaseGPUBuffer(device_, p.far_ib);
    }
    protos.clear();
}

void GpuRenderer::release_sign_groups(std::vector<GpuSignGroup>& groups) {
    if (!device_) return;
    for (auto& g : groups) {
        if (g.texture) SDL_ReleaseGPUTexture(device_, g.texture);
        if (g.mesh.vertex_buffer) SDL_ReleaseGPUBuffer(device_, g.mesh.vertex_buffer);
        if (g.mesh.index_buffer) SDL_ReleaseGPUBuffer(device_, g.mesh.index_buffer);
    }
    groups.clear();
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
    :transfer(std::make_unique<MeshUpload>(renderer.device_,page_bytes)),owner(renderer) {}

bool GpuRenderer::StagedMap::advance(MapUploadStats* measurement,bool blocking) {
    if(!transfer) return true;
    const auto start=SteadyClock::now();
    const bool done=transfer->advance(blocking);
    if(measurement) {
        ++measurement->upload_frames;
        measurement->finish_ms+=ms_since(start);
        measurement->staging_bytes=transfer->staging_bytes();
        measurement->upload_blocks=transfer->block_count();
        if(done) measurement->overlap=query_process_memory(owner.device_name());
    }
    if(done) transfer.reset();
    return done;
}

GpuRenderer::StagedMap::~StagedMap() {
    if (cover) SDL_ReleaseGPUTexture(owner.device_,cover);
    owner.release_buffers(meshes);
    owner.release_buffers(puddles);
    owner.release_prop_protos(props);
    owner.release_sign_groups(signs);
}

double GpuRenderer::replace_map_meshes(
    const MeshPack& pack,bool inject_upload_fail,const PropPack* props,const SignPack* signs,
    RadianceGrid* prepared_light,MapUploadStats* measurement) {
    const auto t0=SteadyClock::now();
    std::optional<RadianceGrid> initial;
    if(!prepared_light) prepared_light=&initial.emplace(RadianceGrid::prepare(pack));
    auto next=stage_resources(pack,props,signs,measurement,inject_upload_fail,MeshUpload::page_limit);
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
        auto& batch=*next->transfer;
        auto upload=[&](const std::string& name, std::uint32_t material,
                        const std::vector<float>& vertices,const std::vector<std::uint32_t>& indices,
                        const std::vector<MeshChunk>& chunks,bool cull,bool spatial) {
            return upload_mesh_buffers(name,material,vertices,indices,chunks,cull,spatial,.65f,0.f,&batch);
        };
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
                                                v.indices.data(),Uint32(v.indices.size()),&batch));
                if(!v.attributes.empty()) {
                    auto& uploaded=staged.back();
                    SDL_GPUBufferCreateInfo info{SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,Uint32(v.attributes.size()),0};
                    uploaded.attributes=SDL_CreateGPUBuffer(device_,&info);
                    if(!uploaded.attributes) throw std::runtime_error(std::string("Map attributes: ")+SDL_GetError());
                    batch.write(uploaded.attributes,v.attributes.data(),info.size);
                    uploaded.gpu_bytes+=info.size;
                }
            } else {
                staged.push_back(upload(
                    sm.name, sm.material_id, sm.vertices, sm.indices, sm.chunks, back_cull, spatial_chunk));
            }
            if (sm.material_id == 4u && sm.vertex_count > 0u) {
                if (!next->wet) {
                    double sum_y = 0.0;
                    const std::size_t sample_n = std::min<std::size_t>(sm.vertex_count, 256u);
                    for (std::size_t k = 0; k < sample_n; ++k) {
                        sum_y += static_cast<double>(sm.vertices[k * 11u + 1u]);
                    }
                    next->level = static_cast<float>(sum_y / static_cast<double>(sample_n));
                    next->wet = true;
                }
                collect_water_patches(sm.vertices, sm.indices, next->water);
            }
            ++uploaded_static;
            if (inject_upload_fail && uploaded_static == 1u) {
                batch.finish();
                throw std::runtime_error("Injected GPU upload failure after partial submesh upload");
            }
        }
        if (pack.cover_size > 0u &&
            pack.cover_pixels.size() == static_cast<std::size_t>(pack.cover_size) * static_cast<std::size_t>(pack.cover_size)) {
            const auto start=Clock::now();
            next->cover = upload_r8_texture(pack.cover_size,pack.cover_size,pack.cover_pixels.data(),nullptr,&batch);
            if(measurement) {
                measurement->textures_ms+=ms_since(start);
                measurement->cover_bytes=pack.cover_pixels.size();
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
                gp.gpu_bytes = main_m.gpu_bytes;
                if (!proto.far_vertices.empty() && !proto.far_indices.empty()) {
                    GpuSubmesh far_m = upload(proto.name + "_far", 0u, proto.far_vertices, proto.far_indices, {}, false, false);
                    gp.far_vb = far_m.vertex_buffer;
                    gp.far_ib = far_m.index_buffer;
                    gp.far_index_count = far_m.index_count;
                    gp.gpu_bytes += far_m.gpu_bytes;
                }
            }
        }
        if (signs != nullptr) {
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
                gg.gpu_bytes = gg.mesh.gpu_bytes;
                for (auto w=sg.width,h=sg.height;;w=std::max(w/2,1u),h=std::max(h/2,1u)) {
                    gg.gpu_bytes+=std::size_t(w)*h*sg.layer_count*(sg.is_mask?1:4);
                    if(w==1 && h==1) break;
                }
                if(measurement) measurement->signs_bytes+=gg.gpu_bytes;
                gg.mesh.chunks.resize(sg.indices.size() / 6);
                for (std::size_t i = 0; i < gg.mesh.chunks.size(); ++i) {
                    auto& face = gg.mesh.chunks[i];
                    face.first_index = static_cast<std::uint32_t>(i * 6);
                    face.index_count = 6;
                    compute_mesh_aabb(std::span(sg.vertices).subspan(i * 60, 60), face.aabb_min, face.aabb_max, 15u);
                }
            }
        }
        if(measurement) {
            for(const auto& m:staged) measurement->geometry_bytes+=m.gpu_bytes;
            for(const auto& m:staged_puddles) measurement->geometry_bytes+=m.gpu_bytes;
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
    if(!next || next->transfer || &next->owner!=this) throw std::runtime_error("Invalid GPU map owner");
    auto id=pack.map_id, revision=pack.map_revision;
    const auto retire=SteadyClock::now();
    if(measurement) measurement->old_bytes=gpu_static_mesh_bytes();
    static_meshes_.swap(next->meshes);
    reference_map_.swap(id);
    reference_revision_.swap(revision);
    puddle_meshes_.swap(next->puddles);
    prop_protos_.swap(next->props);
    prop_scratch_={};
    uploaded_gates_.clear();
    uploaded_arrows_.clear();
    gate_uploaded_indices_=0;
    sign_groups_.swap(next->signs);
    water_chunks_.swap(next->water);
    lamp_sites_.swap(next->lamps);
    std::swap(ground_cover_tex_,next->cover);
    cover_origin_x_=ground_cover_tex_?pack.cover_origin_x:0.f;
    cover_origin_z_=ground_cover_tex_?pack.cover_origin_z:0.f;
    cover_inv_size_=ground_cover_tex_?1.f/float(pack.cover_size):0.f;
    radiance_grid_=std::move(light);
    reference_crc_=pack.crc32;
    refresh_transfer();
    has_water_=next->wet;
    water_level_=next->level;
    far_shadow_valid_=false;
    reflect_valid_=false;
    canopy_valid_=false;
    rad_valid_=false;
    rad_origin_valid_=false;
    ++map_generation_;
    // All uploads have been submitted. SDL defers destruction of old
    // resources until commands referencing them have completed.
    next.reset();
    if(measurement) measurement->retire_ms=ms_since(retire);
}

std::size_t GpuRenderer::gpu_static_mesh_bytes() const {
    std::size_t total = 0;
    if (transfer_tex_) total+=kRadEdge*kRadEdge*4u;
    for (const auto& m : static_meshes_) total += m.gpu_bytes;
    for (const auto& m : puddle_meshes_) total += m.gpu_bytes;
    for (const auto& p : prop_protos_) total += p.gpu_bytes;
    for (const auto& s : sign_groups_) total += s.gpu_bytes;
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
    std::vector<GpuSubmesh> next;
    next.reserve(model.submeshes.size());
    try {
        for (const auto& sm : model.submeshes) {
            next.push_back(upload_mesh_buffers(sm.name,6u,sm.vertices,sm.indices,{},true,false,sm.roughness,sm.metallic));
        }
    } catch(...) {
        for (auto& part:next) {
            SDL_ReleaseGPUBuffer(device_,part.vertex_buffer);
            SDL_ReleaseGPUBuffer(device_,part.index_buffer);
        }
        throw;
    }
    release_external_meshes();
    external_meshes_=std::move(next);
    far_shadow_valid_ = false;
}

void GpuRenderer::clear_external_model() {
    if (!device_) return;
    SDL_WaitForGPUIdle(device_);
    release_external_meshes();
    far_shadow_valid_ = false;
}

void GpuRenderer::configure(RenderChoice choice) {
    const RenderBudget next=choice.budget();
    if (!near_shadow_target_ || !far_shadow_target_ ||
        next.near_shadow!=budget_.near_shadow || next.far_shadow!=budget_.far_shadow) {
        SDL_GPUTextureCreateInfo si{};
        si.type=SDL_GPU_TEXTURETYPE_2D;
        si.format=SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
        si.usage=SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        si.layer_count_or_depth=1;
        si.num_levels=1;
        si.width=si.height=next.far_shadow;
        auto* far_map=SDL_CreateGPUTexture(device_,&si);
        si.width=si.height=next.near_shadow;
        auto* near_map=SDL_CreateGPUTexture(device_,&si);
        if (!far_map || !near_map) {
            const std::string error=SDL_GetError();
            if (far_map) SDL_ReleaseGPUTexture(device_,far_map);
            if (near_map) SDL_ReleaseGPUTexture(device_,near_map);
            throw std::runtime_error("Shadow targets: "+error);
        }
        if (far_shadow_target_) SDL_ReleaseGPUTexture(device_,far_shadow_target_);
        if (near_shadow_target_) SDL_ReleaseGPUTexture(device_,near_shadow_target_);
        far_shadow_target_=far_map;
        near_shadow_target_=near_map;
        far_shadow_valid_=false;
    }
    if (budget_.mirror_scale!=next.mirror_scale || budget_.mirror_edge!=next.mirror_edge ||
        budget_.full_bloom!=next.full_bloom || budget_.ao_step!=next.ao_step) {
        target_w_=0;
    }
    if (choice_.details()!=choice.details() || choice_.sky_lighting!=choice.sky_lighting ||
        choice_.surface_response!=choice.surface_response) {
        reflect_valid_=rad_valid_=false;
        lighting_key_=-1;
    }
    const bool transfer_changed=choice_.transfer_lighting!=choice.transfer_lighting || budget_.volume!=next.volume;
    budget_=next;
    if (choice_!=choice) previous_frame_={};
    if (!choice.temporal) {
        for (auto*& image:history_) if (image) {
            SDL_ReleaseGPUTexture(device_,image);
            image=nullptr;
        }
    }
    choice_=choice;
    if (transfer_changed) refresh_transfer();
}

void GpuRenderer::refresh_transfer() {
    transfer_resource_failed_=false;
    if (transfer_tex_) SDL_ReleaseGPUTexture(device_,transfer_tex_);
    transfer_tex_=nullptr;
    transfer_={};
    rad_valid_=rad_origin_valid_=reflect_valid_=false;
    if (!choice_.transfer_lighting || !budget_.volume || !radiance_grid_.valid()) return;
    try {
        transfer_.load(reference_map_,reference_revision_,reference_crc_);
    } catch(const std::exception& error) {
        transfer_resource_failed_=true;
        SDL_Log("Transfer cache unavailable: %s",error.what());
        return;
    }
    if (!transfer_.valid()) {
        SDL_Log("Transfer cache inactive (status=%d)",int(transfer_.status()));
        return;
    }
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
        transfer_={};
    } else {
        SDL_Log("Transfer cache ready: %s",reference_map_.c_str());
    }
}

void GpuRenderer::ensure_targets(std::uint32_t w, std::uint32_t h) {
    if (hdr_target_ && wet_scene_ && reflect_target_ && reflect_depth_ &&
        bloom_near_ && tone_target_ && depth_target_ &&
        target_w_ == w && target_h_ == h) {
        return;
    }
    auto rel = [&](SDL_GPUTexture*& t) {
        if (t) { SDL_ReleaseGPUTexture(device_, t); t = nullptr; }
    };
    rel(hdr_target_); rel(wet_scene_); rel(reflect_target_); rel(reflect_depth_);
    rel(ssao_raw_); rel(ssao_blur_);
    rel(bloom_near_); rel(bloom_mid_); rel(bloom_far_); rel(bloom_up_mid_); rel(bloom_up_near_);
    rel(tone_target_); rel(depth_target_);
    for (auto*& image:history_) rel(image);
    previous_frame_={};

    SDL_GPUTextureCreateInfo hi{};
    hi.type = SDL_GPU_TEXTURETYPE_2D;
    hi.format = hdr_format_;
    hi.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    hi.width = w; hi.height = h;
    hi.layer_count_or_depth = 1; hi.num_levels = 1;
    hdr_target_ = SDL_CreateGPUTexture(device_, &hi);

    wet_w_ = std::max(1u, w >> 2);
    wet_h_ = std::max(1u, h >> 2);
    SDL_GPUTextureCreateInfo wi = hi;
    wi.width = wet_w_; wi.height = wet_h_;
    wet_scene_ = SDL_CreateGPUTexture(device_, &wi);

    const double r_scale = std::min(budget_.mirror_scale, budget_.mirror_edge / static_cast<double>(std::max(w, h)));
    reflect_w_ = std::max(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(w) * r_scale)));
    reflect_h_ = std::max(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(h) * r_scale)));
    SDL_GPUTextureCreateInfo ri = hi;
    ri.width = reflect_w_; ri.height = reflect_h_;
    reflect_target_ = SDL_CreateGPUTexture(device_, &ri);

    bw4_ = std::max(2u, w >> 2); bh4_ = std::max(2u, h >> 2);
    bw8_ = std::max(2u, w >> 3); bh8_ = std::max(2u, h >> 3);
    bw16_ = std::max(2u, bw8_ >> 1); bh16_ = std::max(2u, bh8_ >> 1);
    SDL_GPUTextureCreateInfo bi = hi;
    bi.width = bw4_; bi.height = bh4_;
    bloom_near_ = SDL_CreateGPUTexture(device_, &bi);
    if (budget_.full_bloom) {
        bloom_up_near_ = SDL_CreateGPUTexture(device_, &bi);
        bi.width = bw8_; bi.height = bh8_;
        bloom_mid_ = SDL_CreateGPUTexture(device_, &bi);
        bloom_up_mid_ = SDL_CreateGPUTexture(device_, &bi);
        bi.width = bw16_; bi.height = bh16_;
        bloom_far_ = SDL_CreateGPUTexture(device_, &bi);
    }

    if (budget_.ao_step) {
        ao_w_ = std::max(1u, w / unsigned(budget_.ao_step));
        ao_h_ = std::max(1u, h / unsigned(budget_.ao_step));
        SDL_GPUTextureCreateInfo ai{};
        ai.type = SDL_GPU_TEXTURETYPE_2D;
        ai.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        ai.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ai.width = ao_w_; ai.height = ao_h_;
        ai.layer_count_or_depth = 1; ai.num_levels = 1;
        ssao_raw_ = SDL_CreateGPUTexture(device_, &ai);
        ssao_blur_ = SDL_CreateGPUTexture(device_, &ai);
    }

    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = w; ci.height = h;
    ci.layer_count_or_depth = 1; ci.num_levels = 1;
    tone_target_ = SDL_CreateGPUTexture(device_, &ci);

    SDL_GPUTextureCreateInfo di{};
    di.type = SDL_GPU_TEXTURETYPE_2D;
    di.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    di.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    di.width = w; di.height = h;
    di.layer_count_or_depth = 1; di.num_levels = 1;
    depth_target_ = SDL_CreateGPUTexture(device_, &di);

    SDL_GPUTextureCreateInfo rdi = di;
    rdi.width = reflect_w_; rdi.height = reflect_h_;
    rdi.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    reflect_depth_ = SDL_CreateGPUTexture(device_, &rdi);

    if (!hdr_target_ || !wet_scene_ || !reflect_target_ || !reflect_depth_ ||
        (budget_.ao_step && (!ssao_raw_ || !ssao_blur_)) || !bloom_near_ ||
        (budget_.full_bloom && (!bloom_mid_ || !bloom_far_ || !bloom_up_mid_ || !bloom_up_near_)) ||
        !tone_target_ || !depth_target_) {
        throw std::runtime_error(std::string("Failed to create GPU render targets: ") + SDL_GetError());
    }
    target_w_ = w;
    target_h_ = h;
    reflect_valid_ = false;
}

void GpuRenderer::ensure_dyn_mesh_buffers(
    SDL_GPUBuffer*& vb, SDL_GPUBuffer*& ib, SDL_GPUTransferBuffer*& tb,
    std::uint32_t& vb_cap, std::uint32_t& ib_cap, std::uint32_t& tb_cap,
    std::uint32_t v_bytes, std::uint32_t i_bytes) {
    if (!vb || v_bytes > vb_cap) {
        if (vb) SDL_ReleaseGPUBuffer(device_, vb);
        vb_cap = std::max(v_bytes, 256u * 1024u);
        SDL_GPUBufferCreateInfo bi{SDL_GPU_BUFFERUSAGE_VERTEX, vb_cap, 0};
        vb = SDL_CreateGPUBuffer(device_, &bi);
    }
    if (!ib || i_bytes > ib_cap) {
        if (ib) SDL_ReleaseGPUBuffer(device_, ib);
        ib_cap = std::max(i_bytes, 64u * 1024u);
        SDL_GPUBufferCreateInfo bi{SDL_GPU_BUFFERUSAGE_INDEX, ib_cap, 0};
        ib = SDL_CreateGPUBuffer(device_, &bi);
    }
    const std::uint32_t total = v_bytes + i_bytes;
    if (!tb || total > tb_cap) {
        if (tb) SDL_ReleaseGPUTransferBuffer(device_, tb);
        tb_cap = std::max(total, 320u * 1024u);
        SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, tb_cap, 0};
        tb = SDL_CreateGPUTransferBuffer(device_, &ti);
    }
}

void GpuRenderer::ensure_dyn_vertex_buffer(
    SDL_GPUBuffer*& vb, SDL_GPUTransferBuffer*& tb,
    std::uint32_t& vb_cap, std::uint32_t& tb_cap,
    std::uint32_t v_bytes, std::uint32_t min_bytes, std::uint32_t extra_upload) {
    if (!vb || v_bytes > vb_cap) {
        if (vb) SDL_ReleaseGPUBuffer(device_, vb);
        vb_cap = std::max(v_bytes, min_bytes);
        SDL_GPUBufferCreateInfo bi{SDL_GPU_BUFFERUSAGE_VERTEX, vb_cap, 0};
        vb = SDL_CreateGPUBuffer(device_, &bi);
    }
    if (!tb || v_bytes+extra_upload > tb_cap) {
        if (tb) SDL_ReleaseGPUTransferBuffer(device_, tb);
        tb_cap = std::max(v_bytes+extra_upload, min_bytes);
        SDL_GPUTransferBufferCreateInfo ti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, tb_cap, 0};
        tb = SDL_CreateGPUTransferBuffer(device_, &ti);
    }
}

#include "render/arcade_pass.inl"

FrameGpuStats GpuRenderer::render_frame(const RenderFrameInput& input) {
    FrameGpuStats stats{};
    if (!input.cam || !input.rider) {
        throw std::invalid_argument("RenderFrameInput requires cam and rider");
    }
    view_history::begin_frame(previous_frame_,input.view_key,map_generation_,input.reset_history || arcade_time_>=0);
    const CameraFrame& cam = *input.cam;
    const Rider& rider = *input.rider;
    const WeatherKind weather = input.weather;
    const double time_sec = input.time_sec;
    const ExternalInstance* external = input.external;
    const std::string& capture_bmp_path = input.capture_bmp_path;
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
    const bool per_stage = (profile_mode == GpuProfileMode::PerStage);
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
        for (int i=0;i<3;++i) {
            wp.sun_color[i]*=atmosphere.direct;
            wp.fill_high[i]*=atmosphere.diffuse;
            wp.sky_low[i]=std::lerp(wp.sky_low[i],wp.fog[i],atmosphere.horizon*.6f);
        }
    }
    const int key = environment ? environment->light_key() : -1;
    const bool relight = key != lighting_key_;
    lighting_key_ = key;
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

    display_w_=sw_w;
    display_h_=sw_h;
    const auto scaled=[&](unsigned edge) { return std::max(1u, (edge*unsigned(choice_.scale)+50u)/100u); };
    ensure_targets(scaled(sw_w), scaled(sw_h));
    auto* display_source=tone_target_;
    if (choice_.temporal && !temporal_pipeline_ && !history_failed_) {
        SDL_Log("Temporal history unavailable: %s", history_pipeline_error_.empty()
                ? "RGBA16F render and sampling unsupported" : history_pipeline_error_.c_str());
        history_failed_=true;
    }
    const bool temporal=choice_.temporal && temporal_available() && arcade_time_<0;
    bool history_reused=false;
    bool submissions_ok=true;
    bool transfer_submitted=true;
    std::uint32_t transfer_bytes=0;
    std::uint64_t history_bytes=0;
    static const bool history_probe=[] {
        const auto* v=SDL_getenv("FZ_HISTORY_PROBE");
        return v && std::strcmp(v,"1")==0;
    }();
    if (!temporal) previous_frame_={};
    if (temporal && !history_[0]) {
        SDL_GPUTextureCreateInfo info{};
        info.type=SDL_GPU_TEXTURETYPE_2D;
        info.format=SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
        info.usage=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width=target_w_; info.height=target_h_;
        info.layer_count_or_depth=info.num_levels=1;
        for (auto*& image:history_) image=SDL_CreateGPUTexture(device_,&info);
        if (!history_[0] || !history_[1]) {
            history_failed_=true;
            SDL_Log("Temporal history unavailable: %s",SDL_GetError());
            for (auto*& image:history_) if (image) {
                SDL_ReleaseGPUTexture(device_,image);
                image=nullptr;
            }
        }
    }

    const bool extra=choice_.sky_lighting || choice_.surface_response || transfer_active();
    const auto& scene=scene_pipelines_[extra];
    const unsigned scene_samplers=extra?10u:9u;

    // HUD upload
    std::uint32_t hud_vert_count = 0;
    if (hud_verts != nullptr && !hud_verts->empty()) {
        const std::uint32_t hvb = static_cast<std::uint32_t>(hud_verts->size() * sizeof(HudVertex));
        hud_vert_count = static_cast<std::uint32_t>(hud_verts->size());
        const auto& font=ride_font_sheet();
        std::vector<FontSheet::Rect> rows;
        if (!font_tex_ || font.version()<font_version_) {
            auto* replacement=upload_r8_texture(font.side,font.side,font.mask.data(),&stats.font_wait_ms);
            if(font_tex_) SDL_ReleaseGPUTexture(device_,font_tex_);
            font_tex_=replacement;
            stats.glyphs=font.version();
            stats.font_bytes=font.side*font.side;
        } else if (font.version()!=font_version_) {
            rows=font.changes_since(font_version_);
            stats.glyphs=font.version()-font_version_;
        }
        // HUD vertices and new atlas rows share one cycled transfer mapping.
        // Old glyphs remain valid for every in-flight frame. Never cycle the
        // texture on a partial write, as that would discard unchanged texels.
        auto align4=[](Uint32 n) { return (n+3u)&~3u; };
        Uint32 end=hvb;
        for(auto r:rows) {
            end=align4(end)+align4(r.w)*r.h;
            stats.font_bytes+=r.w*r.h;
        }
        ensure_dyn_vertex_buffer(hud_vb_,hud_tb_,hud_vb_cap_,hud_tb_cap_,hvb,512u*1024u,end-hvb);
        auto* mapped=static_cast<Uint8*>(SDL_MapGPUTransferBuffer(device_,hud_tb_,true));
        if(!mapped) throw std::runtime_error("Cannot stage HUD");
        std::memcpy(mapped, hud_verts->data(), hvb);
        Uint32 offset=align4(hvb);
        for(auto r:rows) {
            for(unsigned y=0;y<r.h;++y) {
                std::memcpy(mapped+offset,font.mask.data()+(r.y+y)*font.side+r.x,r.w);
                offset+=align4(r.w);
            }
        }
        SDL_UnmapGPUTransferBuffer(device_, hud_tb_);
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(c);
        SDL_GPUTransferBufferLocation sv{hud_tb_, 0};
        SDL_GPUBufferRegion dv{hud_vb_, 0, hvb};
        SDL_UploadToGPUBuffer(copy, &sv, &dv, true);
        offset=align4(hvb);
        for(auto r:rows) {
            SDL_GPUTextureTransferInfo src{hud_tb_,offset,align4(r.w),r.h};
            SDL_GPUTextureRegion dst{font_tex_,0,0,r.x,r.y,0,r.w,r.h,1};
            SDL_UploadToGPUTexture(copy,&src,&dst,false);
            offset+=align4(r.w)*r.h;
        }
        SDL_EndGPUCopyPass(copy);
        font_version_=font.version();
        if (per_stage) submit_and_wait_ms(c);
    }

    // The arcade owns the full frame. Share the depth buffer and the final FXAA/HUD pass.
    if (arcade_time_>=0) {
        auto* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        draw_arcade(c);
        if (per_stage) stats.scene_pre_wet_ms=submit_and_wait_ms(c);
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
    scene_input.street = input.street;
    rider_pose_builder_.build(scene_input, rider_layout_, rider_draw_list_);

    // Upload player limbs (+ first-person grips appended to the same dynamic buffer)
    {
        const auto& limbs = rider_draw_list_.player_limbs;
        const auto& grip_mesh = rider_draw_list_.player_grips;
        const bool grips = rider_draw_list_.draw_grips;
        const std::uint32_t body_v = static_cast<std::uint32_t>(limbs.vertices.size() * sizeof(float));
        const std::uint32_t body_i = static_cast<std::uint32_t>(limbs.indices.size() * sizeof(std::uint32_t));
        const std::uint32_t lv = body_v + (grips ? static_cast<std::uint32_t>(grip_mesh.vertices.size() * sizeof(float)) : 0u);
        const std::uint32_t li = body_i + (grips ? static_cast<std::uint32_t>(grip_mesh.indices.size() * sizeof(std::uint32_t)) : 0u);
        if (lv > 0 && li > 0) {
            ensure_dyn_mesh_buffers(limb_vb_, limb_ib_, limb_tb_, limb_vb_cap_, limb_ib_cap_, limb_tb_cap_, lv, li);
            void* mapped = SDL_MapGPUTransferBuffer(device_, limb_tb_, true);
            if (body_v) std::memcpy(mapped, limbs.vertices.data(), body_v);
            if (body_i) std::memcpy(static_cast<char*>(mapped) + lv, limbs.indices.data(), body_i);
            if (grips) {
                std::memcpy(static_cast<char*>(mapped) + body_v, grip_mesh.vertices.data(), lv - body_v);
                std::memcpy(static_cast<char*>(mapped) + lv + body_i, grip_mesh.indices.data(), li - body_i);
            }
            SDL_UnmapGPUTransferBuffer(device_, limb_tb_);
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(c);
            SDL_GPUTransferBufferLocation sv{limb_tb_, 0};
            SDL_GPUBufferRegion dv{limb_vb_, 0, lv};
            SDL_UploadToGPUBuffer(copy, &sv, &dv, true);
            SDL_GPUTransferBufferLocation si{limb_tb_, lv};
            SDL_GPUBufferRegion di{limb_ib_, 0, li};
            SDL_UploadToGPUBuffer(copy, &si, &di, true);
            SDL_EndGPUCopyPass(copy);
            if (per_stage) stats.limbs_upload_ms = submit_and_wait_ms(c);
        }
    }

    // Upload street rider dynamic meshes (separate buffer per peer so poses cannot overwrite)
    if (rider_draw_list_.street_count > 0) {
        SDL_GPUCommandBuffer* upload = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(upload);
        for (std::size_t i = 0; i < rider_draw_list_.street_count; ++i) {
            const auto& mesh = rider_draw_list_.street_limbs[i];
            const auto lv = static_cast<std::uint32_t>(mesh.vertices.size() * sizeof(float));
            const auto li = static_cast<std::uint32_t>(mesh.indices.size() * sizeof(std::uint32_t));
            if (!lv || !li) continue;
            auto& b = peers_[i];
            ensure_dyn_mesh_buffers(b.vb, b.ib, b.tb, b.vc, b.ic, b.tc, lv, li);
            auto* target = static_cast<char*>(SDL_MapGPUTransferBuffer(device_, b.tb, true));
            if (!target) continue;
            std::memcpy(target, mesh.vertices.data(), lv);
            std::memcpy(target + lv, mesh.indices.data(), li);
            SDL_UnmapGPUTransferBuffer(device_, b.tb);
            SDL_GPUTransferBufferLocation sv{b.tb, 0}, si{b.tb, lv};
            SDL_GPUBufferRegion dv{b.vb, 0, lv}, di{b.ib, 0, li};
            SDL_UploadToGPUBuffer(copy, &sv, &dv, true);
            SDL_UploadToGPUBuffer(copy, &si, &di, true);
        }
        SDL_EndGPUCopyPass(copy);
        if (per_stage) stats.limbs_upload_ms += submit_and_wait_ms(upload);
    }

    // Upload timed ghost dynamic limbs
    if (rider_draw_list_.ghost_visible) {
        const auto& glimbs = rider_draw_list_.ghost_limbs;
        const auto gv = static_cast<std::uint32_t>(glimbs.vertices.size() * sizeof(float));
        const auto gi = static_cast<std::uint32_t>(glimbs.indices.size() * sizeof(std::uint32_t));
        if (gv > 0 && gi > 0) {
            ensure_dyn_mesh_buffers(ghost_limb_vb_, ghost_limb_ib_, ghost_limb_tb_,
                                    ghost_limb_vb_cap_, ghost_limb_ib_cap_, ghost_limb_tb_cap_, gv, gi);
            void* mapped = SDL_MapGPUTransferBuffer(device_, ghost_limb_tb_, true);
            std::memcpy(mapped, glimbs.vertices.data(), gv);
            std::memcpy(static_cast<char*>(mapped) + gv, glimbs.indices.data(), gi);
            SDL_UnmapGPUTransferBuffer(device_, ghost_limb_tb_);
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(c);
            SDL_GPUTransferBufferLocation sv{ghost_limb_tb_, 0};
            SDL_GPUBufferRegion dv{ghost_limb_vb_, 0, gv};
            SDL_UploadToGPUBuffer(copy, &sv, &dv, true);
            SDL_GPUTransferBufferLocation si{ghost_limb_tb_, gv};
            SDL_GPUBufferRegion di{ghost_limb_ib_, 0, gi};
            SDL_UploadToGPUBuffer(copy, &si, &di, true);
            SDL_EndGPUCopyPass(copy);
            if (per_stage) submit_and_wait_ms(c);
        }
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
                    return {limb_vb_, limb_ib_, static_cast<std::uint32_t>(rider_draw_list_.player_limbs.indices.size()), false};
                case RiderDynamicSlot::GhostLimbs:
                    return {ghost_limb_vb_, ghost_limb_ib_, static_cast<std::uint32_t>(rider_draw_list_.ghost_limbs.indices.size()), false};
                case RiderDynamicSlot::StreetPeer0:
                    return {peers_[0].vb, peers_[0].ib, static_cast<std::uint32_t>(rider_draw_list_.street_limbs[0].indices.size()), false};
                case RiderDynamicSlot::StreetPeer1:
                    return {peers_[1].vb, peers_[1].ib, static_cast<std::uint32_t>(rider_draw_list_.street_limbs[1].indices.size()), false};
                case RiderDynamicSlot::StreetPeer2:
                    return {peers_[2].vb, peers_[2].ib, static_cast<std::uint32_t>(rider_draw_list_.street_limbs[2].indices.size()), false};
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

    const FrustumPlanes cam_frustum = extract_frustum_planes_zo(cam.vp);
    // Route gates upload
    std::uint32_t gate_idx_count = 0;
    if (gates != nullptr && !gates->empty()) {
        visible_gates_.clear();
        const int count = static_cast<int>(gates->size());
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
            std::vector<float> gv;
            std::vector<std::uint32_t> gi;
            for(const auto& arrow:arrows) append_road_arrow(arrow,gv,gi);
            for(const auto& g:visible_gates_)
                append_gate_mesh(g.gate,g.terminal,g.active,g.workshop,gv,gi,g.finish);
            const std::uint32_t gvb = static_cast<std::uint32_t>(gv.size() * sizeof(float));
            const std::uint32_t gib = static_cast<std::uint32_t>(gi.size() * sizeof(std::uint32_t));
            gate_idx_count = static_cast<std::uint32_t>(gi.size());
            stats.gate_bytes=gvb+gib;
            ensure_dyn_mesh_buffers(gate_vb_, gate_ib_, gate_tb_, gate_vb_cap_, gate_ib_cap_, gate_tb_cap_, gvb, gib);
            void* mapped = SDL_MapGPUTransferBuffer(device_, gate_tb_, true);
            if (!mapped) throw std::runtime_error(std::string("Gate upload: ")+SDL_GetError());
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
            const std::uint32_t bytes = track_count * sizeof(TireTrackGpu);
            ensure_dyn_vertex_buffer(track_vb_, track_tb_, track_vb_cap_, track_tb_cap_, bytes, 32u * 1024u);
            void* mapped = SDL_MapGPUTransferBuffer(device_, track_tb_, true);
            std::memcpy(mapped, tire_effects->marks().data(), bytes);
            SDL_UnmapGPUTransferBuffer(device_, track_tb_);
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(c);
            SDL_GPUTransferBufferLocation src{track_tb_, 0};
            SDL_GPUBufferRegion dst{track_vb_, 0, bytes};
            SDL_UploadToGPUBuffer(cp, &src, &dst, true);
            SDL_EndGPUCopyPass(cp);
            if (per_stage) submit_and_wait_ms(c);
        }
        const auto& pts = tire_effects->active_particles();
        if (!pts.empty()) {
            particle_count = static_cast<std::uint32_t>(pts.size());
            const std::uint32_t bytes = particle_count * sizeof(TireParticleGpu);
            ensure_dyn_vertex_buffer(particle_vb_, particle_tb_, particle_vb_cap_, particle_tb_cap_, bytes, 16u * 1024u);
            void* mapped = SDL_MapGPUTransferBuffer(device_, particle_tb_, true);
            std::memcpy(mapped, pts.data(), bytes);
            SDL_UnmapGPUTransferBuffer(device_, particle_tb_);
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(c);
            SDL_GPUTransferBufferLocation src{particle_tb_, 0};
            SDL_GPUBufferRegion dst{particle_vb_, 0, bytes};
            SDL_UploadToGPUBuffer(cp, &src, &dst, true);
            SDL_EndGPUCopyPass(cp);
            if (per_stage) submit_and_wait_ms(c);
        }
    }
    if (wake != nullptr && wake->active && wake_vb_ && wake_tb_) {
        float wverts[30];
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
        void* mapped = SDL_MapGPUTransferBuffer(device_, wake_tb_, true);
        std::memcpy(mapped, wverts, sizeof(wverts));
        SDL_UnmapGPUTransferBuffer(device_, wake_tb_);
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(c);
        SDL_GPUTransferBufferLocation src{wake_tb_, 0};
        SDL_GPUBufferRegion dst{wake_vb_, 0, sizeof(wverts)};
        SDL_UploadToGPUBuffer(cp, &src, &dst, true);
        SDL_EndGPUCopyPass(cp);
        if (per_stage) submit_and_wait_ms(c);
        draw_wake = true;
    }

    // Shadow & camera frusta
    const double cam_fwd_len = std::max(std::hypot(cam.back.x, cam.back.z), 1e-6);
    const double cam_fwd_x = -cam.back.x / cam_fwd_len;
    const double cam_fwd_z = -cam.back.z / cam_fwd_len;
    const Vec3 far_center{rider.position.x + cam_fwd_x * 42.0, rider.position.y, rider.position.z + cam_fwd_z * 42.0};
    const Vec3 near_center{rider.position.x + cam_fwd_x * 7.0, rider.position.y + 0.5, rider.position.z + cam_fwd_z * 7.0};

    Mat4 far_light_vp;
    bool refresh_far_shadow = false;
    if (shadow_cache_enabled_) {
        const double moved = std::hypot(far_center.x - far_shadow_anchor_.x, far_center.z - far_shadow_anchor_.z);
        if (relight || !far_shadow_valid_ || far_shadow_weather_ != weather || moved > 10.0) {
            far_shadow_anchor_ = far_center;
            far_shadow_weather_ = weather;
            cached_far_light_vp_ = compute_light_vp(far_center, wp.sun, 145.0, 320.0, 720.0, budget_.far_shadow);
            far_shadow_valid_ = true;
            refresh_far_shadow = true;
        }
        far_light_vp = cached_far_light_vp_;
    } else {
        far_light_vp = compute_light_vp(far_center, wp.sun, 145.0, 320.0, 720.0, budget_.far_shadow);
        refresh_far_shadow = true;
    }
    const Mat4 near_light_vp = compute_light_vp(near_center, wp.sun, 22.0, 260.0, 353.0, budget_.near_shadow);

    const FrustumPlanes far_light_frustum = extract_frustum_planes_zo(far_light_vp);
    const FrustumPlanes near_light_frustum = extract_frustum_planes_zo(near_light_vp);

    // Check indirect lighting-field & radiance-volume refresh conditions
    constexpr float kFieldRecenterMeters=52.f;
    constexpr int kHeightSnap=RadianceGrid::kHeightSnap;
    const bool need_canopy = !canopy_valid_ || canopy_map_gen_ != map_generation_ ||
        std::abs(canopy_domain_[0] - static_cast<float>(cam.eye.x)) > kFieldRecenterMeters ||
        std::abs(canopy_domain_[2] - static_cast<float>(cam.eye.z)) > kFieldRecenterMeters ||
        std::abs((canopy_domain_[1] - 16.0f) - static_cast<float>(cam.eye.y)) > 40.0f;
    const bool need_irradiance = relight || need_canopy || canopy_weather_ != weather;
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
    const bool rad_moved = !rad_origin_valid_ || want_rx != rad_origin_x_ || want_ry != rad_origin_y_ || want_rz != rad_origin_z_;
    const bool need_rad = budget_.volume && radiance_grid_.valid() && (relight || need_canopy || rad_moved || rad_weather_ != weather || !rad_valid_);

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
                PropInstanceData out = inst;
                if (proto.is_avenue) out.flag = 3.0f;
                prop_upload.push_back(out);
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
                    prop_upload.push_back(inst);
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
        if (!prop_upload.empty()) {
            const std::uint32_t bytes = static_cast<std::uint32_t>(prop_upload.size() * sizeof(PropInstanceData));
            ensure_dyn_vertex_buffer(prop_inst_vb_, prop_inst_tb_, prop_inst_cap_, prop_inst_tb_cap_, bytes, 256u * 1024u);
            void* mapped = SDL_MapGPUTransferBuffer(device_, prop_inst_tb_, true);
            std::memcpy(mapped, prop_upload.data(), bytes);
            SDL_UnmapGPUTransferBuffer(device_, prop_inst_tb_);
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(c);
            SDL_GPUTransferBufferLocation src{prop_inst_tb_, 0};
            SDL_GPUBufferRegion dst{prop_inst_vb_, 0, bytes};
            SDL_UploadToGPUBuffer(cp, &src, &dst, true);
            SDL_EndGPUCopyPass(cp);
            if (per_stage) submit_and_wait_ms(c);
        }
    }

    const auto current_capacity=capacities();
    for (std::size_t i=0;i<current_capacity.size();++i)
        stats.prop_grown_buffers+=(current_capacity[i]>prior_capacity[i]);

    const Mat4 ident = mat4_identity();
    const bool draw_external = (external && external->visible && !external_meshes_.empty());
    const Mat4 ext_model = draw_external ? mat4_placement(external->position, 0.0, external->yaw, 0.0) : ident;

    // -------------------------------------------------------------------------
    // Pass 0: Indirect Lighting Field (canopy + floor + irradiance) & Radiance Volume
    // -------------------------------------------------------------------------
    if (need_canopy || need_irradiance || need_rad) {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        if (need_canopy) {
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
                IndexRuns runs{pass,stats.field_draws,stats.field_tris};
                runs.bind(mesh);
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
            SDL_GPUColorTargetInfo cct{canopy_tex_, 0, 0, {0, 0, 0, 0}, SDL_GPU_LOADOP_CLEAR, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
            SDL_GPUDepthStencilTargetInfo cdt{canopy_depth_, 1.0f, SDL_GPU_LOADOP_CLEAR, SDL_GPU_STOREOP_DONT_CARE, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_DONT_CARE, 0, false, 0, 0};
            SDL_GPURenderPass* cp = SDL_BeginGPURenderPass(c, &cct, 1, &cdt);
            SDL_PushGPUVertexUniformData(c, 0, canopy_domain_, sizeof(canopy_domain_));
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
            SDL_EndGPURenderPass(cp);
            SDL_GenerateMipmapsForGPUTexture(c, canopy_tex_);

            SDL_GPUColorTargetInfo fct{floor_tex_, 0, 0, {0, 0, 0, 0}, SDL_GPU_LOADOP_CLEAR, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
            SDL_GPUDepthStencilTargetInfo fdt{floor_depth_, 1.0f, SDL_GPU_LOADOP_CLEAR, SDL_GPU_STOREOP_DONT_CARE, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_DONT_CARE, 0, false, 0, 0};
            SDL_GPURenderPass* fp = SDL_BeginGPURenderPass(c, &fct, 1, &fdt);
            SDL_PushGPUVertexUniformData(c, 0, canopy_domain_, sizeof(canopy_domain_));
            for (const auto& m : static_meshes_) {
                if (m.material_id != 1u && m.material_id != 2u && m.material_id != 4u && m.material_id != 10u) continue;
                field(fp,m);
            }
            SDL_EndGPURenderPass(fp);
            canopy_valid_ = true;
            canopy_map_gen_ = map_generation_;
            ++canopy_rev_;
        }

        if (need_irradiance) {
            SDL_GPUColorTargetInfo ict{irradiance_tex_, 0, 0, {0, 0, 0, 0}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
            SDL_GPURenderPass* ip = SDL_BeginGPURenderPass(c, &ict, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(ip, field_gather_pipeline_);
            SDL_GPUTextureSamplerBinding fbs[2] = {{canopy_tex_, linear_sampler_}, {floor_tex_, linear_sampler_}};
            SDL_BindGPUFragmentSamplers(ip, 0, fbs, 2);
            FieldGatherUBO fg{};
            fg.sun[0] = wp.sun[0]; fg.sun[1] = wp.sun[1]; fg.sun[2] = wp.sun[2];
            fg.key[0] = wp.sun_color[0]; fg.key[1] = wp.sun_color[1]; fg.key[2] = wp.sun_color[2];
            fg.sky[0] = wp.fill_high[0]; fg.sky[1] = wp.fill_high[1]; fg.sky[2] = wp.fill_high[2];
            SDL_PushGPUFragmentUniformData(c, 0, &fg, sizeof(fg));
            SDL_DrawGPUPrimitives(ip, 3, 1, 0, 0);
            SDL_EndGPURenderPass(ip);
            canopy_weather_ = weather;
        }

        if (need_rad) {
            if (rad_moved) {
                radiance_grid_.extract(want_rx, want_ry, want_rz, rad_staging_.data());
                void* mapped = SDL_MapGPUTransferBuffer(device_, rad_grid_tb_, true);
                std::memcpy(mapped, rad_staging_.data(), rad_staging_.size());
                SDL_UnmapGPUTransferBuffer(device_, rad_grid_tb_);
                SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(c);
                SDL_GPUTextureTransferInfo src{rad_grid_tb_, 0, kRadEdge, kRadEdge};
                SDL_GPUTextureRegion dst{};
                dst.texture = rad_grid_tex_;
                dst.w = kRadEdge; dst.h = kRadEdge; dst.d = 1;
                SDL_UploadToGPUTexture(cp, &src, &dst, true);
                SDL_EndGPUCopyPass(cp);
                if (transfer_active()) {
                    // Cycle after recording the geometry upload. The previous
                    // mapping must live until the GPU has consumed it.
                    auto* data=static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(device_,rad_grid_tb_,true));
                    if (data) {
                        transfer_.extract(want_rx,want_ry,want_rz,data);
                        SDL_UnmapGPUTransferBuffer(device_,rad_grid_tb_);
                        auto* upload=SDL_BeginGPUCopyPass(c);
                        dst.texture=transfer_tex_;
                        SDL_UploadToGPUTexture(upload,&src,&dst,true);
                        SDL_EndGPUCopyPass(upload);
                        transfer_bytes=dst.w*dst.h*4u; // One RGBA8 visibility atlas.
                    } else {
                        SDL_Log("Transfer visibility staging unavailable: %s",SDL_GetError());
                        transfer_resource_failed_=true;
                        SDL_ReleaseGPUTexture(device_,transfer_tex_);
                        transfer_tex_=nullptr;
                        transfer_={};
                    }
                }
                rad_origin_x_ = want_rx;
                rad_origin_y_ = want_ry;
                rad_origin_z_ = want_rz;
                rad_origin_valid_ = true;
            }
            // Inject
            {
                SDL_GPUColorTargetInfo rcts[2] = {
                    {rad_direct_tex_, 0, 0, {0, 0, 0, 0}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0},
                    {rad_diffuse_tex_, 0, 0, {0, 0, 0, 0}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0},
                };
                SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(c, rcts, 2, nullptr);
                SDL_BindGPUGraphicsPipeline(rp,transfer_active()?rad_cached_pipeline_:rad_inject_pipeline_);
                SDL_GPUTextureSamplerBinding rbs[]={{rad_grid_tex_,nearest_sampler_},{floor_tex_,linear_sampler_},
                                                    {transfer_tex_,nearest_sampler_}};
                SDL_BindGPUFragmentSamplers(rp,0,rbs,transfer_active()?3:2);
                RadInjectUBO ru{};
                ru.sun[0] = wp.sun[0]; ru.sun[1] = wp.sun[1]; ru.sun[2] = wp.sun[2];
                ru.key[0] = wp.sun_color[0]; ru.key[1] = wp.sun_color[1]; ru.key[2] = wp.sun_color[2];
                ru.sky[0] = wp.fill_high[0]; ru.sky[1] = wp.fill_high[1]; ru.sky[2] = wp.fill_high[2];
                ru.params[0] = canopy_domain_[1] - static_cast<float>(want_ry);
                ru.params[1] = std::max(wp.headlight, 0.34f * wp.wetness);
                ru.params[2] = std::max(wp.headlight, 0.88f * wp.wetness);
                ru.params[3] = 0.0f;
                SDL_PushGPUFragmentUniformData(c, 0, &ru, sizeof(ru));
                SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
                SDL_EndGPURenderPass(rp);
            }
            // Bounce 1 & 2
            for (int pass_i = 0; pass_i < 2; ++pass_i) {
                SDL_GPUColorTargetInfo bct{pass_i == 0 ? rad_bounce1_tex_ : rad_volume_tex_, 0, 0, {0, 0, 0, 0}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
                SDL_GPURenderPass* bp = SDL_BeginGPURenderPass(c, &bct, 1, nullptr);
                SDL_BindGPUGraphicsPipeline(bp, rad_transfer_pipeline_);
                SDL_GPUTextureSamplerBinding bbs[2] = {
                    {pass_i == 0 ? rad_direct_tex_ : rad_bounce1_tex_, nearest_sampler_},
                    {rad_diffuse_tex_, nearest_sampler_},
                };
                SDL_BindGPUFragmentSamplers(bp, 0, bbs, 2);
                const float tp[4] = {pass_i == 0 ? 0.0f : 1.0f, 0.0f, 0.0f, 0.0f};
                SDL_PushGPUFragmentUniformData(c, 0, tp, sizeof(tp));
                SDL_DrawGPUPrimitives(bp, 3, 1, 0, 0);
                SDL_EndGPURenderPass(bp);
            }
            rad_valid_ = true;
            rad_weather_ = weather;
            rad_last_canopy_rev_ = canopy_rev_;
            ++rad_rev_;
        }
        if (per_stage) stats.indirect_ms = submit_and_wait_ms(c,&transfer_submitted);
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
        std::vector<NearLamp> near_lamps;
        near_lamps.reserve(16);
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
    const float rear_strength = std::max(wp.lamp_level, brake_k * 0.78f);
    if (rear_strength > 0.01f && glow_count < 6) {
        const Vec3 rear_lamp = rider_draw_list_.rear_lamp_world;
        glow.light_site[glow_count][0] = static_cast<float>(rear_lamp.x);
        glow.light_site[glow_count][1] = static_cast<float>(rear_lamp.y);
        glow.light_site[glow_count][2] = static_cast<float>(rear_lamp.z);
        glow.light_rgb[glow_count][0] = static_cast<float>(mix(0.95, 4.4, brake_k)) * rear_strength;
        glow.light_rgb[glow_count][1] = static_cast<float>(mix(0.056, 0.19, brake_k)) * rear_strength;
        glow.light_rgb[glow_count][2] = static_cast<float>(mix(0.031, 0.064, brake_k)) * rear_strength;
        glow.light_lens[glow_count][0] = static_cast<float>(-fwd_dir.x);
        glow.light_lens[glow_count][2] = static_cast<float>(-fwd_dir.z);
        glow.light_lens[glow_count][3] = 0.045f;
        ++glow_count;
    }

    auto draw_chunked_indices = [&](SDL_GPURenderPass* pass, const GpuSubmesh& m, const FrustumPlanes& frustum,
                                    bool allow_lod, double max_dist_sq,
                                    std::uint32_t& draw_calls, std::uint32_t& tris) {
        IndexRuns runs{pass,draw_calls,tris};
        runs.bind(m);
        if (m.chunks.empty()) {
            if (max_dist_sq < 1e17 &&
                (aabb_horiz_dist_sq(cam.eye, m.aabb_min, m.aabb_max) > max_dist_sq ||
                 !aabb_intersects_frustum(frustum, m.aabb_min, m.aabb_max))) return;
            runs.append(0,m.index_count);
            runs.flush();
            return;
        }
        const double lod_sq = (m.material_id == 0u) ? (162.0 * 162.0) : ((m.material_id == 1u) ? (196.0 * 196.0) : 1e18);
        for (const auto& ch : m.chunks) {
            const double d2 = aabb_horiz_dist_sq(cam.eye, ch.aabb_min, ch.aabb_max);
            if (max_dist_sq < 1e17 && d2 > max_dist_sq) continue;
            if (!aabb_intersects_frustum(frustum, ch.aabb_min, ch.aabb_max)) continue;
            const bool use_far = allow_lod && ch.far_index_count > 0u && d2 > lod_sq;
            const std::uint32_t fi = use_far ? ch.far_first_index : ch.first_index;
            const std::uint32_t fc = use_far ? ch.far_index_count : ch.index_count;
            runs.append(fi,fc,ch.base_vertex);
        }
        runs.flush();
    };

    // -------------------------------------------------------------------------
    // Pass 1: 2-Cascade Directional Shadow Maps (Far cached + Near per frame)
    // -------------------------------------------------------------------------
    {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        ShadowUBO subo{};
        auto draw_shadow_static = [&](SDL_GPURenderPass* spass, const Mat4& vp_mat, const FrustumPlanes& frustum,
                                      const std::vector<PropDrawSpan>& pspans) {
            std::memcpy(subo.light_vp, vp_mat.m.data(), sizeof(subo.light_vp));
            std::memcpy(subo.model, ident.m.data(), sizeof(subo.model));
            SDL_PushGPUVertexUniformData(c, 0, &subo, sizeof(subo));
            for (const auto& m : static_meshes_) {
                if (m.material_id == 4u || m.material_id == 7u) continue;
                SDL_BindGPUGraphicsPipeline(spass,m.attributes?map_shadow_pipeline_:shadow_pipeline_);
                draw_chunked_indices(spass, m, frustum, false, 1e18, stats.draw_calls_shadow, stats.tris_shadow);
            }
            if (!pspans.empty() && prop_inst_vb_) {
                SDL_BindGPUGraphicsPipeline(spass, prop_shadow_pipeline_);
                SDL_PushGPUVertexUniformData(c, 0, &subo, sizeof(subo));
                for (const auto& sp : pspans) {
                    const auto& pr = prop_protos_[sp.proto_idx];
                    SDL_GPUBufferBinding vbbs[2] = {{pr.vb, 0}, {prop_inst_vb_, 0}};
                    SDL_GPUBufferBinding ibb{pr.ib, 0};
                    SDL_BindGPUVertexBuffers(spass, 0, vbbs, 2);
                    SDL_BindGPUIndexBuffer(spass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
                    SDL_DrawGPUIndexedPrimitives(spass, pr.index_count, sp.count, 0, 0, sp.first_instance);
                    ++stats.draw_calls_shadow;
                    stats.tris_shadow += (pr.index_count / 3) * sp.count;
                }
            }
        };
        auto draw_shadow_dynamic = [&](SDL_GPURenderPass* spass, const Mat4& vp_mat) {
            SDL_BindGPUGraphicsPipeline(spass, shadow_pipeline_);
            std::memcpy(subo.light_vp, vp_mat.m.data(), sizeof(subo.light_vp));
            auto draw_one = [&](SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count, const Mat4& model) {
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
            if (traffic) for (const auto& item:*traffic) {
                if (item.mesh<2 || item.opacity<.5f) continue;
                const auto& m=traffic_meshes_.at(item.mesh);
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

        if (refresh_far_shadow) {
            SDL_GPUDepthStencilTargetInfo fdepth{};
            fdepth.texture = far_shadow_target_;
            fdepth.load_op = SDL_GPU_LOADOP_CLEAR;
            fdepth.store_op = SDL_GPU_STOREOP_STORE;
            fdepth.clear_depth = 1.0f;
            SDL_GPURenderPass* fpass = SDL_BeginGPURenderPass(c, nullptr, 0, &fdepth);
            draw_shadow_static(fpass, far_light_vp, far_light_frustum, prop_far_sh_spans);
            SDL_EndGPURenderPass(fpass);
        }
        SDL_GPUDepthStencilTargetInfo ndepth{};
        ndepth.texture = near_shadow_target_;
        ndepth.load_op = SDL_GPU_LOADOP_CLEAR;
        ndepth.store_op = SDL_GPU_STOREOP_STORE;
        ndepth.clear_depth = 1.0f;
        SDL_GPURenderPass* npass = SDL_BeginGPURenderPass(c, nullptr, 0, &ndepth);
        draw_shadow_static(npass, near_light_vp, near_light_frustum, prop_near_sh_spans);
        draw_shadow_dynamic(npass, near_light_vp);
        SDL_EndGPURenderPass(npass);
        if (per_stage) stats.shadow_ms = submit_and_wait_ms(c);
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
    const Vec3 cam_fwd{-cam.back.x, -cam.back.y, -cam.back.z};
    const double eye_move = std::hypot(cam.eye.x - reflect_last_eye_.x, std::hypot(cam.eye.y - reflect_last_eye_.y, cam.eye.z - reflect_last_eye_.z));
    const double dir_dot = cam_fwd.x * reflect_last_fwd_.x + cam_fwd.y * reflect_last_fwd_.y + cam_fwd.z * reflect_last_fwd_.z;
    const bool refresh_reflection = water_visible && (
        relight || !reflect_valid_ || reflect_weather_ != weather ||
        time_sec < reflect_last_time_ || (time_sec - reflect_last_time_) >= budget_.mirror_interval || eye_move > 0.35 || dir_dot < 0.9996);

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
    frag.cover_domain[0] = cover_origin_x_; frag.cover_domain[1] = cover_origin_z_; frag.cover_domain[2] = cover_inv_size_;
    std::memcpy(frag.light_site, glow.light_site, sizeof(frag.light_site));
    std::memcpy(frag.light_rgb, glow.light_rgb, sizeof(frag.light_rgb));
    frag.street_bounds[0] = bounds_min_x; frag.street_bounds[1] = bounds_min_z; frag.street_bounds[2] = bounds_max_x; frag.street_bounds[3] = bounds_max_z;
    frag.light_meta[0] = static_cast<float>(street_count);
    frag.light_meta[1] = environment ? environment->rain : wp.wetness;
    std::memcpy(frag.canopy_domain, canopy_domain_, sizeof(frag.canopy_domain));
    if (!canopy_valid_) frag.canopy_domain[3] = 0.0f;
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
    vubo.grid[0] = static_cast<float>(rad_origin_x_);
    vubo.grid[1] = static_cast<float>(rad_origin_y_);
    vubo.grid[2] = static_cast<float>(rad_origin_z_);
    vubo.grid[3] = rad_valid_ ? 1.0f : 0.0f;
    if (rad_valid_ && transfer_active()) {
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
    }
    vubo.eye[0] = static_cast<float>(cam.eye.x); vubo.eye[1] = static_cast<float>(cam.eye.y); vubo.eye[2] = static_cast<float>(cam.eye.z);

    SDL_GPUTexture* active_cover_tex = ground_cover_tex_ ? ground_cover_tex_ : default_cover_tex_;
    SDL_GPUTexture* active_canopy = canopy_valid_ ? canopy_tex_ : default_zero_tex_;
    SDL_GPUTexture* active_irr = canopy_valid_ ? irradiance_tex_ : default_zero_tex_;
    SDL_GPUTexture* active_floor = canopy_valid_ ? floor_tex_ : default_zero_tex_;
    SDL_GPUTextureSamplerBinding vol_vert_bind{rad_valid_ ? rad_volume_tex_ : default_zero_tex_, linear_sampler_};
    SDL_GPUTextureSamplerBinding sky_samp{cloud_density_tex_, linear_sampler_};

    SDL_GPUTextureSamplerBinding world_samplers[10] = {
        {far_shadow_target_, shadow_cmp_sampler_},
        {near_shadow_target_, shadow_cmp_sampler_},
        {wet_scene_, linear_sampler_},
        {reflect_target_, linear_sampler_},
        {ground_noise_tex_, repeat_linear_sampler_},
        {active_cover_tex, linear_sampler_},
        {active_canopy, linear_mip_sampler_},
        {active_irr, linear_sampler_},
        {active_floor, linear_sampler_},
        sky_samp,
    };
    SDL_GPUTextureSamplerBinding reflect_samplers[10] = {
        {far_shadow_target_, shadow_cmp_sampler_},
        {near_shadow_target_, shadow_cmp_sampler_},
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
                          VertUBO& vert, FragUBO& surface, const FrustumPlanes* mirror) {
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
            SDL_BindGPUFragmentSamplers(pass, 0, sbs, scene_samplers+1);
            if (mirror) {
                std::uint32_t calls = 0, triangles = 0;
                draw_chunked_indices(pass, sg.mesh, *mirror, false, mirror_range_sq, calls, triangles);
                stats.reflected_sign_faces += triangles / 2;
                continue;
            }
            SDL_GPUBufferBinding vbb{sg.mesh.vertex_buffer, 0};
            SDL_GPUBufferBinding ibb{sg.mesh.index_buffer, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
            SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_DrawGPUIndexedPrimitives(pass, sg.mesh.index_count, 1, 0, 0, 0);
            ++stats.draw_calls_main;
            stats.tris_main += sg.mesh.index_count / 3;
            ++stats.sign_draws;
            stats.sign_tris+=sg.mesh.index_count/3;
        }
    };

    // -------------------------------------------------------------------------
    // Pass 1b: Planar Water Reflection Pass (frustum-culled, throttled, scissored)
    // -------------------------------------------------------------------------
    if (water_visible) stats.reflect_executed = true;
    if (refresh_reflection) {
        stats.reflect_refreshed = true;
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        Mat4 refl_mat = mat4_identity();
        refl_mat.m[5] = -1.0f;
        refl_mat.m[13] = 2.0f * water_level_;
        const Mat4 reflected_vp = mat4_multiply(cam.vp, refl_mat);
        const FrustumPlanes reflected_frustum = extract_frustum_planes_zo(reflected_vp);

        SDL_GPUColorTargetInfo r_ct{};
        r_ct.texture = reflect_target_;
        r_ct.load_op = SDL_GPU_LOADOP_CLEAR;
        r_ct.store_op = SDL_GPU_STOREOP_STORE;
        r_ct.clear_color = {0.15f, 0.25f, 0.35f, 1.0f};
        SDL_GPUDepthStencilTargetInfo rd_ct{};
        rd_ct.texture = reflect_depth_;
        rd_ct.load_op = SDL_GPU_LOADOP_CLEAR;
        rd_ct.store_op = SDL_GPU_STOREOP_DONT_CARE;
        rd_ct.clear_depth = 0.0f;

        SDL_GPURenderPass* rpass = SDL_BeginGPURenderPass(c, &r_ct, 1, &rd_ct);
        SDL_SetGPUScissor(rpass, &refl_scissor);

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
            auto* want=m.attributes?scene.map_reflect_pipeline_:scene.world_nocull_pipeline_;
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
            std::uint32_t ddc = 0, dtr = 0;
            draw_chunked_indices(rpass, m, reflected_frustum, true, m.material_id == 7u ? 1e18 : mirror_range_sq, ddc, dtr);
        }
        SkyUBO rsky = sky;
        rsky.observer[1]=rfrag.eye[1];
        rsky.forward[3] = 1.0f;
        SDL_BindGPUGraphicsPipeline(rpass, scene.sky_pipeline_);
        SDL_BindGPUFragmentSamplers(rpass, 0, &sky_samp, 1);
        SDL_PushGPUFragmentUniformData(c, 0, &rsky, sizeof(rsky));
        SDL_DrawGPUPrimitives(rpass, 3, 1, 0, 0);

        draw_signs(c, rpass, rvubo, rfrag, &reflected_frustum);
        SDL_Rect full_rect{0, 0, static_cast<int>(reflect_w_), static_cast<int>(reflect_h_)};
        SDL_SetGPUScissor(rpass, &full_rect);
        SDL_EndGPURenderPass(rpass);
        if (per_stage) stats.reflect_ms = submit_and_wait_ms(c);

        reflect_valid_ = true;
        reflect_weather_ = weather;
        reflect_last_time_ = time_sec;
        reflect_last_eye_ = cam.eye;
        reflect_last_fwd_ = cam_fwd;
    }

    auto draw_static_submesh = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SDL_GPUGraphicsPipeline*& bound,
                                   const GpuSubmesh& m, SurfacePass mode) {
        auto* want = scene.surfaces_[int(mode)][m.back_cull?1:0][m.attributes?1:0];
        if (want != bound) {
            SDL_BindGPUGraphicsPipeline(pass, want);
            SDL_BindGPUVertexSamplers(pass, 0, &vol_vert_bind, 1);
            if (mode!=SurfacePass::Depth) SDL_BindGPUFragmentSamplers(pass,0,world_samplers,scene_samplers);
            bound = want;
        }
        if(m.attributes) SDL_BindGPUVertexStorageBuffers(pass,0,&m.attributes,1);
        std::memcpy(vubo.model, ident.m.data(), sizeof(vubo.model));
        vubo.vert_params[1] = (m.material_id == 3u) ? 1.0f : 0.0f;
        SDL_PushGPUVertexUniformData(c, 0, &vubo, sizeof(vubo));
        if (mode!=SurfacePass::Depth) {
            select_material(frag,m.material_id);
            frag.mat_props[0] = m.roughness; frag.mat_props[1] = m.metallic;
            frag.sun_scatter[3] = mode==SurfacePass::Visible && m.material_id==2u ? 1.f : 0.f;
            frag.paint_tint[0] = frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
            SDL_PushGPUFragmentUniformData(c,0,&frag,sizeof(frag));
        }
        draw_chunked_indices(pass, m, cam_frustum, true, 1e18, stats.draw_calls_main, stats.tris_main);
    };

    auto draw_props = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SDL_GPUGraphicsPipeline*& bound,
                          SurfacePass mode) {
        if (prop_main_spans.empty() || !prop_inst_vb_) return;
        bound=mode==SurfacePass::Depth ? scene.prop_depth_pipeline_ : scene.prop_visible_pipeline_;
        SDL_BindGPUGraphicsPipeline(pass, bound);
        SDL_BindGPUVertexSamplers(pass, 0, &vol_vert_bind, 1);
        std::memcpy(vubo.model, ident.m.data(), sizeof(vubo.model));
        vubo.vert_params[1] = 0.0f;
        SDL_PushGPUVertexUniformData(c, 0, &vubo, sizeof(vubo));
        if (mode==SurfacePass::Visible) {
            SDL_BindGPUFragmentSamplers(pass, 0, world_samplers, scene_samplers);
            select_material(frag,0);
            frag.mat_props[0] = 0.65f; frag.mat_props[1] = 0.0f;
            frag.sun_scatter[3] = 0.0f;
            frag.paint_tint[0] = frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
            SDL_PushGPUFragmentUniformData(c, 0, &frag, sizeof(frag));
        }
        for (const auto& sp : prop_main_spans) {
            const auto& pr = prop_protos_[sp.proto_idx];
            SDL_GPUBuffer* vb = sp.is_far ? pr.far_vb : pr.vb;
            SDL_GPUBuffer* ib = sp.is_far ? pr.far_ib : pr.ib;
            const std::uint32_t ic = sp.is_far ? pr.far_index_count : pr.index_count;
            SDL_GPUBufferBinding vbbs[2] = {{vb, 0}, {prop_inst_vb_, 0}};
            SDL_GPUBufferBinding ibb{ib, 0};
            SDL_BindGPUVertexBuffers(pass, 0, vbbs, 2);
            SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_DrawGPUIndexedPrimitives(pass, ic, sp.count, 0, 0, sp.first_instance);
            ++stats.draw_calls_main;
            stats.tris_main += (ic / 3) * sp.count;
        }
    };

    // Reserve depth for overlapping buildings, foliage and props. Other
    // surfaces can shade directly, except wet roads that need the scene copy.
    const bool wet_surface = wp.wetness > .01f;
    auto prepass=[wet_surface](const GpuSubmesh& m) {
        return m.material_id==0u || m.material_id==3u || (wet_surface && m.material_id==2u);
    };
    auto draw_depth = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SDL_GPUGraphicsPipeline*& bound) {
        const auto grid_weight=vubo.grid[3];
        vubo.grid[3]=0; // No indirect light sampling in the depth pass.
        draw_props(c,pass,bound,SurfacePass::Depth);
        for (const auto& m : static_meshes_)
            if (prepass(m)) draw_static_submesh(c,pass,bound,m,SurfacePass::Depth);
        vubo.grid[3]=grid_weight;
    };
    auto draw_surfaces = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SDL_GPUGraphicsPipeline*& bound) {
        for (const auto& m : static_meshes_) {
            if (wet_surface && m.material_id==2u) continue;
            draw_static_submesh(c,pass,bound,m,prepass(m)?SurfacePass::Visible:SurfacePass::Opaque);
        }
    };

    auto draw_puddles = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (wp.wetness <= .1f || puddle_meshes_.empty()) return;
        SDL_BindGPUGraphicsPipeline(pass, puddle_pipeline_);
        SDL_PushGPUVertexUniformData(c, 0, cam.vp.m.data(), sizeof(float) * 16);
        PuddleFragUBO pf{};
        pf.eye[0] = static_cast<float>(cam.eye.x); pf.eye[1] = static_cast<float>(cam.eye.y); pf.eye[2] = static_cast<float>(cam.eye.z); pf.eye[3] = static_cast<float>(time_sec);
        pf.sun[0] = wp.sun[0]; pf.sun[1] = wp.sun[1]; pf.sun[2] = wp.sun[2]; pf.sun[3] = frag.light_meta[1];
        pf.fill_low[0] = wp.fill_low[0]; pf.fill_low[1] = wp.fill_low[1]; pf.fill_low[2] = wp.fill_low[2]; pf.fill_low[3] = wp.fog_density;
        pf.fill_high[0] = wp.fill_high[0]; pf.fill_high[1] = wp.fill_high[1]; pf.fill_high[2] = wp.fill_high[2]; pf.fill_high[3] = wp.wetness;
        pf.fog_color[0] = wp.fog[0]; pf.fog_color[1] = wp.fog[1]; pf.fog_color[2] = wp.fog[2]; pf.fog_color[3] = wp.fog_height;
        pf.sun_scatter[0] = wp.sun_scatter[0]; pf.sun_scatter[1] = wp.sun_scatter[1]; pf.sun_scatter[2] = wp.sun_scatter[2];
        SDL_PushGPUFragmentUniformData(c, 0, &pf, sizeof(pf));
        for (const auto& pm : puddle_meshes_) {
            SDL_GPUBufferBinding vbb{pm.vertex_buffer, 0};
            SDL_GPUBufferBinding ibb{pm.index_buffer, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
            SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_DrawGPUIndexedPrimitives(pass, pm.index_count, 1, 0, 0, 0);
            ++stats.draw_calls_main;
            stats.tris_main += pm.index_count / 3;
        }
    };

    auto draw_dynamic_one = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SDL_GPUGraphicsPipeline*& bound,
                                SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count,
                                std::uint32_t mat_id, bool cull, float rough, float metal, const Mat4& model,
                                const float* paint_rgb = nullptr, std::uint32_t first=0, int base=0) {
        SDL_GPUGraphicsPipeline* want = cull ? scene.world_cull_pipeline_ : scene.world_nocull_pipeline_;
        if (want != bound) {
            SDL_BindGPUGraphicsPipeline(pass, want);
            SDL_BindGPUVertexSamplers(pass, 0, &vol_vert_bind, 1);
            SDL_BindGPUFragmentSamplers(pass, 0, world_samplers, scene_samplers);
            bound = want;
        }
        std::memcpy(vubo.model, model.m.data(), sizeof(vubo.model));
        vubo.vert_params[1] = 0.0f;
        select_material(frag,mat_id);
        frag.mat_props[0] = rough; frag.mat_props[1] = metal;
        frag.sun_scatter[3] = 0.0f;
        if (paint_rgb) {
            frag.paint_tint[0] = paint_rgb[0]; frag.paint_tint[1] = paint_rgb[1]; frag.paint_tint[2] = paint_rgb[2]; frag.paint_tint[3] = 1.0f;
        } else {
            frag.paint_tint[0] = frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
        }
        SDL_PushGPUVertexUniformData(c, 0, &vubo, sizeof(vubo));
        SDL_PushGPUFragmentUniformData(c, 0, &frag, sizeof(frag));
        SDL_GPUBufferBinding vbb{vb, 0};
        SDL_GPUBufferBinding ibb{ib, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
        SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_DrawGPUIndexedPrimitives(pass, idx_count, 1, first, base, 0);
        ++stats.draw_calls_main;
        stats.tris_main += idx_count / 3;
    };

    auto draw_dynamic_actors = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass, SDL_GPUGraphicsPipeline*& bound) {
        if (traffic) for (const auto& item:*traffic) {
            const auto& m=traffic_meshes_.at(item.mesh);
            const float traffic_params[3]{item.opacity,item.brake,float(item.paint)};
            draw_dynamic_one(c,pass,bound,m.vertex_buffer,m.index_buffer,m.index_count,13,false,
                             item.spoke_cos,item.spoke_sin,item.model,traffic_params);
        }
        for (const auto& item : rider_draw_list_.opaque_draws) {
            if (!item.main_pass) continue;
            const auto resolved = resolve_rider_draw(item);
            if (resolved.vb && resolved.ib && resolved.index_count > 0) {
                vubo.tyre = item.tyre;
                draw_dynamic_one(c, pass, bound, resolved.vb, resolved.ib, resolved.index_count,
                                 5, resolved.back_cull, item.roughness, 0.0f, item.model,
                                 item.has_paint ? item.paint_rgb : nullptr);
            }
        }
        vubo.tyre = {};
        if (draw_external) {
            for (const auto& m : external_meshes_) draw_dynamic_one(c, pass, bound, m.vertex_buffer, m.index_buffer, m.index_count, 6, m.back_cull, m.roughness, m.metallic, ext_model);
        }
    };

    auto draw_ghost_and_gates = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (!rider_draw_list_.ghost_visible && gate_idx_count == 0) return;
        SDL_BindGPUGraphicsPipeline(pass, scene.ghost_pipeline_);
        SDL_BindGPUVertexSamplers(pass, 0, &vol_vert_bind, 1);
        SDL_BindGPUFragmentSamplers(pass, 0, world_samplers, scene_samplers);
        auto emit_one = [&](SDL_GPUBuffer* vb, SDL_GPUBuffer* ib, std::uint32_t idx_count, float mat_id, const Mat4& model) {
            std::memcpy(vubo.model, model.m.data(), sizeof(vubo.model));
            vubo.vert_params[1] = mat_id == 9.f ? -1.f : 0.f; // gates and route arrows
            frag.params[3] = mat_id;
            frag.sun_scatter[3] = 0.0f;
            frag.paint_tint[0] = mat_id == 8.f ? rider_draw_list_.ghost_opacity : 0.f;
            frag.paint_tint[1] = frag.paint_tint[2] = frag.paint_tint[3] = 0.0f;
            SDL_PushGPUVertexUniformData(c, 0, &vubo, sizeof(vubo));
            SDL_PushGPUFragmentUniformData(c, 0, &frag, sizeof(frag));
            SDL_GPUBufferBinding vbb{vb, 0};
            SDL_GPUBufferBinding ibb{ib, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
            SDL_BindGPUIndexBuffer(pass, &ibb, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            SDL_DrawGPUIndexedPrimitives(pass, idx_count, 1, 0, 0, 0);
        };
        if (gate_idx_count > 0 && gate_vb_ && gate_ib_) emit_one(gate_vb_, gate_ib_, gate_idx_count, 9.0f, ident);
        if (rider_draw_list_.ghost_visible) {
            for (const auto& item : rider_draw_list_.ghost_draws) {
                const auto resolved = resolve_rider_draw(item);
                if (resolved.vb && resolved.ib && resolved.index_count > 0) {
                    emit_one(resolved.vb, resolved.ib, resolved.index_count, 8.0f, item.model);
                }
            }
        }
    };

    auto draw_tire_and_wake = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (track_count > 0 && track_vb_ && tire_effects) {
            SDL_BindGPUGraphicsPipeline(pass, tire_track_pipeline_);
            TrackUBO tu{};
            std::memcpy(tu.vp, cam.vp.m.data(), sizeof(tu.vp));
            tu.eye_clock[0] = static_cast<float>(cam.eye.x); tu.eye_clock[1] = static_cast<float>(cam.eye.y); tu.eye_clock[2] = static_cast<float>(cam.eye.z);
            tu.eye_clock[3] = static_cast<float>(tire_effects->clock());
            SDL_PushGPUVertexUniformData(c, 0, &tu, sizeof(tu));
            SDL_GPUBufferBinding vbb{track_vb_, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
            SDL_DrawGPUPrimitives(pass, 6, track_count, 0, 0);
        }
        if (particle_count > 0 && particle_vb_) {
            SDL_BindGPUGraphicsPipeline(pass, tire_particle_pipeline_);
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
            SDL_PushGPUVertexUniformData(c, 0, &pu, sizeof(pu));
            SDL_PushGPUFragmentUniformData(c, 0, pfill, sizeof(pfill));
            SDL_GPUBufferBinding vbb{particle_vb_, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
            SDL_DrawGPUPrimitives(pass, 6, particle_count, 0, 0);
        }
        if (draw_wake && wake_vb_) {
            SDL_BindGPUGraphicsPipeline(pass, wake_pipeline_);
            SDL_PushGPUVertexUniformData(c, 0, cam.vp.m.data(), sizeof(float) * 16);
            SDL_GPUBufferBinding vbb{wake_vb_, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &vbb, 1);
            SDL_DrawGPUPrimitives(pass, 10, 1, 0, 0);
        }
    };

    auto draw_lamp_glows = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (glow_count <= 0) return;
        SDL_BindGPUGraphicsPipeline(pass, glow_pipeline_);
        SDL_PushGPUVertexUniformData(c, 0, &glow, sizeof(glow));
        SDL_DrawGPUPrimitives(pass, 6, static_cast<std::uint32_t>(glow_count), 0, 0);
    };

    auto draw_rain_or_motes = [&](SDL_GPUCommandBuffer* c, SDL_GPURenderPass* pass) {
        if (rider_draw_list_.draw_grips && limb_vb_ && limb_ib_) {
            SDL_GPUViewport viewport{0, 0, float(target_w_), float(target_h_), .9f, 1.f};
            SDL_SetGPUViewport(pass, &viewport);
            SDL_GPUGraphicsPipeline* pipeline = nullptr;
            draw_dynamic_one(c, pass, pipeline, limb_vb_, limb_ib_,
                static_cast<std::uint32_t>(rider_draw_list_.player_grips.indices.size()),
                5, false, .55f, 0, rider_draw_list_.grip_model, nullptr,
                static_cast<std::uint32_t>(rider_draw_list_.player_limbs.indices.size()),
                static_cast<int>(rider_draw_list_.player_limbs.vertices.size() / 11));
            viewport.min_depth = 0;
            SDL_SetGPUViewport(pass, &viewport);
        }
        const float precipitation = environment ? environment->rain : float(wp.rain);
        if (precipitation > .001f) {
            SDL_BindGPUGraphicsPipeline(pass, rain_pipeline_);
            RainUBO rubo{};
            std::memcpy(rubo.vp, cam.vp.m.data(), sizeof(rubo.vp));
            rubo.wind[0]=vubo.wind[0];
            rubo.wind[1]=vubo.wind[1];
            rubo.eye_time[0] = static_cast<float>(cam.eye.x); rubo.eye_time[1] = static_cast<float>(cam.eye.y); rubo.eye_time[2] = static_cast<float>(cam.eye.z); rubo.eye_time[3] = static_cast<float>(time_sec);
            SDL_PushGPUVertexUniformData(c, 0, &rubo, sizeof(rubo));
            SDL_DrawGPUPrimitives(pass, std::uint32_t(736 * precipitation) * 2, 1, 0, 0);
        } else if (choice_.air_motes && wp.headlight < 0.5f) {
            SDL_BindGPUGraphicsPipeline(pass, mote_pipeline_);
            MoteUBO mubo{};
            std::memcpy(mubo.vp, cam.vp.m.data(), sizeof(mubo.vp));
            mubo.eye_time[0] = static_cast<float>(cam.eye.x); mubo.eye_time[1] = static_cast<float>(cam.eye.y); mubo.eye_time[2] = static_cast<float>(cam.eye.z); mubo.eye_time[3] = static_cast<float>(time_sec);
            mubo.right[0] = static_cast<float>(cam.right.x); mubo.right[1] = static_cast<float>(cam.right.y); mubo.right[2] = static_cast<float>(cam.right.z);
            mubo.right[3] = static_cast<float>(cam.tan_half_fov_y / std::max(1.0, static_cast<double>(target_h_)));
            mubo.up[0] = static_cast<float>(cam.up.x); mubo.up[1] = static_cast<float>(cam.up.y); mubo.up[2] = static_cast<float>(cam.up.z);
            SDL_PushGPUVertexUniformData(c, 0, &mubo, sizeof(mubo));
            SDL_DrawGPUPrimitives(pass, 220 * 6, 1, 0, 0);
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
    if (wet_surface) {
        SDL_GPUColorTargetInfo hdr_ct{hdr_target_, 0, 0, {0.15f, 0.22f, 0.30f, 1.0f}, SDL_GPU_LOADOP_CLEAR, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
        SDL_GPUDepthStencilTargetInfo d_ct{depth_target_, 0.0f, SDL_GPU_LOADOP_CLEAR, SDL_GPU_STOREOP_STORE, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_DONT_CARE, 0, false, 0, 0};

        {
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPURenderPass* pass_a = SDL_BeginGPURenderPass(c, &hdr_ct, 1, &d_ct);
            SDL_GPUGraphicsPipeline* bound = nullptr;
            draw_depth(c,pass_a,bound);
            draw_surfaces(c,pass_a,bound);
            draw_props(c,pass_a,bound,SurfacePass::Visible);
            draw_sky(c, pass_a);
            SDL_EndGPURenderPass(pass_a);
            if (per_stage) stats.scene_pre_wet_ms = submit_and_wait_ms(c);
        }
        {
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPUBlitInfo wb{};
            wb.source.texture = hdr_target_; wb.source.w = target_w_; wb.source.h = target_h_;
            wb.destination.texture = wet_scene_; wb.destination.w = wet_w_; wb.destination.h = wet_h_;
            wb.load_op = SDL_GPU_LOADOP_DONT_CARE; wb.filter = SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(c, &wb);
            if (per_stage) stats.wet_capture_ms = submit_and_wait_ms(c);
        }
        hdr_ct.load_op = SDL_GPU_LOADOP_LOAD;
        d_ct.load_op = SDL_GPU_LOADOP_LOAD;
        {
            SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
            SDL_GPURenderPass* pass_b = SDL_BeginGPURenderPass(c, &hdr_ct, 1, &d_ct);
            SDL_GPUGraphicsPipeline* bound = nullptr;
            for (const auto& m : static_meshes_) {
                if (m.material_id != 2u) continue;
                draw_static_submesh(c,pass_b,bound,m,SurfacePass::Visible);
            }
            draw_puddles(c, pass_b);
            draw_signs(c, pass_b, vubo, frag, nullptr);
            bound = nullptr; // Puddles or labels may have changed the current pipeline.
            draw_dynamic_actors(c, pass_b, bound);
            draw_ghost_and_gates(c, pass_b);
            draw_tire_and_wake(c, pass_b);
            draw_lamp_glows(c, pass_b);
            if (!per_stage) draw_rain_or_motes(c, pass_b);
            SDL_EndGPURenderPass(pass_b);
            if (per_stage) stats.scene_post_wet_ms = submit_and_wait_ms(c);
        }
        if (per_stage) {
            SDL_GPUCommandBuffer* c = SDL_AcquireGPUCommandBuffer(device_);
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(c, &hdr_ct, 1, &d_ct);
            draw_rain_or_motes(c, rp);
            SDL_EndGPURenderPass(rp);
            stats.rain_ms = submit_and_wait_ms(c);
        }
    } else {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        SDL_GPUColorTargetInfo hdr_ct{hdr_target_, 0, 0, {0.2f, 0.4f, 0.6f, 1.0f}, SDL_GPU_LOADOP_CLEAR, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
        SDL_GPUDepthStencilTargetInfo d_ct{depth_target_, 0.0f, SDL_GPU_LOADOP_CLEAR, SDL_GPU_STOREOP_STORE, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_DONT_CARE, 0, false, 0, 0};
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &hdr_ct, 1, &d_ct);
        SDL_GPUGraphicsPipeline* bound = nullptr;
        // Opt-in diagnostic only. Force identical draw lists with either full
        // coverage or a 1x1 scissor. Extra submissions include wait overhead.
        const char* probe = per_stage ? SDL_getenv("FZ_SCENE_PROBE") : nullptr;
        const bool clipped = probe && std::strcmp(probe, "geometry") == 0;
        const bool split = clipped || (probe && std::strcmp(probe, "full") == 0);
        const SDL_Rect pixel{0,0,1,1};
        if (clipped) SDL_SetGPUScissor(pass, &pixel);
        std::array<double,6> times{};
        auto checkpoint = [&](int i) {
            if (!split) return;
            SDL_EndGPURenderPass(pass);
            times[i] = submit_and_wait_ms(c);
            stats.scene_pre_wet_ms += times[i];
            c = SDL_AcquireGPUCommandBuffer(device_);
            hdr_ct.load_op = d_ct.load_op = SDL_GPU_LOADOP_LOAD;
            pass = SDL_BeginGPURenderPass(c, &hdr_ct, 1, &d_ct);
            if (clipped) SDL_SetGPUScissor(pass, &pixel);
            bound = nullptr;
        };
        draw_depth(c,pass,bound);
        checkpoint(0);
        draw_surfaces(c,pass,bound);
        checkpoint(1);
        draw_props(c,pass,bound,SurfacePass::Visible);
        checkpoint(2);
        draw_sky(c, pass);
        checkpoint(3);
        bound = nullptr;
        draw_signs(c, pass, vubo, frag, nullptr);
        checkpoint(4);
        if (!sign_groups_.empty()) bound = nullptr;
        draw_dynamic_actors(c, pass, bound);
        draw_ghost_and_gates(c, pass);
        draw_tire_and_wake(c, pass);
        draw_lamp_glows(c, pass);
        draw_rain_or_motes(c, pass);
        SDL_EndGPURenderPass(pass);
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
            SDL_GPUColorTargetInfo ao_ct{ssao_raw_, 0, 0, {1, 1, 1, 1}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
            SDL_GPURenderPass* sp = SDL_BeginGPURenderPass(c, &ao_ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(sp, ssao_pipeline_);
            SDL_GPUTextureSamplerBinding db{depth_target_, nearest_sampler_};
            SDL_BindGPUFragmentSamplers(sp, 0, &db, 1);
            SsaoUBO subo{};
            subo.clip_tan[0] = static_cast<float>(cam.near_z); subo.clip_tan[1] = static_cast<float>(cam.far_z);
            subo.clip_tan[2] = static_cast<float>(cam.tan_half_fov_x); subo.clip_tan[3] = static_cast<float>(cam.tan_half_fov_y);
            subo.step_info[0] = 1.0f / static_cast<float>(target_w_); subo.step_info[1] = 1.0f / static_cast<float>(target_h_);
            subo.step_info[2]=float(budget_.ao_step);
            SDL_PushGPUFragmentUniformData(c, 0, &subo, sizeof(subo));
            SDL_DrawGPUPrimitives(sp, 3, 1, 0, 0);
            SDL_EndGPURenderPass(sp);
        }
        {
            SDL_GPUColorTargetInfo ao_ct{ssao_blur_, 0, 0, {1, 1, 1, 1}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
            SDL_GPURenderPass* bp = SDL_BeginGPURenderPass(c, &ao_ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(bp, ssao_blur_pipeline_);
            SDL_GPUTextureSamplerBinding bbs[2] = {{ssao_raw_, linear_sampler_}, {depth_target_, nearest_sampler_}};
            SDL_BindGPUFragmentSamplers(bp, 0, bbs, 2);
            BlurUBO bubo{};
            bubo.params[0] = static_cast<float>(cam.near_z); bubo.params[1] = static_cast<float>(cam.far_z);
            bubo.params[2] = float(budget_.ao_step);
            SDL_PushGPUFragmentUniformData(c, 0, &bubo, sizeof(bubo));
            SDL_DrawGPUPrimitives(bp, 3, 1, 0, 0);
            SDL_EndGPURenderPass(bp);
        }
        if (per_stage) stats.ssao_ms = submit_and_wait_ms(c);
    }

    // -------------------------------------------------------------------------
    // Pass 3b: Restrained Dual Kawase Bloom (FORZERO-6 post-process.js)
    // -------------------------------------------------------------------------
    if (choice_.details().bloom) {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        auto bloom_down = [&](SDL_GPUTexture* src, SDL_GPUTexture* dst, std::uint32_t sw, std::uint32_t sh) {
            SDL_GPUColorTargetInfo ct{dst, 0, 0, {0, 0, 0, 1}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
            SDL_GPURenderPass* bp = SDL_BeginGPURenderPass(c, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(bp, bloom_down_pipeline_);
            SDL_GPUTextureSamplerBinding inputs[]={{src,linear_sampler_},{depth_target_,nearest_sampler_},
                {far_shadow_target_,shadow_cmp_sampler_}};
            SDL_BindGPUFragmentSamplers(bp,0,inputs,3);
            struct {
                float texel[4],eye[4],forward[4],right[4],up[4],sun[4],scatter[4],light_vp[16];
            } u{{1.f/float(sw),1.f/float(sh),float(cam.near_z),float(cam.far_z)},
                {float(cam.eye.x),float(cam.eye.y),float(cam.eye.z),0}, {},{},{},{},{},{}};
            // The second reduction carries the already integrated light.
            const float low=std::clamp((.615f-wp.sun[1])*4.f,0.f,1.f);
            const float clear=(1.f-wp.storm)*(1.f-wp.lamp_level);
            if(src==bloom_near_ && low>0 && clear>0) {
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
            SDL_PushGPUFragmentUniformData(c,0,&u,sizeof(u));
            SDL_DrawGPUPrimitives(bp, 3, 1, 0, 0);
            SDL_EndGPURenderPass(bp);
        };
        auto bloom_up = [&](SDL_GPUTexture* src, SDL_GPUTexture* detail, SDL_GPUTexture* dst, std::uint32_t sw, std::uint32_t sh, float blend) {
            SDL_GPUColorTargetInfo ct{dst, 0, 0, {0, 0, 0, 1}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
            SDL_GPURenderPass* bp = SDL_BeginGPURenderPass(c, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(bp, bloom_up_pipeline_);
            SDL_GPUTextureSamplerBinding bs[2] = {{src, linear_sampler_}, {detail, linear_sampler_}};
            SDL_BindGPUFragmentSamplers(bp, 0, bs, 2);
            const float u[4] = {1.0f / static_cast<float>(sw), 1.0f / static_cast<float>(sh), blend, 0.0f};
            SDL_PushGPUFragmentUniformData(c, 0, u, sizeof(u));
            SDL_DrawGPUPrimitives(bp, 3, 1, 0, 0);
            SDL_EndGPURenderPass(bp);
        };
        // Prefilter
        {
            SDL_GPUColorTargetInfo ct{bloom_near_, 0, 0, {0, 0, 0, 1}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
            SDL_GPURenderPass* bp = SDL_BeginGPURenderPass(c, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(bp, bloom_prefilter_pipeline_);
            SDL_GPUTextureSamplerBinding b{hdr_target_, linear_sampler_};
            SDL_BindGPUFragmentSamplers(bp, 0, &b, 1);
            const float u[8] = {1.0f / static_cast<float>(target_w_), 1.0f / static_cast<float>(target_h_), 0.0f, 0.0f, 1.35f, 0.35f, 0.0f, 0.0f};
            SDL_PushGPUFragmentUniformData(c, 0, u, sizeof(u));
            SDL_DrawGPUPrimitives(bp, 3, 1, 0, 0);
            SDL_EndGPURenderPass(bp);
        }
        if (budget_.full_bloom) {
            bloom_down(bloom_near_, bloom_mid_, bw4_, bh4_);
            bloom_down(bloom_mid_, bloom_far_, bw8_, bh8_);
            bloom_up(bloom_far_, bloom_mid_, bloom_up_mid_, bw16_, bh16_, 0.55f);
            bloom_up(bloom_up_mid_, bloom_near_, bloom_up_near_, bw8_, bh8_, 0.52f);
        }
        if (per_stage) stats.bloom_ms = submit_and_wait_ms(c);
    }

    // -------------------------------------------------------------------------
    // Pass 4a: AgX + Bloom + far focus Tone Pass -> tone_target_
    // -------------------------------------------------------------------------
    {
        SDL_GPUCommandBuffer* c = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
        SDL_GPUColorTargetInfo tone_ct{tone_target_, 0, 0, {0, 0, 0, 1}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
        SDL_GPURenderPass* tpass = SDL_BeginGPURenderPass(c, &tone_ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(tpass, tone_pipeline_);
        SDL_GPUTextureSamplerBinding tbinds[4] = {
            {hdr_target_, linear_sampler_},
            {budget_.ao_step ? ssao_blur_ : default_zero_tex_, linear_sampler_},
            {budget_.full_bloom ? bloom_up_near_ : choice_.details().bloom ? bloom_near_ : default_zero_tex_, linear_sampler_},
            {depth_target_, nearest_sampler_},
        };
        SDL_BindGPUFragmentSamplers(tpass, 0, tbinds, 4);
        ToneUBO tubo{};
        tubo.params[0] = wp.exposure;
        tubo.params[1] = choice_.details().bloom ? wp.bloom_strength : 0.f;
        tubo.params[2] = static_cast<float>(cam.near_z);
        tubo.params[3] = static_cast<float>(cam.far_z);
        tubo.ao_params[0] = budget_.ao_step ? wp.ao_strength : 0.f;
        tubo.ao_params[1] = budget_.far_focus ? wp.daylight : 0.f;
        SDL_PushGPUFragmentUniformData(c, 0, &tubo, sizeof(tubo));
        SDL_DrawGPUPrimitives(tpass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(tpass);
        if (temporal && history_[0]) {
            const view_history::Frame current{
                input.view_key,map_generation_,target_w_,target_h_,time_sec,
                {cam.eye.x,cam.eye.y,cam.eye.z},{cam.back.x,cam.back.y,cam.back.z},input.reset_history};
            const bool reuse=view_history::reusable(previous_frame_,current);
            auto parameters=temporal_parameters(cam,previous_vp_,reuse);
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
            auto* write=history_[history_slot_];
            auto* read=reuse ? history_[history_slot_^1] : tone_target_;
            SDL_GPUColorTargetInfo target{};
            target.texture=write;
            target.load_op=SDL_GPU_LOADOP_DONT_CARE;
            target.store_op=SDL_GPU_STOREOP_STORE;
            auto* resolve=SDL_BeginGPURenderPass(c,&target,1,nullptr);
            SDL_BindGPUGraphicsPipeline(resolve,temporal_pipeline_);
            SDL_GPUTextureSamplerBinding taps[]{
                {tone_target_,nearest_sampler_},{depth_target_,nearest_sampler_},{read,nearest_sampler_}};
            SDL_BindGPUFragmentSamplers(resolve,0,taps,3);
            SDL_PushGPUFragmentUniformData(c,0,&parameters,sizeof(parameters));
            SDL_DrawGPUPrimitives(resolve,3,1,0,0);
            SDL_EndGPURenderPass(resolve);
            history_bytes=std::uint64_t(target_w_)*target_h_*8u; // One RGBA16F target, including seed frames.
            if (reuse || history_probe) display_source=write;
            history_slot_^=1;
            previous_vp_=cam.vp;
            previous_frame_=current;
        }
        if (per_stage) {
            stats.tone_ms = submit_and_wait_ms(c,&submissions_ok);
            if (!submissions_ok) previous_frame_={};
        }
    }

    // -------------------------------------------------------------------------
    } // End outdoor frame
    // Pass 4b: FXAA + HUD directly into swapchain (or a temporary native-size target on BMP capture)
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

    const float upscale=std::clamp(4.f*(1.f-float(target_w_)/float(sw_w)),0.f,1.f);
    FxaaUBO fubo{{1.f/float(target_w_),1.f/float(target_h_),choice_.details().fxaa?1.f:0.f,upscale},
                 {display_source!=tone_target_?1.f:0.f,choice_.motion_filter && arcade_time_<0 ?1.f:0.f}};
    const bool motion=fubo.filters[0]>0 || fubo.filters[1]>0;
    if (history_probe && display_source!=tone_target_) {
        fubo.params[2]=fubo.params[3]=fubo.filters[1]=0;
    }
    if (capture_bmp_path.empty()) {
        SDL_GPUColorTargetInfo sw_ct{swapchain, 0, 0, {0, 0, 0, 1}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
        SDL_GPURenderPass* fpass = SDL_BeginGPURenderPass(cmd, &sw_ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(fpass,motion?motion_swapchain_pipeline_:fxaa_swapchain_pipeline_);
        SDL_GPUTextureSamplerBinding fbind{display_source, linear_sampler_};
        SDL_BindGPUFragmentSamplers(fpass, 0, &fbind, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, &fubo, sizeof(fubo));
        SDL_DrawGPUPrimitives(fpass, 3, 1, 0, 0);
        if (hud_vert_count > 0 && hud_vb_) {
            SDL_BindGPUGraphicsPipeline(fpass, hud_swapchain_pipeline_);
            SDL_GPUTextureSamplerBinding images[]{{font_tex_,linear_sampler_},{views_tex_?views_tex_:default_zero_tex_,linear_sampler_}};
            SDL_BindGPUFragmentSamplers(fpass,0,images,2);
            SDL_GPUBufferBinding hbb{hud_vb_, 0};
            SDL_BindGPUVertexBuffers(fpass, 0, &hbb, 1);
            SDL_DrawGPUPrimitives(fpass, hud_vert_count, 1, 0, 0);
        }
        SDL_EndGPURenderPass(fpass);
        if (per_stage) {
            stats.fxaa_ms = submit_and_wait_ms(cmd,&submissions_ok);
            stats.total_gpu_ms = stats.limbs_upload_ms + stats.indirect_ms + stats.shadow_ms + stats.reflect_ms +
                                 stats.scene_pre_wet_ms + stats.wet_capture_ms + stats.scene_post_wet_ms + stats.rain_ms +
                                 stats.ssao_ms + stats.bloom_ms + stats.tone_ms + stats.fxaa_ms + stats.final_blit_ms;
        } else if (profile_mode == GpuProfileMode::SingleFence) {
            stats.total_gpu_ms = submit_and_wait_ms(cmd,&submissions_ok);
        } else {
            submissions_ok=SDL_SubmitGPUCommandBuffer(cmd);
        }
    } else {
        // Screenshots contain the same native-resolution HUD and upscaled world as the display.
        const auto path=std::filesystem::absolute(capture_bmp_path);
        std::filesystem::create_directories(path.parent_path());
        const auto file=path.u8string();
        SDL_GPUTextureCreateInfo info{};
        info.type=SDL_GPU_TEXTURETYPE_2D;
        info.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width=sw_w; info.height=sw_h;
        info.layer_count_or_depth=1; info.num_levels=1;
        auto* capture=SDL_CreateGPUTexture(device_,&info);
        if (!capture) {
            SDL_SubmitGPUCommandBuffer(cmd);
            throw std::runtime_error(std::string("Capture target: ")+SDL_GetError());
        }
        SDL_GPUColorTargetInfo cap_ct{capture, 0, 0, {0, 0, 0, 1}, SDL_GPU_LOADOP_DONT_CARE, SDL_GPU_STOREOP_STORE, nullptr, 0, 0, false, false, 0, 0};
        SDL_GPURenderPass* fpass = SDL_BeginGPURenderPass(cmd, &cap_ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(fpass,motion?motion_capture_pipeline_:fxaa_capture_pipeline_);
        SDL_GPUTextureSamplerBinding fbind{display_source, linear_sampler_};
        SDL_BindGPUFragmentSamplers(fpass, 0, &fbind, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, &fubo, sizeof(fubo));
        SDL_DrawGPUPrimitives(fpass, 3, 1, 0, 0);
        if (hud_vert_count > 0 && hud_vb_) {
            SDL_BindGPUGraphicsPipeline(fpass, hud_capture_pipeline_);
            SDL_GPUTextureSamplerBinding images[]{{font_tex_,linear_sampler_},{views_tex_?views_tex_:default_zero_tex_,linear_sampler_}};
            SDL_BindGPUFragmentSamplers(fpass,0,images,2);
            SDL_GPUBufferBinding hbb{hud_vb_, 0};
            SDL_BindGPUVertexBuffers(fpass, 0, &hbb, 1);
            SDL_DrawGPUPrimitives(fpass, hud_vert_count, 1, 0, 0);
        }
        SDL_EndGPURenderPass(fpass);

        SDL_GPUBlitInfo blit{};
        blit.source.texture = capture; blit.source.w = sw_w; blit.source.h = sw_h;
        blit.destination.texture = swapchain; blit.destination.w = sw_w; blit.destination.h = sw_h;
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE; blit.filter = SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(cmd, &blit);

        const std::uint32_t byte_size = sw_w * sw_h * 4u;
        SDL_GPUTransferBufferCreateInfo tb_info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, byte_size, 0};
        SDL_GPUTransferBuffer* dl = SDL_CreateGPUTransferBuffer(device_, &tb_info);
        if (!dl) {
            SDL_ReleaseGPUTexture(device_,capture);
            SDL_SubmitGPUCommandBuffer(cmd);
            throw std::runtime_error(std::string("Capture download: ")+SDL_GetError());
        }
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion src_reg{};
        src_reg.texture = capture; src_reg.w = sw_w; src_reg.h = sw_h; src_reg.d = 1;
        SDL_GPUTextureTransferInfo dst_info{dl, 0, sw_w, sw_h};
        SDL_DownloadFromGPUTexture(cp, &src_reg, &dst_info);
        SDL_EndGPUCopyPass(cp);
        const double wait_ms = submit_and_wait_ms(cmd,&submissions_ok);
        if (per_stage) stats.fxaa_ms = wait_ms;
        else if (profile_mode == GpuProfileMode::SingleFence) stats.total_gpu_ms = wait_ms;

        SDL_ReleaseGPUTexture(device_,capture);
        void* pixels = SDL_MapGPUTransferBuffer(device_, dl, false);
        SDL_Surface* surf = pixels ? SDL_CreateSurfaceFrom(int(sw_w),int(sw_h),SDL_PIXELFORMAT_RGBA32,pixels,int(sw_w*4u)) : nullptr;
        const bool saved=surf && SDL_SaveBMP(surf,reinterpret_cast<const char*>(file.c_str()));
        const std::string error=saved ? "" : SDL_GetError();
        if (surf) SDL_DestroySurface(surf);
        if (pixels) SDL_UnmapGPUTransferBuffer(device_, dl);
        SDL_ReleaseGPUTransferBuffer(device_, dl);
        if (!saved) throw std::runtime_error("Saving "+capture_bmp_path+": "+error);
        const auto* reference=SDL_getenv("FZ_LIGHTING_REFERENCE");
        if (arcade_time_<0 && reference && std::strcmp(reference,"1")==0)
            write_lighting_capture(path,reference_map_,reference_revision_,cam,sw_w,sw_h,
                                   wp,atmosphere,choice_,environment,time_sec,reference_crc_,transfer_active(),
                                   temporal && history_[0],history_reused,history_probe);
    }

    if (!submissions_ok) previous_frame_={};
    else {
        if (transfer_submitted) stats.transfer_bytes=transfer_bytes;
        stats.history_bytes=history_bytes;
        stats.history_reused=history_reused && !history_probe;
    }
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
    release_buffers(static_meshes_);
    release_buffers(traffic_meshes_);
    release_buffers(puddle_meshes_);
    release_prop_protos(prop_protos_);
    release_sign_groups(sign_groups_);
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
    auto rel_tb = [&](SDL_GPUTransferBuffer*& t) { if (t) { SDL_ReleaseGPUTransferBuffer(device_, t); t = nullptr; } };
    auto rel_tex = [&](SDL_GPUTexture*& t) { if (t) { SDL_ReleaseGPUTexture(device_, t); t = nullptr; } };
    auto rel_smp = [&](SDL_GPUSampler*& s) { if (s) { SDL_ReleaseGPUSampler(device_, s); s = nullptr; } };
    auto rel_pip = [&](SDL_GPUGraphicsPipeline*& p) { if (p) { SDL_ReleaseGPUGraphicsPipeline(device_, p); p = nullptr; } };

    rel_buf(arcade_room_.vertex_buffer); rel_buf(arcade_room_.index_buffer);
    rel_pip(arcade_pipeline_);
    rel_buf(limb_vb_); rel_buf(limb_ib_); rel_tb(limb_tb_);
    for (auto& b:peers_) { rel_buf(b.vb); rel_buf(b.ib); rel_tb(b.tb); b={}; }
    rel_buf(ghost_limb_vb_); rel_buf(ghost_limb_ib_); rel_tb(ghost_limb_tb_);
    rel_buf(gate_vb_); rel_buf(gate_ib_); rel_tb(gate_tb_);
    gate_vb_cap_=gate_ib_cap_=gate_tb_cap_=0;
    uploaded_gates_.clear();
    uploaded_arrows_.clear();
    gate_uploaded_indices_=0;
    rel_buf(hud_vb_); rel_tb(hud_tb_);
    rel_buf(prop_inst_vb_); rel_tb(prop_inst_tb_);
    rel_buf(track_vb_); rel_tb(track_tb_);
    rel_buf(particle_vb_); rel_tb(particle_tb_);
    rel_buf(wake_vb_); rel_tb(wake_tb_);
    rel_tb(rad_grid_tb_);

    rel_tex(hdr_target_); rel_tex(wet_scene_); rel_tex(reflect_target_); rel_tex(reflect_depth_);
    rel_tex(ssao_raw_); rel_tex(ssao_blur_);
    rel_tex(bloom_near_); rel_tex(bloom_mid_); rel_tex(bloom_far_); rel_tex(bloom_up_mid_); rel_tex(bloom_up_near_);
    rel_tex(tone_target_); rel_tex(depth_target_);
    for (auto*& image:history_) rel_tex(image);
    previous_frame_={};
    rel_tex(far_shadow_target_); rel_tex(near_shadow_target_);
    rel_tex(font_tex_);
    if(views_decode_.valid()) views_decode_={};
    rel_tex(views_tex_);
    views_failed_=false;
    font_version_=0;
    rel_tex(cloud_density_tex_); rel_tex(ground_noise_tex_); rel_tex(default_cover_tex_); rel_tex(default_zero_tex_);
    rel_tex(ground_cover_tex_); rel_tex(canopy_tex_); rel_tex(canopy_depth_);
    rel_tex(floor_tex_); rel_tex(floor_depth_); rel_tex(irradiance_tex_);
    rel_tex(rad_grid_tex_); rel_tex(rad_direct_tex_); rel_tex(rad_diffuse_tex_);
    rel_tex(transfer_tex_);
    transfer_={};
    rel_tex(rad_bounce1_tex_); rel_tex(rad_volume_tex_);

    rel_smp(shadow_cmp_sampler_); rel_smp(nearest_sampler_); rel_smp(linear_sampler_);
    rel_smp(label_sampler_); rel_smp(linear_mip_sampler_); rel_smp(repeat_linear_sampler_);

    rel_pip(cloud_bake_pipeline_);
    for (auto& scene:scene_pipelines_) {
        rel_pip(scene.sky_pipeline_);
        for (auto& mode:scene.surfaces_) for(auto& layouts:mode) for (auto*& pipeline:layouts) rel_pip(pipeline);
        rel_pip(scene.map_reflect_pipeline_);
        rel_pip(scene.world_cull_pipeline_); rel_pip(scene.world_nocull_pipeline_);
        rel_pip(scene.prop_depth_pipeline_); rel_pip(scene.prop_visible_pipeline_);
        rel_pip(scene.label_pipeline_); rel_pip(scene.ghost_pipeline_);
    }
    rel_pip(map_shadow_pipeline_); rel_pip(map_field_pipeline_);
    rel_pip(shadow_pipeline_); rel_pip(prop_shadow_pipeline_);
    rel_pip(field_depth_pipeline_); rel_pip(prop_field_depth_pipeline_);
    rel_pip(field_gather_pipeline_); rel_pip(rad_inject_pipeline_); rel_pip(rad_transfer_pipeline_);
    rel_pip(rad_cached_pipeline_);
    rel_pip(rain_pipeline_); rel_pip(mote_pipeline_); rel_pip(puddle_pipeline_);
    rel_pip(tire_track_pipeline_); rel_pip(tire_particle_pipeline_); rel_pip(wake_pipeline_);
    rel_pip(glow_pipeline_); rel_pip(ssao_pipeline_); rel_pip(ssao_blur_pipeline_);
    rel_pip(bloom_prefilter_pipeline_); rel_pip(bloom_down_pipeline_); rel_pip(bloom_up_pipeline_);
    rel_pip(tone_pipeline_); rel_pip(temporal_pipeline_);
    rel_pip(fxaa_swapchain_pipeline_); rel_pip(fxaa_capture_pipeline_);
    rel_pip(motion_swapchain_pipeline_); rel_pip(motion_capture_pipeline_);
    rel_pip(hud_swapchain_pipeline_); rel_pip(hud_capture_pipeline_);

    if (window_) SDL_ReleaseWindowFromGPUDevice(device_, window_);
    SDL_DestroyGPUDevice(device_);
    device_ = nullptr;
    window_ = nullptr;
}

} // namespace forzero
