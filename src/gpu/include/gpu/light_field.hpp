#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>

namespace forzero::gpu {

// Geometry is projected by the caller into two square RGBA8/D16 targets.
// Radiance is optional. Its square RGBA8 atlas is allocated on first use.
struct FieldSize {
    std::uint32_t canopy, floor, atlas;
    bool operator==(const FieldSize&) const = default;
};

struct FieldRequest {
    std::uint64_t scene, light;
    std::array<int,3> origin;
    bool recenter, relight, volume;
    // Borrowed atlas-sized RGBA8 texture. Changing its identity refreshes
    // the volume. Invalidate before destroying it or replacing its contents.
    SDL_GPUTexture* visibility = nullptr;
};

struct FieldUpdate {
    bool geometry, gather, upload, inject;
};

struct FieldUniform {
    const void* data;
    std::uint32_t bytes;
};

// Borrowed only during record(). Shading uses fullscreen triangles and
// fragment uniform block 0. Gather samples canopy and floor, injection
// samples grid and floor plus optional visibility. Each bounce samples the
// preceding result and diffuse, receiving a float4 with pass number in x.
struct FieldBindings {
    SDL_GPUSampler* linear;
    SDL_GPUSampler* nearest;
    SDL_GPUGraphicsPipeline* gather;
    SDL_GPUGraphicsPipeline* inject;
    SDL_GPUGraphicsPipeline* bounce;
    FieldUniform lighting, radiance;
    SDL_GPUGraphicsPipeline* cached_inject = nullptr;
};

struct FieldSources {
    std::function<void(SDL_GPURenderPass*,bool canopy)> geometry;
    // Write atlas * atlas * 4 bytes directly into the mapped upload buffer.
    std::function<void(std::uint8_t*)> grid;
    std::function<void(std::uint8_t*)> visibility;
};

class LightField {
public:
    LightField();
    ~LightField();
    LightField(const LightField&) = delete;
    LightField& operator=(const LightField&) = delete;
    void resize(SDL_GPUDevice* device, FieldSize size);
    void reset() noexcept;
    void invalidate_volume() noexcept { volume_valid_ = false; }
    void invalidate() noexcept { valid_ = false; invalidate_volume(); }
    bool valid() const { return valid_; }
    bool volume_valid() const { return volume_valid_; }
    [[nodiscard]] FieldUpdate plan(const FieldRequest& request) const;
    // True when optional visibility staging succeeded or was not needed.
    // False records the uncached injection fallback. Invalidate after a
    // failed or abandoned submission. Reset before closing the device.
    bool record(SDL_GPUCommandBuffer* commands, const FieldRequest& request,
                const FieldBindings& bindings, const FieldSources& sources);
    SDL_GPUTexture* canopy() const;
    SDL_GPUTexture* floor() const;
    SDL_GPUTexture* irradiance() const;
    SDL_GPUTexture* volume() const;

private:
    struct Targets;
    struct Volume;
    std::unique_ptr<Targets> targets_;
    std::unique_ptr<Volume> volume_;
    FieldRequest previous_{};
    bool valid_ = false, volume_valid_ = false;
};

} // namespace forzero::gpu
