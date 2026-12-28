#pragma once

#include "gpu/device.hpp"
#include "gpu/velocity.hpp"
#include <memory>

namespace forzero::gpu {

// All textures are single-layer, single-sample, with the same scene extent.
// Perceptual RGBA8, finite reversed D32, RG16F previous-current (pixels).
struct Fsr31Frame {
    SDL_GPUTexture *color{}, *depth{}, *velocity{};
    PixelJitter jitter{};
    float near_z{}, far_z{}, vertical_radians{}, elapsed_ms{}, sharpness{};
    bool reset{};
    SDL_GPUTexture* reactive{}; // optional R8 at scene resolution
};

// Independent of the upscaler. Color is a full display-size RGBA8 image
// without UI, while depth and velocity retain the scene extent. The result
// is borrowed until reset/resize. A reset frame seeds history only. Retire
// the recording before finish(false), resizing, or destroying this view.
class FrameGeneration {
public:
    FrameGeneration();
    ~FrameGeneration();
    FrameGeneration(const FrameGeneration&)=delete;
    FrameGeneration& operator=(const FrameGeneration&)=delete;
    bool prepare(Device&,Uint32 width,Uint32 height,Uint32 out_width,Uint32 out_height);
    SDL_GPUTexture* record(SDL_GPUCommandBuffer*,const Fsr31Frame&);
    void finish(bool submitted) noexcept;
    void reset() noexcept;
private:
    struct State;
    std::unique_ptr<State> state_;
};

// Optional GPU extension. One owner per view. The host owns Device,
// input images and submission. Reset this object before closing the device.
class Fsr31 {
public:
    Fsr31();
    ~Fsr31();
    Fsr31(const Fsr31&)=delete;
    Fsr31& operator=(const Fsr31&)=delete;

    // On failure the device remains closed and can be opened normally.
    bool open(Device&,SDL_Window*,PresentMode,bool low_power);
    bool prepare(Uint32 width,Uint32 height,Uint32 out_width,Uint32 out_height);
    PixelJitter jitter(bool reuse) const;
    // Lazily allocate a host-rendered mask. The host must clear it on every use.
    SDL_GPUTexture* reactive_target();
    // Result borrowed until release or resize. Every recorded frame needs
    // finish, including cancelled submissions. No implicit queue submission.
    SDL_GPUTexture* record(SDL_GPUCommandBuffer*,const Fsr31Frame&);
    void finish(bool submitted) noexcept;
    void release() noexcept;
    void reset() noexcept;
private:
    struct State;
    std::unique_ptr<State> state_;
};
} // namespace forzero::gpu
