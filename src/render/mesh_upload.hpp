#pragma once

#include "render/map_extras.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace forzero {

// A map owns the source spans until its last copy. Commands execute on the
// render thread, with no waits for page reuse during an interactive switch.
// Startup and one-off mesh uploads use the same plan with a blocking finish.
class MeshUpload {
    static constexpr Uint32 page_limit=8u*1024u*1024u;
    struct Page {
        SDL_GPUTransferBuffer* buffer=nullptr;
        SDL_GPUFence* fence=nullptr;
    };
    struct Copy {
        const void* data;
        Uint32 offset;
        SDL_GPUBufferRegion destination;
    };
    struct TextureCopy {
        const void* data;
        Uint32 offset,bytes;
        SDL_GPUTextureRegion destination;
        const SignGroupData* signs;
    };
    struct Block {
        std::vector<Copy> copies;
        std::vector<TextureCopy> textures;
        std::vector<SDL_GPUTexture*> mipmaps;
        Uint32 used=0;
    };
    SDL_GPUDevice* device_;
    const Uint32 size_;
    std::array<Page,3> pages_{};
    std::vector<Block> blocks_;
    std::vector<std::vector<std::uint32_t>> generated_;
    std::size_t current_=0;

    static void require(bool ok) {
        if(!ok) throw std::runtime_error(std::string("GPU mesh transfer failed: ")+SDL_GetError());
    }
    Block& reserve(Uint32 minimum) {
        if(blocks_.empty() || size_-blocks_.back().used<minimum) blocks_.emplace_back();
        return blocks_.back();
    }
    bool available(Page& page,bool blocking) {
        if(!page.fence) return true;
        if(blocking) require(SDL_WaitForGPUFences(device_,true,&page.fence,1));
        else if(!SDL_QueryGPUFence(device_,page.fence)) return false;
        SDL_ReleaseGPUFence(device_,page.fence);
        page.fence=nullptr;
        return true;
    }
    void submit(Page& page,const Block& block) {
        if(!page.buffer) {
            SDL_GPUTransferBufferCreateInfo info{};
            info.usage=SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            info.size=size_;
            page.buffer=SDL_CreateGPUTransferBuffer(device_,&info);
            require(page.buffer);
        }
        auto* mapped=static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(device_,page.buffer,false));
        require(mapped);
        for(const auto& c:block.copies) std::memcpy(mapped+c.offset,c.data,c.destination.size);
        try {
            for(const auto& c:block.textures) {
                const auto& d=c.destination;
                if(c.signs) c.signs->copy_rows(mapped+c.offset,d.layer*c.signs->height+d.y,d.h);
                else std::memcpy(mapped+c.offset,c.data,c.bytes);
            }
        } catch(...) {
            SDL_UnmapGPUTransferBuffer(device_,page.buffer);
            throw;
        }
        SDL_UnmapGPUTransferBuffer(device_,page.buffer);
        auto* cmd=SDL_AcquireGPUCommandBuffer(device_);
        require(cmd);
        auto* pass=SDL_BeginGPUCopyPass(cmd);
        if(!pass) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error("Cannot begin mesh copy pass");
        }
        for(const auto& copy:block.copies) {
            SDL_GPUTransferBufferLocation src{page.buffer,copy.offset};
            SDL_UploadToGPUBuffer(pass,&src,&copy.destination,false);
        }
        for(const auto& copy:block.textures) {
            const auto& r=copy.destination;
            SDL_GPUTextureTransferInfo src{page.buffer,copy.offset,r.w,r.h};
            SDL_UploadToGPUTexture(pass,&src,&r,false);
        }
        SDL_EndGPUCopyPass(pass);
        for(auto* texture:block.mipmaps) SDL_GenerateMipmapsForGPUTexture(cmd,texture);
        page.fence=SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        require(page.fence);
    }
public:
    explicit MeshUpload(SDL_GPUDevice* device,std::size_t bytes=page_limit)
        :device_(device),size_(Uint32(std::min<std::size_t>(bytes,page_limit))) {}
    MeshUpload(const MeshUpload&)=delete;
    std::size_t staging_bytes() const {
        return size_*std::count_if(pages_.begin(),pages_.end(),[](const Page& p){return p.buffer!=nullptr;});
    }
    ~MeshUpload() {
        for(auto& page:pages_) {
            if(page.fence) SDL_ReleaseGPUFence(device_,page.fence);
            if(page.buffer) SDL_ReleaseGPUTransferBuffer(device_,page.buffer);
        }
    }
    const std::vector<std::uint32_t>& keep(std::vector<std::uint32_t>&& indices) {
        return generated_.emplace_back(std::move(indices));
    }
    void write(SDL_GPUBuffer* dst,const void* src,Uint32 bytes) {
        Uint32 offset=0;
        while(offset<bytes) {
            auto& block=reserve(1);
            const auto count=std::min(bytes-offset,size_-block.used);
            block.copies.push_back({static_cast<const std::uint8_t*>(src)+offset,block.used,{dst,offset,count}});
            offset+=count;
            block.used+=count;
        }
    }
    // A layer may span pages. Generate mips only after its final row.
    void texture(SDL_GPUTexture* dst,const std::uint8_t* pixels,Uint32 w,Uint32 h,
                 Uint32 layers,Uint32 bpp,bool mipmap,const SignGroupData* signs=nullptr) {
        const Uint32 row=w*bpp;
        if(!w || !h || !layers || !row || row>size_ || (size_&3))
            throw std::runtime_error("Invalid texture transfer row");
        for(Uint32 layer=0;layer<layers;++layer) {
            for(Uint32 y=0;y<h;) {
                auto& block=reserve(row);
                const auto rows=std::min(h-y,(size_-block.used)/row);
                const auto bytes=rows*row;
                block.textures.push_back({pixels,block.used,bytes,{dst,0,layer,0,y,0,w,rows,1},signs});
                if(!signs) pixels+=bytes;
                y+=rows;
                block.used+=(bytes+3u)&~3u;
            }
        }
        if(mipmap) blocks_.back().mipmaps.push_back(dst);
    }
    bool advance(bool blocking=false) {
        const auto limit=blocking ? blocks_.size() : std::min(blocks_.size(),current_+pages_.size());
        while(current_<limit) {
            auto& page=pages_[current_%pages_.size()];
            if(!available(page,blocking)) return false;
            submit(page,blocks_[current_++]);
        }
        if(current_<blocks_.size()) return false;
        // Draws are submitted on this thread after the final upload. SDL
        // retains resources in flight, so only CPU reuse needs a fence.
        if(blocking) for(auto& page:pages_) available(page,true);
        return true;
    }
    void finish() { advance(true); }
};

} // namespace forzero
