#include "gpu/dynamic.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace forzero::gpu {
namespace {

Uint32 align4(Uint32 n) { return (n + 3u) & ~3u; }

// Round frequent small changes up, keeping large streaming buffers within
// one 64 KiB block of their high-water mark.
Uint32 allocation(Uint32 bytes) {
    const Uint32 block = bytes < 4096 ? 256 : bytes < 65536 ? 4096 : 65536;
    return bytes > UINT32_MAX - block ? bytes : (bytes + block - 1) & ~(block - 1);
}

void require(bool ok) {
    if (!ok) throw std::runtime_error(std::string("Dynamic upload: ") + SDL_GetError());
}

} // namespace

void DynamicBuffer::reset() noexcept {
    if (vertex_) SDL_ReleaseGPUBuffer(device_,vertex_);
    if (index_) SDL_ReleaseGPUBuffer(device_,index_);
    vertex_ = index_ = nullptr;
    vertex_bytes_ = index_bytes_ = 0;
    device_ = nullptr;
}

void DynamicUpload::reset() noexcept {
    if (staging_) SDL_ReleaseGPUTransferBuffer(device_,staging_);
    staging_ = nullptr;
    capacity_ = 0;
    device_ = nullptr;
}

Uint32 DynamicUpload::record(SDL_GPUDevice* device, SDL_GPUCommandBuffer* commands,
                             std::span<const DynamicWrite> writes, DynamicMask mask) {
    if (!device || !commands || (device_ && device_ != device))
        throw std::invalid_argument("Invalid dynamic upload device or commands");
    Uint32 total = 0;
    const auto add = [&](std::size_t a, std::size_t b) {
        if (a > UINT32_MAX - 3u - total || b > UINT32_MAX - 3u - total - a)
            throw std::length_error("Dynamic upload exceeds transfer limit");
        total += align4(Uint32(a + b));
    };
    for (const auto& w : writes) {
        if (!w.target || (w.target->device_ && w.target->device_ != device))
            throw std::invalid_argument("Invalid dynamic destination");
        for (auto* prev = writes.data(); prev != &w; ++prev)
            if (prev->target == w.target) throw std::invalid_argument("Repeated dynamic destination");
        add(w.vertices.size(),w.extra_vertices.size());
        add(w.indices.size(),w.extra_indices.size());
    }
    if (!mask.regions.empty()) {
        if (!mask.texture || !mask.width || !mask.height || mask.width > UINT32_MAX - 3u ||
            mask.pixels.size() / mask.width < mask.height)
            throw std::invalid_argument("Invalid R8 source");
        for (const auto r : mask.regions) {
            if (!r.w || !r.h || r.w > mask.width || r.x > mask.width - r.w ||
                r.h > mask.height || r.y > mask.height - r.h)
                throw std::invalid_argument("Invalid R8 region");
            if (r.h > (UINT32_MAX - total) / align4(r.w))
                throw std::length_error("R8 upload exceeds transfer limit");
            total += align4(r.w) * r.h;
        }
    }
    if (!total) return 0;

    // Only growth allocates bookkeeping. Keep all existing destinations
    // intact until the map, allocation and copy-pass setup have succeeded.
    const auto discard = [device](SDL_GPUBuffer* b) { SDL_ReleaseGPUBuffer(device,b); };
    using Buffer = std::unique_ptr<SDL_GPUBuffer,decltype(discard)>;
    struct Growth { SDL_GPUBuffer*& target; Uint32& size; Buffer replacement; Uint32 bytes; };
    std::vector<Growth> growth;
    auto reserve = [&](SDL_GPUBuffer*& buffer, Uint32& size, Uint32 bytes, SDL_GPUBufferUsageFlags usage) {
        if (bytes <= size) return;
        const SDL_GPUBufferCreateInfo info{usage,allocation(bytes),0};
        Buffer next(SDL_CreateGPUBuffer(device,&info),discard);
        require(bool(next));
        growth.push_back({buffer,size,std::move(next),info.size});
    };
    for (const auto& w : writes) {
        auto& t = *w.target;
        reserve(t.vertex_,t.vertex_bytes_,Uint32(w.vertices.size()+w.extra_vertices.size()),SDL_GPU_BUFFERUSAGE_VERTEX);
        reserve(t.index_,t.index_bytes_,Uint32(w.indices.size()+w.extra_indices.size()),SDL_GPU_BUFFERUSAGE_INDEX);
    }
    if (total > capacity_) {
        const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,allocation(total),0};
        auto* next = SDL_CreateGPUTransferBuffer(device,&info);
        require(next != nullptr);
        reset();
        device_ = device;
        staging_ = next;
        capacity_ = info.size;
    }

    auto* mapped = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(device,staging_,true));
    require(mapped != nullptr);
    Uint32 offset = 0;
    const auto stage = [&](auto a, auto b) {
        if (!a.empty()) std::memcpy(mapped+offset,a.data(),a.size());
        if (!b.empty()) std::memcpy(mapped+offset+a.size(),b.data(),b.size());
        offset += align4(Uint32(a.size()+b.size()));
    };
    for (const auto& w : writes) {
        stage(w.vertices,w.extra_vertices);
        stage(w.indices,w.extra_indices);
    }
    for (const auto r : mask.regions) {
        for (Uint32 y = 0; y < r.h; ++y) {
            std::memcpy(mapped+offset,mask.pixels.data()+std::size_t(r.y+y)*mask.width+r.x,r.w);
            offset += align4(r.w);
        }
    }
    SDL_UnmapGPUTransferBuffer(device,staging_);
    auto* copy = SDL_BeginGPUCopyPass(commands);
    require(copy != nullptr);
    for (auto& item : growth) {
        if (item.target) SDL_ReleaseGPUBuffer(device,item.target);
        item.target = item.replacement.release();
        item.size = item.bytes;
    }
    offset = 0;
    const auto upload = [&](SDL_GPUBuffer* dst, Uint32 bytes) {
        if (!bytes) return;
        const SDL_GPUTransferBufferLocation src{staging_,offset};
        const SDL_GPUBufferRegion region{dst,0,bytes};
        SDL_UploadToGPUBuffer(copy,&src,&region,true);
        offset += align4(bytes);
    };
    for (const auto& w : writes) {
        auto& t = *w.target;
        if (t.vertex_ || t.index_) t.device_ = device;
        upload(t.vertex_,Uint32(w.vertices.size()+w.extra_vertices.size()));
        upload(t.index_,Uint32(w.indices.size()+w.extra_indices.size()));
    }
    for (const auto r : mask.regions) {
        const SDL_GPUTextureTransferInfo src{staging_,offset,align4(r.w),r.h};
        const SDL_GPUTextureRegion dst{mask.texture,0,0,r.x,r.y,0,r.w,r.h,1};
        SDL_UploadToGPUTexture(copy,&src,&dst,false);
        offset += align4(r.w)*r.h;
    }
    SDL_EndGPUCopyPass(copy);
    return total;
}

} // namespace forzero::gpu
