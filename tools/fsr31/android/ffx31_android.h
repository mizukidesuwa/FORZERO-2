#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan_core.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Ffx31 Ffx31;
typedef struct Ffx31Image {
    VkImage image;
    VkImageCreateInfo info;
} Ffx31Image;

typedef struct Ffx31Frame {
    // Borrowed single-sample 2D images. RGBA8, reversed D32, RG16F previous-current
    // in render pixels, optional R8 mask and upscaled RGBA8 storage image.
    Ffx31Image color, depth, velocity, reactive, output;
    float jitter_x, jitter_y, near_z, far_z, vertical_radians, elapsed_ms, sharpness;
    bool reset;
} Ffx31Frame;

// The host must enable Vulkan 1.1, shaderStorageImageExtendedFormats and
// shaderStorageImageWriteWithoutFormat. Return 0 on success, FFX error otherwise.
int ffx31_create(Ffx31** out, VkDevice device, VkPhysicalDevice physical,
                 PFN_vkGetDeviceProcAddr get_proc, uint32_t w, uint32_t h,
                 uint32_t ow, uint32_t oh);
// Record only. Inputs enter/leave SHADER_READ_ONLY_OPTIMAL, output GENERAL.
// Keep image handles alive through submission. Recreate after a cancelled recording.
int ffx31_dispatch(Ffx31* ctx, VkCommandBuffer commands, const Ffx31Frame* frame);
// Wait for submitted commands to finish before destroying their context.
void ffx31_destroy(Ffx31* ctx);

// Independent optical flow and frame interpolation. Color is HUD-less,
// display-sized RGBA8 (sampled and transfer source). Depth and velocity
// retain their render size. Output is a distinct display-sized RGBA8 UAV.
// Same layouts and lifetime as above. Reset frames seed history only.
typedef struct Ffx31Fg Ffx31Fg;
int ffx31_fg_create(Ffx31Fg** out, VkDevice device, VkPhysicalDevice physical,
                    PFN_vkGetDeviceProcAddr get_proc, uint32_t w, uint32_t h,
                    uint32_t ow, uint32_t oh);
int ffx31_fg_dispatch(Ffx31Fg* ctx, VkCommandBuffer commands, const Ffx31Frame* frame);
void ffx31_fg_destroy(Ffx31Fg* ctx);

#ifdef __cplusplus
}
#endif
