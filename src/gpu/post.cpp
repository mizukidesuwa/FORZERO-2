#include "gpu/post.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace forzero::gpu {
namespace {
constexpr auto rgba=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
constexpr auto half=SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
constexpr auto mono=SDL_GPU_TEXTUREFORMAT_R8_UNORM;
constexpr auto depth=SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
using Stage=PostStage;

[[noreturn]] void fail(const char* step) {
    throw std::runtime_error(std::string(step)+": "+SDL_GetError());
}

SDL_GPUTexture* texture(SDL_GPUDevice* device,SDL_GPUTextureFormat format,Uint32 w,Uint32 h) {
    SDL_GPUTextureCreateInfo info{};
    info.type=SDL_GPU_TEXTURETYPE_2D;
    info.format=format;
    info.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER |
        (format==depth ? SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
    info.width=w;
    info.height=h;
    info.layer_count_or_depth=info.num_levels=1;
    return SDL_CreateGPUTexture(device,&info);
}

void release(SDL_GPUDevice* device,PostTargets& t) {
    for (auto* image:{t.color,t.depth,t.wet,t.tone,t.occlusion,t.filtered,
                      t.near,t.mid,t.far,t.up_mid,t.up_near})
        if (image) SDL_ReleaseGPUTexture(device,image);
    t={};
}
} // namespace

void PostProcess::create(SDL_GPUDevice* device,const PostShaders& s,SDL_GPUTextureFormat hdr,
                         SDL_GPUTextureFormat display) {
    if (!device || !s.vertex) throw std::invalid_argument("Missing post device or vertex shader");
    PostProcess next;
    next.device_=device;
    auto make=[&](Stage stage,SDL_GPUShader* shader,SDL_GPUTextureFormat format) {
        if (!shader) throw std::invalid_argument("Missing post shader");
        SDL_GPUColorTargetDescription color{};
        color.format=format;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader=s.vertex;
        info.fragment_shader=shader;
        info.primitive_type=SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode=SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode=SDL_GPU_CULLMODE_NONE;
        info.target_info.num_color_targets=1;
        info.target_info.color_target_descriptions=&color;
        auto* p=SDL_CreateGPUGraphicsPipeline(device,&info);
        if (!p && stage!=Stage::Temporal && stage<Stage::Easu) fail("Post pipeline");
        next.pipelines_[unsigned(stage)]=p;
    };
    make(Stage::Occlusion,s.occlusion,mono);
    make(Stage::Filter,s.filter,mono);
    make(Stage::Prefilter,s.prefilter,hdr);
    make(Stage::Down,s.down,hdr);
    make(Stage::Up,s.up,hdr);
    make(Stage::Tone,s.tone,rgba);
    make(Stage::Output,s.output,display);
    make(Stage::Motion,s.motion,display);
    if (display!=rgba) {
        make(Stage::Capture,s.output,rgba);
        make(Stage::MotionCapture,s.motion,rgba);
    }
    if (s.easu && s.rcas) {
        make(Stage::Easu,s.easu,display);
        make(Stage::Rcas,s.rcas,display);
        if (display!=rgba) {
            make(Stage::EasuRGBA,s.easu,rgba);
            make(Stage::RcasRGBA,s.rcas,rgba);
        }
    }
    if (s.temporal && SDL_GPUTextureSupportsFormat(device,half,SDL_GPU_TEXTURETYPE_2D,
            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET|SDL_GPU_TEXTUREUSAGE_SAMPLER))
        make(Stage::Temporal,s.temporal,half);
    reset();
    device_=device;
    hdr_=hdr;
    display_=display;
    pipelines_.swap(next.pipelines_);
}

void PostProcess::reset() noexcept {
    disable_fsr();
    enable_history(false);
    release(device_,targets_);
    for (auto*& p:pipelines_) if (p) SDL_ReleaseGPUGraphicsPipeline(device_,std::exchange(p,nullptr));
    device_=nullptr;
    size_={};
}

const PostTargets& PostProcess::resize(PostSize size) {
    const auto [w,h,step,bloom,full]=size;
    if (!device_ || !w || !h || (full && !bloom)) throw std::invalid_argument("Invalid post dimensions or options");
    if (size_==size) return targets_;
    PostTargets t;
    auto make=[&](SDL_GPUTextureFormat format,Uint32 width,Uint32 height) {
        auto* image=texture(device_,format,width,height);
        if (!image) fail("Post texture");
        return image;
    };
    try {
        t.color=make(hdr_,w,h);
        t.wet_width=std::max(1u,w>>2);
        t.wet_height=std::max(1u,h>>2);
        t.wet=make(hdr_,t.wet_width,t.wet_height);
        if (bloom) {
            t.w4=std::max(2u,w>>2); t.h4=std::max(2u,h>>2);
            t.near=make(hdr_,t.w4,t.h4);
            if (full) {
                t.w8=std::max(2u,w>>3); t.h8=std::max(2u,h>>3);
                t.w16=std::max(2u,w>>4); t.h16=std::max(2u,h>>4);
                t.up_near=make(hdr_,t.w4,t.h4);
                t.mid=make(hdr_,t.w8,t.h8);
                t.up_mid=make(hdr_,t.w8,t.h8);
                t.far=make(hdr_,t.w16,t.h16);
            }
        }
        if (step) {
            t.occlusion=make(mono,std::max(1u,w/step),std::max(1u,h/step));
            t.filtered=make(mono,std::max(1u,w/step),std::max(1u,h/step));
        }
        t.tone=make(rgba,w,h);
        t.depth=make(depth,w,h);
    } catch (...) {
        release(device_,t);
        throw;
    }
    enable_history(false);
    release(device_,targets_);
    disable_fsr();
    size_=size;
    targets_=t;
    return targets_;
}

bool PostProcess::supports_fsr() const {
    return pipelines_[unsigned(Stage::Easu)] && pipelines_[unsigned(Stage::Rcas)] &&
        (display_==rgba || (pipelines_[unsigned(Stage::EasuRGBA)] && pipelines_[unsigned(Stage::RcasRGBA)]));
}

void PostProcess::disable_fsr() noexcept {
    if (aa_) SDL_ReleaseGPUTexture(device_,std::exchange(aa_,nullptr));
    if (enlarged_) SDL_ReleaseGPUTexture(device_,std::exchange(enlarged_,nullptr));
    output_width_=output_height_=0;
    strength_=0;
}

bool PostProcess::prepare_fsr(Uint32 width,Uint32 height,float strength) {
    if (!size_.width || width<size_.width || height<size_.height ||
        width>2ull*size_.width || height>2ull*size_.height || !(strength>=0 && strength<=1))
        throw std::invalid_argument("Invalid FSR dimensions or sharpness");
    if (!supports_fsr() || (width==size_.width && height==size_.height)) {
        disable_fsr();
        return false;
    }
    if (!aa_) aa_=texture(device_,rgba,size_.width,size_.height);
    if (enlarged_ && (width!=output_width_ || height!=output_height_ || strength==0))
        SDL_ReleaseGPUTexture(device_,std::exchange(enlarged_,nullptr));
    if (strength>0 && !enlarged_) enlarged_=texture(device_,rgba,width,height);
    if (!aa_ || (strength>0 && !enlarged_)) {
        disable_fsr();
        return false;
    }
    output_width_=width;
    output_height_=height;
    strength_=strength;
    return true;
}

bool PostProcess::enable_history(bool enabled) {
    if (enabled && history_[0]) return true;
    invalidate();
    slot_=0;
    if (enabled && supports_history() && size_.width) {
        for (auto*& image:history_) {
            image=texture(device_,half,size_.width,size_.height);
            if (!image) break;
        }
        if (history_[1]) return true;
    }
    for (auto*& image:history_) if (image) SDL_ReleaseGPUTexture(device_,std::exchange(image,nullptr));
    return !enabled;
}

SDL_GPURenderPass* PostProcess::begin(SDL_GPUCommandBuffer* cmd,Stage stage,SDL_GPUTexture* target,
                                      std::span<const SDL_GPUTextureSamplerBinding> inputs,PostUniform u) const {
    const auto index=unsigned(stage);
    if (!cmd || !target || index>=pipelines_.size() || !pipelines_[index] || !u.data || !u.size)
        throw std::invalid_argument("Invalid post stage");
    for (const auto& entry:inputs)
        if (!entry.texture || entry.texture==target || !entry.sampler)
            throw std::invalid_argument("Invalid post sampling binding");
    SDL_GPUColorTargetInfo info{};
    info.texture=target;
    info.load_op=SDL_GPU_LOADOP_DONT_CARE;
    info.store_op=SDL_GPU_STOREOP_STORE;
    auto* pass=SDL_BeginGPURenderPass(cmd,&info,1,nullptr);
    if (!pass) fail("Post pass");
    SDL_BindGPUGraphicsPipeline(pass,pipelines_[index]);
    if (!inputs.empty()) SDL_BindGPUFragmentSamplers(pass,0,inputs.data(),Uint32(inputs.size()));
    SDL_PushGPUFragmentUniformData(cmd,0,u.data,u.size);
    SDL_DrawGPUPrimitives(pass,3,1,0,0);
    return pass;
}

void PostProcess::record(SDL_GPUCommandBuffer* cmd,Stage stage,SDL_GPUTexture* target,
                         std::span<const SDL_GPUTextureSamplerBinding> inputs,PostUniform u) const {
    SDL_EndGPURenderPass(begin(cmd,stage,target,inputs,u));
}

SDL_GPUTexture* PostProcess::resolve(SDL_GPUCommandBuffer* cmd,SDL_GPUSampler* sampler,PostUniform u,
                                     const Matrix& current,bool reuse) {
    if (!history_[0] || pending_ || (reuse && !valid_)) throw std::logic_error("Invalid temporal history");
    auto* read=reuse ? history_[slot_^1] : targets_.tone;
    SDL_GPUTextureSamplerBinding taps[]={{targets_.tone,sampler},{targets_.depth,sampler},{read,sampler}};
    record(cmd,Stage::Temporal,history_[slot_],taps,u);
    next_=current;
    pending_=true;
    return history_[slot_];
}

void PostProcess::finish(bool submitted) noexcept {
    if (!submitted || !pending_) { invalidate(); return; }
    previous_=next_;
    slot_^=1;
    valid_=true;
    pending_=false;
}

SDL_GPURenderPass* PostProcess::output(SDL_GPUCommandBuffer* cmd,SDL_GPUTexture* target,
                                      SDL_GPUTextureSamplerBinding source,PostUniform u,
                                      bool motion,bool capture) const {
    const auto stage=capture && display_!=rgba ? (motion?Stage::MotionCapture:Stage::Capture)
                                              : (motion?Stage::Motion:Stage::Output);
    return begin(cmd,stage,target,{&source,1},u);
}

SDL_GPURenderPass* PostProcess::fsr_output(SDL_GPUCommandBuffer* cmd,SDL_GPUTexture* target,
                                          SDL_GPUTextureSamplerBinding source,PostUniform u,
                                          bool motion,bool capture) const {
    if (!aa_) throw std::logic_error("FSR targets not prepared");
    // Reuse the capture-compatible output pipeline for AA at scene resolution.
    SDL_EndGPURenderPass(output(cmd,aa_,source,u,motion,true));
    const float w=float(output_width_), h=float(output_height_);
    const float extent[]{float(size_.width),float(size_.height),w,h};
    const bool convert=display_!=rgba;
    const bool offscreen=capture && convert;
    SDL_GPUTextureSamplerBinding tap{aa_,source.sampler};
    if (!enlarged_)
        return begin(cmd,offscreen?Stage::EasuRGBA:Stage::Easu,target,{&tap,1},PostUniform(extent));
    record(cmd,convert?Stage::EasuRGBA:Stage::Easu,enlarged_,{&tap,1},PostUniform(extent));
    tap.texture=enlarged_;
    const float sharpen[]{1.f/w,1.f/h,-std::log2(strength_),0.f};
    return begin(cmd,offscreen?Stage::RcasRGBA:Stage::Rcas,target,{&tap,1},PostUniform(sharpen));
}

Capture::~Capture() {
    if (mapped_) SDL_UnmapGPUTransferBuffer(device_,transfer_);
    if (transfer_) SDL_ReleaseGPUTransferBuffer(device_,transfer_);
    if (present_ && image_) SDL_ReleaseGPUTexture(device_,image_);
}

SDL_GPUTexture* Capture::prepare(SDL_GPUDevice* device,SDL_GPUTexture* drawable,Uint32 w,Uint32 h,bool offscreen) {
    if (device_ || !device || !drawable || !w || !h || w>UINT32_MAX/4u/h)
        throw std::invalid_argument("Invalid capture request");
    device_=device;
    width_=w; height_=h;
    present_=offscreen ? nullptr : drawable;
    image_=offscreen ? drawable : texture(device,rgba,w,h);
    if (!image_) fail("Capture target");
    SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,w*h*4u,0};
    transfer_=SDL_CreateGPUTransferBuffer(device,&info);
    if (!transfer_) fail("Capture download");
    return image_;
}

void Capture::download(SDL_GPUCommandBuffer* cmd) {
    if (!cmd || !transfer_ || recorded_) throw std::logic_error("Invalid capture download");
    if (present_) {
        SDL_GPUBlitInfo b{};
        b.source.texture=image_; b.source.w=width_; b.source.h=height_;
        b.destination.texture=present_; b.destination.w=width_; b.destination.h=height_;
        b.load_op=SDL_GPU_LOADOP_DONT_CARE;
        b.filter=SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(cmd,&b);
    }
    auto* pass=SDL_BeginGPUCopyPass(cmd);
    if (!pass) fail("Capture copy pass");
    SDL_GPUTextureRegion region{};
    region.texture=image_; region.w=width_; region.h=height_; region.d=1;
    SDL_GPUTextureTransferInfo destination{transfer_,0,width_,height_};
    SDL_DownloadFromGPUTexture(pass,&region,&destination);
    SDL_EndGPUCopyPass(pass);
    recorded_=true;
}

const void* Capture::pixels() {
    if (!recorded_) throw std::logic_error("Missing capture download");
    if (!mapped_) mapped_=SDL_MapGPUTransferBuffer(device_,transfer_,false);
    if (!mapped_) fail("Map capture");
    return mapped_;
}

} // namespace forzero::gpu
