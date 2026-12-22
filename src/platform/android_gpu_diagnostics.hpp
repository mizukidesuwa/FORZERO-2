#pragma once

#include <vulkan/vulkan_core.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <sys/system_properties.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace forzero::android_gpu {

// Mirror SDL 3.4.18's Vulkan device filter after the Android ClipDistance opt-out.
inline std::string missing_features(const VkPhysicalDeviceFeatures& f) {
    std::string missing;
    if (!f.independentBlend) missing += "\nindependentBlend";
    if (!f.imageCubeArray) missing += "\nimageCubeArray";
    if (!f.depthClamp) missing += "\ndepthClamp";
    if (!f.drawIndirectFirstInstance) missing += "\ndrawIndirectFirstInstance";
    if (!f.sampleRateShading) missing += "\nsampleRateShading";
    if (!f.samplerAnisotropy) missing += "\nsamplerAnisotropy";
    return missing;
}

// Probe only on failure. Use a temporary instance, never a second logical device.
inline std::string probe() {
    if (!SDL_Vulkan_LoadLibrary(nullptr)) return std::string("加载 Vulkan 失败\n") + SDL_GetError();
    struct Unload { ~Unload() { SDL_Vulkan_UnloadLibrary(); } } unload;
    auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    if (!get) return "缺少 vkGetInstanceProcAddr";
    auto create = reinterpret_cast<PFN_vkCreateInstance>(get(nullptr, "vkCreateInstance"));
    if (!create) return "缺少 vkCreateInstance";
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pEngineName = "SDLGPU";
    app.engineVersion = SDL_VERSION;
    app.apiVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    info.ppEnabledExtensionNames = SDL_Vulkan_GetInstanceExtensions(&info.enabledExtensionCount);
    if (!info.ppEnabledExtensionNames) return std::string("查询实例扩展失败\n") + SDL_GetError();
    VkInstance instance{};
    VkResult result = create(&info, nullptr, &instance);
    if (result != VK_SUCCESS) return "vkCreateInstance = " + std::to_string(result);
    auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(get(instance, "vkDestroyInstance"));
    if (!destroy) return "缺少 vkDestroyInstance";
    auto release = [destroy](VkInstance v) { destroy(v, nullptr); };
    std::unique_ptr<VkInstance_T, decltype(release)> guard(instance, release);
    auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(get(instance, "vkEnumeratePhysicalDevices"));
    auto properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(get(instance, "vkGetPhysicalDeviceProperties"));
    auto features = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(get(instance, "vkGetPhysicalDeviceFeatures"));
    auto extensions = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(get(instance, "vkEnumerateDeviceExtensionProperties"));
    auto queues = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(get(instance, "vkGetPhysicalDeviceQueueFamilyProperties"));
    if (!enumerate || !properties || !features || !extensions || !queues) return "Vulkan 设备查询接口不完整";

    uint32_t count = 0;
    result = enumerate(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    if (result == VK_SUCCESS && count) result = enumerate(instance, &count, devices.data());
    if (result != VK_SUCCESS) return "vkEnumeratePhysicalDevices = " + std::to_string(result);
    if (!count) return "Vulkan 未枚举到 GPU";
    devices.resize(count);
    std::string report;
    for (auto device : devices) {
        VkPhysicalDeviceProperties p{};
        VkPhysicalDeviceFeatures f{};
        properties(device, &p);
        features(device, &f);
        // driverVersion has vendor-specific encoding. Preserve its exact bits.
        char version[96];
        std::snprintf(version, sizeof(version), "\nVulkan %u.%u.%u　驱动 0x%08X",
                      VK_API_VERSION_MAJOR(p.apiVersion), VK_API_VERSION_MINOR(p.apiVersion),
                      VK_API_VERSION_PATCH(p.apiVersion), p.driverVersion);
        if (!report.empty()) report += "\n";
        report += std::string(p.deviceName) + version;
        report += f.shaderClipDistance ? "\nshaderClipDistance  支持（可选）" : "\nshaderClipDistance  不支持（可选）";
        auto missing = missing_features(f);
        uint32_t n = 0;
        result = extensions(device, nullptr, &n, nullptr);
        std::vector<VkExtensionProperties> exts(n);
        if (result == VK_SUCCESS && n) result = extensions(device, nullptr, &n, exts.data());
        if (result == VK_SUCCESS) {
            exts.resize(n);
            for (auto name : {"VK_KHR_swapchain", "VK_KHR_maintenance1"}) {
                if (std::none_of(exts.begin(), exts.end(), [name](const auto& e) {
                        return std::strcmp(e.extensionName, name) == 0;
                    })) missing += std::string("\n") + name;
            }
        } else {
            report += "\n查询设备扩展失败 " + std::to_string(result);
        }
        n = 0;
        queues(device, &n, nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        if (n) queues(device, &n, families.data());
        bool present = false;
        for (uint32_t i = 0; i < n; ++i) {
            if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
                SDL_Vulkan_GetPresentationSupport(instance, device, i)) present = true;
        }
        if (!present) missing += "\n可呈现的图形队列";
        report += missing.empty() ? "\n已查项未发现缺失" : "\n缺少必需项" + missing;
    }
    return report;
}

inline std::string startup_error(const char* stage, std::string sdl_error) {
    // Copy SDL's thread-local error before probing, which can overwrite it.
    char model[PROP_VALUE_MAX]{};
    __system_property_get("ro.product.model", model);
    return std::string("图形初始化失败　") + stage + "\n" + model +
           "　Android API " + std::to_string(SDL_GetAndroidSDKVersion()) + "\n" +
           probe() + "\nSDL  " + sdl_error + "\n请截图反馈此窗口";
}

} // namespace forzero::android_gpu
