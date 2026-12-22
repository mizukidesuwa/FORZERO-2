#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace forzero {

// Bound host-visible transfer memory per load, regardless of map size. Small
// meshes share one submission. While one page is on the GPU, the next can be
// filled on the CPU. A caller can discard an unsubmitted batch on rollback.
class MeshUpload {
    static constexpr Uint32 page_limit=8u*1024u*1024u;
    struct Page {
        SDL_GPUTransferBuffer* buffer=nullptr;
        SDL_GPUFence* fence=nullptr;
    };
    struct Copy {
        Uint32 source;
        SDL_GPUBufferRegion destination;
    };
    SDL_GPUDevice* device_;
    std::array<Page,2> pages_{};
    unsigned current_=0;
    Uint32 size_,used_=0;
    std::uint8_t* mapped_=nullptr;
    std::vector<Copy> copies_;

    static void require(bool ok) {
        if(!ok) throw std::runtime_error(std::string("GPU mesh transfer failed: ")+SDL_GetError());
    }
    void wait(Page& page) {
        if(!page.fence) return;
        const auto ok=SDL_WaitForGPUFences(device_,true,&page.fence,1);
        SDL_ReleaseGPUFence(device_,page.fence);
        page.fence=nullptr;
        require(ok);
    }
    void map() {
        auto& page=pages_[current_];
        wait(page);
        if(!page.buffer) {
            SDL_GPUTransferBufferCreateInfo info{};
            info.usage=SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            info.size=size_;
            page.buffer=SDL_CreateGPUTransferBuffer(device_,&info);
            require(page.buffer);
        }
        mapped_=static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(device_,page.buffer,false));
        require(mapped_);
    }
    void submit() {
        if(copies_.empty()) return;
        auto& page=pages_[current_];
        SDL_UnmapGPUTransferBuffer(device_,page.buffer);
        mapped_=nullptr;
        auto* cmd=SDL_AcquireGPUCommandBuffer(device_);
        require(cmd);
        auto* pass=SDL_BeginGPUCopyPass(cmd);
        if(!pass) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error("Cannot begin mesh copy pass");
        }
        for(const auto& copy:copies_) {
            SDL_GPUTransferBufferLocation src{page.buffer,copy.source};
            SDL_UploadToGPUBuffer(pass,&src,&copy.destination,false);
        }
        SDL_EndGPUCopyPass(pass);
        page.fence=SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        require(page.fence);
        current_^=1u;
        copies_.clear();
        used_=0;
    }
public:
    explicit MeshUpload(SDL_GPUDevice* device,std::size_t bytes=page_limit)
        :device_(device),size_(Uint32(std::min<std::size_t>(bytes,page_limit))) {}
    MeshUpload(const MeshUpload&)=delete;
    ~MeshUpload() {
        if(mapped_) SDL_UnmapGPUTransferBuffer(device_,pages_[current_].buffer);
        for(auto& page:pages_) {
            if(page.fence) SDL_ReleaseGPUFence(device_,page.fence);
            if(page.buffer) SDL_ReleaseGPUTransferBuffer(device_,page.buffer);
        }
    }
    void write(SDL_GPUBuffer* dst,const void* src,Uint32 bytes) {
        Uint32 offset=0;
        while(offset<bytes) {
            if(!mapped_) map();
            const auto count=std::min(bytes-offset,size_-used_);
            std::memcpy(mapped_+used_,static_cast<const std::uint8_t*>(src)+offset,count);
            copies_.push_back({used_,{dst,offset,count}});
            offset+=count;
            used_+=count;
            if(used_==size_) submit();
        }
    }
    void finish() {
        submit();
        for(auto& page:pages_) wait(page);
    }
};
} // namespace forzero
