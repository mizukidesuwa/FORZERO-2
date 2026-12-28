#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <span>
#include <type_traits>

namespace forzero::gpu {

// Pick one backend before allocating targets. A temporal upscaler can also
// resolve at native size. A spatial pass only runs for a real upscale.
enum class Upscaler { None, Fsr1, Fsr31 };
constexpr Upscaler select_upscaler(Upscaler request, bool scaled, bool spatial, bool temporal) {
    if (request==Upscaler::Fsr31 && temporal) return Upscaler::Fsr31;
    if (request!=Upscaler::None && scaled && spatial) return Upscaler::Fsr1;
    return Upscaler::None;
}

// Shaders and samplers are supplied by the host. Slots are numbered from zero.
// The vertex shader generates a full-screen triangle from the vertex index.
enum class PostStage : unsigned { Occlusion, Filter, Prefilter, Down, Up, Tone, Temporal,
                                 Output, Motion, Capture, MotionCapture, Easu, EasuRGBA, Rcas, RcasRGBA, Count };
struct PostShaders {
    SDL_GPUShader *vertex, *occlusion, *filter, *prefilter, *down, *up, *tone, *output, *motion;
    SDL_GPUShader* temporal = nullptr;
    SDL_GPUShader *easu = nullptr, *rcas = nullptr;
};

struct PostSize {
    Uint32 width, height, ao_step;
    bool bloom, full_bloom;
    bool operator==(const PostSize&) const = default;
};

struct PostTargets {
    SDL_GPUTexture *color{}, *depth{}, *wet{}, *tone{}, *occlusion{}, *filtered{};
    SDL_GPUTexture *near{}, *mid{}, *far{}, *up_mid{}, *up_near{};
    Uint32 wet_width{}, wet_height{}, w4{}, h4{}, w8{}, h8{}, w16{}, h16{};
};

struct PostUniform {
    const void* data;
    Uint32 size;
    template<class T> explicit PostUniform(const T& value) : data(&value),size(sizeof(T)) {
        static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);
    }
};

// All resources are owned by one render view. Handles are borrowed through
// the next resize/rebuild/reset. Release before closing the device.
class PostProcess {
public:
    PostProcess() = default;
    PostProcess(const PostProcess&) = delete;
    PostProcess& operator=(const PostProcess&) = delete;
    ~PostProcess() { reset(); }
    void create(SDL_GPUDevice*, const PostShaders&, SDL_GPUTextureFormat hdr, SDL_GPUTextureFormat display);
    void reset() noexcept;
    const PostTargets& resize(PostSize size);
    const PostTargets& targets() const { return targets_; }
    bool supports_history() const { return pipelines_[unsigned(PostStage::Temporal)] != nullptr; }
    bool enable_history(bool enabled);
    bool supports_fsr() const;
    // After resize, request the output extent and linear RCAS strength [0,1].
    // Zero strength skips RCAS. Disable on bypass to release both scratch images.
    bool prepare_fsr(Uint32 width,Uint32 height,float strength);
    void disable_fsr() noexcept;
    bool fsr_active() const { return aa_!=nullptr; }
    void invalidate() noexcept { valid_=pending_=false; }
    bool reusable() const { return valid_ && !pending_; }
    using Matrix = std::array<float,16>;
    const Matrix& previous() const { return previous_; }

    // Draws use one fragment uniform block. No implicit submission or wait.
    void record(SDL_GPUCommandBuffer*,PostStage,SDL_GPUTexture* target,
                std::span<const SDL_GPUTextureSamplerBinding>,PostUniform) const;
    // Resolve reads tone, depth and either the last submitted history or tone.
    // The caller supplies view continuity and commits only on successful submission.
    SDL_GPUTexture* resolve(SDL_GPUCommandBuffer*,SDL_GPUSampler*,PostUniform,const Matrix&,bool reuse);
    void finish(bool submitted) noexcept;
    // Returns an open pass for native-resolution overlays. End before readback.
    SDL_GPURenderPass* output(SDL_GPUCommandBuffer*,SDL_GPUTexture* target,
                              SDL_GPUTextureSamplerBinding source,PostUniform,bool motion,bool capture) const;
    // Same source and uniform as output(), with the host's scaling filter disabled.
    // The sampler must clamp to edge. Returns an open pass for the same overlays.
    SDL_GPURenderPass* fsr_output(SDL_GPUCommandBuffer*,SDL_GPUTexture* target,
                                  SDL_GPUTextureSamplerBinding source,PostUniform,bool motion,bool capture) const;
private:
    SDL_GPURenderPass* begin(SDL_GPUCommandBuffer*,PostStage,SDL_GPUTexture*,
                             std::span<const SDL_GPUTextureSamplerBinding>,PostUniform) const;
    SDL_GPUDevice* device_{};
    SDL_GPUTextureFormat hdr_{},display_{};
    std::array<SDL_GPUGraphicsPipeline*,unsigned(PostStage::Count)> pipelines_{};
    PostSize size_{};
    PostTargets targets_{};
    SDL_GPUTexture* history_[2]{};
    SDL_GPUTexture *aa_{}, *enlarged_{};
    Uint32 output_width_{},output_height_{};
    float strength_{};
    unsigned slot_{};
    bool pending_{},valid_{};
    Matrix previous_{},next_{};
};

// A screen capture reuses an offscreen RGBA8 output. On a window it renders
// to RGBA8 first and blits to the drawable. Read only after a successful fence.
class Capture {
public:
    Capture() = default;
    Capture(const Capture&) = delete;
    Capture& operator=(const Capture&) = delete;
    ~Capture();
    SDL_GPUTexture* prepare(SDL_GPUDevice*,SDL_GPUTexture* drawable,Uint32 w,Uint32 h,bool offscreen);
    void download(SDL_GPUCommandBuffer*);
    const void* pixels();
private:
    SDL_GPUDevice* device_{};
    SDL_GPUTexture *image_{}, *present_{};
    SDL_GPUTransferBuffer* transfer_{};
    Uint32 width_{},height_{};
    void* mapped_{};
    bool recorded_{};
};

} // namespace forzero::gpu
