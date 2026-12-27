#include "gpu/light_field.hpp"

#include <bit>
#include <stdexcept>
#include <string>

namespace forzero::gpu {
namespace {

template<class T> T* checked(T* value) {
    if (!value) throw std::runtime_error(std::string("Light field: ")+SDL_GetError());
    return value;
}

SDL_GPUTexture* texture(SDL_GPUDevice* device, Uint32 edge, bool depth=false,
                        bool mip=false, bool sampled_only=false) {
    SDL_GPUTextureCreateInfo info{};
    info.type=SDL_GPU_TEXTURETYPE_2D;
    info.width=info.height=edge;
    info.layer_count_or_depth=1;
    info.num_levels=mip ? std::bit_width(edge) : 1;
    info.format=depth ? SDL_GPU_TEXTUREFORMAT_D16_UNORM : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage=depth ? SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET : SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (!depth && !sampled_only) info.usage|=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    return checked(SDL_CreateGPUTexture(device,&info));
}

void shade(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* first, SDL_GPUTexture* second,
           SDL_GPUGraphicsPipeline* pipeline, const SDL_GPUTextureSamplerBinding* samplers,
           Uint32 count, FieldUniform uniform) {
    if (!pipeline || !uniform.data || !uniform.bytes) throw std::invalid_argument("Missing field shading inputs");
    SDL_GPUColorTargetInfo out[2]{};
    out[0].texture=first;
    out[1].texture=second;
    for (auto& target:out) {
        target.load_op=SDL_GPU_LOADOP_DONT_CARE;
        target.store_op=SDL_GPU_STOREOP_STORE;
    }
    auto* pass=checked(SDL_BeginGPURenderPass(cmd,out,second ? 2 : 1,nullptr));
    SDL_BindGPUGraphicsPipeline(pass,pipeline);
    SDL_BindGPUFragmentSamplers(pass,0,samplers,count);
    SDL_PushGPUFragmentUniformData(cmd,0,uniform.data,uniform.bytes);
    SDL_DrawGPUPrimitives(pass,3,1,0,0);
    SDL_EndGPURenderPass(pass);
}
} // namespace

struct LightField::Targets {
    SDL_GPUDevice* device=nullptr;
    FieldSize size{};
    SDL_GPUTexture *canopy=nullptr,*floor=nullptr,*irradiance=nullptr;
    SDL_GPUTexture *canopy_depth=nullptr,*floor_depth=nullptr;
    ~Targets() {
        for (auto* p:{canopy,floor,irradiance,canopy_depth,floor_depth})
            if (p) SDL_ReleaseGPUTexture(device,p);
    }
};

struct LightField::Volume {
    SDL_GPUDevice* device=nullptr;
    SDL_GPUTexture *grid=nullptr,*direct=nullptr,*diffuse=nullptr,*bounce=nullptr;
    SDL_GPUTransferBuffer* staging=nullptr;
    ~Volume() {
        if (staging) SDL_ReleaseGPUTransferBuffer(device,staging);
        for (auto* p:{grid,direct,diffuse,bounce}) if (p) SDL_ReleaseGPUTexture(device,p);
    }
};

LightField::LightField()=default;
LightField::~LightField()=default;

SDL_GPUTexture* LightField::canopy() const { return valid_ ? targets_->canopy : nullptr; }
SDL_GPUTexture* LightField::floor() const { return valid_ ? targets_->floor : nullptr; }
SDL_GPUTexture* LightField::irradiance() const { return valid_ ? targets_->irradiance : nullptr; }
SDL_GPUTexture* LightField::volume() const { return volume_valid_ ? volume_->direct : nullptr; }

void LightField::reset() noexcept {
    invalidate();
    volume_.reset();
    targets_.reset();
}

void LightField::resize(SDL_GPUDevice* device, FieldSize size) {
    if (!device || !size.canopy || !size.floor || size.atlas>32767)
        throw std::invalid_argument("Invalid light field dimensions");
    if (targets_ && targets_->device!=device) throw std::logic_error("Reset field before device change");
    if (targets_ && targets_->size==size) return;
    auto t=std::make_unique<Targets>();
    t->device=device;
    t->size=size;
    t->canopy=texture(device,size.canopy,false,true);
    t->floor=texture(device,size.floor);
    t->irradiance=texture(device,size.floor);
    t->canopy_depth=texture(device,size.canopy,true);
    t->floor_depth=texture(device,size.floor,true);
    reset();
    targets_=std::move(t);
}

FieldUpdate LightField::plan(const FieldRequest& r) const {
    const bool geometry=!valid_ || r.scene!=previous_.scene || r.recenter;
    const bool gather=geometry || r.relight || r.light!=previous_.light;
    const bool upload=r.volume && (!volume_valid_ || r.scene!=previous_.scene ||
                                    r.origin!=previous_.origin || r.visibility!=previous_.visibility);
    return {geometry,gather,upload,r.volume && (gather || upload)};
}

bool LightField::record(SDL_GPUCommandBuffer* cmd, const FieldRequest& request,
                        const FieldBindings& b, const FieldSources& sources) {
    if (!targets_ || !cmd) throw std::invalid_argument("Missing light field targets or command buffer");
    const auto update=plan(request);
    auto& t=*targets_;
    auto* device=t.device;
    const auto edge=t.size.atlas;
    if ((update.geometry && !sources.geometry) || (update.gather && !b.linear) ||
        (update.inject && (!edge || !b.linear || !b.nearest)) ||
        (update.upload && (!sources.grid || (request.visibility && !sources.visibility))))
        throw std::invalid_argument("Incomplete light field bindings");
    if (request.volume && !volume_) {
        auto v=std::make_unique<Volume>();
        v->device=device;
        v->direct=texture(device,edge);
        v->diffuse=texture(device,edge);
        v->bounce=texture(device,edge);
        v->grid=texture(device,edge,false,false,true);
        const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,edge*edge*4u,0};
        v->staging=checked(SDL_CreateGPUTransferBuffer(device,&info));
        volume_=std::move(v);
    }
    // Invalidate before touching any live texture. Commit only after the
    // final pass. Failing callbacks must leave no open copy/render pass.
    invalidate();
    if (update.geometry) {
        for (bool canopy:{true,false}) {
            SDL_GPUColorTargetInfo color{};
            color.texture=canopy ? t.canopy : t.floor;
            color.load_op=SDL_GPU_LOADOP_CLEAR;
            color.store_op=SDL_GPU_STOREOP_STORE;
            SDL_GPUDepthStencilTargetInfo depth{};
            depth.texture=canopy ? t.canopy_depth : t.floor_depth;
            depth.clear_depth=1.f;
            depth.load_op=SDL_GPU_LOADOP_CLEAR;
            depth.store_op=SDL_GPU_STOREOP_DONT_CARE;
            depth.stencil_load_op=SDL_GPU_LOADOP_DONT_CARE;
            depth.stencil_store_op=SDL_GPU_STOREOP_DONT_CARE;
            auto* pass=checked(SDL_BeginGPURenderPass(cmd,&color,1,&depth));
            try { sources.geometry(pass,canopy); }
            catch (...) { SDL_EndGPURenderPass(pass); throw; }
            SDL_EndGPURenderPass(pass);
            if (canopy && t.size.canopy>1) SDL_GenerateMipmapsForGPUTexture(cmd,t.canopy);
        }
    }
    if (update.gather) {
        const SDL_GPUTextureSamplerBinding inputs[]={{t.canopy,b.linear},{t.floor,b.linear}};
        shade(cmd,t.irradiance,nullptr,b.gather,inputs,2,b.lighting);
    }
    bool success=true;
    if (update.inject) {
        auto& v=*volume_;
        if (update.upload) {
            auto upload=[&](SDL_GPUTexture* dest,const auto& fill) {
                auto* data=static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(device,v.staging,true));
                if (!data) return false;
                try { fill(data); }
                catch (...) { SDL_UnmapGPUTransferBuffer(device,v.staging); throw; }
                SDL_UnmapGPUTransferBuffer(device,v.staging);
                auto* copy=checked(SDL_BeginGPUCopyPass(cmd));
                const SDL_GPUTextureTransferInfo src{v.staging,0,edge,edge};
                SDL_GPUTextureRegion dst{};
                dst.texture=dest;
                dst.w=dst.h=edge;
                dst.d=1;
                SDL_UploadToGPUTexture(copy,&src,&dst,true);
                SDL_EndGPUCopyPass(copy);
                return true;
            };
            if (!upload(v.grid,sources.grid))
                throw std::runtime_error(std::string("Field grid staging: ")+SDL_GetError());
            if (request.visibility) success=upload(request.visibility,sources.visibility);
        }
        const bool cached=request.visibility && success;
        const SDL_GPUTextureSamplerBinding inputs[]={{v.grid,b.nearest},{t.floor,b.linear},{request.visibility,b.nearest}};
        shade(cmd,v.direct,v.diffuse,cached ? b.cached_inject : b.inject,inputs,cached ? 3 : 2,b.radiance);
        // After the first bounce the direct target is dead. Reuse it for
        // the final result instead of keeping a fourth render target.
        for (int i=0;i<2;++i) {
            const SDL_GPUTextureSamplerBinding incoming[]={{i ? v.bounce : v.direct,b.nearest},{v.diffuse,b.nearest}};
            const float params[4]={float(i),0,0,0};
            shade(cmd,i ? v.direct : v.bounce,nullptr,b.bounce,incoming,2,{params,sizeof(params)});
        }
    }
    previous_=request;
    // The fallback was injected without visibility. A retry with the same
    // texture must upload it before using the cached injection shader.
    if (!success || !request.volume) previous_.visibility=nullptr;
    valid_=true;
    volume_valid_=request.volume;
    return success;
}

} // namespace forzero::gpu
