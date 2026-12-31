#include "render/water_reflection.hpp"

#include <algorithm>
#include <tuple>
#include <utility>

namespace forzero {

bool WaterSurface::visible(const CameraFrame& cam,const FrustumPlanes& frustum,
                           std::uint32_t rw,std::uint32_t rh,SDL_Rect& out_rect) const {
    if (!present_) return false;
    gpu::ReflectionRegion receivers;
    for (const auto& patch : patches_) {
        if (aabb_horiz_dist_sq(cam.eye, patch.lo, patch.hi) >= 160.0 * 160.0) continue;
        if (!aabb_intersects_frustum(frustum, patch.lo, patch.hi)) continue;
        const double y = patch.lo.y;
        receivers.add(cam.vp.m, {{{patch.lo.x,y,patch.lo.z}, {patch.hi.x,y,patch.lo.z},
                                 {patch.hi.x,y,patch.hi.z}, {patch.lo.x,y,patch.hi.z}}});
    }
    return receivers.scissor(rw,rh,.045,4,out_rect);
}

void WaterSurface::add(const std::vector<float>& v,const std::vector<std::uint32_t>& ix) {
    if (!present_) {
        level_=v.at(1);
        present_=true;
    }
    if (v.size() < 11u || ix.size() < 3u) return;
    // Do not merge distant elevations in the same horizontal tile.
    std::map<std::tuple<int,int,float>,Patch> cells;
    for (std::size_t i = 0; i + 2u < ix.size(); i += 3u) {
        const float* a = &v[static_cast<std::size_t>(ix[i]) * 11u];
        const float* b = &v[static_cast<std::size_t>(ix[i + 1u]) * 11u];
        const float* c = &v[static_cast<std::size_t>(ix[i + 2u]) * 11u];
        // A mirror must lie on a real surface. Different water levels can
        // share a material and a mesh, including in imported scenes.
        if (a[1]==b[1] && a[1]==c[1]) {
            const double twice_area=std::abs(double(b[0]-a[0])*(c[2]-a[2])-double(b[2]-a[2])*(c[0]-a[0]));
            if (twice_area>0) area_[a[1]]+=twice_area;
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
    patches_.reserve(patches_.size()+cells.size());
    for (const auto& [_, bounds] : cells) patches_.push_back(bounds);
}

void WaterSurface::finish() {
    if (!area_.empty()) {
        level_=std::max_element(area_.begin(),area_.end(),
            [](const auto& a,const auto& b) { return a.second<b.second; })->first;
        // Only receivers in the fragment shader's one-centimetre band
        // can sample the mirror. Keep boundary and sloping faces.
        std::erase_if(patches_,[plane=level_](const Patch& patch) {
            return patch.lo.y>plane+.0101 || patch.hi.y<plane-.0101;
        });
    }
    area_.clear();
}

void WaterReflection::install(WaterSurface&& surface) {
    surface_=std::move(surface);
    if (surface_.present()) invalidate();
    else reset();
}

void WaterReflection::resize(std::uint32_t w,std::uint32_t h,const RenderBudget& budget) {
    const double r_scale = std::min(budget.mirror_scale, budget.mirror_edge / static_cast<double>(std::max(w, h)));
    width_ = std::max(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(w) * r_scale)));
    height_ = std::max(1u, static_cast<std::uint32_t>(std::lround(static_cast<double>(h) * r_scale)));
    invalidate();
}

WaterReflection::State WaterReflection::prepare(SDL_GPUDevice* device,SDL_GPUTextureFormat format,
        const CameraFrame& cam,const FrustumPlanes& frustum,double seconds,std::uint64_t light_version,
        double interval,bool relight) {
    if (!surface_.visible(cam,frustum,width_,height_,region_)) return Hidden;
    image_.resize(device,format,width_,height_);
    view_={{cam.eye.x,cam.eye.y,cam.eye.z},{-cam.back.x,-cam.back.y,-cam.back.z},seconds,light_version};
    if (!relight && !image_.needs_update(view_,{interval,.35,.9996})) return Reuse;
    camera_=cam.vp;
    return Refresh;
}

Mat4 WaterReflection::mirrored_view() const {
    auto mirror=mat4_identity();
    mirror.m[5]=-1.f;
    mirror.m[13]=2.f*level();
    return mat4_multiply(camera_,mirror);
}

gpu::ReflectionClip WaterReflection::clip(const Mat4& reflected,float wind_x,float wind_z) const {
    // Allow for world.vert sway and matrix rounding at the scissor edges.
    return {reflected.m,width_,height_,region_,.15+.016*std::hypot(wind_x,wind_z)};
}

SDL_GPURenderPass* WaterReflection::begin(SDL_GPUCommandBuffer* commands) {
    return image_.begin(commands,view_,region_,{.15f,.25f,.35f,1.f});
}

void WaterReflection::end() noexcept {
    image_.end();
    // Cache the unmirrored camera including jitter. Keep bilinear taps
    // inside the region drawn with that camera, even if the next view moves.
    const auto& r=region_;
    cached_={camera_,{(r.x+.5f)/width_,(r.y+.5f)/height_,
                     (r.x+r.w-.5f)/width_,(r.y+r.h-.5f)/height_}};
}

} // namespace forzero
