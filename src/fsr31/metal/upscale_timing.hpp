#pragma once

#import <Metal/Metal.h>
#include "ffx31_metal.h"

// Standalone readback only. The caller owns one buffer and waits for the
// preceding command to complete before reusing any of its sample slots.
struct UpscaleTiming {
    static constexpr unsigned capacity = 8; // Seven passes, plus optional RCAS.
    id<MTLCounterSampleBuffer> samples = nil;
    NSString* labels[capacity]{};
    unsigned count = 0;

    id<MTLComputeCommandEncoder> encoder(id<MTLCommandBuffer> cmd, NSString* label) {
        if (!samples || !label || count >= capacity) return nil;
        auto pass = [MTLComputePassDescriptor computePassDescriptor];
        pass.dispatchType = MTLDispatchTypeSerial;
        auto attachment = pass.sampleBufferAttachments[0];
        attachment.sampleBuffer = samples;
        attachment.startOfEncoderSampleIndex = 2 * count;
        attachment.endOfEncoderSampleIndex = 2 * count + 1;
        labels[count++] = label;
        return [cmd computeCommandEncoderWithDescriptor:pass];
    }
};

void ffx31_enable_timing(Ffx31* context, UpscaleTiming& timing);
