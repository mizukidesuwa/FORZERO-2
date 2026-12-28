#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Ffx31 Ffx31;
typedef struct Ffx31Image {
    void* image; // Borrowed id<MTLTexture>, 2D, single sample and single mip.
} Ffx31Image;

typedef struct Ffx31Frame {
    // Read RGBA8, reversed Depth32Float, RG16Float (previous-current in render
    // pixels), optional R8 reactive mask. Write a distinct RGBA8 UAV.
    Ffx31Image color, depth, velocity, reactive, output;
    float jitter_x, jitter_y, near_z, far_z, vertical_radians, elapsed_ms, sharpness;
    bool reset;
} Ffx31Frame;

// Native objects use non-transferring __bridge casts. Zero means success.
// The context owns all internal resources and Metal state for a single view.
int ffx31_create(Ffx31** out, void* device, uint32_t w, uint32_t h, uint32_t ow, uint32_t oh);
// Supply an open id<MTLCommandBuffer> with no active encoder. Record serially
// on one queue. Submit in order and keep textures alive through completion.
// A failed or cancelled recording requires a fresh context before reuse.
int ffx31_dispatch(Ffx31* ctx, void* commands, const Ffx31Frame* frame);
// Wait for all outstanding work before destroying the context.
void ffx31_destroy(Ffx31* ctx);

// Independent optical flow + frame interpolation view. Color and output are
// full-resolution RGBA8; depth and motion retain the render resolution.
// Submission, cancellation and lifetime rules are the same as for upscaling.
typedef struct Ffx31Fg Ffx31Fg;
int ffx31_fg_create(Ffx31Fg** out, void* device, uint32_t w, uint32_t h, uint32_t ow, uint32_t oh);
int ffx31_fg_dispatch(Ffx31Fg* ctx, void* commands, const Ffx31Frame* frame);
void ffx31_fg_destroy(Ffx31Fg* ctx);

#ifdef __cplusplus
}
#endif
