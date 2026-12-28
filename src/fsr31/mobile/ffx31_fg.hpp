#pragma once

// Include the platform's Ffx31Frame declaration first. Each effect has its
// own single-context backend (ID 0). The caller serializes recording and waits
// for GPU completion before destroy(), including after partial dispatch.
#include <FidelityFX/host/ffx_frameinterpolation.h>
#include <FidelityFX/host/ffx_opticalflow.h>
#include <algorithm>
#include <cmath>

struct Ffx31FgHost {
    FfxOpticalflowContext flow{};
    FfxFrameInterpolationContext interpolation{};
    FfxInterface of{}, fi{};
    FfxDimensions2D render{}, display{};
    FfxResourceInternal vectors{}, sceneChange{}, dilatedDepth{}, dilatedMotion{}, previousDepth{};
    bool flowReady{}, interpolationReady{};
    uint64_t frameId{};

    int init(FfxInterface& flowApi, FfxInterface& interpolationApi,
             uint32_t w, uint32_t h, uint32_t ow, uint32_t oh) {
        if (flowReady || interpolationReady) return FFX_ERROR_INVALID_ARGUMENT;
        if (w < 64 || h < 64 || w > ow || h > oh || ow > 3ull*w || oh > 3ull*h)
            return FFX_ERROR_INVALID_SIZE;
        if (ffxOpticalflowGetEffectVersion() != FFX_SDK_MAKE_VERSION(1,1,2) ||
            ffxFrameInterpolationGetEffectVersion() != FFX_SDK_MAKE_VERSION(1,1,3))
            return FFX_ERROR_INVALID_VERSION;
        render = {w,h};
        display = {ow,oh};
        of = flowApi;
        fi = interpolationApi;
        FfxOpticalflowContextDescription od{};
        od.backendInterface = of;
        od.resolution = display;
        int status = ffxOpticalflowContextCreate(&flow, &od);
        if (status) return status;
        flowReady = true;
        FfxFrameInterpolationContextDescription fd{};
        fd.backendInterface = fi;
        fd.flags = FFX_FRAMEINTERPOLATION_ENABLE_DEPTH_INVERTED;
        fd.maxRenderSize = render;
        fd.displaySize = display;
        fd.previousInterpolationSourceFormat = fd.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        status = ffxFrameInterpolationContextCreate(&interpolation, &fd);
        if (status) return status;
        interpolationReady = true;
        FfxOpticalflowSharedResourceDescriptions o{};
        FfxFrameInterpolationSharedResourceDescriptions f{};
        if ((status = ffxOpticalflowGetSharedResourceDescriptions(&flow, &o)) ||
            (status = ffxFrameInterpolationGetSharedResourceDescriptions(&interpolation, &f)) ||
            (status = of.fpCreateResource(&of, &o.opticalFlowVector, 0, &vectors)) ||
            (status = of.fpCreateResource(&of, &o.opticalFlowSCD, 0, &sceneChange)) ||
            (status = fi.fpCreateResource(&fi, &f.dilatedDepth, 0, &dilatedDepth)) ||
            (status = fi.fpCreateResource(&fi, &f.dilatedMotionVectors, 0, &dilatedMotion)) ||
            (status = fi.fpCreateResource(&fi, &f.reconstructedPrevNearestDepth, 0, &previousDepth)))
            return status;
        return 0;
    }

    int dispatch(FfxCommandList cmd, FfxResource color, FfxResource depth,
                 FfxResource velocity, FfxResource output, const Ffx31Frame& frame) {
        if (!interpolationReady || !cmd || !color.resource || !depth.resource ||
            !velocity.resource || !output.resource || color.resource == output.resource ||
            !(frame.near_z > 0 && frame.far_z > frame.near_z && std::isfinite(frame.far_z) &&
              frame.vertical_radians > 0 && frame.vertical_radians < 3.142f && frame.elapsed_ms >= 0 &&
              std::isfinite(frame.elapsed_ms) && std::isfinite(frame.jitter_x) && std::isfinite(frame.jitter_y)))
            return FFX_ERROR_INVALID_ARGUMENT;
        FfxFrameInterpolationPrepareDescription p{};
        p.commandList = cmd;
        p.frameID = ++frameId;
        p.renderSize = render;
        p.depth = depth;
        p.motionVectors = velocity;
        p.jitterOffset = {frame.jitter_x, frame.jitter_y};
        p.motionVectorScale = {1,1};
        p.dilatedDepth = fi.fpGetResource(&fi, dilatedDepth);
        p.dilatedMotionVectors = fi.fpGetResource(&fi, dilatedMotion);
        p.reconstructedPrevDepth = fi.fpGetResource(&fi, previousDepth);
        p.cameraNear = frame.far_z;
        p.cameraFar = frame.near_z;
        p.cameraFovAngleVertical = frame.vertical_radians;
        p.viewSpaceToMetersFactor = 1;
        p.frameTimeDelta = std::clamp(frame.elapsed_ms, 1.f, 200.f);
        int status = ffxFrameInterpolationPrepare(&interpolation, &p);
        if (status) return status;
        FfxOpticalflowDispatchDescription o{};
        o.commandList = cmd;
        o.color = color;
        o.opticalFlowVector = of.fpGetResource(&of, vectors);
        o.opticalFlowSCD = of.fpGetResource(&of, sceneChange);
        o.reset = frame.reset || frameId == 1;
        o.backbufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
        o.minMaxLuminance = {0,1};
        status = ffxOpticalflowContextDispatch(&flow, &o);
        if (status) return status;

        FfxFrameInterpolationDispatchDescription d{};
        d.commandList = cmd;
        d.frameID = frameId;
        d.renderSize = render;
        d.displaySize = display;
        d.interpolationRect = {0,0,int32_t(display.width),int32_t(display.height)};
        d.currentBackBuffer = color;
        d.output = output;
        // Fetch again after the producer has run. Vulkan marks a newly
        // allocated resource UNDEFINED on the first fpGetResource call.
        d.dilatedDepth = fi.fpGetResource(&fi, dilatedDepth);
        d.dilatedMotionVectors = fi.fpGetResource(&fi, dilatedMotion);
        d.reconstructedPrevDepth = fi.fpGetResource(&fi, previousDepth);
        d.opticalFlowVector = of.fpGetResource(&of, vectors);
        d.opticalFlowSceneChangeDetection = of.fpGetResource(&of, sceneChange);
        d.opticalFlowBufferSize = {d.opticalFlowVector.description.width, d.opticalFlowVector.description.height};
        d.opticalFlowScale = {1.f/display.width, 1.f/display.height};
        d.opticalFlowBlockSize = 8;
        d.cameraNear = p.cameraNear;
        d.cameraFar = p.cameraFar;
        d.cameraFovAngleVertical = p.cameraFovAngleVertical;
        d.viewSpaceToMetersFactor = 1;
        d.frameTimeDelta = p.frameTimeDelta;
        d.backBufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
        d.minMaxLuminance[1] = 1;
        d.reset = o.reset;
        return ffxFrameInterpolationDispatch(&interpolation, &d);
    }

    void destroy() {
        if (interpolationReady) {
            for (auto id : {dilatedDepth, dilatedMotion, previousDepth})
                if (id.internalIndex) fi.fpDestroyResource(&fi, id, 0);
            ffxFrameInterpolationContextDestroy(&interpolation);
            interpolationReady = false;
        }
        if (flowReady) {
            for (auto id : {vectors, sceneChange})
                if (id.internalIndex) of.fpDestroyResource(&of, id, 0);
            ffxOpticalflowContextDestroy(&flow);
            flowReady = false;
        }
    }
};
