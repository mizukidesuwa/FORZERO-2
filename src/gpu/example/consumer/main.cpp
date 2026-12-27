// A minimal client of the public GPU API. No game assets or simulation.
#include <gpu/dynamic.hpp>
#include <gpu/post.hpp>
#include <gpu/scene.hpp>
#include <gpu/surface.hpp>
#include "readback.hpp"
#include <cstdio>

namespace {
using namespace forzero::gpu;
using gpu_example::require;

void run(Device& gpu, const std::filesystem::path& shaders) {
    auto* d=gpu.get();
    auto release=[d](SDL_GPUShader* p){SDL_ReleaseGPUShader(d,p);};
    auto shader=[&](const char* name, SDL_GPUShaderStage stage, Uint32 uniforms, Uint32 textures=0) {
        return std::unique_ptr<SDL_GPUShader,decltype(release)>(
            gpu.load_shader(shaders/name,stage,uniforms,textures),release);
    };
    const auto vs=shader("surface.vert.spv",SDL_GPU_SHADERSTAGE_VERTEX,1);
    const auto fs=shader("surface.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,1,1);
    SDL_GPUVertexBufferDescription stream{0,3*sizeof(float),SDL_GPU_VERTEXINPUTRATE_VERTEX,0};
    SDL_GPUVertexAttribute position{0,0,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,0};
    SurfacePipeline pipeline;
    pipeline.create(d,{vs.get(),fs.get(),{&stream,1,&position,1},gpu.output_format(),SDL_GPU_TEXTUREFORMAT_D32_FLOAT});
    const auto screen=shader("post.vert.spv",SDL_GPU_SHADERSTAGE_VERTEX,0);
    const auto flat=shader("post.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,1);
    const auto sample=shader("sample.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,1,1);
    const auto history=shader("history.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,1,3);
    PostProcess post;
    post.create(d,{screen.get(),flat.get(),flat.get(),flat.get(),flat.get(),flat.get(),
                   sample.get(),sample.get(),sample.get(),history.get()},gpu.output_format(),gpu.output_format());
    SDL_GPUSamplerCreateInfo config{};
    auto drop=[d](SDL_GPUSampler* p){SDL_ReleaseGPUSampler(d,p);};
    std::unique_ptr<SDL_GPUSampler,decltype(drop)> sampler(SDL_CreateGPUSampler(d,&config),drop);
    require(bool(sampler),"Material sampler");

    // Upload a static backdrop once. A nearer, sloping panel crosses it.
    constexpr float wall[][3]={{-1.8f,-1.8f,2},{1.8f,-1.8f,2},{1.8f,1.8f,2},{-1.8f,1.8f,2}};
    constexpr Uint32 indices[]={0,1,2,0,2,3};
    constexpr Uint8 white[]={255,255,255,255};
    Scene scene(d);
    Scene::Candidate assets(scene,64);
    SurfaceMesh backdrop{assets.buffer(SDL_GPU_BUFFERUSAGE_VERTEX,wall,sizeof(wall)),
                         assets.buffer(SDL_GPU_BUFFERUSAGE_INDEX,indices,sizeof(indices))};
    const SDL_GPUTextureCreateInfo tex{SDL_GPU_TEXTURETYPE_2D,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREUSAGE_SAMPLER,1,1,1,1,SDL_GPU_SAMPLECOUNT_1,0};
    const SDL_GPUTextureSamplerBinding material[]={{assets.texture(tex,white),sampler.get()}};
    require(assets.advance(true),"Stage assets");
    scene.install(assets);
    DynamicBuffer panel;
    DynamicUpload stream_upload;
    constexpr MotionMatrix projection{1,0,0,0, 0,1,0,0, 0,0,0,1, 0,0,.25f,0};
    constexpr std::array<float,4> green{0,1,0,1},red{1,0,0,1};
    for (int i=0;i<3;++i) {
        const Uint32 w=i==2?80:64, h=48;
        const auto& t=post.resize({w,h,0,false,false});
        require(post.enable_history(true) && post.reusable()==(i==1),"History continuity");
        const float x=i==0?-.5f:.5f;
        const float vertices[][3]={{x-.24f,-.3f,.9f},{x+.24f,-.3f,1.1f},
                                  {x+.24f,.3f,1.1f},{x-.24f,.3f,.9f}};
        const DynamicWrite update{&panel,std::as_bytes(std::span(vertices)),std::as_bytes(std::span(indices))};
        gpu_example::render_and_check(gpu,w*2,h*2,[&](auto* cmd,auto* out){
            stream_upload.record(d,cmd,{&update,1});
            SurfacePass pass;
            pass.begin(cmd,{t.color,t.depth,{0,0,1,1}});
            pass.bind(pipeline,{{},material});
            auto draw=[&](const SurfaceMesh& mesh,const auto& tint){
                pass.uniforms(projection.data(),sizeof(projection),tint.data(),sizeof(tint));
                pass.draw(mesh,IndexedDraw{0,6,0});
            };
            draw({panel.vertices(),panel.indices()},green);
            draw(backdrop,red);
            pass.end();
            const SDL_GPUTextureSamplerBinding color[]={{t.color,sampler.get()}};
            const std::array<float,4> params{float(w),float(h),.25f,1};
            post.record(cmd,PostStage::Tone,t.tone,color,PostUniform(params));
            auto* resolved=post.resolve(cmd,sampler.get(),PostUniform(params),projection,i==1);
            const std::array<float,4> display{float(w*2),float(h*2),0,1};
            SDL_EndGPURenderPass(post.output(cmd,out,{resolved,sampler.get()},PostUniform(display),false,false));
        },[&](const Uint8* pixels){
            auto matches=[&](Uint32 col,int r,int g,int b){
                const auto* p=pixels+4*(w*2*h+col);
                return std::abs(p[0]-r)<=1 && std::abs(p[1]-g)<=1 && std::abs(p[2]-b)<=1 && p[3]==255;
            };
            const int left[]={0,191,255};
            return matches(1,0,0,255) && matches(w,255,0,0) &&
                   matches(w/2,left[i],255-left[i],0) && matches(w*3/2,255-left[i],left[i],0);
        });
        post.finish(true);
    }
    std::puts("[PASS] Static scene, moving mesh, depth, temporal blend, resize and 2x output");
}
}

int main(int argc,char** argv) {
    try {
        require(argc==2 && SDL_Init(SDL_INIT_VIDEO),"Initialize offscreen consumer");
        Device gpu;
        gpu.open(nullptr,PresentMode::Offscreen,true);
        run(gpu,argv[1]);
    } catch (const std::exception& e) {
        std::fprintf(stderr,"[FAIL] %s\n",e.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
}
