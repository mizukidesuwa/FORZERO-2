#include "gpu/object_velocity.hpp"

#include <algorithm>
#include <stdexcept>
#include <tuple>

namespace forzero::gpu {

void ObjectVelocity::create(SDL_GPUDevice* device, SDL_GPUShader* vertex, SDL_GPUShader* fragment,
                            Uint32 stride) {
    if (stride < 3*sizeof(float)) throw std::invalid_argument("Invalid velocity vertex stride");
    reset();
    SDL_GPUVertexBufferDescription streams[]{{0,stride,SDL_GPU_VERTEXINPUTRATE_VERTEX,0},
                                             {1,stride,SDL_GPU_VERTEXINPUTRATE_VERTEX,0}};
    // Rigid geometry uses the same local position at both times.
    SDL_GPUVertexAttribute positions[]{{0,0,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,0},
                                       {1,0,SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,0}};
    SurfacePipelineInfo config{vertex,fragment,{streams,1,positions,2},
        SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SurfaceMode::Equal};
    solid_.create(device,config);
    config.cull = SDL_GPU_CULLMODE_BACK;
    culled_.create(device,config);
    config.cull = SDL_GPU_CULLMODE_NONE;
    config.layout.num_vertex_buffers = 2;
    positions[1].buffer_slot = 1;
    paired_.create(device,config);
}

void ObjectVelocity::reset() noexcept {
    invalidate();
    solid_.reset();
    culled_.reset();
    paired_.reset();
}

void ObjectVelocity::begin(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* velocity, SDL_GPUTexture* depth,
                           const MotionMatrix& raster, const MotionMatrix& camera,
                           Uint32 width, Uint32 height, bool reuse) {
    if (!ready() || commands_ || recorded_) throw std::logic_error("Invalid velocity frame state");
    if (!commands || !velocity || !depth || !width || !height)
        throw std::invalid_argument("Missing velocity target");
    if (!reuse || width!=width_ || height!=height_) submitted_.clear();
    commands_ = commands;
    targets_ = {velocity,depth,{},0,SDL_GPU_LOADOP_LOAD};
    raster_ = raster;
    camera_ = camera;
    width_ = width;
    height_ = height;
}

void ObjectVelocity::add(MotionPart part, const MotionMatrix& model, SurfaceMesh mesh,
                         IndexedDraw range, bool back_cull, std::array<float,4> deformation) {
    if (!commands_) throw std::logic_error("No velocity frame");
    if (!part.key.domain || !part.corresponding_vertices ||
        part.deformation==Deformation::Generated || !range.count) return;
    if (!mesh.vertices || !mesh.indices || mesh.attributes || mesh.instances)
        throw std::invalid_argument("Expected indexed velocity mesh");
    pending_.push_back({part,model,deformation,draws_.size()});
    draws_.push_back({mesh,range,back_cull});
}

void ObjectVelocity::add_anchor(MotionPart part, const MotionMatrix& parent, SurfaceMesh mesh,
                                IndexedDraw range, float min_depth, SDL_GPUBuffer* previous_vertices) {
    if (!commands_) throw std::logic_error("No velocity frame");
    if (!part.key.domain || !range.count) return;
    if (part.deformation!=Deformation::Generated || !(min_depth>=0 && min_depth<1) ||
        !mesh.vertices || !mesh.indices || mesh.attributes || mesh.instances ||
        (previous_vertices && (!part.corresponding_vertices || previous_vertices==mesh.vertices)))
        throw std::invalid_argument("Invalid velocity anchor");
    mesh.instances=previous_vertices; // Second per-vertex stream in paired_.
    pending_.push_back({part,parent,{},draws_.size(),min_depth});
    draws_.push_back({mesh,range,false});
}

Uint32 ObjectVelocity::end() {
    if (!commands_) throw std::logic_error("No velocity frame");
    // Reuse contiguous storage across frames. Match by identity rather than
    // draw order; a repeated key in either list cannot identify a surface.
    auto identity = [](const Sample& sample) {
        const auto& k = sample.part.key;
        return std::tie(k.domain,k.object,k.generation,k.part);
    };
    std::sort(pending_.begin(),pending_.end(),[&](const Sample& a,const Sample& b) {
        return identity(a)<identity(b);
    });
    auto ambiguous = [](const auto& list, std::size_t i) {
        return (i && list[i-1].part.key==list[i].part.key) ||
               (i+1<list.size() && list[i+1].part.key==list[i].part.key);
    };
    struct Uniform {
        MotionMatrix raster, camera, previous_camera, model, previous_model;
        std::array<float,4> deformation, previous_deformation, pixels;
    };
    SurfacePass pass;
    Uint32 count=0;
    float viewport_min=0;
    std::size_t j=0;
    for (std::size_t i=0; i<pending_.size(); ++i) {
        const auto& current = pending_[i];
        while (j<submitted_.size() && identity(submitted_[j])<identity(current)) ++j;
        if (j==submitted_.size()) break;
        const auto& previous = submitted_[j];
        if (current.part!=previous.part || current.min_depth!=previous.min_depth ||
            ambiguous(pending_,i) || ambiguous(submitted_,j)) continue;
        const auto& draw = draws_[current.draw];
        if (!count) pass.begin(commands_,targets_);
        if (viewport_min!=current.min_depth) {
            viewport_min=current.min_depth;
            const SDL_GPUViewport viewport{0,0,float(width_),float(height_),viewport_min,1.f};
            SDL_SetGPUViewport(pass.native(),&viewport);
        }
        pass.bind(draw.mesh.instances ? paired_ : draw.cull ? culled_ : solid_);
        const Uniform u{raster_,camera_,previous_camera_,current.model,previous.model,
                        current.deformation,previous.deformation,{.5f*width_,-.5f*height_,0,0}};
        pass.uniforms(&u,sizeof(u));
        pass.draw(draw.mesh,draw.range);
        ++count;
    }
    pass.end();
    commands_ = nullptr;
    targets_ = {};
    draws_.clear();
    recorded_ = true;
    return count;
}

void ObjectVelocity::commit() noexcept {
    if (!recorded_) return invalidate();
    submitted_.swap(pending_);
    pending_.clear();
    previous_camera_ = camera_;
    recorded_ = false;
}

void ObjectVelocity::invalidate() noexcept {
    commands_ = nullptr;
    targets_ = {};
    recorded_ = false;
    pending_.clear();
    submitted_.clear();
    draws_.clear();
}

} // namespace forzero::gpu
