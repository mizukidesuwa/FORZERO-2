#pragma once

#ifndef FORZERO_SDL_BACKEND
#include <SDL3/SDL.h>
#include <vulkan/vulkan_core.h>
#endif

// Process-local ABI for the test SDL DLL. Resolve both functions by name.
// All handles are borrowed. Device dependencies must die before SDL's device.
typedef struct FZ_VulkanDevice {
    VkDevice device;
    VkPhysicalDevice physicalDevice;
    PFN_vkGetDeviceProcAddr getDeviceProcAddr;
} FZ_VulkanDevice;

typedef struct FZ_VulkanImage {
    VkImage image;
    VkImageCreateInfo info;
} FZ_VulkanImage;

// Called synchronously outside SDL passes, in the command buffer's thread.
// Record only. Never submit, throw across this boundary or call SDL GPU here.
// Return inputs in SHADER_READ_ONLY_OPTIMAL and output in GENERAL, even on
// error. Use caller-owned textures from this device, never swapchain images.
typedef bool (*FZ_VulkanCallback)(VkCommandBuffer cmd, const FZ_VulkanImage *inputs,
                                  Uint32 inputCount, const FZ_VulkanImage *output, void *userdata);
typedef bool (*FZ_GetVulkanDeviceFn)(SDL_GPUDevice *, FZ_VulkanDevice *);
typedef bool (*FZ_DispatchVulkanFn)(SDL_GPUCommandBuffer *, SDL_GPUTexture *const *, Uint32,
                                    SDL_GPUTexture *, FZ_VulkanCallback, void *);

#ifndef FORZERO_SDL_BACKEND
#ifdef __ANDROID__
extern "C" bool FZ_GetVulkanDevice(SDL_GPUDevice*, FZ_VulkanDevice*);
extern "C" bool FZ_DispatchVulkan(SDL_GPUCommandBuffer*, SDL_GPUTexture* const*, Uint32,
                                  SDL_GPUTexture*, FZ_VulkanCallback, void*);
#endif
// Keep this object in place until SDL_CreateGPUDeviceWithProperties returns.
// Failure to create the experimental device should fall back to stock options.
typedef struct FZ_VulkanOptions {
    SDL_GPUVulkanOptions options;
    VkPhysicalDeviceFeatures features;
    VkPhysicalDeviceVulkan12Features features12;
    VkPhysicalDeviceVulkan13Features features13;
    const char *extensions[2];
} FZ_VulkanOptions;

static inline bool FZ_ConfigureVulkan(SDL_PropertiesID props, FZ_VulkanOptions *v)
{
    SDL_zero(*v);
#ifdef __ANDROID__
    // The mobile provider has fixed FP32 shaders. It uses core Vulkan 1.1
    // entry points and does not require desktop FP16 or subgroup size control.
    v->options.vulkan_api_version = VK_API_VERSION_1_1;
    v->features.shaderStorageImageExtendedFormats = VK_TRUE;
    v->features.shaderStorageImageWriteWithoutFormat = VK_TRUE;
    v->options.vulkan_10_physical_device_features = &v->features;
#else
    v->options.vulkan_api_version = VK_API_VERSION_1_3;
    v->features.shaderStorageImageExtendedFormats = VK_TRUE;
    v->features.shaderStorageImageWriteWithoutFormat = VK_TRUE;
    v->features.shaderStorageImageReadWithoutFormat = VK_TRUE;
    v->options.vulkan_10_physical_device_features = &v->features;
    v->features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    v->features12.shaderFloat16 = VK_TRUE;
    v->features12.pNext = &v->features13;
    v->features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    v->features13.subgroupSizeControl = VK_TRUE;
    v->features13.synchronization2 = VK_TRUE;
    v->options.feature_list = &v->features12;
    // The FFX 1.1.4 backend explicitly resolves the KHR alias even on 1.3.
    v->extensions[0] = VK_KHR_GET_MEMORY_REQUIREMENTS_2_EXTENSION_NAME;
    v->extensions[1] = VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME;
    v->options.device_extension_count = 2;
    v->options.device_extension_names = v->extensions;
#endif
    return SDL_SetPointerProperty(props, SDL_PROP_GPU_DEVICE_CREATE_VULKAN_OPTIONS_POINTER, &v->options);
}
#endif
