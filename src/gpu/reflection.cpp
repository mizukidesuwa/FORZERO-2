#include "gpu/reflection.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

namespace forzero::gpu {

namespace {
struct ClipPt {
    double x, y, z, w;
};

ClipPt transform_clip(const std::array<float,16>& vp, const ReflectionRegion::Point& p) {
    return {
        vp[0] * p.x + vp[4] * p.y + vp[8] * p.z + vp[12],
        vp[1] * p.x + vp[5] * p.y + vp[9] * p.z + vp[13],
        vp[2] * p.x + vp[6] * p.y + vp[10] * p.z + vp[14],
        vp[3] * p.x + vp[7] * p.y + vp[11] * p.z + vp[15],
    };
}

} // namespace

void ReflectionRegion::add(const std::array<float,16>& vp, const std::array<Point,4>& quad) {
    const auto mix=[](double a,double b,double t) { return a+(b-a)*t; };
    const ClipPt corners[]{transform_clip(vp,quad[0]), transform_clip(vp,quad[1]),
                           transform_clip(vp,quad[2]), transform_clip(vp,quad[3])};
    auto extend = [&](const ClipPt& c) {
        if (c.w <= 1e-5) return;
        const double nx = c.x / c.w;
        const double ny = c.y / c.w;
        left_ = std::min(left_, nx);
        right_ = std::max(right_, nx);
        bottom_ = std::min(bottom_, ny);
        top_ = std::max(top_, ny);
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

bool ReflectionRegion::scissor(std::uint32_t rw, std::uint32_t rh, double kPad,
                               int pixels, SDL_Rect& out_rect) const {
    if (pixels<0 || !std::isfinite(kPad) || kPad<0 ||
        std::max(rw,rh)>unsigned(std::numeric_limits<int>::max()-pixels))
        throw std::invalid_argument("Invalid reflection extent");
    double left=left_, right=right_, bottom=bottom_, top=top_;
    if (left > right || bottom > top) return false;
    left = std::clamp(left - kPad, -1.0, 1.0);
    right = std::clamp(right + kPad, -1.0, 1.0);
    bottom = std::clamp(bottom - kPad, -1.0, 1.0);
    top = std::clamp(top + kPad, -1.0, 1.0);
    if (right <= left || top <= bottom) return false;

    // Vulkan framebuffer Y-down: ndc.y = +1 -> row 0, ndc.y = -1 -> row rh
    const int x0 = std::max(0, static_cast<int>(std::floor((left * 0.5 + 0.5) * rw)) - pixels);
    const int x1 = std::min(static_cast<int>(rw), static_cast<int>(std::ceil((right * 0.5 + 0.5) * rw)) + pixels);
    const int y0 = std::max(0, static_cast<int>(std::floor((0.5 - top * 0.5) * rh)) - pixels);
    const int y1 = std::min(static_cast<int>(rh), static_cast<int>(std::ceil((0.5 - bottom * 0.5) * rh)) + pixels);
    if (x1 <= x0 || y1 <= y0) return false;
    out_rect = {x0, y0, x1 - x0, y1 - y0};
    return true;
}

static bool fits(SDL_Rect r, std::uint32_t width, std::uint32_t height) {
    return r.x>=0 && r.y>=0 && r.w>0 && r.h>0 &&
        std::uint32_t(r.x)+r.w<=width && std::uint32_t(r.y)+r.h<=height;
}

ReflectionClip::ReflectionClip(const std::array<float,16>& vp, std::uint32_t width,
                               std::uint32_t height, SDL_Rect r, double padding) {
    if (!fits(r,width,height) || !(padding>=0)) throw std::invalid_argument("Invalid reflection clip");
    // Expand one pixel beyond the scissor and inflate in world units as
    // well. Edges of the viewport already have regular frustum planes.
    auto add=[&](unsigned row, double sign, double w) {
        auto& p=planes_[count_++];
        for (unsigned i=0;i<4;++i) p[i]=sign*vp[4*i+row]+w*vp[4*i+3];
        p[3]+=padding*std::sqrt(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]);
    };
    if (r.x>1) add(0,1,1-2.*(r.x-1)/width);
    if (r.x+double(r.w)+1<width) add(0,-1,2.*(r.x+double(r.w)+1)/width-1);
    if (r.y>1) add(1,-1,1-2.*(r.y-1)/height);
    if (r.y+double(r.h)+1<height) add(1,1,2.*(r.y+double(r.h)+1)/height-1);
}

void PlanarReflection::resize(SDL_GPUDevice* device, SDL_GPUTextureFormat format,
                              std::uint32_t width, std::uint32_t height) {
    if (pass_) throw std::logic_error("Cannot resize during reflection pass");
    if (!device || !width || !height || format==SDL_GPU_TEXTUREFORMAT_INVALID || (device_ && device_!=device))
        throw std::invalid_argument("Invalid reflection target");
    if (width==width_ && height==height_ && format==format_) return;
    auto release=[device](SDL_GPUTexture* p) { SDL_ReleaseGPUTexture(device,p); };
    auto make=[&](SDL_GPUTextureFormat fmt, SDL_GPUTextureUsageFlags usage) {
        SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D,fmt,usage,width,height,1,1,SDL_GPU_SAMPLECOUNT_1,0};
        std::unique_ptr<SDL_GPUTexture,decltype(release)> next(SDL_CreateGPUTexture(device,&info),release);
        if (!next) throw std::runtime_error(std::string("Reflection target: ")+SDL_GetError());
        return next;
    };
    auto color=make(format,SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    auto depth=make(SDL_GPU_TEXTUREFORMAT_D32_FLOAT,SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    reset();
    device_=device;
    color_=color.release();
    depth_=depth.release();
    format_=format;
    width_=width;
    height_=height;
}

bool PlanarReflection::needs_update(const ReflectionView& view, ReflectionLimits limits) const {
    if (!valid_ || view.light_version!=last_.light_version || view.seconds<last_.seconds ||
        view.seconds-last_.seconds>=limits.interval) return true;
    const auto& a=view.forward;
    const auto& b=last_.forward;
    if (a[0]*b[0]+a[1]*b[1]+a[2]*b[2]<limits.min_dot) return true;
    const auto& p=view.eye;
    const auto& q=last_.eye;
    return std::hypot(p[0]-q[0],std::hypot(p[1]-q[1],p[2]-q[2]))>limits.translation;
}

SDL_GPURenderPass* PlanarReflection::begin(SDL_GPUCommandBuffer* commands, const ReflectionView& view,
                                          SDL_Rect scissor, SDL_FColor clear) {
    if (pass_) throw std::logic_error("Reflection pass already open");
    if (!commands || !fits(scissor,width_,height_)) throw std::invalid_argument("Invalid reflection pass");
    SDL_GPUColorTargetInfo color{};
    color.texture=color_;
    color.load_op=SDL_GPU_LOADOP_CLEAR;
    color.store_op=SDL_GPU_STOREOP_STORE;
    color.clear_color=clear;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture=depth_;
    depth.load_op=SDL_GPU_LOADOP_CLEAR;
    depth.store_op=SDL_GPU_STOREOP_DONT_CARE;
    depth.stencil_load_op=SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op=SDL_GPU_STOREOP_DONT_CARE;
    pass_=SDL_BeginGPURenderPass(commands,&color,1,&depth);
    if (!pass_) throw std::runtime_error(std::string("Reflection pass: ")+SDL_GetError());
    SDL_SetGPUScissor(pass_,&scissor);
    last_=view;
    valid_=false;
    return pass_;
}

void PlanarReflection::end() noexcept {
    if (!pass_) return;
    SDL_EndGPURenderPass(pass_);
    pass_=nullptr;
    valid_=true;
}

void PlanarReflection::abort() noexcept {
    end();
    invalidate();
}

void PlanarReflection::reset() noexcept {
    abort();
    if (depth_) SDL_ReleaseGPUTexture(device_,depth_);
    if (color_) SDL_ReleaseGPUTexture(device_,color_);
    depth_=color_=nullptr;
    width_=height_=0;
    device_=nullptr;
}

} // namespace forzero::gpu
