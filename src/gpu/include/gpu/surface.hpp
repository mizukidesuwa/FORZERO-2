#pragma once

#include "gpu/indexed_draw.hpp"
#include "gpu/motion.hpp"

#include <SDL3/SDL.h>
#include <cstdint>
#include <span>

namespace forzero::gpu {

// Depth masks colour writes. Equal shades a matching prepass. Transparent
// and Additive test depth without writing it. Overlay has no depth target.
enum class SurfaceMode { Depth, Opaque, Equal, Transparent, Additive, Overlay };

struct SurfacePipelineInfo {
    SDL_GPUShader* vertex;
    SDL_GPUShader* fragment;
    SDL_GPUVertexInputState layout;
    SDL_GPUTextureFormat color;
    SDL_GPUTextureFormat depth;
    SurfaceMode mode = SurfaceMode::Opaque;
    SDL_GPUCullMode cull = SDL_GPU_CULLMODE_NONE;
    SDL_GPUCompareOp compare = SDL_GPU_COMPAREOP_GREATER; // Ignored for Equal.
    SDL_GPUFrontFace front = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    SDL_GPUPrimitiveType primitive = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
};

// Owns a single immutable pipeline. Shaders and layout are borrowed only for
// create(). Reset before closing the device. A failed create keeps the old one.
class SurfacePipeline {
public:
    SurfacePipeline() = default;
    SurfacePipeline(const SurfacePipeline&) = delete;
    SurfacePipeline& operator=(const SurfacePipeline&) = delete;
    ~SurfacePipeline() { reset(); }

    void create(SDL_GPUDevice* device, const SurfacePipelineInfo& info);
    void reset() noexcept;
    SDL_GPUGraphicsPipeline* get() const { return pipeline_; }
    SDL_GPUPrimitiveType primitive() const { return primitive_; }

private:
    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
    SDL_GPUPrimitiveType primitive_ = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
};

struct SurfaceTargets {
    SDL_GPUTexture* color;
    SDL_GPUTexture* depth;
    SDL_FColor clear_color{};
    float clear_depth = 0.f;
    SDL_GPULoadOp load = SDL_GPU_LOADOP_CLEAR; // LOAD to resume both targets.
    SDL_GPUStoreOp depth_store = SDL_GPU_STOREOP_STORE;
};

struct SurfaceSamplers {
    std::span<const SDL_GPUTextureSamplerBinding> vertex{};
    std::span<const SDL_GPUTextureSamplerBinding> fragment{};
};

// Direct or instanced line/triangle list, including vertex-ID-generated
// geometry. All input buffers, uniforms and samplers are borrowed per call.
struct PrimitiveDraw {
    std::uint32_t vertices, instances = 1;
    SDL_GPUBuffer* stream = nullptr;
    const void* vertex = nullptr;
    std::uint32_t vertex_bytes = 0;
    const void* fragment = nullptr;
    std::uint32_t fragment_bytes = 0;
    SurfaceSamplers samplers{};
};
void record_primitives(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass,
                       const SurfacePipeline& pipeline, const PrimitiveDraw& draw);

struct SurfaceMesh {
    SDL_GPUBuffer* vertices;
    SDL_GPUBuffer* indices;
    SDL_GPUIndexElementSize index_size = SDL_GPU_INDEXELEMENTSIZE_32BIT;
    SDL_GPUBuffer* attributes = nullptr; // Optional vertex storage slot 0.
    SDL_GPUBuffer* instances = nullptr;  // Optional second vertex stream.
};

struct SurfaceDrawStats {
    std::uint32_t calls = 0, triangles = 0;
};

// Borrows all resources and records into the caller's command buffer. End
// before submission. Mixing in other rendering via native() invalidates the
// cached pipeline. Rebind before drawing further surfaces.
class SurfacePass {
public:
    SurfacePass() = default;
    SurfacePass(const SurfacePass&) = delete;
    SurfacePass& operator=(const SurfacePass&) = delete;
    ~SurfacePass() { end(); }

    void begin(SDL_GPUCommandBuffer* commands, const SurfaceTargets& targets);
    void end() noexcept;
    SDL_GPURenderPass* native() { bound_ = nullptr; return pass_; }

    // bind() always sets the supplied samplers starting at slot 0. If the
    // same samplers are shared across draws, skip bind() while bound() is true.
    bool bound(const SurfacePipeline& pipeline) const { return bound_ && bound_ == pipeline.get(); }
    void bind(const SurfacePipeline& pipeline, SurfaceSamplers samplers = {});
    void uniforms(const void* vertex, std::uint32_t vertex_bytes,
                  const void* fragment = nullptr, std::uint32_t fragment_bytes = 0);
    // Writes the current object matrix into the caller's uniform block.
    // Optional previous data is reserved for a later velocity pass.
    void transform(const MotionInput& input, std::span<float,16> model) const;
    SurfaceDrawStats draw(const SurfaceMesh& mesh, std::span<const IndexedDraw> draws,
                          std::uint32_t instances = 1, std::uint32_t first_instance = 0);
    SurfaceDrawStats draw(const SurfaceMesh& mesh, IndexedDraw range,
                          std::uint32_t instances = 1, std::uint32_t first_instance = 0) {
        return draw(mesh, std::span<const IndexedDraw>(&range, 1), instances, first_instance);
    }

private:
    SDL_GPUCommandBuffer* commands_ = nullptr;
    SDL_GPURenderPass* pass_ = nullptr;
    SDL_GPUGraphicsPipeline* bound_ = nullptr;
    bool triangles_ = true;
};

} // namespace forzero::gpu
