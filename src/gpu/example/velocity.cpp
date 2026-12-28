#include "gpu/velocity.hpp"
#include "readback.hpp"

#include <cmath>
#include <cstdio>

namespace {
using namespace forzero::gpu;
using gpu_example::require;

float half_value(Uint16 bits) {
    int exponent=(bits>>10)&31;
    int mantissa=bits&1023;
    if (exponent) mantissa+=1024;
    else exponent=1;
    return std::ldexp(float((bits&0x8000) ? -mantissa : mantissa),exponent-25);
}

void run(Device& gpu,const std::filesystem::path& dir) {
    auto* device=gpu.get();
    constexpr Uint32 width=32,height=16;
    constexpr auto depth_usage=SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER;
    const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D,SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
        depth_usage,width,height,1,1,SDL_GPU_SAMPLECOUNT_1,0};
    auto free_image=[device](SDL_GPUTexture* p) { SDL_ReleaseGPUTexture(device,p); };
    std::unique_ptr<SDL_GPUTexture,decltype(free_image)> depth(SDL_CreateGPUTexture(device,&info),free_image);
    require(depth!=nullptr,"Create depth");
    SDL_GPUSamplerCreateInfo sampler_info{};
    auto free_sampler=[device](SDL_GPUSampler* p) { SDL_ReleaseGPUSampler(device,p); };
    std::unique_ptr<SDL_GPUSampler,decltype(free_sampler)> sampler(
        SDL_CreateGPUSampler(device,&sampler_info),free_sampler);
    require(sampler!=nullptr,"Create sampler");
    const SDL_GPUTransferBufferCreateInfo transfer{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,width*height*4,0};
    auto release=[device](SDL_GPUTransferBuffer* p) { SDL_ReleaseGPUTransferBuffer(device,p); };
    std::unique_ptr<SDL_GPUTransferBuffer,decltype(release)> download(
        SDL_CreateGPUTransferBuffer(device,&transfer),release);
    require(download!=nullptr,"Create velocity readback");
    auto free_shader=[device](SDL_GPUShader* p) { SDL_ReleaseGPUShader(device,p); };
    using Shader=std::unique_ptr<SDL_GPUShader,decltype(free_shader)>;
    Shader vs(gpu.load_shader(dir/"post.vert.spv",SDL_GPU_SHADERSTAGE_VERTEX,0,0),free_shader);
    Shader fs(gpu.load_shader(dir/"velocity.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,1,1),free_shader);
    VelocityPass velocity;
    require(velocity.create(device,vs.get(),fs.get()),"Create velocity pipeline");
    Shader tint(gpu.load_shader(dir/"post_output.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,1,1),free_shader);
    SurfacePipeline local;
    local.create(device,{vs.get(),tint.get(),{},SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT,
                         SDL_GPU_TEXTUREFORMAT_INVALID,SurfaceMode::Overlay});
    vs.reset();
    fs.reset();
    require(velocity.resize(8,4) && velocity.resize(width,height),"Resize velocity target");
    auto* target=velocity.texture();
    require(target && !velocity.resize(0,height) && velocity.resize(width,height)
            && velocity.texture()==target,"Preserve target");

    // Camera looks down -Z, near=1, far=3 and tan(half FOV)=(2,1).
    VelocityFrame frame{{.5f,0,0,0, 0,1,0,0, 0,0,.5f,-1, 0,0,1.5f,0},
                        {},{2,0,0},{0,1,0},{0,0,-1},1,3,{},true};
    auto check=[&](float d,float dx,float dy,bool roll=false,bool overlay=false) {
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(&SDL_CancelGPUCommandBuffer)> cmd(
            SDL_AcquireGPUCommandBuffer(device),SDL_CancelGPUCommandBuffer);
        require(cmd!=nullptr,"Acquire velocity commands");
        SDL_GPUDepthStencilTargetInfo clear{};
        clear.texture=depth.get();
        clear.load_op=SDL_GPU_LOADOP_CLEAR;
        clear.store_op=SDL_GPU_STOREOP_STORE;
        clear.clear_depth=d;
        auto* pass=SDL_BeginGPURenderPass(cmd.get(),nullptr,0,&clear);
        require(pass,"Begin depth pass");
        SDL_EndGPURenderPass(pass);
        const float color[]={3,0,0,1};
        const SDL_GPUTextureSamplerBinding input{depth.get(),sampler.get()};
        const VelocityLayer layer{&local,{3,2,4,6},{3,1,nullptr,nullptr,0,color,sizeof(color),{{},{&input,1}}}};
        require(velocity.record(cmd.get(),depth.get(),sampler.get(),frame,overlay ? &layer : nullptr)==target,
                "Record velocity");
        auto* copy=SDL_BeginGPUCopyPass(cmd.get());
        require(copy,"Begin readback");
        SDL_GPUTextureRegion region{};
        region.texture=target;
        region.w=width;
        region.h=height;
        region.d=1;
        const SDL_GPUTextureTransferInfo dst{download.get(),0,width,height};
        SDL_DownloadFromGPUTexture(copy,&region,&dst);
        SDL_EndGPUCopyPass(copy);
        require(gpu.submit_and_wait(cmd.release()),"Submit velocity");
        const auto* rg=static_cast<const Uint16*>(SDL_MapGPUTransferBuffer(device,download.get(),false));
        require(rg,"Map RG16F");
        bool valid=true;
        for (Uint32 y=0;y<height;++y) for (Uint32 x=0;x<width;++x) {
            const bool inside=overlay && frame.reuse && x>=3 && x<7 && y>=2 && y<8;
            const float vx=inside ? 3.f : roll ? width-2.f*(x+.5f-frame.jitter.x) : dx;
            const float vy=roll ? height-2.f*(y+.5f-frame.jitter.y) : dy;
            const auto* pixel=rg+2*(y*width+x);
            valid=valid && std::abs(half_value(pixel[0])-vx)<.001f && std::abs(half_value(pixel[1])-vy)<.001f;
        }
        SDL_UnmapGPUTransferBuffer(device,download.get());
        if (!valid) throw std::runtime_error("Incorrect velocity field");
    };

    const auto phase=halton_jitter(1,18);
    require(phase.x==-.25f && std::abs(phase.y-1.f/6)<1e-6f && phase.y==halton_jitter(19,18).y,
            "Halton phase and wrap");
    auto vp=frame.previous;
    jitter_projection(vp,width,height,halton_jitter(3,0));
    require(vp==frame.previous,"Unjittered projection");
    frame.previous[12]=-1;
    frame.previous[13]=-2;
    check(.25f,-8,8); // Unjittered history with an offset previous camera.
    frame.previous=vp;
    frame.jitter={.25f,-.375f};
    jitter_projection(vp,width,height,frame.jitter);
    require(vp[8]==-1.f/64 && vp[9]==-3.f/64 && vp[10]==.5f && vp[11]==-1,"Projection shift");
    check(.25f,0,0); // A jittered static view must have no velocity.
    check(1,0,0,false,true);
    frame.eye={1,2,0};
    check(.25f,4,-8); // View distance 2.
    check(1,8,-16);
    check(0,0,0); // No parallax for the sky.
    frame.previous[0]=-.5f;
    frame.previous[5]=-1;
    check(0,0,0,true); // 180-degree roll around the unjittered center.
    frame.reuse=false;
    check(1,0,0,false,true);
    check(.25f,0,0);
    frame.reuse=true;
    frame.jitter={};
    frame.previous[11]=1;
    check(.25f,0,0); // Behind the previous camera.
    velocity.reset();
    require(!velocity.texture(),"Release velocity target");
    std::puts("[PASS] RG16F velocity, reversed depth, jitter, sky, view discontinuity and resize");
}
} // namespace

int main(int argc,char** argv) {
    try {
        require(argc==2 && SDL_Init(SDL_INIT_VIDEO),"Initialize SDL and supply shader directory");
        Device gpu;
        gpu.open(nullptr,PresentMode::Offscreen,true);
        run(gpu,argv[1]);
    } catch (const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
