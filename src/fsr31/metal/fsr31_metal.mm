#include "fsr31/fsr31.hpp"
#include "forzero_metal.h"
#include "ffx31_metal.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace forzero::gpu {
namespace {
constexpr auto output_usage=SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
constexpr auto mask_usage=SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
constexpr auto rgba=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

SDL_GPUTexture* texture(SDL_GPUDevice* gpu,SDL_GPUTextureFormat format,SDL_GPUTextureUsageFlags usage,
                        Uint32 width,Uint32 height) {
    SDL_GPUTextureCreateInfo info{};
    info.type=SDL_GPU_TEXTURETYPE_2D;
    info.format=format;
    info.usage=usage;
    info.width=width;
    info.height=height;
    info.layer_count_or_depth=info.num_levels=1;
    return SDL_CreateGPUTexture(gpu,&info);
}

// SDL lends its command buffer and active images for the duration of this call.
// Keep the native references local even if dispatch fails partway through.
struct Dispatch {
    const Fsr31Frame& frame;
    bool reset;
    Ffx31* upscaler{};
    Ffx31Fg* generation{};
};

bool encode(void* cmd,void* const* images,Uint32 count,void* user) {
    auto& d=*static_cast<Dispatch*>(user);
    const auto& f=d.frame;
    const bool mask=d.upscaler && f.reactive;
    if (count!=(mask ? 5u : 4u)) return SDL_SetError("Unexpected FSR Metal image count");
    Ffx31Frame args{};
    args.color.image=images[0];
    args.depth.image=images[1];
    args.velocity.image=images[2];
    if (mask) args.reactive.image=images[3];
    args.output.image=images[count-1];
    args.jitter_x=f.jitter.x;
    args.jitter_y=f.jitter.y;
    args.near_z=f.near_z;
    args.far_z=f.far_z;
    args.vertical_radians=f.vertical_radians;
    args.elapsed_ms=std::clamp(f.elapsed_ms,1.f,200.f);
    args.sharpness=f.sharpness;
    args.reset=d.reset;
    if (d.generation) {
        int code=ffx31_fg_dispatch(d.generation,cmd,&args);
        return !code || SDL_SetError("FSR 3.1 Metal frame generation failed (%d)",code);
    }
    int code=ffx31_dispatch(d.upscaler,cmd,&args);
    return !code || SDL_SetError("FSR 3.1 Metal dispatch failed (%d)",code);
}
}

struct Fsr31::State {
    SDL_GPUDevice* gpu{};
    void* device{};
    Ffx31* context{};
    SDL_GPUTexture *output{}, *mask{};
    Uint32 w{},h{},ow{},oh{},phase{},phases{};
    bool valid{},pending{},abandoned{},reset{};

    ~State() { release(); }
    void release() noexcept {
        if (context) {
            // Only teardown and reconfiguration wait. Normal frames remain
            // in SDL's ordered queue and use Metal's tracked resource hazards.
            SDL_WaitForGPUIdle(gpu);
            ffx31_destroy(context);
            context=nullptr;
        }
        if (output) SDL_ReleaseGPUTexture(gpu,output);
        if (mask) SDL_ReleaseGPUTexture(gpu,mask);
        output=mask=nullptr;
        valid=pending=abandoned=false;
        phase=0;
    }
};

Fsr31::Fsr31()=default;
Fsr31::~Fsr31()=default;
void Fsr31::reset() noexcept { state_.reset(); }
void Fsr31::release() noexcept { if (state_) state_->release(); }

bool Fsr31::open(Device& device,SDL_Window* window,PresentMode mode,bool low_power) {
    if (state_ || device.get()) return SDL_SetError("FSR needs an unopened device");
    auto s=std::make_unique<State>();
    try { device.open(window,mode,low_power); }
    catch (const std::runtime_error& e) { return SDL_SetError("%s",e.what()); }
    s->gpu=device.get();
    s->device=FZ_GetMetalDevice(s->gpu);
    if (!s->device || !SDL_GPUTextureSupportsFormat(s->gpu,rgba,SDL_GPU_TEXTURETYPE_2D,output_usage)) {
        device.close();
        return SDL_SetError("Cannot use Metal FSR output");
    }
    state_=std::move(s);
    return true;
}

bool Fsr31::prepare(Uint32 w,Uint32 h,Uint32 ow,Uint32 oh) {
    if (!state_ || !w || !h || w>ow || h>oh || ow>3ull*w || oh>3ull*h || state_->pending)
        return SDL_SetError("Invalid FSR dimensions or pending submission");
    auto& s=*state_;
    if (!s.abandoned && s.output && s.w==w && s.h==h && s.ow==ow && s.oh==oh) return true;
    s.release();
    int code=ffx31_create(&s.context,s.device,w,h,ow,oh);
    if (code || !s.context) {
        s.release();
        return SDL_SetError("FSR 3.1 Metal creation failed (%d)",code);
    }
    s.output=texture(s.gpu,rgba,output_usage,ow,oh);
    if (!s.output) { s.release(); return false; }
    s.w=w; s.h=h; s.ow=ow; s.oh=oh;
    const float ratio=float(ow)/w;
    s.phases=Uint32(8.f*ratio*ratio);
    SDL_Log("FSR provider 3.1.4, %ux%u -> %ux%u, Metal %s",w,h,ow,oh,
            w==ow && h==oh ? "Native AA" : "upscale");
    return true;
}

PixelJitter Fsr31::jitter(bool reuse) const {
    if (!state_ || !state_->output || state_->abandoned) return {};
    return halton_jitter(reuse && state_->valid ? state_->phase : 0,state_->phases);
}

SDL_GPUTexture* Fsr31::reactive_target() {
    if (!state_ || !state_->output || state_->abandoned) return nullptr;
    auto& s=*state_;
    if (!s.mask) s.mask=texture(s.gpu,SDL_GPU_TEXTUREFORMAT_R8_UNORM,mask_usage,s.w,s.h);
    return s.mask;
}

SDL_GPUTexture* Fsr31::record(SDL_GPUCommandBuffer* cmd,const Fsr31Frame& f) {
    if (!state_ || !state_->output || state_->abandoned || state_->pending || !cmd ||
        !f.color || !f.depth || !f.velocity || !std::isfinite(f.far_z) ||
        !std::isfinite(f.jitter.x) || !std::isfinite(f.jitter.y) || !std::isfinite(f.elapsed_ms) ||
        !(f.near_z>0 && f.far_z>f.near_z && f.vertical_radians>0 && f.vertical_radians<3.142f &&
          f.sharpness>=0 && f.sharpness<=1 && f.elapsed_ms>=0)) {
        SDL_SetError("Invalid FSR Metal frame");
        return nullptr;
    }
    auto& s=*state_;
    FZ_MetalBinding images[5]{
        {f.color,rgba,s.w,s.h},
        {f.depth,SDL_GPU_TEXTUREFORMAT_D32_FLOAT,s.w,s.h},
        {f.velocity,SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT,s.w,s.h},
        {f.reactive,SDL_GPU_TEXTUREFORMAT_R8_UNORM,s.w,s.h}
    };
    const Uint32 inputs=f.reactive ? 4 : 3;
    images[inputs]={s.output,rgba,s.ow,s.oh};
    s.reset=f.reset || !s.valid;
    Dispatch dispatch{f,s.reset,s.context};
    s.pending=true;
    if (!FZ_DispatchMetal(s.gpu,cmd,images,inputs+1,encode,&dispatch)) {
        finish(false);
        return nullptr;
    }
    return s.output;
}

void Fsr31::finish(bool submitted) noexcept {
    if (!state_) return;
    auto& s=*state_;
    // A cancelled recording may have advanced the SDK's internal counters.
    // Recreate the context on prepare after the host retires that recording.
    if (!submitted && s.pending) s.abandoned=true;
    s.valid=submitted && s.pending;
    s.phase=s.valid ? ((s.reset ? 0u : s.phase)+1)%s.phases : 0;
    s.pending=false;
}

struct FrameGeneration::State {
    SDL_GPUDevice* gpu{};
    Ffx31Fg* context{};
    SDL_GPUTexture* output{};
    Uint32 w{},h{},ow{},oh{};
    bool valid{},pending{},abandoned{};

    ~State() {
        if (context) {
            SDL_WaitForGPUIdle(gpu);
            ffx31_fg_destroy(context);
        }
        if (output) SDL_ReleaseGPUTexture(gpu,output);
    }
};

FrameGeneration::FrameGeneration()=default;
FrameGeneration::~FrameGeneration()=default;
void FrameGeneration::reset() noexcept { state_.reset(); }

bool FrameGeneration::prepare(Device& device,Uint32 w,Uint32 h,Uint32 ow,Uint32 oh) {
    auto* gpu=device.get();
    if (!gpu || !w || !h || w>ow || h>oh || ow>3ull*w || oh>3ull*h || (state_ && state_->pending))
        return SDL_SetError("Invalid Metal frame generation dimensions or pending submission");
    if (state_ && !state_->abandoned && state_->gpu==gpu && state_->w==w && state_->h==h &&
        state_->ow==ow && state_->oh==oh) return true;
    reset();
    void* native=FZ_GetMetalDevice(gpu);
    if (!native || !SDL_GPUTextureSupportsFormat(gpu,rgba,SDL_GPU_TEXTURETYPE_2D,output_usage))
        return SDL_SetError("Cannot use Metal frame generation output");
    auto s=std::make_unique<State>();
    s->gpu=gpu;
    s->w=w; s->h=h; s->ow=ow; s->oh=oh;
    int status=ffx31_fg_create(&s->context,native,w,h,ow,oh);
    if (status || !s->context) return SDL_SetError("Metal frame generation creation failed (%d)",status);
    s->output=texture(gpu,rgba,output_usage,ow,oh);
    if (!s->output) return false;
    state_=std::move(s);
    return true;
}

SDL_GPUTexture* FrameGeneration::record(SDL_GPUCommandBuffer* cmd,const Fsr31Frame& f) {
    if (!state_ || state_->abandoned || state_->pending || !cmd || !f.color || !f.depth || !f.velocity) {
        SDL_SetError("Invalid Metal frame generation input");
        return nullptr;
    }
    auto& s=*state_;
    FZ_MetalBinding images[]{
        {f.color,rgba,s.ow,s.oh},
        {f.depth,SDL_GPU_TEXTUREFORMAT_D32_FLOAT,s.w,s.h},
        {f.velocity,SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT,s.w,s.h},
        {s.output,rgba,s.ow,s.oh}
    };
    Dispatch dispatch{f,f.reset || !s.valid,nullptr,s.context};
    s.pending=true;
    if (!FZ_DispatchMetal(s.gpu,cmd,images,4,encode,&dispatch)) {
        finish(false);
        return nullptr;
    }
    return s.output;
}

void FrameGeneration::finish(bool submitted) noexcept {
    if (!state_ || !state_->pending) return;
    state_->valid=submitted;
    state_->abandoned=!submitted;
    state_->pending=false;
}
} // namespace forzero::gpu
