#pragma once

#include "gpu/reflection.hpp"
#include "render/frustum.hpp"
#include "render/graphics.hpp"
#include <map>
#include <vector>

namespace forzero {

// Built with the staged map. A failed upload never changes the active plane.
class WaterSurface {
public:
    void add(const std::vector<float>& vertices,const std::vector<std::uint32_t>& indices);
    void finish();
    bool visible(const CameraFrame&,const FrustumPlanes&,std::uint32_t w,std::uint32_t h,SDL_Rect&) const;
    bool present() const { return present_; }
    float level() const { return level_; }
private:
    struct Patch { Vec3 lo,hi; };
    std::vector<Patch> patches_;
    std::map<float,double> area_;
    float level_=.017f;
    bool present_=false;
};

// Commands belong to the renderer. The texture, projection and drawn region
// are a single cache entry, valid only while PlanarReflection permits reuse.
class WaterReflection {
public:
    enum State { Hidden, Refresh, Reuse };
    struct Sampling { Mat4 camera; std::array<float,4> bounds{}; };

    void install(WaterSurface&& surface);
    void resize(std::uint32_t w,std::uint32_t h,const RenderBudget&);
    State prepare(SDL_GPUDevice*,SDL_GPUTextureFormat,const CameraFrame&,const FrustumPlanes&,
                  double seconds,std::uint64_t light_version,double interval,bool relight);
    Mat4 mirrored_view() const;
    gpu::ReflectionClip clip(const Mat4& reflected,float wind_x,float wind_z) const;
    SDL_GPURenderPass* begin(SDL_GPUCommandBuffer*);
    void end() noexcept;
    void abort() noexcept { image_.abort(); }
    void invalidate() noexcept { image_.invalidate(); }
    void reset() noexcept { image_.reset(); }

    float level() const { return surface_.level(); }
    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
    SDL_GPUTexture* target() const { return image_.target(); }
    const Sampling& sampling() const { return cached_; }

private:
    WaterSurface surface_;
    gpu::PlanarReflection image_;
    std::uint32_t width_=0,height_=0;
    gpu::ReflectionView view_{};
    SDL_Rect region_{};
    Mat4 camera_;
    Sampling cached_;
};

} // namespace forzero
