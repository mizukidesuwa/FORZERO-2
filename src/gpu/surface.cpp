#include "gpu/surface.hpp"
#include <algorithm>
#include <stdexcept>
#include <string>

namespace forzero::gpu {

void SurfacePipeline::create(SDL_GPUDevice* device, const SurfacePipelineInfo& info) {
    if (!device || !info.vertex || !info.fragment ||
        (info.primitive != SDL_GPU_PRIMITIVETYPE_TRIANGLELIST && info.primitive != SDL_GPU_PRIMITIVETYPE_LINELIST) ||
        info.color == SDL_GPU_TEXTUREFORMAT_INVALID ||
        (info.mode == SurfaceMode::Overlay) != (info.depth == SDL_GPU_TEXTUREFORMAT_INVALID) ||
        (info.layout.num_vertex_buffers && !info.layout.vertex_buffer_descriptions) ||
        (info.layout.num_vertex_attributes && !info.layout.vertex_attributes))
        throw std::invalid_argument("Invalid surface pipeline");

    SDL_GPUColorTargetDescription target{};
    target.format = info.color;
    if (info.mode == SurfaceMode::Depth) {
        target.blend_state.enable_color_write_mask = true;
        target.blend_state.color_write_mask = 0;
    } else if (info.mode == SurfaceMode::Transparent || info.mode == SurfaceMode::Overlay ||
               info.mode == SurfaceMode::Additive) {
        auto& blend = target.blend_state;
        blend.enable_blend = true;
        blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
        blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        if (info.mode == SurfaceMode::Overlay) {
            blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        } else if (info.mode == SurfaceMode::Additive) {
            blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        }
    }

    SDL_GPUGraphicsPipelineCreateInfo pipeline{};
    pipeline.vertex_shader = info.vertex;
    pipeline.fragment_shader = info.fragment;
    pipeline.vertex_input_state = info.layout;
    pipeline.primitive_type = info.primitive;
    pipeline.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipeline.rasterizer_state.front_face = info.front;
    pipeline.rasterizer_state.cull_mode = info.cull;
    pipeline.target_info.num_color_targets = 1;
    pipeline.target_info.color_target_descriptions = &target;
    pipeline.target_info.has_depth_stencil_target = info.mode != SurfaceMode::Overlay;
    pipeline.target_info.depth_stencil_format = info.depth;
    auto& depth = pipeline.depth_stencil_state;
    depth.enable_depth_test = pipeline.target_info.has_depth_stencil_target;
    depth.enable_depth_write = info.mode == SurfaceMode::Depth || info.mode == SurfaceMode::Opaque;
    depth.compare_op = info.mode == SurfaceMode::Equal ? SDL_GPU_COMPAREOP_EQUAL : info.compare;
    auto* next = SDL_CreateGPUGraphicsPipeline(device, &pipeline);
    if (!next) throw std::runtime_error(std::string("Surface pipeline: ") + SDL_GetError());
    reset();
    device_ = device;
    pipeline_ = next;
    primitive_ = info.primitive;
}

void SurfacePipeline::reset() noexcept {
    if (pipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_);
    pipeline_ = nullptr;
    device_ = nullptr;
}

void record_primitives(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass,
                       const SurfacePipeline& pipeline, const PrimitiveDraw& draw) {
    if (!draw.vertices || !draw.instances) return;
    if (!commands || !pass || !pipeline.get() || (draw.vertex_bytes && !draw.vertex) ||
        (draw.fragment_bytes && !draw.fragment))
        throw std::invalid_argument("Incomplete primitive draw");
    SDL_BindGPUGraphicsPipeline(pass, pipeline.get());
    const auto& samplers = draw.samplers;
    if (!samplers.vertex.empty())
        SDL_BindGPUVertexSamplers(pass, 0, samplers.vertex.data(), Uint32(samplers.vertex.size()));
    if (!samplers.fragment.empty())
        SDL_BindGPUFragmentSamplers(pass, 0, samplers.fragment.data(), Uint32(samplers.fragment.size()));
    if (draw.vertex_bytes) SDL_PushGPUVertexUniformData(commands, 0, draw.vertex, draw.vertex_bytes);
    if (draw.fragment_bytes) SDL_PushGPUFragmentUniformData(commands, 0, draw.fragment, draw.fragment_bytes);
    if (draw.stream) {
        SDL_GPUBufferBinding vertex{draw.stream, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vertex, 1);
    }
    SDL_DrawGPUPrimitives(pass, draw.vertices, draw.instances, 0, 0);
}

void SurfacePass::transform(const MotionInput& input, std::span<float,16> model) const {
    if (!input.current) throw std::invalid_argument("Missing current object transform");
    std::copy(input.current->begin(), input.current->end(), model.begin());
}

void SurfacePass::begin(SDL_GPUCommandBuffer* commands, const SurfaceTargets& targets) {
    if (pass_) throw std::logic_error("Surface pass already open");
    if (!commands || !targets.color || !targets.depth)
        throw std::invalid_argument("Missing surface command buffer or target");
    SDL_GPUColorTargetInfo color{};
    color.texture = targets.color;
    color.clear_color = targets.clear_color;
    color.load_op = targets.load;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPUDepthStencilTargetInfo depth{};
    depth.texture = targets.depth;
    depth.clear_depth = targets.clear_depth;
    depth.load_op = targets.load;
    depth.store_op = targets.depth_store;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    pass_ = SDL_BeginGPURenderPass(commands, &color, 1, &depth);
    if (!pass_) throw std::runtime_error(std::string("Surface pass: ") + SDL_GetError());
    commands_ = commands;
}

void SurfacePass::end() noexcept {
    if (pass_) SDL_EndGPURenderPass(pass_);
    pass_ = nullptr;
    commands_ = nullptr;
    bound_ = nullptr;
}

void SurfacePass::bind(const SurfacePipeline& pipeline, SurfaceSamplers samplers) {
    if (!pass_ || !pipeline.get()) throw std::logic_error("Missing surface pass or pipeline");
    if (!bound(pipeline)) {
        bound_ = pipeline.get();
        triangles_ = pipeline.primitive() == SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        SDL_BindGPUGraphicsPipeline(pass_, bound_);
    }
    if (!samplers.vertex.empty())
        SDL_BindGPUVertexSamplers(pass_, 0, samplers.vertex.data(), Uint32(samplers.vertex.size()));
    if (!samplers.fragment.empty())
        SDL_BindGPUFragmentSamplers(pass_, 0, samplers.fragment.data(), Uint32(samplers.fragment.size()));
}

void SurfacePass::uniforms(const void* vertex, std::uint32_t vertex_bytes,
                           const void* fragment, std::uint32_t fragment_bytes) {
    if (!bound_) throw std::logic_error("No surface pipeline bound");
    if ((vertex_bytes && !vertex) || (fragment_bytes && !fragment))
        throw std::invalid_argument("Missing surface uniform data");
    if (vertex_bytes) SDL_PushGPUVertexUniformData(commands_, 0, vertex, vertex_bytes);
    if (fragment_bytes) SDL_PushGPUFragmentUniformData(commands_, 0, fragment, fragment_bytes);
}

SurfaceDrawStats SurfacePass::draw(const SurfaceMesh& mesh, std::span<const IndexedDraw> draws,
                                   std::uint32_t instances, std::uint32_t first_instance) {
    if (!bound_) throw std::logic_error("No surface pipeline bound");
    if (draws.empty() || !instances) return {};
    if (!mesh.vertices || !mesh.indices) throw std::invalid_argument("Missing surface buffers");
    if (mesh.attributes) SDL_BindGPUVertexStorageBuffers(pass_, 0, &mesh.attributes, 1);
    const SDL_GPUBufferBinding vertices[]{{mesh.vertices, 0}, {mesh.instances, 0}};
    const SDL_GPUBufferBinding indices{mesh.indices, 0};
    SDL_BindGPUVertexBuffers(pass_, 0, vertices, mesh.instances ? 2 : 1);
    SDL_BindGPUIndexBuffer(pass_, &indices, mesh.index_size);
    SurfaceDrawStats stats{};
    for (auto range : draws) {
        SDL_DrawGPUIndexedPrimitives(pass_, range.count, instances, range.first, Sint32(range.base), first_instance);
        ++stats.calls;
        if (triangles_) stats.triangles += range.count / 3 * instances;
    }
    return stats;
}

} // namespace forzero::gpu
