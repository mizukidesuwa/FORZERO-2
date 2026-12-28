#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <cstdint>

namespace forzero::gpu {

// Position and translation limit are in caller units. Forward is a unit
// vector. Reuse limits are relative to the last recorded view, not a hit.
struct ReflectionView {
    std::array<double,3> eye, forward;
    double seconds;
    std::uint64_t light_version;
};

struct ReflectionLimits {
    double interval, translation, min_dot;
};

// Accumulate visible receiver quads in a reversed-depth view. Supply
// corners in perimeter order. The caller chooses the visibility range,
// distortion margin in NDC, and the filter footprint in target pixels.
class ReflectionRegion {
public:
    struct Point { double x,y,z; };
    void add(const std::array<float,16>& vp, const std::array<Point,4>& quad);
    bool scissor(std::uint32_t width, std::uint32_t height, double margin,
                 int pixels, SDL_Rect& out) const;
private:
    double left_=1e9, bottom_=1e9, right_=-1e9, top_=-1e9;
};

// Additional clip planes for geometry rendered into a scissored target.
// Column-major view-projection, NDC +Y up. Keep the caller's original
// visibility and LOD tests. Include maximum vertex displacement in padding.
class ReflectionClip {
public:
    ReflectionClip(const std::array<float,16>& vp, std::uint32_t width, std::uint32_t height,
                   SDL_Rect scissor, double padding);
    bool intersects(const auto& lo, const auto& hi) const {
        for (unsigned i=0;i<count_;++i) {
            const auto& p=planes_[i];
            if (p[0]*(p[0]>=0 ? hi.x : lo.x) + p[1]*(p[1]>=0 ? hi.y : lo.y) +
                p[2]*(p[2]>=0 ? hi.z : lo.z) + p[3] < 0) return false;
        }
        return true;
    }
private:
    std::array<std::array<double,4>,4> planes_;
    unsigned count_ = 0;
};

// Owns a sampleable colour image, D32 depth and the cached view. Resize
// only when visible. reset() disables the target and must precede device
// teardown. Borrowed handles expire on replacement or reset.
class PlanarReflection {
public:
    PlanarReflection() = default;
    PlanarReflection(const PlanarReflection&) = delete;
    PlanarReflection& operator=(const PlanarReflection&) = delete;
    ~PlanarReflection() { reset(); }

    void resize(SDL_GPUDevice* device, SDL_GPUTextureFormat format,
                std::uint32_t width, std::uint32_t height);
    SDL_GPUTexture* target() const { return color_; }
    bool needs_update(const ReflectionView& view, ReflectionLimits limits) const;

    // The caller owns commands. Clear reversed depth to zero. Draw within
    // the given scissor and end before submitting. Invalidate if a completed
    // recording is abandoned or its submission fails.
    SDL_GPURenderPass* begin(SDL_GPUCommandBuffer* commands, const ReflectionView& view,
                             SDL_Rect scissor, SDL_FColor clear);
    void end() noexcept;
    void invalidate() noexcept { valid_ = false; }
    void abort() noexcept;
    void reset() noexcept;

private:
    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUTexture* color_ = nullptr;
    SDL_GPUTexture* depth_ = nullptr;
    SDL_GPUTextureFormat format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    std::uint32_t width_ = 0, height_ = 0;
    SDL_GPURenderPass* pass_ = nullptr;
    ReflectionView last_{};
    bool valid_ = false;
};

} // namespace forzero::gpu
