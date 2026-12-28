#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include "upscale_timing.hpp"
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// Match the Android test's translating red/blue boundary. The second sweep
// resets history and enables sharpening. The last resolution tests Native AA.
static void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}
static void check(int error, const char* action) {
    if (error) throw std::runtime_error(std::string(action)+" status="+std::to_string(error));
}
static auto makeTextures(id<MTLDevice> device) {
    return [device](MTLPixelFormat format,unsigned width,unsigned height,bool output=false) {
        auto spec=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
                    width:width height:height mipmapped:NO];
        const bool depth=format==MTLPixelFormatDepth32Float;
        spec.storageMode=depth ? MTLStorageModePrivate : MTLStorageModeShared;
        spec.usage=MTLTextureUsageShaderRead;
        if (output) spec.usage|=MTLTextureUsageShaderWrite;
        if (depth) spec.usage|=MTLTextureUsageRenderTarget;
        auto result=[device newTextureWithDescriptor:spec];
        require(result!=nil,"texture");
        return result;
    };
}
static void clearDepth(id<MTLCommandBuffer> cmd,id<MTLTexture> depth,double value) {
    auto pass=[MTLRenderPassDescriptor renderPassDescriptor];
    pass.depthAttachment.texture=depth;
    pass.depthAttachment.loadAction=MTLLoadActionClear;
    pass.depthAttachment.storeAction=MTLStoreActionStore;
    pass.depthAttachment.clearDepth=value;
    auto clear=[cmd renderCommandEncoderWithDescriptor:pass];
    require(clear!=nil,"depth clear");
    [clear endEncoding];
}
static void submit(id<MTLCommandBuffer> cmd) {
    [cmd commit];
    [cmd waitUntilCompleted];
    if (cmd.status!=MTLCommandBufferStatusCompleted) {
        NSLog(@"Metal command failed %@",cmd.error);
        throw std::runtime_error("submission");
    }
}
struct TimedRun {
    UpscaleTiming timing;
    MTLTimestamp cpuStart{}, gpuStart{};
    std::ostringstream csv;

    bool open(id<MTLDevice> device) {
        if (![device supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary]) return false;
        id<MTLCounterSet> timestamps=nil;
        for (id<MTLCounterSet> set in device.counterSets) {
            if (![set.name isEqualToString:MTLCommonCounterSetTimestamp]) continue;
            for (id<MTLCounter> counter in set.counters)
                if ([counter.name isEqualToString:MTLCommonCounterTimestamp]) timestamps=set;
        }
        if (!timestamps) return false;
        auto spec=[MTLCounterSampleBufferDescriptor new];
        spec.counterSet=timestamps;
        spec.storageMode=MTLStorageModeShared;
        spec.sampleCount=2*UpscaleTiming::capacity;
        NSError* error=nil;
        timing.samples=[device newCounterSampleBufferWithDescriptor:spec error:&error];
        if (!timing.samples) NSLog(@"Failed to allocate Metal timestamp samples %@",error);
        require(timing.samples!=nil,"timestamp buffer");
        csv<<"render_w,render_h,output_w,output_h,frame,reset,sharpness,pass,gpu_ms\n"
           <<std::fixed<<std::setprecision(6);
        return true;
    }

    void begin(id<MTLDevice> device) {
        timing.count=0;
        [device sampleTimestamps:&cpuStart gpuTimestamp:&gpuStart];
    }

    void collect(id<MTLDevice> device, unsigned w, unsigned h, unsigned ow, unsigned oh,
                 unsigned frame, const Ffx31Frame& input) {
        MTLTimestamp cpuEnd{},gpuEnd{};
        [device sampleTimestamps:&cpuEnd gpuTimestamp:&gpuEnd];
        require(cpuEnd>cpuStart && gpuEnd>gpuStart &&
                cpuEnd!=MTLCounterErrorValue && gpuEnd!=MTLCounterErrorValue,"invalid clock calibration");
        // Metal CPU timestamps are in ns. The paired timestamps calibrate
        // the GPU clock only. Both endpoints of every pass come from the GPU.
        const double msPerTick=double(cpuEnd-cpuStart)/double(gpuEnd-gpuStart)/1e6;
        const bool sharp=input.sharpness>0;
        require(timing.count==(sharp ? 8u : 7u),"incomplete FSR pass sequence");
        auto data=[timing.samples resolveCounterRange:NSMakeRange(0,2*timing.count)];
        require(data.length==2*timing.count*sizeof(MTLCounterResultTimestamp),"incomplete timestamp data");
        auto stamps=static_cast<const MTLCounterResultTimestamp*>(data.bytes);
        NSString* expected[]={@"FSR3-PREPARE-INPUTS",@"FSR3-LUMA-PYRAMID",
            @"FSR3-SHADING-CHANGE-PYRAMID",@"FSR3-SHADING-CHANGE",@"FSR3-PREPARE-REACTIVITY",
            @"FSR3-LUMA-INSTABILITY",sharp ? @"FSR3-ACCUM_SHARP" : @"FSR3-ACCUMULATE",@"FSR3-RCAS"};
        for (unsigned j=0;j<timing.count;++j) {
            auto label=timing.labels[j];
            require([label isEqualToString:expected[j]],"unexpected FSR pass");
            auto start=stamps[2*j].timestamp, end=stamps[2*j+1].timestamp;
            require(start>=gpuStart && end<=gpuEnd && start && end>start &&
                    end!=MTLCounterErrorValue,"invalid or stale GPU timestamp");
            csv<<w<<','<<h<<','<<ow<<','<<oh<<','<<frame<<','<<input.reset<<','<<input.sharpness
               <<','<<label.UTF8String<<','<<(end-start)*msPerTick<<'\n';
        }
    }
};

static void run(id<MTLDevice> device, unsigned w, unsigned h, unsigned ow, unsigned oh,
                TimedRun* profile=nullptr) {
    auto queue=[device newCommandQueue];
    require(queue!=nil,"command queue");
    Ffx31* context=nullptr;
    auto gpu=(__bridge void*)device;
    require(ffx31_create(&context,gpu,0,h,ow,oh)!=0 && !context,"invalid extent accepted");
    check(ffx31_create(&context,gpu,w,h,ow,oh),"create");
    std::unique_ptr<Ffx31,decltype(&ffx31_destroy)> scope(context,ffx31_destroy);
    auto texture=makeTextures(device);
    auto color=texture(MTLPixelFormatRGBA8Unorm,w,h);
    auto velocity=texture(MTLPixelFormatRG16Float,w,h);
    auto mask=texture(MTLPixelFormatR8Unorm,w,h);
    auto depth=texture(MTLPixelFormatDepth32Float,w,h);
    auto output=texture(MTLPixelFormatRGBA8Unorm,ow,oh,true);
    std::vector<uint8_t> pixels(w*h*4), reactive(w*h), result(ow*oh*4);
    std::vector<uint32_t> motion(w*h);
    constexpr float jx[]{0,-.25f,.25f,-.375f}, jy[]{-1.f/6,1.f/6,-7.f/18,-1.f/18};
    // One warmup sweep, then ten paired sweeps. Hold the reactive mask
    // constant across both sharpening settings in the timed comparison.
    for (unsigned i=0;i<(profile ? 88u : 8u);++i) @autoreleasepool {
        unsigned k=i%4;
        bool sharp=i%8>=4;
        if (profile && i==8) ffx31_enable_timing(context,profile->timing);
        for (unsigned y=0;y<h;++y) for (unsigned x=0;x<w;++x) {
            unsigned index=y*w+x;
            float u=x+.5f-jx[k]-2*k, v=y+.5f-jy[k];
            bool red=u<w*.5f;
            pixels[index*4]=red ? 225 : 32;
            pixels[index*4+1]=((int(u/13)^int(v/13))&1) ? 140 : 60;
            pixels[index*4+2]=red ? 32 : 225;
            pixels[index*4+3]=255;
            motion[index]=k==0 ? 0 : 0xc000; // half2(-2,0)
            reactive[index]=std::abs(u-w*.5f)<1 ? 80 : 0;
        }
        auto region=MTLRegionMake2D(0,0,w,h);
        [color replaceRegion:region mipmapLevel:0 withBytes:pixels.data() bytesPerRow:4*w];
        [velocity replaceRegion:region mipmapLevel:0 withBytes:motion.data() bytesPerRow:4*w];
        [mask replaceRegion:region mipmapLevel:0 withBytes:reactive.data() bytesPerRow:w];
        auto cmd=[queue commandBuffer];
        clearDepth(cmd,depth,.05);
        Ffx31Frame f{};
        f.color.image=(__bridge void*)color;
        f.velocity.image=(__bridge void*)velocity;
        if (profile || sharp) f.reactive.image=(__bridge void*)mask;
        f.output.image=(__bridge void*)output;
        f.jitter_x=jx[k]; f.jitter_y=jy[k];
        f.near_z=.1f; f.far_z=2000; f.vertical_radians=1; f.elapsed_ms=16.67f;
        f.reset=!k; f.sharpness=sharp ? .35f : 0.f;
        if (!i) require(ffx31_dispatch(context,(__bridge void*)cmd,&f)!=0,"missing depth accepted");
        f.depth.image=(__bridge void*)depth;
        if (profile && i>=8) profile->begin(device);
        check(ffx31_dispatch(context,(__bridge void*)cmd,&f),"dispatch");
        submit(cmd);
        if (profile && i>=8) profile->collect(device,w,h,ow,oh,i-8,f);
        [output getBytes:result.data() bytesPerRow:4*ow fromRegion:MTLRegionMake2D(0,0,ow,oh) mipmapLevel:0];
        double expected=(w*.5+2*k)*ow/w;
        unsigned good=0, red=0;
        for (unsigned n=0;n<ow*oh;++n) {
            auto p=&result[4*n];
            red+=p[0]>p[2];
            good+=((n%ow<expected ? p[0]>180 && p[2]<75 : p[2]>180 && p[0]<75) &&
                   p[1]>20 && p[1]<180);
        }
        double actual=double(red)/oh;
        if (!profile) std::printf("%ux%u -> %ux%u frame %u valid %u/%u red %.2f expected %.2f\n",
                    w,h,ow,oh,i,good,ow*oh,actual,expected);
        require(good>=.98*ow*oh && std::abs(actual-expected)<=2.0,"wrong pixels or motion");
    }
}

// The real color boundary advances eight display pixels per frame. A copied
// endpoint or a cross-fade cannot satisfy the midpoint and color checks.
static void generation(id<MTLDevice> device,unsigned scale) {
    constexpr unsigned ow=512,oh=256;
    unsigned w=ow/scale,h=oh/scale;
    auto queue=[device newCommandQueue];
    require(queue!=nil,"FG command queue");
    Ffx31Fg* ctx=nullptr;
    check(ffx31_fg_create(&ctx,(__bridge void*)device,w,h,ow,oh),"FG create");
    std::unique_ptr<Ffx31Fg,decltype(&ffx31_fg_destroy)> scope(ctx,ffx31_fg_destroy);
    auto texture=makeTextures(device);
    auto color=texture(MTLPixelFormatRGBA8Unorm,ow,oh);
    auto depth=texture(MTLPixelFormatDepth32Float,w,h);
    auto velocity=texture(MTLPixelFormatRG16Float,w,h);
    auto output=texture(MTLPixelFormatRGBA8Unorm,ow,oh,true);
    std::vector<uint32_t> pixels(ow*oh), motion(w*h,scale==1 ? 0xc800u : 0xc400u); // half2(-8/scale,0)
    std::vector<uint8_t> result(4*ow*oh);
    [velocity replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:motion.data() bytesPerRow:w*4];
    for (unsigned i=1;i<=18;++i) @autoreleasepool {
        unsigned edge=i<10 ? 120+8*i : 270+8*(i-10);
        for (unsigned p=0;p<ow*oh;++p) pixels[p]=p%ow<edge ? 0xff2030edu : 0xffed3020u;
        auto region=MTLRegionMake2D(0,0,ow,oh);
        [color replaceRegion:region mipmapLevel:0 withBytes:pixels.data() bytesPerRow:ow*4];
        auto cmd=[queue commandBuffer];
        clearDepth(cmd,depth,.5);
        Ffx31Frame f{};
        f.color.image=(__bridge void*)color;
        f.depth.image=(__bridge void*)depth;
        f.velocity.image=(__bridge void*)velocity;
        f.near_z=.1f; f.far_z=2000; f.vertical_radians=1; f.elapsed_ms=16.67f;
        f.reset=i==1 || i==10;
        if (i==1) {
            f.output=f.color;
            require(ffx31_fg_dispatch(ctx,(__bridge void*)cmd,&f)!=0,"FG accepted aliased output");
        }
        f.output.image=(__bridge void*)output;
        check(ffx31_fg_dispatch(ctx,(__bridge void*)cmd,&f),"FG dispatch");
        submit(cmd);
        [output getBytes:result.data() bytesPerRow:ow*4 fromRegion:region mipmapLevel:0];
        unsigned red=0,good=0,expected=f.reset ? edge : edge-4;
        for (unsigned n=0;n<ow*oh;++n) {
            auto p=&result[4*n];
            red+=p[0]>p[2];
            good+=n%ow<expected ? p[0]>180 && p[2]<75 : p[2]>180 && p[0]<75;
        }
        double actual=double(red)/oh;
        std::printf("FG %ux%u -> %ux%u frame %u current %u expected %u measured %.2f valid %u/%u\n",
                    w,h,ow,oh,i,edge,expected,actual,good,ow*oh);
        require(std::abs(actual-expected)<=1.5 && good>.98*ow*oh,"incorrect interpolated edge");
    }
}

int main(int argc, char** argv) {
    @autoreleasepool {
        setbuf(stdout,nullptr);
        try {
            require(argc==1 || (argc==2 && std::string(argv[1])=="--gpu-timing"),
                    "usage: metal_readback [--gpu-timing]");
            auto device=MTLCreateSystemDefaultDevice();
            require(device!=nil,"no Metal device");
            NSLog(@"Metal %@ read/write tier %lu",device.name,(unsigned long)device.readWriteTextureSupport);
            if (argc==2) {
                TimedRun profile;
                if (!profile.open(device)) {
                    std::fprintf(stderr,"SKIP Metal GPU timestamps at stage boundaries unsupported\n");
                    return 77;
                }
                run(device,1592,1112,2388,1668,&profile);
                require(profile.csv.good() && std::fputs(profile.csv.str().c_str(),stdout)>=0 &&
                        !std::fflush(stdout),"timing CSV output");
                return 0;
            }
            run(device,320,192,480,288);
            run(device,213,127,320,191);
            run(device,320,192,320,192);
            puts("PASS FSR 3.1.4 Metal, 24 readbacks, motion, history, mask and Native AA");
            generation(device,1);
            generation(device,2);
            puts("PASS FSR 3.1 Metal frame generation, 36 readbacks, midpoint, reset and scaled depth");
        } catch (const std::exception& e) {
            std::fprintf(stderr,"FAIL %s\n",e.what());
            return 1;
        }
        return 0;
    }
}
