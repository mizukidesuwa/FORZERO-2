// Standalone offscreen check of the private SDL GPU Vulkan extension.
// No game or FidelityFX dependencies. All submissions use SDL's own queue.
#include "forzero_vk.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

extern "C" bool FZ_GetVulkanDevice(SDL_GPUDevice *, FZ_VulkanDevice *);
extern "C" bool FZ_DispatchVulkan(SDL_GPUCommandBuffer *, SDL_GPUTexture *const *, Uint32,
                                   SDL_GPUTexture *, FZ_VulkanCallback, void *);

static void check(bool ok, const char *what)
{
    if (!ok) {
        std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
        std::exit(1);
    }
}

static void vk_check(VkResult result)
{
    if (result != VK_SUCCESS) {
        std::fprintf(stderr, "Vulkan error %d\n", int(result));
        std::exit(1);
    }
}

// The check waits for completion before updating this single descriptor set.
struct Compute {
    VkDevice device;
    VkShaderModule shader{};
    VkDescriptorSetLayout bindings{};
    VkDescriptorPool pool{};
    VkDescriptorSet set{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    VkImageView views[2]{};

    Compute(VkDevice d, const char *file) : device(d)
    {
        VkShaderModuleCreateInfo code{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        void *bytes = SDL_LoadFile(file, &code.codeSize);
        check(bytes && code.codeSize && !(code.codeSize % 4), "SPIR-V");
        code.pCode = static_cast<Uint32 *>(bytes);
        vk_check(vkCreateShaderModule(d, &code, nullptr, &shader));
        SDL_free(bytes);

        VkDescriptorSetLayoutBinding slots[] = {
            {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}
        };
        VkDescriptorSetLayoutCreateInfo descriptor{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        descriptor.bindingCount = 2;
        descriptor.pBindings = slots;
        vk_check(vkCreateDescriptorSetLayout(d, &descriptor, nullptr, &bindings));

        VkDescriptorPoolSize sizes[] = {{slots[0].descriptorType, 1}, {slots[1].descriptorType, 1}};
        VkDescriptorPoolCreateInfo storage{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        storage.maxSets = 1;
        storage.poolSizeCount = 2;
        storage.pPoolSizes = sizes;
        vk_check(vkCreateDescriptorPool(d, &storage, nullptr, &pool));
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = pool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &bindings;
        vk_check(vkAllocateDescriptorSets(d, &alloc, &set));

        VkPipelineLayoutCreateInfo shape{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        shape.setLayoutCount = 1;
        shape.pSetLayouts = &bindings;
        vk_check(vkCreatePipelineLayout(d, &shape, nullptr, &layout));
        VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        info.layout = layout;
        info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        info.stage.module = shader;
        info.stage.pName = "main";
        vk_check(vkCreateComputePipelines(d, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline));
    }

    void release_views()
    {
        for (auto &view : views) {
            vkDestroyImageView(device, view, nullptr);
            view = VK_NULL_HANDLE;
        }
    }

    ~Compute()
    {
        release_views();
        vkDestroyPipeline(device, pipeline, nullptr);
        vkDestroyPipelineLayout(device, layout, nullptr);
        vkDestroyDescriptorPool(device, pool, nullptr);
        vkDestroyDescriptorSetLayout(device, bindings, nullptr);
        vkDestroyShaderModule(device, shader, nullptr);
    }

    static bool record(VkCommandBuffer cmd, const FZ_VulkanImage *inputs, Uint32 count,
                       const FZ_VulkanImage *out, void *userdata)
    {
        auto &test = *static_cast<Compute *>(userdata);
        check(count == 1 && inputs->info.extent.width == out->info.extent.width &&
              inputs->info.extent.height == out->info.extent.height, "Texture dimensions");
        VkDescriptorImageInfo image[2]{};
        VkWriteDescriptorSet writes[2]{};
        for (Uint32 i = 0; i < 2; ++i) {
            const auto &texture = i ? *out : *inputs;
            VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            info.image = texture.image;
            info.viewType = VK_IMAGE_VIEW_TYPE_2D;
            info.format = texture.info.format;
            info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vk_check(vkCreateImageView(test.device, &info, nullptr, &test.views[i]));
            image[i].imageView = test.views[i];
            image[i].imageLayout = i ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[i].dstSet = test.set;
            writes[i].dstBinding = i;
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            writes[i].pImageInfo = &image[i];
        }
        vkUpdateDescriptorSets(test.device, 2, writes, 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, test.pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, test.layout, 0, 1, &test.set, 0, nullptr);
        vkCmdDispatch(cmd, (out->info.extent.width + 7) / 8, (out->info.extent.height + 7) / 8, 1);
        return true;
    }
};

static bool reject(VkCommandBuffer, const FZ_VulkanImage *, Uint32, const FZ_VulkanImage *, void *called)
{
    *static_cast<bool *>(called) = true;
    return false;
}

static void exercise(SDL_GPUDevice *device, Compute &test, Uint32 w, Uint32 h)
{
    auto texture = [&](SDL_GPUTextureUsageFlags usage) {
        SDL_GPUTextureCreateInfo desc{};
        desc.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        desc.type = SDL_GPU_TEXTURETYPE_2D;
        desc.width = w;
        desc.height = h;
        desc.layer_count_or_depth = desc.num_levels = 1;
        desc.usage = usage | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        auto *t = SDL_CreateGPUTexture(device, &desc);
        check(t, "Create texture");
        return t;
    };
    auto *src = texture(SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
    auto *out = texture(SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE);
    auto *dst = texture(SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
    SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, w*h*4, 0};
    auto *download = SDL_CreateGPUTransferBuffer(device, &info);
    check(download, "Create transfer buffer");

    for (int frame = 0; frame < 3; ++frame) {
        auto *cmd = SDL_AcquireGPUCommandBuffer(device);
        check(cmd, "Acquire");
        auto clear = [&](SDL_FColor color, bool cycle) {
            SDL_GPUColorTargetInfo target{};
            target.texture = src;
            target.clear_color = color;
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = SDL_GPU_STOREOP_STORE;
            target.cycle = cycle;
            auto *pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
            check(pass, "Clear source");
            SDL_EndGPURenderPass(pass);
        };
        // Force SDL to cycle the source while this command buffer still refers
        // to the first backing image. Only the active image has the test color.
        clear({0,0,1,1}, false);
        clear(frame == 2 ? SDL_FColor{0,1,0,1} : SDL_FColor{1,0,0,1}, true);
        bool called = false;
        check(!FZ_DispatchVulkan(cmd, &out, 1, out, reject, &called) && !called, "Reject alias");
        check(!FZ_DispatchVulkan(cmd, &src, 1, dst, reject, &called) && !called, "Reject non-storage");
        SDL_ClearError();
        check(!FZ_DispatchVulkan(cmd, &src, 1, out, reject, &called) && called, "Callback error");
        check(FZ_DispatchVulkan(cmd, &src, 1, out, Compute::record, &test), "Record compute");
        if (frame == 0) {
            check(SDL_CancelGPUCommandBuffer(cmd), "Cancel");
            test.release_views();
            continue;
        }

        SDL_GPUBlitInfo blit{};
        blit.source = {out, 0, 0, 0, 0, w, h};
        blit.destination = {dst, 0, 0, 0, 0, w, h};
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        blit.filter = SDL_GPU_FILTER_NEAREST;
        SDL_BlitGPUTexture(cmd, &blit);
        auto *copy = SDL_BeginGPUCopyPass(cmd);
        check(copy, "Copy pass");
        SDL_GPUTextureRegion region{dst, 0, 0, 0, 0, 0, w, h, 1};
        SDL_GPUTextureTransferInfo transfer{download, 0, w, h};
        SDL_DownloadFromGPUTexture(copy, &region, &transfer);
        SDL_EndGPUCopyPass(copy);
        auto *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        check(fence && SDL_WaitForGPUFences(device, true, &fence, 1), "Wait for readback");
        SDL_ReleaseGPUFence(device, fence);
        test.release_views();
        auto *rgba = static_cast<Uint8 *>(SDL_MapGPUTransferBuffer(device, download, false));
        check(rgba, "Map");
        for (Uint32 i = 0; i < w*h; ++i) {
            const Uint8 *p = rgba + 4*i;
            check(p[0] == 0 && p[1] == (frame == 1 ? 255 : 0) &&
                  p[2] == (frame == 2 ? 255 : 0) && p[3] == 255, "Unexpected RGBA after Vulkan and SDL");
        }
        SDL_UnmapGPUTransferBuffer(device, download);
    }
    SDL_ReleaseGPUTransferBuffer(device, download);
    for (auto *t : {src, out, dst}) SDL_ReleaseGPUTexture(device, t);
    std::printf("  %ux%u: cancel, retry, cycle, compute and SDL readback OK\n", w, h);
}

int main(int argc, char **argv)
{
    check(argc == 2 && SDL_Init(SDL_INIT_VIDEO), "Initialize SDL");
    for (bool low : {true, false}) {
        const auto p = SDL_CreateProperties();
        FZ_VulkanOptions options;
        check(p && FZ_ConfigureVulkan(p, &options)
              && SDL_SetBooleanProperty(p, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true)
              && SDL_SetBooleanProperty(p, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, true)
              && SDL_SetBooleanProperty(p, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, low), "Configure");
        auto *d = SDL_CreateGPUDeviceWithProperties(p);
        SDL_DestroyProperties(p);
        FZ_VulkanDevice native{};
        check(d && FZ_GetVulkanDevice(d, &native), "Create Vulkan device");
        check(native.getDeviceProcAddr(native.device, "vkGetBufferMemoryRequirements2KHR"), "KHR alias");
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(native.physicalDevice, &props);
        std::printf("Vulkan: %s\n", props.deviceName);
        {
            Compute test(native.device, argv[1]);
            exercise(d, test, 17, 11);
            exercise(d, test, 64, 48);
        }
        SDL_DestroyGPUDevice(d);
    }
    SDL_Quit();
}
