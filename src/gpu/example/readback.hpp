#pragma once
#include "gpu/device.hpp"

#include <memory>
#include <stdexcept>
#include <string>

namespace gpu_example {

inline void require(bool ok, const char* action) {
    if (!ok) throw std::runtime_error(std::string(action) + ": " + SDL_GetError());
}

inline void render_and_check(forzero::gpu::Device& gpu, Uint32 w, Uint32 h,
                             auto record, auto check) {
    auto* device = gpu.get();
    auto* target = gpu.offscreen_target(w, h);
    require(target != nullptr, "Create offscreen target");
    const SDL_GPUTransferBufferCreateInfo transfer{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, w*h*4, 0};
    auto release = [device](SDL_GPUTransferBuffer* p) { SDL_ReleaseGPUTransferBuffer(device, p); };
    std::unique_ptr<SDL_GPUTransferBuffer, decltype(release)> download(
        SDL_CreateGPUTransferBuffer(device, &transfer), release);
    require(download != nullptr, "Create download buffer");
    std::unique_ptr<SDL_GPUCommandBuffer, decltype(&SDL_CancelGPUCommandBuffer)> cmd(
        SDL_AcquireGPUCommandBuffer(device), SDL_CancelGPUCommandBuffer);
    require(cmd != nullptr, "Acquire commands");
    record(cmd.get(), target);
    auto* copy = SDL_BeginGPUCopyPass(cmd.get());
    require(copy != nullptr, "Begin copy pass");
    SDL_GPUTextureRegion region{};
    region.texture = target;
    region.w = w;
    region.h = h;
    region.d = 1;
    const SDL_GPUTextureTransferInfo dst{download.get(), 0, w, h};
    SDL_DownloadFromGPUTexture(copy, &region, &dst);
    SDL_EndGPUCopyPass(copy);
    require(gpu.submit_and_wait(cmd.release()), "Submit and wait");

    auto* pixels = static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(device, download.get(), false));
    require(pixels != nullptr, "Map download buffer");
    const bool valid = check(pixels);
    SDL_UnmapGPUTransferBuffer(device, download.get());
    if (!valid) throw std::runtime_error("Unexpected pixels in GPU readback");
}

} // namespace gpu_example
