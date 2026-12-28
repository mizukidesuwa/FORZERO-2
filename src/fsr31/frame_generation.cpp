#include "fsr31/fsr31.hpp"
#ifdef SDL_PLATFORM_ANDROID
#include <ffx31_android.h>
#else
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <ffx_framegeneration.h>
#include <vk/ffx_api_vk.h>
#endif
#include <forzero_vk.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace forzero::gpu {
struct FrameGeneration::State {
    SDL_GPUDevice* device{};
    SDL_GPUTexture* output{};
    FZ_DispatchVulkanFn bridge{};
    Uint32 w{},h{},ow{},oh{};
    Uint64 id{};
    bool pending{},abandoned{};
#ifdef SDL_PLATFORM_ANDROID
    Ffx31Fg* context{};
#else
    HMODULE lib{};
    ffxContext context{};
    PfnFfxDestroyContext destroy{};
    PfnFfxConfigure configure{};
    PfnFfxDispatch dispatch{};
#endif
    ~State() {
        if (context) {
            SDL_WaitForGPUIdle(device);
#ifdef SDL_PLATFORM_ANDROID
            ffx31_fg_destroy(context);
#else
            destroy(&context,nullptr);
#endif
        }
        if (output) SDL_ReleaseGPUTexture(device,output);
#ifndef SDL_PLATFORM_ANDROID
        if (lib) FreeLibrary(lib);
#endif
    }
    bool init() {
        FZ_VulkanDevice vk{};
#ifdef SDL_PLATFORM_ANDROID
        bridge=FZ_DispatchVulkan;
        if (!FZ_GetVulkanDevice(device,&vk)) return false;
        const int code=ffx31_fg_create(&context,vk.device,vk.physicalDevice,vk.getDeviceProcAddr,w,h,ow,oh);
#else
        auto sdl=GetModuleHandleW(L"SDL3.dll");
        auto get=std::bit_cast<FZ_GetVulkanDeviceFn>(GetProcAddress(sdl,"FZ_GetVulkanDevice"));
        bridge=std::bit_cast<FZ_DispatchVulkanFn>(GetProcAddress(sdl,"FZ_DispatchVulkan"));
        if (!get || !bridge || !get(device,&vk)) return SDL_SetError("No Vulkan frame generation bridge");
        auto* base=SDL_GetBasePath();
        if (!base) return false;
        const auto path=std::filesystem::path(reinterpret_cast<const char8_t*>(base))/L"amd_fidelityfx_vk.dll";
        lib=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!lib) return SDL_SetError("Missing frame generation runtime");
        auto create=std::bit_cast<PfnFfxCreateContext>(GetProcAddress(lib,"ffxCreateContext"));
        auto query=std::bit_cast<PfnFfxQuery>(GetProcAddress(lib,"ffxQuery"));
        destroy=std::bit_cast<PfnFfxDestroyContext>(GetProcAddress(lib,"ffxDestroyContext"));
        configure=std::bit_cast<PfnFfxConfigure>(GetProcAddress(lib,"ffxConfigure"));
        dispatch=std::bit_cast<PfnFfxDispatch>(GetProcAddress(lib,"ffxDispatch"));
        if (!create || !query || !destroy || !configure || !dispatch)
            return SDL_SetError("Incomplete frame generation API");
        uint64_t ids[16]{}, count=16, selected=0;
        const char* versions[16]{};
        ffxQueryDescGetVersions q{{FFX_API_QUERY_DESC_TYPE_GET_VERSIONS,nullptr},
            FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION,nullptr,&count,ids,versions};
        if (!query(nullptr,&q.header) && count<=16)
            for (size_t i=0;i<count;i++) if (versions[i] && std::strcmp(versions[i],"1.1.3")==0) selected=ids[i];
        if (!selected) return SDL_SetError("Missing FSR frame generation provider 1.1.3");
        ffxOverrideVersion version{{FFX_API_DESC_TYPE_OVERRIDE_VERSION,nullptr},selected};
        ffxCreateBackendVKDesc backend{{FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK,&version.header},
            vk.device,vk.physicalDevice,vk.getDeviceProcAddr};
        ffxCreateContextDescFrameGeneration fg{{FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION,&backend.header},
            FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED,{ow,oh},{w,h},FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM};
        auto code=create(&context,&fg.header,nullptr);
#endif
        if (code || !context) return SDL_SetError("Frame generation create failed (%u)",unsigned(code));
        SDL_GPUTextureCreateInfo t{};
        t.type=SDL_GPU_TEXTURETYPE_2D;
        t.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        t.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER|SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
        t.width=ow; t.height=oh; t.layer_count_or_depth=t.num_levels=1;
        output=SDL_CreateGPUTexture(device,&t);
        return output!=nullptr;
    }
    struct Job { State& state; const Fsr31Frame& frame; };
    static bool encode(VkCommandBuffer cmd,const FZ_VulkanImage* in,Uint32 count,
                       const FZ_VulkanImage* out,void* userdata) {
        auto& job=*static_cast<Job*>(userdata);
        auto& s=job.state;
        const auto& f=job.frame;
        if (count!=3 || in[0].info.format!=VK_FORMAT_R8G8B8A8_UNORM ||
            in[1].info.format!=VK_FORMAT_D32_SFLOAT || in[2].info.format!=VK_FORMAT_R16G16_SFLOAT ||
            out->info.format!=VK_FORMAT_R8G8B8A8_UNORM || out->info.extent.width!=s.ow ||
            out->info.extent.height!=s.oh) return SDL_SetError("Invalid frame generation textures");
        for (unsigned i=0;i<3;++i)
            if (in[i].info.extent.width!=(i?s.w:s.ow) || in[i].info.extent.height!=(i?s.h:s.oh) ||
                in[i].image==out->image) return SDL_SetError("Invalid frame generation extent or alias");
        const float dt=std::clamp(f.elapsed_ms,1.f,200.f);
        const bool reset=f.reset || !s.id;
        ++s.id;
#ifdef SDL_PLATFORM_ANDROID
        Ffx31Frame a{};
        a.color={in[0].image,in[0].info};
        a.depth={in[1].image,in[1].info};
        a.velocity={in[2].image,in[2].info};
        a.output={out->image,out->info};
        a.jitter_x=f.jitter.x; a.jitter_y=f.jitter.y;
        a.near_z=f.near_z; a.far_z=f.far_z;
        a.vertical_radians=f.vertical_radians; a.elapsed_ms=dt; a.reset=reset;
        auto code=ffx31_fg_dispatch(s.context,cmd,&a);
#else
        auto resource=[](const FZ_VulkanImage& image,bool write=false) {
            auto desc=ffxApiGetImageResourceDescriptionVK(image.image,image.info,0);
            return ffxApiGetResourceVK(image.image,desc,write ? FFX_API_RESOURCE_STATE_UNORDERED_ACCESS
                                                               : FFX_API_RESOURCE_STATE_COMPUTE_READ);
        };
        // SDL retains sole ownership of the swapchain on all three platforms.
        ffxConfigureDescFrameGeneration cfg{};
        cfg.header.type=FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
        cfg.frameID=s.id;
        cfg.flags=FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY;
        cfg.frameGenerationEnabled=true;
        cfg.generationRect={0,0,int(s.ow),int(s.oh)};
        auto code=s.configure(&s.context,&cfg.header);
        if (code) return SDL_SetError("Frame generation configure failed (%u)",code);
        ffxDispatchDescFrameGenerationPrepare p{};
        p.header.type=FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE;
        p.commandList=cmd; p.frameID=s.id; p.renderSize={s.w,s.h};
        p.jitterOffset={f.jitter.x,f.jitter.y};
        p.motionVectorScale={1,1};
        p.frameTimeDelta=dt; p.cameraNear=f.far_z; p.cameraFar=f.near_z;
        p.cameraFovAngleVertical=f.vertical_radians; p.viewSpaceToMetersFactor=1;
        p.depth=resource(in[1]); p.motionVectors=resource(in[2]);
        code=s.dispatch(&s.context,&p.header);
        if (code) return SDL_SetError("Frame generation prepare failed (%u)",code);
        ffxDispatchDescFrameGeneration g{};
        g.header.type=FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION;
        g.commandList=cmd; g.frameID=s.id; g.generationRect=cfg.generationRect;
        g.presentColor=resource(in[0]); g.outputs[0]=resource(*out,true);
        g.numGeneratedFrames=1; g.reset=reset;
        g.backbufferTransferFunction=FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
        g.minMaxLuminance[1]=100;
        code=s.dispatch(&s.context,&g.header);
#endif
        return !code || SDL_SetError("Frame generation dispatch failed (%u)",unsigned(code));
    }
};

FrameGeneration::FrameGeneration()=default;
FrameGeneration::~FrameGeneration()=default;
void FrameGeneration::reset() noexcept { state_.reset(); }

bool FrameGeneration::prepare(Device& device,Uint32 w,Uint32 h,Uint32 ow,Uint32 oh) {
    if (!device.get() || w<64 || h<64 || w>ow || h>oh || ow>16384 || oh>16384 ||
        (state_ && state_->pending)) return SDL_SetError("Invalid frame generation dimensions or state");
    if (state_ && !state_->abandoned && state_->device==device.get() &&
        state_->w==w && state_->h==h && state_->ow==ow && state_->oh==oh) return true;
    reset();
    auto s=std::make_unique<State>();
    s->device=device.get(); s->w=w; s->h=h; s->ow=ow; s->oh=oh;
    if (!s->init()) return false;
    state_=std::move(s);
    return true;
}

SDL_GPUTexture* FrameGeneration::record(SDL_GPUCommandBuffer* cmd,const Fsr31Frame& f) {
    if (!state_ || state_->pending || state_->abandoned || !cmd || !f.color || !f.depth || !f.velocity ||
        !(f.near_z>0 && f.far_z>f.near_z && std::isfinite(f.far_z) && f.vertical_radians>0 &&
          f.vertical_radians<3.142f && f.elapsed_ms>=0 && std::isfinite(f.elapsed_ms) &&
          std::isfinite(f.jitter.x) && std::isfinite(f.jitter.y))) {
        SDL_SetError("Invalid frame generation input");
        return nullptr;
    }
    auto& s=*state_;
    State::Job job{s,f};
    SDL_GPUTexture* inputs[]{f.color,f.depth,f.velocity};
    s.pending=true;
    if (!s.bridge(cmd,inputs,3,s.output,State::encode,&job)) {
        s.abandoned=true;
        return nullptr;
    }
    return s.output;
}

void FrameGeneration::finish(bool submitted) noexcept {
    if (state_ && state_->pending) {
        if (!submitted) state_->abandoned=true;
        state_->pending=false;
    }
}
} // namespace forzero::gpu
