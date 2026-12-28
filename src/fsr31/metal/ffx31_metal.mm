#include "ffx31_metal.h"
#import <Metal/Metal.h>
#ifdef FORZERO_METAL_READBACK
#include "upscale_timing.hpp"
#endif
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include "../mobile/ffx31_fg.hpp"
#include "ffx31_msl.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <memory>
#include <new>

namespace {
// One backend per SDK effect. Optical flow has 31 internal resources and
// two shared outputs. Index zero is null; frame imports occupy the tail.
constexpr int maxResources = 56;
constexpr int dynamicStart = 40;
constexpr unsigned maxLevels = 15;
constexpr unsigned maxPasses = std::max({unsigned(FFX_FSR3UPSCALER_PASS_COUNT),
    unsigned(FFX_OPTICALFLOW_PASS_COUNT), unsigned(FFX_FRAMEINTERPOLATION_PASS_COUNT)});

struct Image {
    FfxResourceDescription desc{};
    id<MTLTexture> texture = nil;
    id<MTLBuffer> atomic = nil;
    id<MTLTexture> levels[maxLevels]{};

    void* handle() const {
        if (atomic) return (__bridge void*)atomic;
        return (__bridge void*)texture;
    }
};

struct Backend {
    FfxEffect effect = FFX_EFFECT_FSR3UPSCALER;
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> queue = nil;
    id<MTLCommandBuffer> commands = nil;
    id<MTLComputeCommandEncoder> computeEncoder = nil;
    id<MTLSamplerState> samplers[2]{};
    id<MTLComputePipelineState> pipelines[maxPasses]{};
    NSString* labels[maxPasses]{};
#ifdef FORZERO_METAL_READBACK
    UpscaleTiming* timing = nullptr;
#endif
    Image images[maxResources]{};
    int permanent = 1, dynamic = dynamicStart;
    // Optical flow uploads two base blocks and a new block at each of seven levels.
    alignas(16) uint32_t constants[9][256]{};
    unsigned staged = 0;
    unsigned executed = 0;
    FfxErrorCode error = FFX_OK;

    void endCompute() {
        if (!computeEncoder) return;
        [computeEncoder endEncoding];
        computeEncoder = nil;
    }

    // 3.1.4 discards several callback returns in its dispatch path.
    FfxErrorCode fail(FfxErrorCode status = FFX_ERROR_BACKEND_API_ERROR) {
        if (!error) error = status;
        return error;
    }
    Image* get(FfxResourceInternal handle) {
        int index = handle.internalIndex;
        if (index <= 0 || index >= maxResources || !images[index].handle()) {
            fail(FFX_ERROR_OUT_OF_RANGE);
            return nullptr;
        }
        return &images[index];
    }
};

Backend& state(FfxInterface* api) {
    return *static_cast<Backend*>(api->scratchBuffer);
}

MTLPixelFormat format(FfxSurfaceFormat f) {
    switch (f) {
    case FFX_SURFACE_FORMAT_R8_UINT: return MTLPixelFormatR8Uint;
    case FFX_SURFACE_FORMAT_R8G8_UNORM: return MTLPixelFormatRG8Unorm;
    // OF reads and writes this texture in one kernel. Metal Tier 2 supports
    // RGBA16Sint for that access, and both effects use only its xy channels.
    case FFX_SURFACE_FORMAT_R16G16_SINT: return MTLPixelFormatRGBA16Sint;
    case FFX_SURFACE_FORMAT_R8_UNORM: return MTLPixelFormatR8Unorm;
    case FFX_SURFACE_FORMAT_R16_FLOAT: return MTLPixelFormatR16Float;
    case FFX_SURFACE_FORMAT_R16_SNORM: return MTLPixelFormatR16Snorm;
    case FFX_SURFACE_FORMAT_R16G16_FLOAT: return MTLPixelFormatRG16Float;
    case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT: return MTLPixelFormatRGBA16Float;
    case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM: return MTLPixelFormatRGBA8Unorm;
    case FFX_SURFACE_FORMAT_R32_FLOAT: return MTLPixelFormatR32Float;
    case FFX_SURFACE_FORMAT_R32G32_FLOAT: return MTLPixelFormatRG32Float;
    case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT: return MTLPixelFormatRGBA32Float;
    default: return MTLPixelFormatInvalid;
    }
}

FfxErrorCode createImage(FfxInterface* api, const FfxCreateResourceDescription* info,
                         uint32_t, FfxResourceInternal* out) {
    auto& b = state(api);
    if (b.permanent >= dynamicStart) return b.fail(FFX_ERROR_INSUFFICIENT_MEMORY);
    auto& image = b.images[b.permanent];
    auto& d = image.desc = info->resourceDescription;
    auto& init = info->initData;
    if (!d.width || !d.height || d.depth != 1 ||
        (d.type != FFX_RESOURCE_TYPE_TEXTURE2D && d.type != FFX_RESOURCE_TYPE_BUFFER))
        return b.fail(FFX_ERROR_INVALID_SIZE);
    if (!d.mipCount) d.mipCount = std::bit_width(std::max(d.width, d.height));
    if (d.mipCount > maxLevels) return b.fail(FFX_ERROR_INVALID_SIZE);

    if (d.type == FFX_RESOURCE_TYPE_BUFFER || d.format == FFX_SURFACE_FORMAT_R32_UINT) {
        // Both reads and atomics use the same tightly packed uint[] in MSL.
        NSUInteger bytes = d.type == FFX_RESOURCE_TYPE_BUFFER ? d.size :
                           NSUInteger(d.width) * d.height * sizeof(uint32_t);
        if (bytes > b.device.maxBufferLength) return b.fail(FFX_ERROR_INVALID_SIZE);
        if (init.type == FFX_RESOURCE_INIT_DATA_TYPE_VALUE && !init.value && bytes == 4) {
            const uint32_t zero = 0;
            image.atomic = [b.device newBufferWithBytes:&zero length:bytes options:MTLResourceStorageModeShared];
        } else if (init.type == FFX_RESOURCE_INIT_DATA_TYPE_UNINITIALIZED) {
            image.atomic = [b.device newBufferWithLength:bytes options:MTLResourceStorageModePrivate];
        } else return b.fail(FFX_ERROR_INVALID_ARGUMENT);
        if (!image.atomic) return b.fail(FFX_ERROR_OUT_OF_MEMORY);
    } else {
        // The SPD chain uses a read_write level-5 UAV. Metal Tier 2 supports
        // RGBA16Float for this access but not RG16Float. Keep the original
        // two channels in xy; dilated motion and the external velocity stay RG.
        const bool spd = d.mipCount > 1 && d.format == FFX_SURFACE_FORMAT_R16G16_FLOAT;
        MTLPixelFormat pixel = spd ? MTLPixelFormatRGBA16Float : format(d.format);
        if (pixel == MTLPixelFormatInvalid) return b.fail(FFX_ERROR_INVALID_ENUM);
        auto spec = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pixel
                          width:d.width height:d.height mipmapped:d.mipCount > 1];
        spec.mipmapLevelCount = d.mipCount;
        spec.usage = MTLTextureUsageShaderRead;
        spec.storageMode = MTLStorageModePrivate;
        const bool upload = init.type != FFX_RESOURCE_INIT_DATA_TYPE_UNINITIALIZED;
        if (upload) {
            // Only the immutable LUT and 1x1 fallback inputs are uploaded.
            spec.storageMode = MTLStorageModeShared;
#if TARGET_OS_OSX
            if (!b.device.hasUnifiedMemory) spec.storageMode = MTLStorageModeManaged;
#endif
        } else {
            spec.usage |= MTLTextureUsageShaderWrite | MTLTextureUsageRenderTarget;
        }
        image.texture = [b.device newTextureWithDescriptor:spec];
        if (!image.texture) return b.fail(FFX_ERROR_OUT_OF_MEMORY);
        if (upload) {
            const size_t stride = pixel == MTLPixelFormatR16Snorm || pixel == MTLPixelFormatRG8Unorm ? 2 :
                                  pixel == MTLPixelFormatRG32Float ? 8 : 1;
            const void* data = init.type == FFX_RESOURCE_INIT_DATA_TYPE_BUFFER ? init.buffer :
                init.type == FFX_RESOURCE_INIT_DATA_TYPE_VALUE && init.size == 1 ? &init.value : nullptr;
            if (!data || d.height != 1 || init.size != stride * d.width)
                return b.fail(FFX_ERROR_INVALID_SIZE);
            [image.texture replaceRegion:MTLRegionMake2D(0, 0, d.width, 1)
                             mipmapLevel:0 withBytes:data bytesPerRow:init.size];
        }
        // SPD samples the full chain but writes distinct single-level UAVs.
        if (d.mipCount > 1) {
            for (unsigned i = 0; i < d.mipCount; ++i) {
                image.levels[i] = [image.texture newTextureViewWithPixelFormat:pixel
                    textureType:MTLTextureType2D levels:NSMakeRange(i, 1) slices:NSMakeRange(0, 1)];
                if (!image.levels[i]) return b.fail();
            }
            // The interpolation shader declares the entire mip UAV array even at
            // small sizes. Give trailing, unused slots distinct writable views
            // to avoid overlapping bindings under Metal validation.
            if (b.effect == FFX_EFFECT_FRAMEINTERPOLATION) {
                spec.width = spec.height = spec.mipmapLevelCount = 1;
                for (unsigned i = d.mipCount; i < 12; ++i) {
                    image.levels[i] = [b.device newTextureWithDescriptor:spec];
                    if (!image.levels[i]) return b.fail(FFX_ERROR_OUT_OF_MEMORY);
                }
            }
        }
    }
    *out = {b.permanent++};
    return FFX_OK;
}

FfxResource getResource(FfxInterface* api, FfxResourceInternal handle) {
    FfxResource res{};
    if (auto* image = state(api).get(handle)) {
        res.description = image->desc;
        res.resource = image->handle();
        res.state = FFX_RESOURCE_STATE_UNORDERED_ACCESS;
    }
    return res;
}

FfxErrorCode registerImage(FfxInterface* api, const FfxResource* resource, uint32_t, FfxResourceInternal* out) {
    auto& b = state(api);
    if (!resource->resource) return b.fail(FFX_ERROR_INVALID_POINTER);
    // The three shared images are created here, then passed back to the SDK as
    // external resources each frame. Keep the original handles and buffer kind.
    for (int i = 1; i < b.permanent; ++i) {
        if (b.images[i].handle() == resource->resource) {
            *out = {i};
            return FFX_OK;
        }
    }
    if (b.dynamic >= maxResources) return b.fail(FFX_ERROR_INSUFFICIENT_MEMORY);
    auto& image = b.images[b.dynamic];
    image.desc = resource->description;
    // Scene change detection is produced by the optical-flow backend and
    // imported by the separate interpolation backend as the same buffer.
    if (image.desc.type == FFX_RESOURCE_TYPE_BUFFER || image.desc.format == FFX_SURFACE_FORMAT_R32_UINT)
        image.atomic = (__bridge id<MTLBuffer>)resource->resource;
    else
        image.texture = (__bridge id<MTLTexture>)resource->resource;
    *out = {b.dynamic++};
    return FFX_OK;
}

FfxErrorCode unregisterImages(FfxInterface* api, FfxCommandList, uint32_t) {
    auto& b = state(api);
    while (b.dynamic > dynamicStart) {
        auto& image = b.images[--b.dynamic];
        image.texture = nil;
        image.atomic = nil;
    }
    b.staged = 0;
    return b.error;
}

template<size_t N>
bool copyBindings(FfxResourceBinding (&dst)[N], const Ffx31Binding* bindings, unsigned count) {
    if (count > N) return false;
    for (unsigned i = 0; i < count; ++i) {
        auto& src = bindings[i];
        if (!src.name || std::wcslen(src.name) >= FFX_RESOURCE_NAME_SIZE) return false;
        dst[i].slotIndex = src.slot;
        std::wmemcpy(dst[i].name, src.name, std::wcslen(src.name) + 1);
    }
    return true;
}

FfxErrorCode createPipeline(FfxInterface* api, FfxEffect effect, FfxPass pass, uint32_t,
                            const FfxPipelineDescription* desc, uint32_t, FfxPipelineState* out) {
    auto& b = state(api);
    if (effect != b.effect || pass >= maxPasses)
        return b.fail(FFX_ERROR_INVALID_ENUM);
    auto* shader = ffx31_shader(effect, pass);
    if (!shader) return b.fail(FFX_ERROR_INCOMPLETE_INTERFACE);
    if (!copyBindings(out->srvTextureBindings, shader->srv, shader->srvCount) ||
        !copyBindings(out->uavTextureBindings, shader->uav, shader->uavCount) ||
        !copyBindings(out->srvBufferBindings, shader->srvBuffer, shader->srvBufferCount) ||
        !copyBindings(out->uavBufferBindings, shader->uavBuffer, shader->uavBufferCount) ||
        !copyBindings(out->constantBufferBindings, shader->cb, shader->cbCount))
        return b.fail(FFX_ERROR_INVALID_SIZE);
    out->srvTextureCount = shader->srvCount;
    out->uavTextureCount = shader->uavCount;
    out->srvBufferCount = shader->srvBufferCount;
    out->uavBufferCount = shader->uavBufferCount;
    out->constCount = shader->cbCount;
    out->passId = pass;
    std::wmemcpy(out->name, desc->name, std::wcslen(desc->name) + 1);
    if (effect == FFX_EFFECT_FSR3UPSCALER) {
        // Preserve the SDK's individual FSR3-* pass names in GPU captures.
        b.labels[pass] = [[NSString alloc] initWithBytes:desc->name
            length:std::wcslen(desc->name) * sizeof(wchar_t) encoding:NSUTF32LittleEndianStringEncoding];
    }
    NSError* error = nil;
    MTLCompileOptions* options = [MTLCompileOptions new];
    options.languageVersion = MTLLanguageVersion2_4;
    id<MTLLibrary> library = [b.device newLibraryWithSource:[NSString stringWithUTF8String:shader->source]
                                                    options:options error:&error];
    id<MTLFunction> fn = [library newFunctionWithName:@"main0"];
    if (fn) b.pipelines[pass] = [b.device newComputePipelineStateWithFunction:fn error:&error];
    auto pipeline = b.pipelines[pass];
    if (!pipeline) {
        NSLog(@"FSR 3.1 Metal effect %u pipeline %u failed: %@", unsigned(effect), pass, error);
        return b.fail();
    }
    if (shader->threadsX * shader->threadsY * shader->threadsZ > pipeline.maxTotalThreadsPerThreadgroup)
        return b.fail(FFX_ERROR_INVALID_SIZE);
    // AMD's V5 search partitions its 64 threads into at most two SIMD groups.
    if (effect == FFX_EFFECT_OPTICALFLOW && pass == FFX_OPTICALFLOW_PASS_COMPUTE_OPTICAL_FLOW_ADVANCED_V5 &&
        pipeline.threadExecutionWidth != 32 && pipeline.threadExecutionWidth != 64)
        return b.fail(FFX_ERROR_BACKEND_API_ERROR);
    out->pipeline = (__bridge void*)pipeline;
    return FFX_OK;
}

FfxErrorCode stageConstants(FfxInterface* api, void* data, uint32_t bytes, FfxConstantBuffer* out) {
    auto& b = state(api);
    if (!data || !bytes || bytes % 4 || bytes > sizeof(b.constants[0]) ||
        b.staged >= std::size(b.constants)) return b.fail(FFX_ERROR_INVALID_SIZE);
    auto* dst = b.constants[b.staged++];
    std::memcpy(dst, data, bytes);
    // SPIRV-Cross can round a constant block's tail out to a 16-byte boundary.
    const uint32_t padded = (bytes + 15u) & ~15u;
    std::memset(dst + bytes / 4, 0, padded - bytes);
    *out = {padded / 4, dst};
    return FFX_OK;
}

FfxErrorCode clear(Backend& b, const FfxClearFloatJobDescription& job) {
    auto* image = b.get(job.target);
    if (!image) return b.error;
    auto* color = job.color;
    if (image->atomic) {
        // The SDK clears all atomic resources to zero for inverted depth.
        if (color[0] != 0) return b.fail(FFX_ERROR_INVALID_ARGUMENT);
        id<MTLBlitCommandEncoder> encoder = [b.commands blitCommandEncoder];
        if (!encoder) return b.fail();
        [encoder fillBuffer:image->atomic range:NSMakeRange(0, image->atomic.length) value:0];
        [encoder endEncoding];
    } else {
        MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
        auto attachment = pass.colorAttachments[0];
        attachment.texture = image->texture;
        attachment.loadAction = MTLLoadActionClear;
        attachment.storeAction = MTLStoreActionStore;
        attachment.clearColor = MTLClearColorMake(color[0], color[1], color[2], color[3]);
        for (unsigned i = 0; i < image->desc.mipCount; ++i) {
            attachment.level = i;
            id<MTLRenderCommandEncoder> encoder = [b.commands renderCommandEncoderWithDescriptor:pass];
            if (!encoder) return b.fail();
            [encoder endEncoding];
        }
    }
    return FFX_OK;
}

void bindImage(Backend& b, id<MTLComputeCommandEncoder> encoder, const Ffx31Binding& binding,
               FfxResourceInternal handle, int mip = -1) {
    auto* image = b.get(handle);
    if (!image) return;
    if (binding.buffer) {
        if (!image->atomic || mip > 0) { b.fail(FFX_ERROR_INVALID_ARGUMENT); return; }
        [encoder setBuffer:image->atomic offset:0 atIndex:binding.slot];
    } else {
        if (!image->texture || mip >= int(maxLevels) ||
            (mip >= int(image->desc.mipCount) && !image->levels[mip])) {
            b.fail(FFX_ERROR_INVALID_ARGUMENT);
            return;
        }
        auto texture = mip >= 0 && image->desc.mipCount > 1 ? image->levels[mip] : image->texture;
        [encoder setTexture:texture atIndex:binding.slot];
    }
}

FfxErrorCode compute(Backend& b, const FfxComputeJobDescription& job) {
    unsigned pass = job.pipeline.passId;
    if (pass >= maxPasses || !b.pipelines[pass]) return b.fail(FFX_ERROR_INVALID_ENUM);
    auto& shader = *ffx31_shader(b.effect, pass);
    // Adjacent FG dispatches use one serial encoder. Rebind every declared
    // resource and constant on every dispatch. Only samplers are invariant.
    if (!b.computeEncoder) {
#ifdef FORZERO_METAL_READBACK
        if (b.timing) b.computeEncoder = b.timing->encoder(b.commands, b.labels[pass]);
        else
#endif
        b.computeEncoder = [b.commands computeCommandEncoderWithDispatchType:MTLDispatchTypeSerial];
        if (!b.computeEncoder) return b.fail();
        b.computeEncoder.label = b.effect == FFX_EFFECT_OPTICALFLOW ? @"FSR3 Optical Flow" :
            b.effect == FFX_EFFECT_FRAMEINTERPOLATION ?
                (b.executed ? @"FSR3 Interpolation" : @"FSR3 Interpolation Prepare") : b.labels[pass];
        [b.computeEncoder setSamplerState:b.samplers[0] atIndex:0];
        [b.computeEncoder setSamplerState:b.samplers[1] atIndex:1];
    }
    id<MTLComputeCommandEncoder> encoder = b.computeEncoder;
    [encoder setComputePipelineState:b.pipelines[pass]];
    for (unsigned i = 0; i < shader.srvCount; ++i)
        bindImage(b, encoder, shader.srv[i], job.srvTextures[i].resource);
    for (unsigned i = 0; i < shader.uavCount; ++i)
        bindImage(b, encoder, shader.uav[i], job.uavTextures[i].resource, int(job.uavTextures[i].mip));
    for (unsigned i = 0; i < shader.srvBufferCount; ++i)
        bindImage(b, encoder, shader.srvBuffer[i], job.srvBuffers[i].resource);
    for (unsigned i = 0; i < shader.uavBufferCount; ++i)
        bindImage(b, encoder, shader.uavBuffer[i], job.uavBuffers[i].resource);
    for (unsigned i = 0; i < shader.cbCount; ++i) {
        auto& cb = job.cbs[i];
        if (!cb.data || !cb.num32BitEntries || cb.num32BitEntries > 256) {
            b.fail(FFX_ERROR_INVALID_SIZE);
            break;
        }
        // Metal copies these small blocks into command-buffer owned storage.
        [encoder setBytes:cb.data length:cb.num32BitEntries * 4 atIndex:shader.cb[i].slot];
    }
    if (!b.error) {
        auto groups = MTLSizeMake(job.dimensions[0], job.dimensions[1], job.dimensions[2]);
        auto threads = MTLSizeMake(shader.threadsX, shader.threadsY, shader.threadsZ);
        [encoder dispatchThreadgroups:groups threadsPerThreadgroup:threads];
    }
    if (b.effect == FFX_EFFECT_FSR3UPSCALER || b.error) b.endCompute();
    return b.error;
}

// The command buffer is known before entering the SDK. Encode jobs immediately
// in SDK order, avoiding copies of its large, short-lived pipeline descriptions.
// Keep encoder boundaries at explicit barriers, clears, copies and effect
// transitions. Tracked resources remain on the same queue across frames.
FfxErrorCode schedule(FfxInterface* api, const FfxGpuJobDescription* job) {
    auto& b = state(api);
    if (job->jobType != FFX_GPU_JOB_COMPUTE) b.endCompute();
    if (b.error) return b.error;
    if (!b.commands) return b.fail(FFX_ERROR_INVALID_ARGUMENT);
    switch (job->jobType) {
    case FFX_GPU_JOB_CLEAR_FLOAT: return clear(b, job->clearJobDescriptor);
    case FFX_GPU_JOB_COMPUTE: return compute(b, job->computeJobDescriptor);
    case FFX_GPU_JOB_COPY: {
        // FI stores the current UI-free color as next frame's previous input.
        auto* src = b.get(job->copyJobDescriptor.src);
        auto* dst = b.get(job->copyJobDescriptor.dst);
        if (!src || !dst || !src->texture || !dst->texture ||
            src->texture.pixelFormat != dst->texture.pixelFormat ||
            src->texture.width != dst->texture.width || src->texture.height != dst->texture.height)
            return b.fail(FFX_ERROR_INVALID_ARGUMENT);
        id<MTLBlitCommandEncoder> encoder = [b.commands blitCommandEncoder];
        if (!encoder) return b.fail();
        [encoder copyFromTexture:src->texture toTexture:dst->texture];
        [encoder endEncoding];
        return FFX_OK;
    }
    case FFX_GPU_JOB_BARRIER: // Separate encoders and tracked hazards order access.
    case FFX_GPU_JOB_DISCARD: return FFX_OK; // Dedicated allocations need no alias transition.
    default: return b.fail(FFX_ERROR_INVALID_ENUM);
    }
}

void configure(FfxInterface& api, Backend& b) {
    api.device = (__bridge void*)b.device;
    api.scratchBuffer = &b;
    api.scratchBufferSize = sizeof(b);
    api.fpGetSDKVersion = [](FfxInterface*) -> FfxVersionNumber {
        return FFX_SDK_MAKE_VERSION(1, 1, 4);
    };
    api.fpCreateBackendContext = [](FfxInterface* api, FfxEffect effect, FfxEffectBindlessConfig* bindless,
                                    uint32_t* out) -> FfxErrorCode {
        if (effect != state(api).effect || bindless) return FFX_ERROR_INVALID_ARGUMENT;
        *out = 0;
        return FFX_OK;
    };
    api.fpGetDeviceCapabilities = [](FfxInterface*, FfxDeviceCapabilities* caps) -> FfxErrorCode {
        *caps = {};
        // Match the fixed FP32 permutation. Never request wave64 or FP16.
        caps->maximumSupportedShaderModel = FFX_SHADER_MODEL_6_0;
        caps->waveLaneCountMin = caps->waveLaneCountMax = 32;
        return FFX_OK;
    };
    api.fpCreateResource = createImage;
    api.fpGetResource = getResource;
    api.fpGetResourceDescription = [](FfxInterface* api, FfxResourceInternal ref) {
        return getResource(api, ref).description;
    };
    api.fpRegisterResource = registerImage;
    api.fpUnregisterResources = unregisterImages;
    api.fpCreatePipeline = createPipeline;
    api.fpStageConstantBufferDataFunc = stageConstants;
    api.fpScheduleGpuJob = schedule;
    api.fpExecuteGpuJobs = [](FfxInterface* api, FfxCommandList list, uint32_t) -> FfxErrorCode {
        auto& b = state(api);
        b.endCompute();
        if (!list || list != (__bridge void*)b.commands) return b.fail();
        ++b.executed;
        return b.error;
    };
    // The host destroys some alias handles more than once and assumes extra
    // staging allocations for uploads. Instead, release all strong references
    // with the enclosing backend, including on partial construction failure.
    api.fpDestroyResource = [](FfxInterface*, FfxResourceInternal, uint32_t) -> FfxErrorCode { return FFX_OK; };
    api.fpDestroyPipeline = [](FfxInterface*, FfxPipelineState*, uint32_t) -> FfxErrorCode { return FFX_OK; };
    api.fpDestroyBackendContext = [](FfxInterface*, uint32_t) -> FfxErrorCode { return FFX_OK; };
}

bool external(Backend& b, FfxResource& resource, Ffx31Image image, FfxDimensions2D size,
              FfxSurfaceFormat surface, FfxResourceUsage usage = FFX_RESOURCE_USAGE_READ_ONLY) {
    auto texture = (__bridge id<MTLTexture>)image.image;
    const bool depth = usage == FFX_RESOURCE_USAGE_DEPTHTARGET;
    const bool write = usage == FFX_RESOURCE_USAGE_UAV;
    if (!texture || texture.device != b.device || texture.textureType != MTLTextureType2D ||
        texture.width != size.width || texture.height != size.height || texture.mipmapLevelCount != 1 ||
        texture.sampleCount != 1 || texture.framebufferOnly ||
        texture.pixelFormat != (depth ? MTLPixelFormatDepth32Float : format(surface)) ||
        texture.hazardTrackingMode == MTLHazardTrackingModeUntracked ||
        !(texture.usage & (write ? MTLTextureUsageShaderWrite : MTLTextureUsageShaderRead)) ||
        (write && b.effect == FFX_EFFECT_FRAMEINTERPOLATION && !(texture.usage & MTLTextureUsageShaderRead)))
        return false;
    resource.resource = image.image;
    resource.description = {FFX_RESOURCE_TYPE_TEXTURE2D, surface, size.width, size.height,
                            1, 1, FFX_RESOURCE_FLAGS_NONE, usage};
    resource.state = write ? FFX_RESOURCE_STATE_UNORDERED_ACCESS : FFX_RESOURCE_STATE_COMPUTE_READ;
    return true;
}

int initialize(Backend& b, FfxInterface& api, FfxEffect effect, void* device) {
    b.device = (__bridge id<MTLDevice>)device;
    b.effect = effect;
    if (b.device.readWriteTextureSupport < MTLReadWriteTextureTier2)
        return FFX_ERROR_BACKEND_API_ERROR;
    for (int i = 0; i < 2; ++i) {
        MTLSamplerDescriptor* sampler = [MTLSamplerDescriptor new];
        sampler.minFilter = sampler.magFilter = i ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
        sampler.mipFilter = i ? MTLSamplerMipFilterLinear : MTLSamplerMipFilterNearest;
        sampler.sAddressMode = sampler.tAddressMode = sampler.rAddressMode = MTLSamplerAddressModeClampToEdge;
        b.samplers[i] = [b.device newSamplerStateWithDescriptor:sampler];
        if (!b.samplers[i]) return b.fail();
    }
    configure(api, b);
    return FFX_OK;
}

bool validFrame(const Ffx31Frame& f) {
    return f.near_z > 0 && f.far_z > f.near_z && std::isfinite(f.far_z) &&
           f.vertical_radians > 0 && f.vertical_radians < 3.141593f &&
           f.elapsed_ms >= 0 && std::isfinite(f.elapsed_ms) &&
           std::isfinite(f.jitter_x) && std::isfinite(f.jitter_y);
}
} // namespace

struct Ffx31 {
    Backend backend{};
    alignas(64) FfxFsr3UpscalerContext sdk{};
    FfxFsr3UpscalerContextDescription desc{};
    FfxResourceInternal shared[3]{};
    bool created = false;

    ~Ffx31() {
        if (created) ffxFsr3UpscalerContextDestroy(&sdk);
    }
};

int ffx31_create(Ffx31** out, void* device, uint32_t w, uint32_t h, uint32_t ow, uint32_t oh) {
    if (!out) return FFX_ERROR_INVALID_POINTER;
    *out = nullptr;
    if (!device) return FFX_ERROR_NULL_DEVICE;
    if (w < 64 || h < 64 || w > ow || h > oh || ow > 3ull*w || oh > 3ull*h || ow > 16384 || oh > 16384)
        return FFX_ERROR_INVALID_SIZE;
    if (ffxFsr3UpscalerGetEffectVersion() != FFX_SDK_MAKE_VERSION(3, 1, 4)) return FFX_ERROR_INVALID_VERSION;
    @autoreleasepool {
        std::unique_ptr<Ffx31> ctx(new (std::nothrow) Ffx31{});
        if (!ctx) return FFX_ERROR_OUT_OF_MEMORY;
        auto& b = ctx->backend;
        auto& desc = ctx->desc;
        desc.flags = FFX_FSR3UPSCALER_ENABLE_DEPTH_INVERTED | FFX_FSR3UPSCALER_ENABLE_AUTO_EXPOSURE;
        desc.maxRenderSize = {w, h};
        desc.maxUpscaleSize = {ow, oh};
        auto& api = desc.backendInterface;
        int status = initialize(b, api, FFX_EFFECT_FSR3UPSCALER, device);
        if (status) return status;
        status = ffxFsr3UpscalerContextCreate(&ctx->sdk, &desc);
        if (status) return status;
        ctx->created = true;
        FfxFsr3UpscalerSharedResourceDescriptions shared{};
        status = ffxFsr3UpscalerGetSharedResourceDescriptions(&ctx->sdk, &shared);
        if (status) return status;
        unsigned index = 0;
        for (auto* info : {&shared.dilatedDepth, &shared.dilatedMotionVectors,
                           &shared.reconstructedPrevNearestDepth}) {
            status = createImage(&api, info, 0, &ctx->shared[index++]);
            if (status) return status;
        }
        if (b.error) return b.error;
        *out = ctx.release();
        return FFX_OK;
    }
}

int ffx31_dispatch(Ffx31* ctx, void* commands, const Ffx31Frame* frame) {
    if (!ctx || !commands || !frame) return FFX_ERROR_INVALID_POINTER;
    @autoreleasepool {
        auto& b = ctx->backend;
        if (b.error) return b.error;
        auto cmd = (__bridge id<MTLCommandBuffer>)commands;
        if (cmd.device != b.device || cmd.status != MTLCommandBufferStatusNotEnqueued ||
            (b.queue && b.queue != cmd.commandQueue)) return FFX_ERROR_INVALID_ARGUMENT;
        const auto& f = *frame;
        FfxFsr3UpscalerDispatchDescription d{};
        d.renderSize = ctx->desc.maxRenderSize;
        d.upscaleSize = ctx->desc.maxUpscaleSize;
        if (f.output.image == f.color.image ||
            !external(b, d.color, f.color, d.renderSize, FFX_SURFACE_FORMAT_R8G8B8A8_UNORM) ||
            !external(b, d.depth, f.depth, d.renderSize, FFX_SURFACE_FORMAT_R32_FLOAT, FFX_RESOURCE_USAGE_DEPTHTARGET) ||
            !external(b, d.motionVectors, f.velocity, d.renderSize, FFX_SURFACE_FORMAT_R16G16_FLOAT) ||
            (f.reactive.image && !external(b, d.reactive, f.reactive, d.renderSize, FFX_SURFACE_FORMAT_R8_UNORM)) ||
            !external(b, d.output, f.output, d.upscaleSize, FFX_SURFACE_FORMAT_R8G8B8A8_UNORM, FFX_RESOURCE_USAGE_UAV) ||
            !validFrame(f) || !(f.sharpness >= 0 && f.sharpness <= 1))
            return FFX_ERROR_INVALID_ARGUMENT;
        auto& api = ctx->desc.backendInterface;
        d.commandList = commands;
        d.dilatedDepth = getResource(&api, ctx->shared[0]);
        d.dilatedMotionVectors = getResource(&api, ctx->shared[1]);
        d.reconstructedPrevNearestDepth = getResource(&api, ctx->shared[2]);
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
        b.queue = cmd.commandQueue;
        b.commands = cmd;
        b.executed = 0;
        b.staged = 0;
        int status = ffxFsr3UpscalerContextDispatch(&ctx->sdk, &d);
        b.commands = nil;
        if (status) return b.fail(status);
        if (b.executed != 1 || b.dynamic != dynamicStart) return b.fail();
        return b.error;
    }
}

#ifdef FORZERO_METAL_READBACK
void ffx31_enable_timing(Ffx31* context, UpscaleTiming& timing) {
    context->backend.timing = &timing;
}
#endif

void ffx31_destroy(Ffx31* ctx) {
    delete ctx;
}

struct Ffx31Fg {
    Backend flow{}, interpolation{};
    FfxInterface flowApi{}, interpolationApi{};
    FfxDimensions2D render{}, display{};
    alignas(64) Ffx31FgHost host{};
    ~Ffx31Fg() { host.destroy(); }
};

int ffx31_fg_create(Ffx31Fg** out, void* device, uint32_t w, uint32_t h, uint32_t ow, uint32_t oh) {
    if (!out) return FFX_ERROR_INVALID_POINTER;
    *out = nullptr;
    if (!device) return FFX_ERROR_NULL_DEVICE;
    if (w < 64 || h < 64 || w > ow || h > oh || ow > 3ull*w || oh > 3ull*h || ow > 16384 || oh > 16384)
        return FFX_ERROR_INVALID_SIZE;
    @autoreleasepool {
        std::unique_ptr<Ffx31Fg> ctx(new (std::nothrow) Ffx31Fg{});
        if (!ctx) return FFX_ERROR_OUT_OF_MEMORY;
        ctx->render = {w, h};
        ctx->display = {ow, oh};
        int status = initialize(ctx->flow, ctx->flowApi, FFX_EFFECT_OPTICALFLOW, device);
        if (status) return status;
        status = initialize(ctx->interpolation, ctx->interpolationApi, FFX_EFFECT_FRAMEINTERPOLATION, device);
        if (status) return status;
        status = ctx->host.init(ctx->flowApi, ctx->interpolationApi, w, h, ow, oh);
        if (status) return status;
        if (ctx->flow.error) return ctx->flow.error;
        if (ctx->interpolation.error) return ctx->interpolation.error;
        *out = ctx.release();
        return FFX_OK;
    }
}

int ffx31_fg_dispatch(Ffx31Fg* ctx, void* commands, const Ffx31Frame* frame) {
    if (!ctx || !commands || !frame) return FFX_ERROR_INVALID_POINTER;
    @autoreleasepool {
        auto& of = ctx->flow;
        auto& fi = ctx->interpolation;
        if (of.error) return of.error;
        if (fi.error) return fi.error;
        auto cmd = (__bridge id<MTLCommandBuffer>)commands;
        const auto& f = *frame;
        FfxResource color{}, depth{}, velocity{}, output{};
        if (cmd.device != fi.device || cmd.status != MTLCommandBufferStatusNotEnqueued ||
            (fi.queue && fi.queue != cmd.commandQueue) || !validFrame(f) || f.color.image == f.output.image ||
            !external(fi, color, f.color, ctx->display, FFX_SURFACE_FORMAT_R8G8B8A8_UNORM) ||
            !external(fi, depth, f.depth, ctx->render, FFX_SURFACE_FORMAT_R32_FLOAT, FFX_RESOURCE_USAGE_DEPTHTARGET) ||
            !external(fi, velocity, f.velocity, ctx->render, FFX_SURFACE_FORMAT_R16G16_FLOAT) ||
            !external(fi, output, f.output, ctx->display, FFX_SURFACE_FORMAT_R8G8B8A8_UNORM, FFX_RESOURCE_USAGE_UAV))
            return FFX_ERROR_INVALID_ARGUMENT;
        fi.queue = cmd.commandQueue;
        of.commands = fi.commands = cmd;
        of.executed = fi.executed = 0;
        int status = ctx->host.dispatch(commands, color, depth, velocity, output, f);
        // An early SDK error can skip fpExecuteGpuJobs. Return SDL an idle
        // command buffer even when this frame falls back to the real image.
        of.endCompute();
        fi.endCompute();
        of.commands = fi.commands = nil;
        if (status) return fi.fail(status);
        if (of.error) return of.error;
        // FI prepares the render-resolution motion and depth and then generates
        // one display-resolution image. OF executes once between those phases.
        if (of.executed != 1 || fi.executed != 2 || of.dynamic != dynamicStart || fi.dynamic != dynamicStart)
            return fi.fail();
        return fi.error;
    }
}

void ffx31_fg_destroy(Ffx31Fg* ctx) {
    delete ctx;
}
