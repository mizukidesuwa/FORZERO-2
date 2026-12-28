#include "fsr31/fsr31.hpp"

#ifdef SDL_PLATFORM_ANDROID
#include <ffx31_android.h>
#else
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <ffx_upscale.h>
#include <vk/ffx_api_vk.h>
#endif
#include <forzero_vk.h>
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace forzero::gpu {
namespace {
constexpr auto write_usage=SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE;
#ifdef SDL_PLATFORM_ANDROID
Ffx31Image resource(const FZ_VulkanImage& image) {
    return {image.image,image.info};
}
#else
template<class T> T symbol(HMODULE module,const char* name) {
    return module ? std::bit_cast<T>(GetProcAddress(module,name)) : nullptr;
}
FfxApiResource resource(const FZ_VulkanImage& image,bool output=false) {
    auto desc=ffxApiGetImageResourceDescriptionVK(image.image,image.info,0);
    return ffxApiGetResourceVK(image.image,desc,output ? FFX_API_RESOURCE_STATE_UNORDERED_ACCESS
                                                      : FFX_API_RESOURCE_STATE_COMPUTE_READ);
}
#endif
}

struct Fsr31::State {
    FZ_DispatchVulkanFn bridge{};
    FZ_VulkanDevice vk{};
    SDL_GPUDevice* gpu{};
#ifdef SDL_PLATFORM_ANDROID
    Ffx31* context{};
    Ffx31Frame args{};
#else
    HMODULE library{};
    PfnFfxCreateContext create{};
    PfnFfxDestroyContext destroy{};
    PfnFfxQuery query{};
    PfnFfxDispatch dispatch{};
    ffxContext context{};
    ffxDispatchDescUpscale args{};
#endif
    SDL_GPUTexture *output{}, *mask{};
    Uint32 w{},h{},ow{},oh{},phase{},phases{};
    bool valid{},pending{},abandoned{};

    ~State() {
        release();
#ifndef SDL_PLATFORM_ANDROID
        if (library) FreeLibrary(library);
#endif
    }
    void release() {
        if (context) {
            // The SDK owns internal images referenced by submitted commands.
            SDL_WaitForGPUIdle(gpu);
#ifdef SDL_PLATFORM_ANDROID
            ffx31_destroy(context);
#else
            destroy(&context,nullptr);
#endif
            context=nullptr;
        }
        if (output) SDL_ReleaseGPUTexture(gpu,output);
        if (mask) SDL_ReleaseGPUTexture(gpu,mask);
        output=mask=nullptr;
        valid=pending=abandoned=false;
        phase=0;
    }
    static bool run(VkCommandBuffer commands,const FZ_VulkanImage* in,Uint32 count,
                    const FZ_VulkanImage* out,void* user) {
        auto& s=*static_cast<State*>(user);
        if ((count!=3 && count!=4) || (count==4 && in[3].info.format!=VK_FORMAT_R8_UNORM) ||
            in[0].info.format!=VK_FORMAT_R8G8B8A8_UNORM ||
            in[1].info.format!=VK_FORMAT_D32_SFLOAT || in[2].info.format!=VK_FORMAT_R16G16_SFLOAT ||
            out->info.extent.width!=s.ow || out->info.extent.height!=s.oh)
            return SDL_SetError("Unexpected FSR image description");
        for (unsigned i=0;i<count;++i)
            if (in[i].info.extent.width!=s.w || in[i].info.extent.height!=s.h)
                return SDL_SetError("Unexpected FSR input dimensions");
        auto& a=s.args;
        a.color=resource(in[0]);
        a.depth=resource(in[1]);
        if (count==4) a.reactive=resource(in[3]);
#ifdef SDL_PLATFORM_ANDROID
        a.velocity=resource(in[2]);
        a.output=resource(*out);
        const auto code=ffx31_dispatch(s.context,commands,&a);
#else
        a.commandList=commands;
        a.motionVectors=resource(in[2]);
        a.output=resource(*out,true);
        auto code=s.dispatch(&s.context,&a.header);
#endif
        return !code || SDL_SetError("FSR dispatch failed (%u)",unsigned(code));
    }
};

Fsr31::Fsr31()=default;
Fsr31::~Fsr31()=default;
void Fsr31::reset() noexcept { state_.reset(); }
void Fsr31::release() noexcept { if (state_) state_->release(); }

bool Fsr31::open(Device& device,SDL_Window* window,PresentMode mode,bool low_power) {
    if (state_ || device.get()) return SDL_SetError("FSR needs an unopened device");
    auto s=std::make_unique<State>();
#ifdef SDL_PLATFORM_ANDROID
    auto get=FZ_GetVulkanDevice;
    s->bridge=FZ_DispatchVulkan;
#else
    auto sdl=GetModuleHandleW(L"SDL3.dll");
    auto get=symbol<FZ_GetVulkanDeviceFn>(sdl,"FZ_GetVulkanDevice");
    s->bridge=symbol<FZ_DispatchVulkanFn>(sdl,"FZ_DispatchVulkan");
    if (!get || !s->bridge) return SDL_SetError("SDL Vulkan bridge unavailable");
    // Only the pinned runtime next to this executable may be loaded.
    const char* base=SDL_GetBasePath();
    if (!base) return false;
    const auto dll=std::filesystem::path(reinterpret_cast<const char8_t*>(base))/L"amd_fidelityfx_vk.dll";
    s->library=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!s->library) return SDL_SetError("Missing Vulkan FidelityFX runtime (%lu)",GetLastError());
    s->create=symbol<PfnFfxCreateContext>(s->library,"ffxCreateContext");
    s->destroy=symbol<PfnFfxDestroyContext>(s->library,"ffxDestroyContext");
    s->query=symbol<PfnFfxQuery>(s->library,"ffxQuery");
    s->dispatch=symbol<PfnFfxDispatch>(s->library,"ffxDispatch");
    if (!s->create || !s->destroy || !s->query || !s->dispatch)
        return SDL_SetError("Incomplete FidelityFX API");
#endif
    FZ_VulkanOptions options{};
    auto props=SDL_CreateProperties();
    if (!props) return false;
    struct Cleanup { SDL_PropertiesID id; ~Cleanup(){ SDL_DestroyProperties(id); } } cleanup{props};
    if (!FZ_ConfigureVulkan(props,&options)) return false;
    try { device.open(window,mode,low_power,props); }
    catch (const std::runtime_error& e) { return SDL_SetError("%s",e.what()); }
    if (!get(device.get(),&s->vk) ||
        !SDL_GPUTextureSupportsFormat(device.get(),SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                      SDL_GPU_TEXTURETYPE_2D,write_usage)) {
        device.close();
        return SDL_SetError("Cannot use Vulkan FSR output");
    }
    s->gpu=device.get();
    state_=std::move(s);
    return true;
}

bool Fsr31::prepare(Uint32 w,Uint32 h,Uint32 ow,Uint32 oh) {
    if (!state_ || !w || !h || w>ow || h>oh || ow>3ull*w || oh>3ull*h || state_->pending)
        return SDL_SetError("Invalid FSR dimensions or pending submission");
    auto& s=*state_;
    if (!s.abandoned && s.output && s.w==w && s.h==h && s.ow==ow && s.oh==oh) return true;
    s.release();
#ifdef SDL_PLATFORM_ANDROID
    const auto code=ffx31_create(&s.context,s.vk.device,s.vk.physicalDevice,s.vk.getDeviceProcAddr,w,h,ow,oh);
    if (code) return SDL_SetError("FSR create failed (%d)",code);
    const char* provider="3.1.4";
#else
    uint64_t ids[16]{}, count=16;
    const char* names[16]{};
    ffxQueryDescGetVersions versions{{FFX_API_QUERY_DESC_TYPE_GET_VERSIONS,nullptr},
        FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE,nullptr,&count,ids,names};
    auto code=s.query(nullptr,&versions.header);
    if (code || count>16) return SDL_SetError("FSR version query failed (%u)",code);
    uint64_t id=0;
    for (size_t i=0;i<count;++i)
        if (names[i] && std::strcmp(names[i],"3.1.4")==0) id=ids[i];
    if (!id) return SDL_SetError("No FSR 3.1.4 provider");
    ffxOverrideVersion version{{FFX_API_DESC_TYPE_OVERRIDE_VERSION,nullptr},id};
    ffxCreateBackendVKDesc backend{{FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK,&version.header},
        s.vk.device,s.vk.physicalDevice,s.vk.getDeviceProcAddr};
    ffxCreateContextDescUpscale desc{{FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE,&backend.header},
        FFX_UPSCALE_ENABLE_DEPTH_INVERTED|FFX_UPSCALE_ENABLE_AUTO_EXPOSURE|FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE,
        {w,h},{ow,oh},nullptr};
    code=s.create(&s.context,&desc.header,nullptr);
    if (code) { s.context=nullptr; return SDL_SetError("FSR create failed (%u)",code); }
    ffxQueryGetProviderVersion actual{{FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION,nullptr},0,nullptr};
    if (s.query(&s.context,&actual.header) || actual.versionId!=id) {
        s.release();
        return SDL_SetError("FSR provider did not match 3.1.4");
    }
    const char* provider=actual.versionName;
#endif
    SDL_GPUTextureCreateInfo tex{};
    tex.type=SDL_GPU_TEXTURETYPE_2D;
    tex.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    tex.usage=write_usage;
    tex.width=ow; tex.height=oh;
    tex.layer_count_or_depth=tex.num_levels=1;
    s.output=SDL_CreateGPUTexture(s.gpu,&tex);
    if (!s.output) { s.release(); return false; }
    s.w=w; s.h=h; s.ow=ow; s.oh=oh;
    const float ratio=float(ow)/w;
    s.phases=Uint32(8.f*ratio*ratio);
    SDL_Log("FSR provider %s, %ux%u -> %ux%u",provider,w,h,ow,oh);
    return true;
}

PixelJitter Fsr31::jitter(bool reuse) const {
    if (!state_ || !state_->output) return {};
    return halton_jitter(reuse && state_->valid ? state_->phase : 0,state_->phases);
}

SDL_GPUTexture* Fsr31::reactive_target() {
    if (!state_ || !state_->output) return nullptr;
    auto& s=*state_;
    if (!s.mask) {
        SDL_GPUTextureCreateInfo t{};
        t.type=SDL_GPU_TEXTURETYPE_2D;
        t.format=SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        t.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER|SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        t.width=s.w; t.height=s.h;
        t.layer_count_or_depth=t.num_levels=1;
        s.mask=SDL_CreateGPUTexture(s.gpu,&t);
    }
    return s.mask;
}

SDL_GPUTexture* Fsr31::record(SDL_GPUCommandBuffer* cmd,const Fsr31Frame& f) {
    if (!state_ || !state_->output || state_->pending || !cmd || !f.color || !f.depth || !f.velocity ||
        !(f.near_z>0 && f.far_z>f.near_z && f.vertical_radians>0 && f.vertical_radians<3.142f &&
          f.sharpness>=0 && f.sharpness<=1 && f.elapsed_ms>=0)) {
        SDL_SetError("Invalid FSR frame");
        return nullptr;
    }
    auto& s=*state_;
    auto& a=s.args;
    a={};
#ifdef SDL_PLATFORM_ANDROID
    a.jitter_x=f.jitter.x;
    a.jitter_y=f.jitter.y;
    a.near_z=f.near_z;
    a.far_z=f.far_z;
    a.vertical_radians=f.vertical_radians;
    a.elapsed_ms=std::clamp(f.elapsed_ms,1.f,200.f);
    a.sharpness=f.sharpness;
    a.reset=f.reset || !s.valid;
#else
    a.header.type=FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    a.renderSize={s.w,s.h};
    a.upscaleSize={s.ow,s.oh};
    a.jitterOffset={f.jitter.x,f.jitter.y};
    a.motionVectorScale={1,1};
    a.enableSharpening=f.sharpness>0;
    a.sharpness=f.sharpness;
    a.frameTimeDelta=std::clamp(f.elapsed_ms,1.f,200.f);
    a.preExposure=1;
    a.reset=f.reset || !s.valid;
    a.cameraNear=f.far_z; // finite reversed Z
    a.cameraFar=f.near_z;
    a.cameraFovAngleVertical=f.vertical_radians;
    a.viewSpaceToMetersFactor=1;
    a.flags=FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB;
#endif
    SDL_GPUTexture* inputs[]{f.color,f.depth,f.velocity,f.reactive};
    s.pending=true;
    if (!s.bridge(cmd,inputs,f.reactive ? 4 : 3,s.output,State::run,&s)) {
        finish(false);
        return nullptr;
    }
    return s.output;
}

void Fsr31::finish(bool submitted) noexcept {
    if (!state_) return;
    auto& s=*state_;
    // A cancelled command list can contain the SDK's first-use barriers.
    // Recreate on the next prepare, after the host retired the command list.
    if (!submitted && s.pending) s.abandoned=true;
    s.valid=submitted && s.pending;
    s.phase=s.valid ? ((s.args.reset ? 0u : s.phase)+1)%s.phases : 0;
    s.pending=false;
}
} // namespace forzero::gpu
