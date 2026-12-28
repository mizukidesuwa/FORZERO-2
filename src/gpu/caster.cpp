#include "gpu/caster.hpp"
#include <stdexcept>
#include <string>

namespace forzero::gpu {

void CasterPipeline::create(SDL_GPUDevice* device, const CasterPipelineInfo& info) {
    if (!device || !info.vertex || !info.fragment ||
        !info.layout.num_vertex_buffers || info.layout.num_vertex_buffers > 2 ||
        !info.layout.vertex_buffer_descriptions || !info.layout.vertex_attributes ||
        !info.layout.num_vertex_attributes)
        throw std::invalid_argument("Invalid shadow caster pipeline");
    SDL_GPUGraphicsPipelineCreateInfo pi{};
    pi.vertex_shader = info.vertex;
    pi.fragment_shader = info.fragment;
    pi.vertex_input_state = info.layout;
    pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pi.rasterizer_state.front_face = info.front;
    pi.rasterizer_state.cull_mode = info.cull;
    pi.rasterizer_state.enable_depth_bias = info.constant_bias != 0 || info.slope_bias != 0;
    pi.rasterizer_state.depth_bias_constant_factor = info.constant_bias;
    pi.rasterizer_state.depth_bias_slope_factor = info.slope_bias;
    pi.target_info.has_depth_stencil_target = true;
    pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    pi.depth_stencil_state.enable_depth_test = true;
    pi.depth_stencil_state.enable_depth_write = true;
    pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    auto* next = SDL_CreateGPUGraphicsPipeline(device, &pi);
    if (!next) throw std::runtime_error(std::string("Shadow caster pipeline: ") + SDL_GetError());
    reset();
    device_ = device;
    pipeline_ = next;
}

void CasterPipeline::reset() noexcept {
    if (pipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_);
    pipeline_ = nullptr;
    device_ = nullptr;
}

CasterPass::CasterPass(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass)
    : commands_(commands), pass_(pass) {
    if (!commands || !pass) throw std::invalid_argument("Missing shadow pass");
}

void CasterPass::uniforms(const void* data, std::uint32_t bytes) {
    if (!data || !bytes) throw std::invalid_argument("Missing caster uniforms");
    SDL_PushGPUVertexUniformData(commands_, 0, data, bytes);
}

void CasterPass::draw(const CasterPipeline& pipeline, const SurfaceMesh& mesh, IndexedDraw range,
                      std::uint32_t instances, std::uint32_t first_instance) {
    if (!range.count || !instances) return;
    if (!pipeline.get() || !mesh.vertices || !mesh.indices)
        throw std::invalid_argument("Missing caster pipeline or buffers");
    if (pipeline.get() != bound_) {
        bound_ = pipeline.get();
        SDL_BindGPUGraphicsPipeline(pass_, bound_);
        mesh_ = {};
    }
    // Culled meshes never reach this point. Disjoint visible spans reuse
    // the current buffers, including the optional per-instance stream.
    if (mesh.attributes && mesh.attributes != mesh_.attributes)
        SDL_BindGPUVertexStorageBuffers(pass_, 0, &mesh.attributes, 1);
    if (mesh.vertices != mesh_.vertices || mesh.instances != mesh_.instances) {
        const SDL_GPUBufferBinding vb[]{{mesh.vertices, 0}, {mesh.instances, 0}};
        SDL_BindGPUVertexBuffers(pass_, 0, vb, mesh.instances ? 2 : 1);
    }
    if (mesh.indices != mesh_.indices || mesh.index_size != mesh_.index_size) {
        const SDL_GPUBufferBinding ib{mesh.indices, 0};
        SDL_BindGPUIndexBuffer(pass_, &ib, mesh.index_size);
    }
    mesh_ = mesh;
    SDL_DrawGPUIndexedPrimitives(pass_, range.count, instances, range.first, Sint32(range.base), first_instance);
    ++stats_.calls;
    stats_.triangles += range.count / 3 * instances;
}

} // namespace forzero::gpu
