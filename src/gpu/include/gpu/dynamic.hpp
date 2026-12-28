#pragma once

#include <SDL3/SDL.h>
#include <cstddef>
#include <span>

namespace forzero::gpu {

// One independently cycled vertex (or instance) stream with optional indices.
// Borrowed handles survive until growth or reset. Reset before device teardown.
class DynamicBuffer {
public:
    DynamicBuffer() = default;
    DynamicBuffer(const DynamicBuffer&) = delete;
    DynamicBuffer& operator=(const DynamicBuffer&) = delete;
    ~DynamicBuffer() { reset(); }

    SDL_GPUBuffer* vertices() const { return vertex_; }
    SDL_GPUBuffer* indices() const { return index_; }
    Uint32 vertex_capacity() const { return vertex_bytes_; }
    Uint32 index_capacity() const { return index_bytes_; }
    void reset() noexcept;

private:
    friend class DynamicUpload;
    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUBuffer *vertex_ = nullptr, *index_ = nullptr;
    Uint32 vertex_bytes_ = 0, index_bytes_ = 0;
};

// Each destination appears once per batch. Appended data follows the main
// stream contiguously without rewriting indices. Omitted streams are untouched.
struct DynamicWrite {
    DynamicBuffer* target;
    std::span<const std::byte> vertices, indices{}, extra_vertices{}, extra_indices{};
};

// Optional dirty regions from a tightly packed R8 image. The destination must
// have the same dimensions. Partial writes preserve all other texels.
struct DynamicRect { Uint32 x, y, w, h; };
struct DynamicMask {
    SDL_GPUTexture* texture = nullptr;
    Uint32 width = 0, height = 0;
    std::span<const Uint8> pixels{};
    std::span<const DynamicRect> regions{};
};

class DynamicUpload {
public:
    DynamicUpload() = default;
    DynamicUpload(const DynamicUpload&) = delete;
    DynamicUpload& operator=(const DynamicUpload&) = delete;
    ~DynamicUpload() { reset(); }

    // Borrow the inputs for this call only. Stage all writes in a single
    // cycled mapping and copy pass. Return staged bytes including alignment.
    // No submission or wait. If the caller abandons the commands it must
    // repeat any uploads that would otherwise be skipped as unchanged.
    Uint32 record(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands,
                  std::span<const DynamicWrite> writes, DynamicMask mask = {});
    Uint32 capacity() const { return capacity_; }
    void reset() noexcept;

private:
    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUTransferBuffer* staging_ = nullptr;
    Uint32 capacity_ = 0;
};

} // namespace forzero::gpu
