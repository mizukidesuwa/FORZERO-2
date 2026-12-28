#pragma once

#include "gpu/surface.hpp"
#include <array>
#include <vector>

namespace forzero::gpu {

// One instance per view. Overwrite camera-only velocity at visible, matched
// surfaces. The host owns the colour/depth images, viewport and cut policy.
class ObjectVelocity {
public:
    // The vertex stream starts with a float3 position. The vertex shader may
    // implement a deformation using four host parameters for each frame.
    void create(SDL_GPUDevice* device, SDL_GPUShader* vertex, SDL_GPUShader* fragment,
                Uint32 stride);
    void reset() noexcept;

    // Borrow targets and meshes through end(). Both images must be initialized,
    // scene-sized RG16F velocity and D32F depth, with the same sample positions.
    // raster is the exact VP used for depth; camera excludes projection jitter.
    void begin(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* velocity, SDL_GPUTexture* depth,
               const MotionMatrix& raster, const MotionMatrix& camera,
               Uint32 width, Uint32 height, bool reuse);
    void add(MotionPart part, const MotionMatrix& model, SurfaceMesh mesh, IndexedDraw range,
             bool back_cull = false, std::array<float,4> deformation = {});
    // Generated surfaces normally track their parent alone. A host that can
    // guarantee vertex correspondence may supply the last submitted positions
    // with the same stride and indices. Borrowed through end(), never retained.
    void add_anchor(MotionPart part, const MotionMatrix& parent, SurfaceMesh mesh,
                    IndexedDraw range, float min_depth = 0, SDL_GPUBuffer* previous_vertices = nullptr);
    Uint32 end();

    // Commit after successful command submission only. Invalidate a failed
    // frame or a gap before resuming this view. Neither path waits for the GPU.
    void commit() noexcept;
    void invalidate() noexcept;
    bool ready() const noexcept { return solid_.get() && culled_.get() && paired_.get(); }

private:
    struct Sample {
        MotionPart part;
        MotionMatrix model;
        std::array<float,4> deformation;
        std::size_t draw;
        float min_depth{};
    };
    struct Draw {
        SurfaceMesh mesh;
        IndexedDraw range;
        bool cull;
    };
    SurfacePipeline solid_, culled_, paired_;
    SDL_GPUCommandBuffer* commands_{};
    SurfaceTargets targets_{};
    MotionMatrix raster_{}, camera_{}, previous_camera_{};
    Uint32 width_{}, height_{};
    std::vector<Sample> submitted_, pending_;
    std::vector<Draw> draws_;
    bool recorded_{};
};

} // namespace forzero::gpu
