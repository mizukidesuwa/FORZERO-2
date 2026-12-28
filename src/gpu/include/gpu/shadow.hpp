#pragma once

#include <SDL3/SDL.h>
#include <cstdint>

namespace forzero::gpu {

// Anchor and threshold use the same caller-defined coordinates. Change the
// version when lighting changes, or force a refresh for one frame.
struct FarShadowRequest {
    double x, y, threshold;
    std::uint64_t light_version;
    bool cache = true;
    bool force = false;
};

// Owns two square, sampleable D32 targets. The caller owns the device, draw
// state and matrices. Reset before closing the device. A failed resize keeps
// both targets. Borrowed handles last until their level is replaced or reset.
class ShadowMaps {
public:
    ShadowMaps() = default;
    ShadowMaps(const ShadowMaps&) = delete;
    ShadowMaps& operator=(const ShadowMaps&) = delete;
    ~ShadowMaps() { reset(); }

    void resize(SDL_GPUDevice* device, std::uint32_t near_size, std::uint32_t far_size);
    void reset() noexcept;
    SDL_GPUTexture* near_target() const { return near_; }
    SDL_GPUTexture* far_target() const { return far_; }

    // Queries never move the anchor. On a hit keep using the matrix of the
    // last recorded far pass. Invalidate for scene changes and after a failed
    // or cancelled submission, including if recording is abandoned.
    [[nodiscard]] bool needs_far_update(const FarShadowRequest& request) const;
    void invalidate() noexcept { state_ = State::Invalid; }

    // Both passes clear depth to 1 and store it. End before submitting or
    // cancelling the borrowed command buffer. Only end() commits a far pass.
    SDL_GPURenderPass* begin_far(SDL_GPUCommandBuffer* commands, const FarShadowRequest& request);
    // Optional two-part update using the same depth target. Record the first
    // part only after all readers. A partial map is never a cache hit. Resume
    // with the ORIGINAL matrix or start a fresh clear if the view has changed.
    SDL_GPURenderPass* prepare_far(SDL_GPUCommandBuffer* commands, const FarShadowRequest& request);
    [[nodiscard]] bool can_resume_far(const FarShadowRequest& request) const;
    SDL_GPURenderPass* resume_far(SDL_GPUCommandBuffer* commands, const FarShadowRequest& request);
    SDL_GPURenderPass* begin_near(SDL_GPUCommandBuffer* commands);
    void end() noexcept;
    // Close a partial pass without caching. The caller still owns commands.
    void abort() noexcept { invalidate(); end(); }

private:
    SDL_GPURenderPass* begin(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target, bool load=false);
    bool matches(const FarShadowRequest& request) const;

    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUTexture* near_ = nullptr;
    SDL_GPUTexture* far_ = nullptr;
    std::uint32_t near_size_ = 0, far_size_ = 0;
    SDL_GPURenderPass* pass_ = nullptr;
    enum class State { Invalid, Preparing, Partial, Recording, Valid };
    State state_ = State::Invalid;
    double x_ = 0, y_ = 0;
    std::uint64_t light_version_ = 0;
};

} // namespace forzero::gpu
