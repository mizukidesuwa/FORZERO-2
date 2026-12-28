#include "ffx31_android.h"
#include "ffx31_fg.hpp"
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <new>

namespace {
// ffxGetDeviceVK uses process-global storage during setup.
std::mutex setup;
bool supports(VkPhysicalDevice physical, uint32_t width, uint32_t height, bool fg = false) {
    VkPhysicalDeviceSubgroupProperties groups{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &groups};
    vkGetPhysicalDeviceProperties2(physical, &props);
    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(physical, &features);
    const auto& limit = props.properties.limits;
    if (props.properties.apiVersion < VK_API_VERSION_1_1 ||
        !features.shaderStorageImageExtendedFormats || !features.shaderStorageImageWriteWithoutFormat ||
        !(groups.supportedStages & VK_SHADER_STAGE_COMPUTE_BIT) ||
        !(groups.supportedOperations & VK_SUBGROUP_FEATURE_QUAD_BIT) ||
        limit.maxComputeWorkGroupInvocations < 256 || limit.maxComputeWorkGroupSize[0] < 256 ||
        limit.maxPerStageDescriptorStorageImages < 7 || limit.maxDescriptorSetStorageImages < 7 ||
        limit.maxImageDimension2D < std::max(width, height)) return false;

    constexpr auto storage = VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if (fg) {
        // Optical flow combines one 64-lane wave or two 32-lane waves.
        if ((groups.subgroupSize != 32 && groups.subgroupSize != 64) ||
            !(groups.supportedOperations & VK_SUBGROUP_FEATURE_ARITHMETIC_BIT) ||
            limit.maxPerStageDescriptorStorageImages < 12 || limit.maxDescriptorSetStorageImages < 12 ||
            limit.maxComputeWorkGroupSize[1] < 16 || limit.maxComputeWorkGroupSize[2] < 4)
            return false;
        for (auto format : {VK_FORMAT_R8_UINT, VK_FORMAT_R16G16_SINT, VK_FORMAT_R8G8_UNORM}) {
            VkFormatProperties fp;
            vkGetPhysicalDeviceFormatProperties(physical, format, &fp);
            if ((fp.optimalTilingFeatures & storage) != storage) return false;
        }
    }
    for (auto format : {VK_FORMAT_R8_UNORM, VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16G16_SFLOAT,
                        VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R32_SFLOAT,
                        VK_FORMAT_R32_UINT, VK_FORMAT_R32G32B32A32_SFLOAT}) {
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(physical, format, &fp);
        if ((fp.optimalTilingFeatures & storage) != storage) return false;
        if (format == VK_FORMAT_R32_UINT &&
            !(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_ATOMIC_BIT)) return false;
    }
    return true;
}

bool matches(const Ffx31Image& image, FfxDimensions2D size, VkFormat format,
             VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT) {
    auto& i = image.info;
    return image.image && i.imageType == VK_IMAGE_TYPE_2D && i.format == format &&
           i.extent.width == size.width && i.extent.height == size.height && i.extent.depth == 1 &&
           i.samples == VK_SAMPLE_COUNT_1_BIT && i.arrayLayers == 1 && i.mipLevels == 1 && (i.usage & usage);
}

FfxResource resource(const Ffx31Image& image, bool output = false) {
    auto desc = ffxGetImageResourceDescriptionVK(image.image, image.info);
    return ffxGetResourceVK(image.image, desc, nullptr,
                            output ? FFX_RESOURCE_STATE_UNORDERED_ACCESS : FFX_RESOURCE_STATE_COMPUTE_READ);
}
}

struct Ffx31 {
    std::unique_ptr<uint8_t[]> scratch;
    FfxFsr3UpscalerContext sdk{};
    FfxFsr3UpscalerContextDescription desc{};
    FfxResourceInternal shared[3]{};
    bool created{};

    ~Ffx31() {
        if (!created) return;
        auto& api = desc.backendInterface;
        for (auto id : shared)
            if (id.internalIndex) api.fpDestroyResource(&api, id, 0);
        ffxFsr3UpscalerContextDestroy(&sdk);
    }
};

int ffx31_create(Ffx31** out, VkDevice device, VkPhysicalDevice physical,
                 PFN_vkGetDeviceProcAddr get_proc, uint32_t w, uint32_t h, uint32_t ow, uint32_t oh) {
    if (!out) return FFX_ERROR_INVALID_POINTER;
    *out = nullptr;
    if (!device || !physical || !get_proc) return FFX_ERROR_NULL_DEVICE;
    if (w < 64 || h < 64 || w > ow || h > oh || ow > 3ull*w || oh > 3ull*h)
        return FFX_ERROR_INVALID_SIZE;
    if (ffxFsr3UpscalerGetEffectVersion() != FFX_SDK_MAKE_VERSION(3, 1, 4))
        return FFX_ERROR_INVALID_VERSION;
    if (!get_proc(device, "vkGetBufferMemoryRequirements2") || !supports(physical, ow, oh))
        return FFX_ERROR_BACKEND_API_ERROR;
    std::unique_ptr<Ffx31> ctx(new (std::nothrow) Ffx31{});
    if (!ctx) return FFX_ERROR_OUT_OF_MEMORY;
    size_t bytes = ffxGetScratchMemorySizeVK(physical, 1);
    ctx->scratch.reset(new (std::nothrow) uint8_t[bytes]{});
    if (!ctx->scratch) return FFX_ERROR_OUT_OF_MEMORY;
    auto& desc = ctx->desc;
    desc.flags = FFX_FSR3UPSCALER_ENABLE_DEPTH_INVERTED | FFX_FSR3UPSCALER_ENABLE_AUTO_EXPOSURE;
    desc.maxRenderSize = {w, h};
    desc.maxUpscaleSize = {ow, oh};
    auto& api = desc.backendInterface;
    std::lock_guard lock(setup);
    VkDeviceContext vk{device, physical, get_proc};
    int status = ffxGetInterfaceVK(&api, ffxGetDeviceVK(&vk), ctx->scratch.get(), bytes, 1);
    if (status) return status;
    status = ffxFsr3UpscalerContextCreate(&ctx->sdk, &desc);
    if (status) return status;
    ctx->created = true;
    FfxFsr3UpscalerSharedResourceDescriptions textures{};
    status = ffxFsr3UpscalerGetSharedResourceDescriptions(&ctx->sdk, &textures);
    if (status) return status;
    // There is exactly one effect in this private backend, hence context ID 0.
    unsigned i = 0;
    for (auto* info : {&textures.dilatedDepth, &textures.dilatedMotionVectors,
                       &textures.reconstructedPrevNearestDepth}) {
        status = api.fpCreateResource(&api, info, 0, &ctx->shared[i++]);
        if (status) return status;
    }
    *out = ctx.release();
    return 0;
}

int ffx31_dispatch(Ffx31* ctx, VkCommandBuffer commands, const Ffx31Frame* frame) {
    if (!ctx || !commands || !frame) return FFX_ERROR_INVALID_POINTER;
    auto& f = *frame;
    auto& api = ctx->desc.backendInterface;
    FfxFsr3UpscalerDispatchDescription d{};
    d.renderSize = ctx->desc.maxRenderSize;
    d.upscaleSize = ctx->desc.maxUpscaleSize;
    if (!matches(f.color, d.renderSize, VK_FORMAT_R8G8B8A8_UNORM) ||
        !matches(f.depth, d.renderSize, VK_FORMAT_D32_SFLOAT) ||
        !matches(f.velocity, d.renderSize, VK_FORMAT_R16G16_SFLOAT) ||
        (f.reactive.image && !matches(f.reactive, d.renderSize, VK_FORMAT_R8_UNORM)) ||
        !matches(f.output, d.upscaleSize, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT) ||
        !(f.near_z > 0 && f.far_z > f.near_z && std::isfinite(f.far_z) &&
          f.vertical_radians > 0 && f.vertical_radians < 3.142f && f.elapsed_ms >= 0 &&
          std::isfinite(f.jitter_x) && std::isfinite(f.jitter_y) && f.sharpness >= 0 && f.sharpness <= 1))
        return FFX_ERROR_INVALID_ARGUMENT;
    d.commandList = ffxGetCommandListVK(commands);
    d.color = resource(f.color);
    d.depth = resource(f.depth);
    d.motionVectors = resource(f.velocity);
    if (f.reactive.image) d.reactive = resource(f.reactive);
    d.output = resource(f.output, true);
    d.dilatedDepth = api.fpGetResource(&api, ctx->shared[0]);
    d.dilatedMotionVectors = api.fpGetResource(&api, ctx->shared[1]);
    d.reconstructedPrevNearestDepth = api.fpGetResource(&api, ctx->shared[2]);
    d.jitterOffset = {f.jitter_x, f.jitter_y};
    d.motionVectorScale = {1, 1};
    d.enableSharpening = f.sharpness > 0;
    d.sharpness = f.sharpness;
    d.frameTimeDelta = std::clamp(f.elapsed_ms, 1.f, 200.f);
    d.preExposure = 1;
    d.reset = f.reset;
    d.cameraNear = f.far_z;
    d.cameraFar = f.near_z;
    d.cameraFovAngleVertical = f.vertical_radians;
    d.viewSpaceToMetersFactor = 1;
    return ffxFsr3UpscalerContextDispatch(&ctx->sdk, &d);
}

void ffx31_destroy(Ffx31* ctx) {
    delete ctx;
}

struct Ffx31Fg {
    std::unique_ptr<uint8_t[]> scratch[2];
    Ffx31FgHost host{};
    ~Ffx31Fg() { host.destroy(); }
};

int ffx31_fg_create(Ffx31Fg** out, VkDevice device, VkPhysicalDevice physical,
                    PFN_vkGetDeviceProcAddr get_proc, uint32_t w, uint32_t h, uint32_t ow, uint32_t oh) {
    if (!out) return FFX_ERROR_INVALID_POINTER;
    *out = nullptr;
    if (!device || !physical || !get_proc) return FFX_ERROR_NULL_DEVICE;
    if (!get_proc(device, "vkGetBufferMemoryRequirements2") || !supports(physical, ow, oh, true))
        return FFX_ERROR_BACKEND_API_ERROR;
    std::unique_ptr<Ffx31Fg> ctx(new (std::nothrow) Ffx31Fg{});
    if (!ctx) return FFX_ERROR_OUT_OF_MEMORY;
    size_t bytes = ffxGetScratchMemorySizeVK(physical, 1);
    FfxInterface api[2]{};
    std::lock_guard lock(setup);
    VkDeviceContext vk{device, physical, get_proc};
    for (int i = 0; i < 2; ++i) {
        ctx->scratch[i].reset(new (std::nothrow) uint8_t[bytes]{});
        if (!ctx->scratch[i]) return FFX_ERROR_OUT_OF_MEMORY;
        int status = ffxGetInterfaceVK(&api[i], ffxGetDeviceVK(&vk), ctx->scratch[i].get(), bytes, 1);
        if (status) return status;
    }
    int status = ctx->host.init(api[0], api[1], w, h, ow, oh);
    if (status) return status;
    *out = ctx.release();
    return 0;
}

int ffx31_fg_dispatch(Ffx31Fg* ctx, VkCommandBuffer commands, const Ffx31Frame* frame) {
    if (!ctx || !commands || !frame) return FFX_ERROR_INVALID_POINTER;
    auto& f = *frame;
    auto& host = ctx->host;
    if (!matches(f.color, host.display, VK_FORMAT_R8G8B8A8_UNORM) ||
        !(f.color.info.usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) ||
        !matches(f.depth, host.render, VK_FORMAT_D32_SFLOAT) ||
        !matches(f.velocity, host.render, VK_FORMAT_R16G16_SFLOAT) ||
        !matches(f.output, host.display, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT))
        return FFX_ERROR_INVALID_ARGUMENT;
    return host.dispatch(ffxGetCommandListVK(commands), resource(f.color), resource(f.depth),
                         resource(f.velocity), resource(f.output, true), f);
}

void ffx31_fg_destroy(Ffx31Fg* ctx) {
    delete ctx;
}
