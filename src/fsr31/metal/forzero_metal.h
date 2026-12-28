#pragma once

#ifndef FORZERO_SDL_METAL_BACKEND
#include <SDL3/SDL.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifdef SDL_PLATFORM_IOS
enum { FZ_METAL_WINDOWS = 600 };
typedef struct FZ_Presentation {
    Uint64 serial;
    Uint32 presented, dropped, gpu_samples;
    double first, last, gpu_ms;
    int thermal;
    Uint32 acquire_samples;
    double fence_ms, drawable_ms; // CPU totals for successful acquisitions.
} FZ_Presentation;
void FZ_SelectPresentationWindow(Uint64 serial);
FZ_Presentation FZ_ReadPresentationWindow(Uint64 serial);
#endif

// Private static-link API for the pinned SDL build. No retained native objects.
typedef struct FZ_MetalBinding {
    SDL_GPUTexture *texture;
    SDL_GPUTextureFormat format;
    Uint32 width, height;
} FZ_MetalBinding;

// Encode synchronously between SDL passes. The last texture is the writable
// result. Leave no encoder active, even on failure. Only SDL submits/cancels.
typedef bool (*FZ_MetalCallback)(void *commands, void *const *textures, Uint32 count, void *userdata);
void *FZ_GetMetalDevice(SDL_GPUDevice *device);
bool FZ_DispatchMetal(SDL_GPUDevice *device, SDL_GPUCommandBuffer *commands,
                      const FZ_MetalBinding *bindings, Uint32 count,
                      FZ_MetalCallback record, void *userdata);

#ifdef __cplusplus
}
#endif
