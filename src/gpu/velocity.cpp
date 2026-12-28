#include "gpu/velocity.hpp"

#include <cmath>
#include <utility>

namespace forzero::gpu {
namespace {
constexpr auto format=SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
constexpr auto usage=SDL_GPU_TEXTUREUSAGE_COLOR_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER;

float radical_inverse(Uint32 index,Uint32 base) noexcept {
    float fraction=1.f,value=0.f;
    while (index) {
        fraction/=float(base);
        value+=fraction*float(index%base);
        index/=base;
    }
    return value;
}

struct VelocityUniform {
    float reprojection[16];
    float jitter_x,jitter_y,inverse_near,inverse_far;
};
static_assert(sizeof(VelocityUniform)==80);

// Precompose the camera ray basis with the previous VP once per frame.
// Using reciprocal view depth lets the shader do one matrix multiply and
// avoids rebuilding distant world positions for every pixel.
VelocityUniform uniforms(const VelocityFrame& frame) {
    VelocityUniform block{{},frame.jitter.x,frame.jitter.y,1.f/frame.near_z,1.f/frame.far_z};
    const auto& m=frame.previous;
    auto project=[&](int column,const std::array<float,3>& v) {
        for (int row=0;row<4;++row)
            block.reprojection[column*4+row]=float(double(m[row])*v[0]+double(m[row+4])*v[1]
                +double(m[row+8])*v[2]+(column==3 ? double(m[row+12]) : 0.));
    };
    project(0,frame.right);
    project(1,frame.up);
    project(2,frame.forward);
    project(3,frame.eye);
    return block;
}
} // namespace

PixelJitter halton_jitter(Uint32 index,Uint32 phases) noexcept {
    if (!phases) return {};
    const auto sample=index%phases+1;
    return {radical_inverse(sample,2)-.5f,radical_inverse(sample,3)-.5f};
}

void jitter_projection(std::array<float,16>& vp,Uint32 width,Uint32 height,PixelJitter offset) noexcept {
    if (!width || !height || (offset.x==0 && offset.y==0)) return;
    const float dx=2.f*offset.x/float(width),dy=-2.f*offset.y/float(height);
    for (int i=0;i<16;i+=4) {
        vp[i]+=dx*vp[i+3];
        vp[i+1]+=dy*vp[i+3];
    }
}

bool VelocityPass::create(SDL_GPUDevice* device,SDL_GPUShader* vertex,SDL_GPUShader* fragment) {
    if (!device || !vertex || !fragment) return SDL_SetError("Missing velocity shader or device");
    if (!SDL_GPUTextureSupportsFormat(device,format,SDL_GPU_TEXTURETYPE_2D,usage))
        return SDL_SetError("Velocity requires a sampleable RG16F color target");
    SDL_GPUColorTargetDescription color{};
    color.format=format;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader=vertex;
    info.fragment_shader=fragment;
    info.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode=SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode=SDL_GPU_CULLMODE_NONE;
    info.target_info.num_color_targets=1;
    info.target_info.color_target_descriptions=&color;
    auto* pipeline=SDL_CreateGPUGraphicsPipeline(device,&info);
    if (!pipeline) return false;
    reset();
    device_=device;
    pipeline_=pipeline;
    return true;
}

bool VelocityPass::resize(Uint32 width,Uint32 height) {
    if (!device_ || !width || !height) return SDL_SetError("Invalid velocity target");
    if (width==width_ && height==height_) return true;
    SDL_GPUTextureCreateInfo info{};
    info.type=SDL_GPU_TEXTURETYPE_2D;
    info.format=format;
    info.usage=usage;
    info.width=width;
    info.height=height;
    info.layer_count_or_depth=info.num_levels=1;
    auto* texture=SDL_CreateGPUTexture(device_,&info);
    if (!texture) return false;
    if (texture_) SDL_ReleaseGPUTexture(device_,texture_);
    texture_=texture;
    width_=width;
    height_=height;
    return true;
}

SDL_GPUTexture* VelocityPass::record(SDL_GPUCommandBuffer* cmd,SDL_GPUTexture* depth,
                                     SDL_GPUSampler* nearest,const VelocityFrame& frame,
                                     const VelocityLayer* layer) const {
    if (layer && frame.reuse) {
        const auto& r=layer->area;
        if (!layer->pipeline || !layer->pipeline->get() || r.x<0 || r.y<0 || r.w<=0 || r.h<=0 ||
            Uint32(r.x)+Uint32(r.w)>width_ || Uint32(r.y)+Uint32(r.h)>height_) {
            SDL_SetError("Invalid velocity layer");
            return nullptr;
        }
    }
    if (!cmd || !texture_ || (frame.reuse && (!depth || depth==texture_ || !nearest ||
            !(frame.near_z>0 && frame.far_z>frame.near_z) || !std::isfinite(frame.far_z)))) {
        SDL_SetError("Invalid velocity inputs");
        return nullptr;
    }
    SDL_GPUColorTargetInfo target{};
    target.texture=texture_;
    target.load_op=frame.reuse ? SDL_GPU_LOADOP_DONT_CARE : SDL_GPU_LOADOP_CLEAR;
    target.store_op=SDL_GPU_STOREOP_STORE;
    auto* pass=SDL_BeginGPURenderPass(cmd,&target,1,nullptr);
    if (!pass) return nullptr;
    if (frame.reuse) {
        const auto block=uniforms(frame);
        SDL_GPUTextureSamplerBinding binding{depth,nearest};
        SDL_BindGPUGraphicsPipeline(pass,pipeline_);
        SDL_BindGPUFragmentSamplers(pass,0,&binding,1);
        SDL_PushGPUFragmentUniformData(cmd,0,&block,sizeof(block));
        SDL_DrawGPUPrimitives(pass,3,1,0,0);
        if (layer) {
            SDL_SetGPUScissor(pass,&layer->area);
            try {
                record_primitives(cmd,pass,*layer->pipeline,layer->draw);
            } catch (...) {
                SDL_EndGPURenderPass(pass);
                throw;
            }
        }
    }
    SDL_EndGPURenderPass(pass);
    return texture_;
}

void VelocityPass::release_target() noexcept {
    if (texture_) SDL_ReleaseGPUTexture(device_,std::exchange(texture_,nullptr));
    width_=height_=0;
}

void VelocityPass::reset() noexcept {
    release_target();
    if (pipeline_) SDL_ReleaseGPUGraphicsPipeline(device_,std::exchange(pipeline_,nullptr));
    device_=nullptr;
}

} // namespace forzero::gpu
