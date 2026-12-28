#include "gpu/shadow.hpp"

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>

namespace forzero::gpu {

void ShadowMaps::resize(SDL_GPUDevice* device, std::uint32_t near_size, std::uint32_t far_size) {
    if (pass_) throw std::logic_error("Cannot resize during a shadow pass");
    if (!device || !near_size || !far_size) throw std::invalid_argument("Invalid shadow targets");
    if (device_ && device_ != device) throw std::logic_error("Reset shadows before changing device");
    if (near_size == near_size_ && far_size == far_size_) return;

    auto release = [device](SDL_GPUTexture* p) { SDL_ReleaseGPUTexture(device, p); };
    auto make = [&](std::uint32_t size, std::uint32_t current) {
        std::unique_ptr<SDL_GPUTexture, decltype(release)> next(nullptr, release);
        if (size != current) {
            const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
                SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
                size, size, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
            next.reset(SDL_CreateGPUTexture(device, &info));
            if (!next) throw std::runtime_error(std::string("Shadow target: ") + SDL_GetError());
        }
        return next;
    };
    // Finish both allocations before replacing either live target.
    auto next_far = make(far_size, far_size_);
    auto next_near = make(near_size, near_size_);
    device_ = device;
    if (next_far) {
        if (far_) release(far_);
        far_ = next_far.release();
        far_size_ = far_size;
        invalidate();
    }
    if (next_near) {
        if (near_) release(near_);
        near_ = next_near.release();
        near_size_ = near_size;
    }
}

void ShadowMaps::reset() noexcept {
    abort();
    if (near_) SDL_ReleaseGPUTexture(device_, near_);
    if (far_) SDL_ReleaseGPUTexture(device_, far_);
    near_ = far_ = nullptr;
    near_size_ = far_size_ = 0;
    device_ = nullptr;
}

bool ShadowMaps::matches(const FarShadowRequest& request) const {
    return request.cache && !request.force && request.light_version == light_version_ &&
        std::hypot(request.x - x_, request.y - y_) <= request.threshold;
}

bool ShadowMaps::needs_far_update(const FarShadowRequest& request) const {
    return state_ != State::Valid || !matches(request);
}

SDL_GPURenderPass* ShadowMaps::begin(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target, bool load) {
    if (pass_) throw std::logic_error("Shadow pass already open");
    if (!commands || !target) throw std::invalid_argument("Missing shadow command buffer or target");
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = target;
    depth.clear_depth = 1.f;
    depth.load_op = load ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_STORE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    pass_ = SDL_BeginGPURenderPass(commands, nullptr, 0, &depth);
    if (!pass_) throw std::runtime_error(std::string("Shadow pass: ") + SDL_GetError());
    return pass_;
}

SDL_GPURenderPass* ShadowMaps::begin_far(SDL_GPUCommandBuffer* commands, const FarShadowRequest& request) {
    auto* pass = begin(commands, far_);
    x_ = request.x;
    y_ = request.y;
    light_version_ = request.light_version;
    state_ = request.cache ? State::Recording : State::Invalid;
    return pass;
}

SDL_GPURenderPass* ShadowMaps::prepare_far(SDL_GPUCommandBuffer* commands, const FarShadowRequest& request) {
    if (!request.cache) throw std::invalid_argument("Partial shadow needs a cache");
    auto* pass = begin_far(commands,request);
    state_ = State::Preparing;
    return pass;
}

bool ShadowMaps::can_resume_far(const FarShadowRequest& request) const {
    return state_ == State::Partial && matches(request);
}

SDL_GPURenderPass* ShadowMaps::resume_far(SDL_GPUCommandBuffer* commands, const FarShadowRequest& request) {
    if (!can_resume_far(request)) throw std::logic_error("No matching partial shadow");
    auto* pass = begin(commands,far_,true);
    state_ = State::Recording;
    return pass;
}

SDL_GPURenderPass* ShadowMaps::begin_near(SDL_GPUCommandBuffer* commands) {
    return begin(commands, near_);
}

void ShadowMaps::end() noexcept {
    if (!pass_) return;
    SDL_EndGPURenderPass(pass_);
    pass_ = nullptr;
    if (state_ == State::Recording) state_ = State::Valid;
    else if (state_ == State::Preparing) state_ = State::Partial;
}

} // namespace forzero::gpu
