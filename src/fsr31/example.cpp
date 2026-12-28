#include "fsr31/fsr31.hpp"
#include "readback.hpp"
#include <cstdio>
#include <cmath>

using namespace forzero::gpu;
using gpu_example::require;

static void test(bool low) {
    Device device;
    Fsr31 fsr;
    require(fsr.open(device,nullptr,PresentMode::Offscreen,low),"Vulkan bridge");
    auto* d=device.get();
    auto image=[&](SDL_GPUTextureFormat format) {
        SDL_GPUTextureCreateInfo info{};
        info.type=SDL_GPU_TEXTURETYPE_2D;
        info.format=format;
        info.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER | (format==SDL_GPU_TEXTUREFORMAT_D32_FLOAT
            ? SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
        info.width=320; info.height=180;
        info.layer_count_or_depth=info.num_levels=1;
        auto* t=SDL_CreateGPUTexture(d,&info);
        require(t,"input texture");
        return t;
    };
    auto* color=image(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);
    auto* depth=image(SDL_GPU_TEXTUREFORMAT_D32_FLOAT);
    auto* mv=image(SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT);
    require(!fsr.prepare(320,180,160,90),"reject downscale");
    for (unsigned scale:{2u,3u}) {
        auto width=320*scale,height=180*scale;
        require(fsr.prepare(320,180,width,height),"prepare");
        for (unsigned frame=0;frame<5;++frame) {
            const bool green=frame>=3;
            const bool reset=frame==0 || frame==3;
            gpu_example::render_and_check(device,width,height,[&](auto* cmd,auto* target){
                SDL_GPUColorTargetInfo colors[2]{};
                colors[0].texture=color;
                colors[0].clear_color={green?0.f:1.f,green?1.f:0.f,0,1};
                colors[1].texture=mv;
                for (auto& c:colors) { c.load_op=SDL_GPU_LOADOP_CLEAR; c.store_op=SDL_GPU_STOREOP_STORE; }
                SDL_GPUDepthStencilTargetInfo z{};
                z.texture=depth; z.clear_depth=.5f;
                z.load_op=SDL_GPU_LOADOP_CLEAR; z.store_op=SDL_GPU_STOREOP_STORE;
                auto* pass=SDL_BeginGPURenderPass(cmd,colors,2,&z);
                require(pass,"clear inputs");
                SDL_EndGPURenderPass(pass);
                SDL_GPUTexture* mask=nullptr;
                if (green) {
                    mask=fsr.reactive_target();
                    require(mask,"reactive mask");
                    colors[0].texture=mask;
                    colors[0].clear_color={.8f,0,0,0};
                    pass=SDL_BeginGPURenderPass(cmd,colors,1,nullptr);
                    require(pass,"clear mask");
                    SDL_EndGPURenderPass(pass);
                }
                auto* out=fsr.record(cmd,{color,depth,mv,fsr.jitter(!reset),.1f,2000,1,16,.25f,reset,mask});
                require(out,"upscale");
                SDL_GPUBlitInfo blit{};
                blit.source.texture=out; blit.destination.texture=target;
                blit.source.w=blit.destination.w=width;
                blit.source.h=blit.destination.h=height;
                blit.load_op=SDL_GPU_LOADOP_DONT_CARE;
                SDL_BlitGPUTexture(cmd,&blit);
            },[&](const Uint8* pixels) {
                for (unsigned y=8;y<height-8;y+=13) for (unsigned x=8;x<width-8;x+=13) {
                    auto p=pixels+4*(width*y+x);
                    if (p[green]<220 || p[!green]>25 || p[2]>25) {
                        std::fprintf(stderr,"frame %u (%u,%u) RGB %u,%u,%u\n",frame,x,y,p[0],p[1],p[2]);
                        return false;
                    }
                }
                return true;
            });
            fsr.finish(true);
        }
    }
    fsr.release();
    FrameGeneration fg;
    require(!fg.prepare(device,320,180,160,90),"reject frame generation downscale");
    require(fg.prepare(device,320,180,320,180),"prepare frame generation");
    SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,320*180*4,0};
    auto* upload=SDL_CreateGPUTransferBuffer(d,&info);
    require(upload,"generation color upload");
    for (unsigned i=0;i<10;++i) {
        const unsigned edge=(i<5 ? 80 : 144)+8*i;
        const bool reset=i==0 || i==5;
        auto* pixels=static_cast<Uint32*>(SDL_MapGPUTransferBuffer(d,upload,false));
        require(pixels,"map generation color");
        for (unsigned j=0;j<320*180;++j) pixels[j]=j%320<edge ? 0xff2030ed : 0xffed3020;
        SDL_UnmapGPUTransferBuffer(d,upload);
        gpu_example::render_and_check(device,320,180,[&](auto* cmd,auto* target){
            auto* copy=SDL_BeginGPUCopyPass(cmd);
            require(copy,"copy generation color");
            SDL_GPUTextureTransferInfo src{upload,0,320,180};
            SDL_GPUTextureRegion dst{color,0,0,0,0,0,320,180,1};
            SDL_UploadToGPUTexture(copy,&src,&dst,false);
            SDL_EndGPUCopyPass(copy);
            SDL_GPUColorTargetInfo v{};
            v.texture=mv; v.clear_color={-8,0,0,0};
            v.load_op=SDL_GPU_LOADOP_CLEAR; v.store_op=SDL_GPU_STOREOP_STORE;
            SDL_GPUDepthStencilTargetInfo z{};
            z.texture=depth; z.clear_depth=.5f;
            z.load_op=SDL_GPU_LOADOP_CLEAR; z.store_op=SDL_GPU_STOREOP_STORE;
            auto* pass=SDL_BeginGPURenderPass(cmd,&v,1,&z);
            require(pass,"render generation inputs");
            SDL_EndGPURenderPass(pass);
            auto* out=fg.record(cmd,{color,depth,mv,{},.1f,1000,1,16.67f,0,reset});
            require(out,"interpolate");
            SDL_GPUBlitInfo blit{};
            blit.source.texture=out; blit.destination.texture=target;
            blit.source.w=blit.destination.w=320;
            blit.source.h=blit.destination.h=180;
            blit.load_op=SDL_GPU_LOADOP_DONT_CARE;
            SDL_BlitGPUTexture(cmd,&blit);
        },[&](const Uint8* p) {
            unsigned red=0,good=0;
            for (unsigned j=0;j<320*180;++j,p+=4) {
                red+=p[0]>p[2];
                good+=p[0]>180 || p[2]>180;
            }
            return good>320*180*.98 && std::abs(red/180.-(edge-(reset?0:4)))<1.5;
        });
        fg.finish(true);
    }
    SDL_ReleaseGPUTransferBuffer(d,upload);
    fg.reset();
    std::puts("[PASS] FSR frame generation, midpoint and discontinuity");
    fsr.reset();
    for (auto* t:{color,depth,mv}) SDL_ReleaseGPUTexture(d,t);
    std::puts("[PASS] FSR 3.1 Vulkan, red/green readback, reuse, reset, resize");
}

int main(int argc,char** argv) {
    try {
        require(SDL_Init(SDL_INIT_VIDEO),"SDL");
        test(argc<3 || SDL_strcmp(argv[2],"high")!=0);
        SDL_Quit();
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());
        SDL_Quit();
        return 1;
    }
}
