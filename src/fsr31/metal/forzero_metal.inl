// Included only in the private SDL_gpu_metal.m translation unit.
#define FORZERO_SDL_METAL_BACKEND
#include "forzero_metal.h"

#ifdef SDL_PLATFORM_IOS
#import <Foundation/Foundation.h>
#import <TargetConditionals.h>
#if TARGET_OS_SIMULATOR
// The simulator SDK omits MTLDrawable presentation callbacks. A missing
// serial exports empty Metal fields, never a fabricated display count.
void FZ_SelectPresentationWindow(Uint64 serial) { (void)serial; }
FZ_Presentation FZ_ReadPresentationWindow(Uint64 serial)
{
    (void)serial;
    return (FZ_Presentation){0};
}
void FZ_ObservePresent(id<MTLCommandBuffer> command, id<CAMetalDrawable> drawable)
{
    (void)command;
    (void)drawable;
}
void FZ_ObserveAcquire(Uint64 fence_ns, Uint64 drawable_ns)
{
    (void)fence_ns;
    (void)drawable_ns;
}
#else
#include <pthread.h>

// Keep only numeric counters. A late callback may outlive its ride or even
// the renderer. Never wait for GPU completion or retain a drawable here.
static pthread_mutex_t fz_lock = PTHREAD_MUTEX_INITIALIZER;
static FZ_Presentation fz_windows[FZ_METAL_WINDOWS];
static Uint64 fz_current;

void FZ_SelectPresentationWindow(Uint64 serial)
{
    pthread_mutex_lock(&fz_lock);
    fz_current = serial;
    FZ_Presentation *slot = &fz_windows[serial % FZ_METAL_WINDOWS];
    if (serial && slot->serial != serial) {
        *slot = (FZ_Presentation){ .serial = serial, .thermal = (int)[NSProcessInfo processInfo].thermalState };
    }
    pthread_mutex_unlock(&fz_lock);
}

FZ_Presentation FZ_ReadPresentationWindow(Uint64 serial)
{
    pthread_mutex_lock(&fz_lock);
    FZ_Presentation value = fz_windows[serial % FZ_METAL_WINDOWS];
    pthread_mutex_unlock(&fz_lock);
    return value;
}

void FZ_ObserveAcquire(Uint64 fence_ns, Uint64 drawable_ns)
{
    pthread_mutex_lock(&fz_lock);
    if (fz_current) {
        FZ_Presentation *slot = &fz_windows[fz_current % FZ_METAL_WINDOWS];
        ++slot->acquire_samples;
        slot->fence_ms += (double)fence_ns / 1e6;
        slot->drawable_ms += (double)drawable_ns / 1e6;
    }
    pthread_mutex_unlock(&fz_lock);
}

void FZ_ObservePresent(id<MTLCommandBuffer> command, id<CAMetalDrawable> drawable)
{
    pthread_mutex_lock(&fz_lock);
    const Uint64 serial = fz_current;
    pthread_mutex_unlock(&fz_lock);
    if (!serial) return;
    FZ_Presentation *const slot = &fz_windows[serial % FZ_METAL_WINDOWS];
    [drawable addPresentedHandler:^(id<MTLDrawable> frame) {
        const double t = frame.presentedTime;
        pthread_mutex_lock(&fz_lock);
        if (slot->serial == serial) {
            if (t > 0) {
                if (!slot->presented || t < slot->first) slot->first = t;
                if (t > slot->last) slot->last = t;
                ++slot->presented;
            } else ++slot->dropped;
        }
        pthread_mutex_unlock(&fz_lock);
    }];
    [command addCompletedHandler:^(id<MTLCommandBuffer> buffer) {
        const double start = buffer.GPUStartTime, end = buffer.GPUEndTime;
        if (start <= 0 || end <= start) return;
        pthread_mutex_lock(&fz_lock);
        if (slot->serial == serial) {
            ++slot->gpu_samples;
            slot->gpu_ms += 1000.0 * (end - start);
        }
        pthread_mutex_unlock(&fz_lock);
    }];
}
#endif
#endif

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
