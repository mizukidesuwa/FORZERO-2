#pragma once

#include "gpu/surface.hpp"

namespace forzero::gpu {

// A depth-only triangle list for ShadowMaps. D32, clear to 1, LESS.
// Layout pointers and shaders are borrowed only for create().
struct CasterPipelineInfo {
    SDL_GPUShader* vertex;
    SDL_GPUShader* fragment;
    SDL_GPUVertexInputState layout;
    float constant_bias = 0;
    float slope_bias = 0;
    SDL_GPUCullMode cull = SDL_GPU_CULLMODE_NONE;
    SDL_GPUFrontFace front = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
};

class CasterPipeline {
public:
    CasterPipeline() = default;
    CasterPipeline(const CasterPipeline&) = delete;
    CasterPipeline& operator=(const CasterPipeline&) = delete;
    ~CasterPipeline() { reset(); }

    // Retains the old pipeline on failure. Reset before closing the device.
    void create(SDL_GPUDevice* device, const CasterPipelineInfo& info);
    void reset() noexcept;
    SDL_GPUGraphicsPipeline* get() const { return pipeline_; }

private:
    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
};

// One encoder per open depth pass. Borrows all handles, does not end or
// submit the pass. Do not interleave external bindings with this encoder.
// Supply the shader's vertex block at slot 0 when the transform changes.
class CasterPass {
public:
    CasterPass(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass);
    CasterPass(const CasterPass&) = delete;
    CasterPass& operator=(const CasterPass&) = delete;

    void uniforms(const void* data, std::uint32_t bytes);
    void draw(const CasterPipeline& pipeline, const SurfaceMesh& mesh, IndexedDraw range,
              std::uint32_t instances = 1, std::uint32_t first_instance = 0);
    SurfaceDrawStats stats() const { return stats_; }

private:
    SDL_GPUCommandBuffer* commands_;
    SDL_GPURenderPass* pass_;
    SDL_GPUGraphicsPipeline* bound_ = nullptr;
    SurfaceMesh mesh_{};
    SurfaceDrawStats stats_{};
};

} // namespace forzero::gpu
