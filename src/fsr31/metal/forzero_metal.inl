// Included only in the private SDL_gpu_metal.m translation unit.
#define FORZERO_SDL_METAL_BACKEND
#include "forzero_metal.h"

void *FZ_GetMetalDevice(SDL_GPUDevice *device)
{
    if (!device || device->DestroyDevice != METAL_DestroyDevice) {
        SDL_SetError("Metal interop requires an SDL Metal device");
        return NULL;
    }
    MetalRenderer *renderer = (MetalRenderer *)device->driverData;
    return (__bridge void *)renderer->device;
}

bool FZ_DispatchMetal(SDL_GPUDevice *device, SDL_GPUCommandBuffer *commands,
                      const FZ_MetalBinding *bindings, Uint32 count,
                      FZ_MetalCallback record, void *userdata)
{
    @autoreleasepool {
        MetalTexture *textures[5];
        void *handles[SDL_arraysize(textures)];
        if (!device || device->DestroyDevice != METAL_DestroyDevice || !commands ||
            !bindings || !record || count < 2 || count > SDL_arraysize(textures)) {
            return SDL_SetError("Invalid Metal interop arguments");
        }
        MetalCommandBuffer *cmd = (MetalCommandBuffer *)commands;
        if (cmd->common.device != device || cmd->renderer != (MetalRenderer *)device->driverData ||
            !cmd->handle || cmd->handle.status != MTLCommandBufferStatusNotEnqueued ||
            cmd->renderEncoder || cmd->computeEncoder || cmd->blitEncoder) {
            return SDL_SetError("Metal interop requires an idle, unsubmitted command buffer");
        }
        for (Uint32 i = 0; i < count; ++i) {
            MetalTextureContainer *container = (MetalTextureContainer *)bindings[i].texture;
            if (!container || !container->canBeCycled || !container->activeTexture) {
                return SDL_SetError("Metal interop requires an application texture");
            }
            MetalTexture *texture = container->activeTexture;
            id<MTLTexture> image = texture->handle;
            if (texture->fz_owner != cmd->renderer || !image ||
                image.textureType != MTLTextureType2D || image.mipmapLevelCount != 1 ||
                image.width != bindings[i].width || image.height != bindings[i].height ||
                image.pixelFormat != SDLToMetal_TextureFormat(bindings[i].format) ||
                !(image.usage & MTLTextureUsageShaderRead) ||
                (i + 1 == count && !(image.usage & MTLTextureUsageShaderWrite))) {
                return SDL_SetError("Unexpected Metal texture at binding %u", i);
            }
            for (Uint32 j = 0; j < i; ++j) {
                if (texture == textures[j]) {
                    return SDL_SetError("Metal interop textures must be distinct");
                }
            }
            textures[i] = texture;
            handles[i] = (__bridge void *)image;
        }
        // Match SDL's own resource tracking so cycling, cancellation and fence
        // retirement work for these passes too. SDL's textures use Metal's
        // default tracked hazards on a single queue.
        for (Uint32 i = 0; i < count; ++i) {
            METAL_INTERNAL_TrackTexture(cmd, textures[i]);
        }
        return record((__bridge void *)cmd->handle, handles, count, userdata);
    }
}
