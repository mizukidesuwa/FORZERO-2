#include "gpu/post.hpp"
#include "readback.hpp"
#include <cstdio>

using namespace forzero::gpu;
using gpu_example::require;
using Color=std::array<float,4>;

static void run(Device& device,const std::filesystem::path& dir) {
    auto* d=device.get();
    PostProcess post;
    auto vertex=device.load_shader(dir/"post.vert.spv",SDL_GPU_SHADERSTAGE_VERTEX,0,0);
    auto flat=device.load_shader(dir/"post.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,1,0);
    auto output=device.load_shader(dir/"post_output.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,1,1);
    auto temporal=device.load_shader(dir/"post_temporal.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,1,3);
    PostShaders shaders{vertex,flat,flat,flat,flat,flat,flat,output,output,temporal};
    post.create(d,shaders,device.output_format(),device.output_format());
    for (auto* p:{vertex,flat,output,temporal}) SDL_ReleaseGPUShader(d,p);
    SDL_GPUSamplerCreateInfo info{};
    auto* sampler=SDL_CreateGPUSampler(d,&info);
    require(sampler,"Create sampler");
    const auto& t=post.resize({17,11,2,true,true});
    auto* first=t.color;
    require(post.resize({17,11,2,true,true}).color==first && t.up_near && t.filtered && t.h16==2,"Post targets");
    bool rejected=false;
    try { post.resize({0,11,0,false,false}); } catch (const std::invalid_argument&) { rejected=true; }
    require(rejected && t.color==first && post.enable_history(true),"Keep targets on bad resize");
    auto frame=[&](bool reuse,bool submit,bool mirror) {
        SDL_GPUCommandBuffer* cmd=nullptr;
        SDL_GPUTexture* drawable=nullptr;
        Uint32 width=23,height=17;
        double wait=-1;
        require(device.acquire_output(cmd,drawable,width,height,wait) && cmd && drawable && wait==0,
                "Acquire post commands");
        const Color red{1,0,0,1},green{0,1,0,1},white{1,1,1,1};
        post.record(cmd,PostStage::Occlusion,t.occlusion,{},PostUniform(white));
        post.record(cmd,PostStage::Filter,t.filtered,{},PostUniform(white));
        post.record(cmd,PostStage::Prefilter,t.near,{},PostUniform(red));
        post.record(cmd,PostStage::Down,t.mid,{},PostUniform(red));
        post.record(cmd,PostStage::Up,t.up_near,{},PostUniform(red));
        post.record(cmd,PostStage::Tone,t.tone,{},PostUniform(reuse?green:red));
        PostProcess::Matrix matrix{};
        matrix[12]=reuse?2.f:1.f;
        if (reuse) require(post.reusable() && post.previous()[12]==1.f,"Last submitted transform");
        const Color weight{.5f,0,0,0};
        auto* resolved=post.resolve(cmd,sampler,PostUniform(weight),matrix,reuse);
        require(!post.reusable(),"Unsubmitted resolve");
        if (!submit) {
            SDL_CancelGPUCommandBuffer(cmd);
            post.finish(false);
            require(!post.reusable(),"Discard history");
            return;
        }
        Capture capture;
        auto* image=capture.prepare(d,drawable,23,17,!mirror);
        SDL_EndGPURenderPass(post.output(cmd,image,{resolved,sampler},PostUniform(white),reuse,true));
        capture.download(cmd);
        require(device.submit_and_wait(cmd),"Submit resolve");
        post.finish(true);
        auto* pixels=static_cast<const Uint8*>(capture.pixels());
        auto valid=[&](const Uint8* p){
            return reuse ? p[0]>=127 && p[0]<=128 && p[1]>=127 && p[1]<=128 : p[0]==255 && p[1]==0;
        };
        require(valid(pixels) && valid(pixels+4*(23*17-1)),"Temporal output");
        if (mirror) gpu_example::render_and_check(device,23,17,[](auto*,auto*){},valid);
    };
    frame(false,true,false);
    frame(true,true,true);
    frame(false,false,false);
    frame(false,true,false);
    post.resize({19,9,0,false,false});
    require(!post.reusable() && !t.occlusion && !t.near && post.enable_history(false),"Resize and disable");
    SDL_ReleaseGPUSampler(d,sampler);
    std::puts("[PASS] Post targets, temporal seed, resolve, abort, resize, native output and capture");
}
int main(int argc,char** argv) {
    try {
        require(argc==2 && SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
        Device device;
        device.open(nullptr,PresentMode::Offscreen,true);
        run(device,argv[1]);
        device.close();
        SDL_Quit();
        return 0;
    } catch(const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());
        SDL_Quit();
        return 1;
    }
}
