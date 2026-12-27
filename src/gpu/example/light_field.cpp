#include "gpu/light_field.hpp"
#include "readback.hpp"

#include <cstdio>
#include <filesystem>

namespace {
using namespace forzero::gpu;
using gpu_example::require;

void run(Device& gpu, const std::filesystem::path& dir) {
    auto* device=gpu.get();
    auto release_shader=[device](SDL_GPUShader* p) { SDL_ReleaseGPUShader(device,p); };
    using Shader=std::unique_ptr<SDL_GPUShader,decltype(release_shader)>;
    Shader vs(gpu.load_shader(dir/"light_field.vert.spv",SDL_GPU_SHADERSTAGE_VERTEX,0,0),release_shader);
    auto release_pipeline=[device](SDL_GPUGraphicsPipeline* p) { SDL_ReleaseGPUGraphicsPipeline(device,p); };
    using Pipeline=std::unique_ptr<SDL_GPUGraphicsPipeline,decltype(release_pipeline)>;
    auto make=[&](const char* name,Uint32 outputs,Uint32 inputs=2) {
        Shader fs(gpu.load_shader(dir/name,SDL_GPU_SHADERSTAGE_FRAGMENT,1,inputs),release_shader);
        SDL_GPUColorTargetDescription color[2]{};
        color[0].format=color[1].format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader=vs.get();
        info.fragment_shader=fs.get();
        info.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions=color;
        info.target_info.num_color_targets=outputs;
        Pipeline pipeline(SDL_CreateGPUGraphicsPipeline(device,&info),release_pipeline);
        require(pipeline!=nullptr,"Create light field pipeline");
        return pipeline;
    };
    auto gather=make("light_field.frag.spv",1);
    auto inject=make("light_inject.frag.spv",2);
    auto cached=make("light_cached.frag.spv",2,3);
    const SDL_GPUSamplerCreateInfo sampler_info{};
    auto release_sampler=[device](SDL_GPUSampler* p) { SDL_ReleaseGPUSampler(device,p); };
    std::unique_ptr<SDL_GPUSampler,decltype(release_sampler)> sampler(
        SDL_CreateGPUSampler(device,&sampler_info),release_sampler);
    require(sampler!=nullptr,"Create field sampler");

    constexpr Uint32 size=16;
    auto release_texture=[device](SDL_GPUTexture* p) { SDL_ReleaseGPUTexture(device,p); };
    auto atlas=[&] {
        const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            SDL_GPU_TEXTUREUSAGE_SAMPLER,size,size,1,1,SDL_GPU_SAMPLECOUNT_1,0};
        std::unique_ptr<SDL_GPUTexture,decltype(release_texture)> result(
            SDL_CreateGPUTexture(device,&info),release_texture);
        require(result!=nullptr,"Create visibility atlas");
        return result;
    };
    auto first=atlas(), second=atlas();
    LightField field;
    FieldSize dims{32,size,size};
    field.resize(device,dims);
    const float sky[4]={1,0,0,0}, energy[4]={0,.25f,0,0};
    const FieldBindings bindings{sampler.get(),sampler.get(),gather.get(),inject.get(),gather.get(),
                                 {sky,sizeof(sky)},{energy,sizeof(energy)},cached.get()};
    int passes=0,uploads=0,visits=0;
    const FieldSources sources{
        [&](SDL_GPURenderPass* pass,bool canopy) {
            require(pass && canopy==(passes%2==0),"Wrong geometry order");
            ++passes;
        },
        [&](std::uint8_t* p) {
            ++uploads;
            for (Uint32 i=0;i<size*size;++i) {
                p[4*i]=255;
                p[4*i+1]=p[4*i+2]=0;
                p[4*i+3]=255;
            }
        },
        [&](std::uint8_t* p) {
            ++visits;
            for (Uint32 i=0;i<size*size;++i) {
                p[4*i]=0;
                p[4*i+1]=p[4*i+2]=p[4*i+3]=255;
            }
        }};
    FieldRequest request{3,7,{0,0,0},false,false,false};
    auto frame=[&](FieldUpdate expected) {
        const auto update=field.plan(request);
        require(update.geometry==expected.geometry && update.upload==expected.upload &&
                update.gather==expected.gather && update.inject==expected.inject,"Wrong field refresh");
        const int before=passes,old_uploads=uploads;
        gpu_example::render_and_check(gpu,size,size,[&](auto* cmd,auto* target) {
            require(field.record(cmd,request,bindings,sources),"Record field");
            require(field.valid() && field.volume_valid()==request.volume,"Wrong cache validity");
            require((field.volume()!=nullptr)==request.volume,"Unexpected volume binding");
            SDL_GPUBlitInfo blit{};
            blit.source.texture=request.volume ? field.volume() : field.irradiance();
            blit.source.w=blit.source.h=size;
            blit.destination.texture=target;
            blit.destination.w=blit.destination.h=size;
            blit.load_op=SDL_GPU_LOADOP_DONT_CARE;
            blit.filter=SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(cmd,&blit);
        },[&](const Uint8* p) {
            // A cleared floor and canopy gather blue. Two bounces add
            // 64 green each to a red grid, and the second pass adds blue.
            for (Uint32 i=0;i<size*size;++i,p+=4)
                if (p[0]!=(request.volume && !request.visibility ? 255 : 0) || p[1]!=(request.volume ? 128 : 0) ||
                    p[2]!=255 || p[3]!=255) return false;
            return true;
        });
        require(passes==before+2*expected.geometry && uploads==old_uploads+expected.upload,
                "Unexpected field callback count");
    };
    frame({true,true,false,false});
    auto* previous=field.canopy();
    field.resize(device,dims);
    try {
        field.resize(device,{32,0,16});
        throw std::runtime_error("Invalid field accepted");
    } catch (const std::invalid_argument&) {}
    require(previous==field.canopy(),"Field lost on unchanged or invalid resize");
    frame({});
    request.volume=true;
    frame({false,false,true,true});
    frame({});
    ++request.light;
    frame({false,true,false,true});
    request.visibility=first.get();
    frame({false,false,true,true});
    ++request.light;
    frame({false,true,false,true});
    request.visibility=second.get();
    frame({false,false,true,true});
    require(visits==2,"Wrong visibility upload count");
    request.visibility=nullptr;
    frame({false,false,true,true});
    ++request.origin[1];
    frame({false,false,true,true});
    ++request.scene;
    frame({true,true,true,true});
    field.invalidate();
    frame({true,true,true,true});
    request.volume=false;
    frame({});
    field.resize(device,{64,size,0});
    frame({true,true,false,false});
    field.reset();
    require(!field.canopy() && !field.volume(),"Reset retained field");
    std::puts("[PASS] Field gather, atlas upload, injection, two bounces, cache and resize");
}
} // namespace

int main(int argc,char** argv) {
    try {
        if (argc!=2) throw std::invalid_argument("Expected shader directory");
        require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
        forzero::gpu::Device gpu;
        gpu.open(nullptr,forzero::gpu::PresentMode::Offscreen,true);
        run(gpu,argv[1]);
    } catch (const std::exception& e) {
        std::fprintf(stderr,"[FAIL] %s\n",e.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
