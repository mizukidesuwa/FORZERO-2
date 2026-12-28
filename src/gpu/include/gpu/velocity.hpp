#pragma once

#include "gpu/surface.hpp"
#include <array>

namespace forzero::gpu {

// Render pixels, positive right and down. Zero phases disables jitter.
struct PixelJitter { float x{},y{}; };
PixelJitter halton_jitter(Uint32 index,Uint32 phases) noexcept;
// Apply once to a copy of the column-major scene VP. Preserve the original
// for history, culling and stable overlays.
void jitter_projection(std::array<float,16>& vp,Uint32 width,Uint32 height,PixelJitter) noexcept;

// Perspective scene with finite, reversed [0,1] depth. Zero means sky.
// The host supplies the last successfully submitted unjittered VP and decides
// continuity. The current right/up axes include tan(horizontal/vertical FOV / 2)
// for their respective dimensions. Forward is the unit viewing direction.
struct VelocityFrame {
    std::array<float,16> previous{};
    std::array<float,3> eye{},right{},up{},forward{};
    float near_z{},far_z{};
    PixelJitter jitter{};
    bool reuse{};
};

// Optional local corrections to camera motion, in the same RG16F render
// pass. Coordinates are render pixels. All resources are borrowed for record().
struct VelocityLayer {
    const SurfacePipeline* pipeline;
    SDL_Rect area;
    PrimitiveDraw draw;
};

// One pass per view. The host owns all input resources. The returned RG16F
// texture holds previous minus current pixel coordinates excluding jitter.
// It can be used as a color target for object velocities after record().
// No submission, synchronization or history allocation here.
class VelocityPass {
public:
    VelocityPass() = default;
    VelocityPass(const VelocityPass&) = delete;
    VelocityPass& operator=(const VelocityPass&) = delete;
    ~VelocityPass() { reset(); }
    // Fullscreen triangle vertex shader and velocity.frag (one sampler, one UBO).
    bool create(SDL_GPUDevice*,SDL_GPUShader* vertex,SDL_GPUShader* fragment);
    bool resize(Uint32 width,Uint32 height);
    // Depth and output must have the same extent. Invalid history clears to zero.
    SDL_GPUTexture* record(SDL_GPUCommandBuffer*,SDL_GPUTexture* depth,
                           SDL_GPUSampler* nearest,const VelocityFrame&,
                           const VelocityLayer* layer=nullptr) const;
    SDL_GPUTexture* texture() const { return texture_; }
    void release_target() noexcept;
    void reset() noexcept;
private:
    SDL_GPUDevice* device_{};
    SDL_GPUGraphicsPipeline* pipeline_{};
    SDL_GPUTexture* texture_{};
    Uint32 width_{},height_{};
};

} // namespace forzero::gpu
