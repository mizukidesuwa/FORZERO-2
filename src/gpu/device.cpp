#include "gpu/device.hpp"

#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace forzero::gpu {

void Device::open(SDL_Window* window, PresentMode requested, bool prefer_low_power,
                  SDL_PropertiesID backend_properties) {
    if (device_) throw std::logic_error("GPU device already open");
    if (!window && requested != PresentMode::Offscreen)
        throw std::invalid_argument("GPU presentation requires a window");

    const auto props = SDL_CreateProperties();
#if defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_MACOS)
    constexpr auto shader_property = SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN;
#else
    constexpr auto shader_property = SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN;
#endif
    const bool configured = props && (!backend_properties || SDL_CopyProperties(backend_properties, props)) &&
        SDL_SetBooleanProperty(props, shader_property, true) &&
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, false) &&
#ifdef SDL_PLATFORM_ANDROID
        // Android devices may lack ClipDistance. The supplied shaders must not use it.
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false) &&
#endif
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, prefer_low_power);
    if (configured) device_ = SDL_CreateGPUDeviceWithProperties(props);
    if (props) SDL_DestroyProperties(props);
    if (!device_) throw std::runtime_error(std::string("GPU device: ") + SDL_GetError());
    if (requested == PresentMode::Offscreen) {
        mode_ = requested;
        format_ = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        return;
    }

    if (!SDL_ClaimWindowForGPUDevice(device_, window)) {
        const std::string error = SDL_GetError();
        close();
        throw std::runtime_error("GPU window: " + error);
    }
    claimed_ = window;
    const auto mode = requested == PresentMode::Immediate ? SDL_GPU_PRESENTMODE_IMMEDIATE :
                      requested == PresentMode::Mailbox ? SDL_GPU_PRESENTMODE_MAILBOX : SDL_GPU_PRESENTMODE_VSYNC;
    // A newly claimed window defaults to SDR/vsync. Keep that mode if unavailable.
    if (requested != PresentMode::Vsync && SDL_WindowSupportsGPUPresentMode(device_, window, mode) &&
        SDL_SetGPUSwapchainParameters(device_, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode))
        mode_ = requested;
    format_ = SDL_GetGPUSwapchainTextureFormat(device_, window);
    if (format_ == SDL_GPU_TEXTUREFORMAT_INVALID) {
        const std::string error = SDL_GetError();
        close();
        throw std::runtime_error("GPU output format: " + error);
    }
}

void Device::close() noexcept {
    if (!device_) return;
    if (output_) SDL_ReleaseGPUTexture(device_, output_);
    if (claimed_) SDL_ReleaseWindowFromGPUDevice(device_, claimed_);
    SDL_DestroyGPUDevice(device_);
    device_ = nullptr;
    claimed_ = nullptr;
    output_ = nullptr;
    mode_ = PresentMode::Vsync;
    format_ = SDL_GPU_TEXTUREFORMAT_INVALID;
}

const char* Device::present_name() const {
    switch (mode_) {
        case PresentMode::Offscreen: return "offscreen";
        case PresentMode::Immediate: return "immediate";
        case PresentMode::Mailbox: return "mailbox";
        default: return "vsync";
    }
}

SDL_GPUTexture* Device::offscreen_target(std::uint32_t width, std::uint32_t height) {
    if (!offscreen()) throw std::logic_error("Offscreen device required");
    if (!width || !height) throw std::invalid_argument("Empty offscreen target");
    if (output_ && width == width_ && height == height_) return output_;
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format_;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = info.num_levels = 1;
    auto* next = SDL_CreateGPUTexture(device_, &info);
    if (!next) throw std::runtime_error(std::string("Offscreen target: ") + SDL_GetError());
    if (output_) SDL_ReleaseGPUTexture(device_, output_);
    width_ = width;
    height_ = height;
    return output_ = next;
}

bool Device::acquire_output(SDL_GPUCommandBuffer*& commands,SDL_GPUTexture*& drawable,
                            Uint32& width,Uint32& height,double& wait_ms) {
    if (!device_) throw std::logic_error("GPU device not open");
    wait_ms=0;
    drawable=offscreen() ? offscreen_target(width,height) : nullptr;
    commands=SDL_AcquireGPUCommandBuffer(device_);
    if (offscreen()) {
        if (!commands) throw std::runtime_error(std::string("Offscreen commands: ")+SDL_GetError());
        return true;
    }
    if (!commands) return false;
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    const bool ok=SDL_WaitAndAcquireGPUSwapchainTexture(commands,claimed_,&drawable,&width,&height);
    wait_ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    if (ok && drawable && width && height) return true;
    if (drawable) SDL_SubmitGPUCommandBuffer(commands);
    else SDL_CancelGPUCommandBuffer(commands);
    commands=nullptr;
    drawable=nullptr;
    return false;
}

SDL_GPUShader* Device::load_shader(std::filesystem::path path, SDL_GPUShaderStage stage,
                                    std::uint32_t uniforms, std::uint32_t samplers,
                                    std::uint32_t storage_buffers) const {
    if (!device_) throw std::logic_error("GPU device not open");
    SDL_GPUShaderCreateInfo info{};
#if defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_MACOS)
    path.replace_extension(".msl");
    info.entrypoint = "main0";
    info.format = SDL_GPU_SHADERFORMAT_MSL;
#else
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
#endif
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Failed to open shader: " + path.string());
    const std::streamsize size = file.tellg();
    if (size <= 0) throw std::runtime_error("Empty shader: " + path.string());
    std::vector<std::uint8_t> code(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(code.data()), size))
        throw std::runtime_error("Failed to read shader: " + path.string());
    info.code_size = code.size();
    info.code = code.data();
    info.stage = stage;
    info.num_uniform_buffers = uniforms;
    info.num_samplers = samplers;
    info.num_storage_buffers = storage_buffers;
    auto* shader = SDL_CreateGPUShader(device_, &info);
    if (!shader) throw std::runtime_error("SDL_CreateGPUShader failed for " + path.string() + ": " + SDL_GetError());
    return shader;
}

bool Device::submit_and_wait(SDL_GPUCommandBuffer* commands) const {
    if (!device_ || !commands) return false;
    auto* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(commands);
    if (!fence) return false;
    const bool completed = SDL_WaitForGPUFences(device_, true, &fence, 1);
    SDL_ReleaseGPUFence(device_, fence);
    return completed;
}

} // namespace forzero::gpu
