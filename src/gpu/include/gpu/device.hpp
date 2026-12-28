#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <filesystem>

namespace forzero::gpu {

enum class PresentMode { Vsync, Immediate, Mailbox, Offscreen };

// The caller owns SDL initialization and the window. Release all caller-created
// resources before close(), on the thread that claimed the window.
class Device {
public:
    Device() = default;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    ~Device() { close(); }

    // Optional backend properties are copied for creation only. Pointers in
    // them are borrowed until open returns. The caller owns the property set.
    void open(SDL_Window* window, PresentMode requested, bool prefer_low_power = false,
              SDL_PropertiesID backend_properties = 0);
    void close() noexcept;
    SDL_GPUDevice* get() const { return device_; }
    const char* present_name() const;
    SDL_GPUTextureFormat output_format() const { return format_; }
    bool offscreen() const { return mode_ == PresentMode::Offscreen; }

    // Borrowed until the next successful resize or close.
    SDL_GPUTexture* offscreen_target(std::uint32_t width, std::uint32_t height);
    // Acquire commands and a matching drawable. A minimized window can
    // return false without handing back commands. Window images require
    // submission even if the caller aborts. Offscreen commands may be cancelled.
    bool acquire_output(SDL_GPUCommandBuffer*& commands, SDL_GPUTexture*& drawable,
                        Uint32& width, Uint32& height, double& wait_ms);
    // Caller releases the shader with SDL_ReleaseGPUShader after pipeline creation.
    SDL_GPUShader* load_shader(std::filesystem::path path, SDL_GPUShaderStage stage,
                               std::uint32_t uniforms, std::uint32_t samplers,
                               std::uint32_t storage_buffers = 0) const;
    // Consumes the command buffer. One blocking fence, no queue depth change.
    [[nodiscard]] bool submit_and_wait(SDL_GPUCommandBuffer* commands) const;

private:
    SDL_GPUDevice* device_ = nullptr;
    SDL_Window* claimed_ = nullptr;
    SDL_GPUTexture* output_ = nullptr;
    std::uint32_t width_ = 0, height_ = 0;
    SDL_GPUTextureFormat format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    PresentMode mode_ = PresentMode::Vsync;
};

} // namespace forzero::gpu
