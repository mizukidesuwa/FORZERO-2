// Compiled as part of the pinned SDL GPU Vulkan backend in a private build.
#define FORZERO_SDL_BACKEND
#include "forzero_vk.h"

#define FZ_MAX_INPUTS 8
#ifdef __ANDROID__
#define FZ_EXPORT __attribute__((visibility("default")))
#else
#define FZ_EXPORT __declspec(dllexport)
#endif

FZ_EXPORT bool FZ_GetVulkanDevice(SDL_GPUDevice *device, FZ_VulkanDevice *native)
{
    if (!device || !native || device->DestroyDevice != VULKAN_DestroyDevice) {
        return SDL_SetError("Vulkan interop requires an SDL Vulkan device");
    }
    VulkanRenderer *renderer = (VulkanRenderer *)device->driverData;
    native->device = renderer->logicalDevice;
    native->physicalDevice = renderer->physicalDevice;
    native->getDeviceProcAddr = renderer->vkGetDeviceProcAddr;
    return true;
}

// All images start and end in SDL's default sampled layout. Passing sampler
// textures to compute needs an explicit dependency because SDL's default
// sampler barriers target only vertex and fragment shaders.
static void FZ_Barrier(VulkanCommandBuffer *cmd, VulkanTexture **textures,
                       Uint32 inputCount, bool before)
{
    VkImageMemoryBarrier barriers[FZ_MAX_INPUTS + 1];
    for (Uint32 i = 0; i <= inputCount; i++) {
        const bool output = i == inputCount;
        const VkImageLayout computeLayout = output ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        const VkAccessFlags computeAccess = VK_ACCESS_SHADER_READ_BIT | (output ? VK_ACCESS_SHADER_WRITE_BIT : 0);
        const VkAccessFlags otherAccess = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        VkImageMemoryBarrier *b = &barriers[i];
        SDL_zerop(b);
        b->sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b->srcAccessMask = before ? otherAccess : computeAccess;
        b->dstAccessMask = before ? computeAccess : otherAccess;
        b->oldLayout = before ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : computeLayout;
        b->newLayout = before ? computeLayout : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b->srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b->dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b->image = textures[i]->image;
        b->subresourceRange.aspectMask = textures[i]->aspectFlags;
        b->subresourceRange.levelCount = 1;
        b->subresourceRange.layerCount = 1;
    }
    cmd->renderer->vkCmdPipelineBarrier(
        cmd->commandBuffer,
        before ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        before ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
        0, 0, NULL, 0, NULL, inputCount + 1, barriers);
}

FZ_EXPORT bool FZ_DispatchVulkan(SDL_GPUCommandBuffer *commands,
                                            SDL_GPUTexture *const *inputs, Uint32 inputCount,
                                            SDL_GPUTexture *output, FZ_VulkanCallback callback, void *userdata)
{
    if (!commands || !inputs || inputCount == 0 || inputCount > FZ_MAX_INPUTS || !output || !callback) {
        return SDL_SetError("Invalid Vulkan interop arguments");
    }
    CommandBufferCommonHeader *common = (CommandBufferCommonHeader *)commands;
    if (common->device->DestroyDevice != VULKAN_DestroyDevice) {
        return SDL_SetError("Vulkan command buffer required");
    }
    // SDL only maintains these flags in debug mode.
    if (common->device->debug_mode && (common->submitted || common->render_pass.in_progress ||
        common->compute_pass.in_progress || common->copy_pass.in_progress)) {
        return SDL_SetError("Record outside SDL passes and before submit");
    }
    VulkanCommandBuffer *cmd = (VulkanCommandBuffer *)commands;
    VulkanTexture *textures[FZ_MAX_INPUTS + 1];
    FZ_VulkanImage images[FZ_MAX_INPUTS + 1];
    for (Uint32 i = 0; i <= inputCount; i++) {
        VulkanTextureContainer *container = (VulkanTextureContainer *)(i == inputCount ? output : inputs[i]);
        if (!container || !container->canBeCycled) {
            return SDL_SetError("Expected an application texture");
        }
        VulkanTexture *texture = container->activeTexture;
        if (!texture || texture->fz_owner != cmd->renderer ||
            texture->type != SDL_GPU_TEXTURETYPE_2D || texture->subresourceCount != 1 ||
            texture->fz_info.samples != VK_SAMPLE_COUNT_1_BIT ||
            !(texture->usage & SDL_GPU_TEXTUREUSAGE_SAMPLER) ||
            (i == inputCount && !(texture->fz_info.usage & VK_IMAGE_USAGE_STORAGE_BIT))) {
            return SDL_SetError("Expected sampled 2D textures and a storage-writable output on this device");
        }
        for (Uint32 j = 0; j < i; j++) {
            if (texture == textures[j]) {
                return SDL_SetError("Vulkan interop textures must be distinct");
            }
        }
        textures[i] = texture;
        images[i].image = texture->image;
        images[i].info = texture->fz_info;
    }
    for (Uint32 i = 0; i <= inputCount; i++) {
        VULKAN_INTERNAL_TrackTexture(cmd, textures[i]);
    }
    FZ_Barrier(cmd, textures, inputCount, true);
    const bool ok = callback(cmd->commandBuffer, images, inputCount, &images[inputCount], userdata);
    FZ_Barrier(cmd, textures, inputCount, false);
    return ok;
}
