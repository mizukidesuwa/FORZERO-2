#include "gpu/dynamic.hpp"
#include "readback.hpp"

#include <array>
#include <cstdio>
#include <cstring>

namespace {
using namespace forzero::gpu;
using gpu_example::require;

void run(Device& gpu) {
    auto* device = gpu.get();
    const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D,SDL_GPU_TEXTUREFORMAT_R8_UNORM,
        SDL_GPU_TEXTUREUSAGE_SAMPLER,8,4,1,1,SDL_GPU_SAMPLECOUNT_1,0};
    auto release = [device](SDL_GPUTexture* texture) { SDL_ReleaseGPUTexture(device,texture); };
    std::unique_ptr<SDL_GPUTexture,decltype(release)> atlas(SDL_CreateGPUTexture(device,&info),release);
    require(bool(atlas),"Create mask");
    auto acquire = [device] {
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(&SDL_CancelGPUCommandBuffer)> cmd(
            SDL_AcquireGPUCommandBuffer(device),SDL_CancelGPUCommandBuffer);
        require(bool(cmd),"Acquire commands");
        return cmd;
    };
    auto bytes = [](const auto& a) { return std::as_bytes(std::span{a}); };
    DynamicUpload upload;
    DynamicBuffer body, instances;
    auto first = acquire();
    require(upload.record(device,first.get(),{})==0 && !upload.capacity(),"Empty batch");
    std::array<Uint32,2> vertices{1,2}, extra{3,4}, stream{91,92};
    std::array<Uint32,1> indices{5}, more{6};
    std::array<Uint8,32> pixels{};
    const DynamicRect whole[]{{0,0,8,4}};
    const DynamicWrite initial[]{{&body,bytes(vertices),bytes(indices),bytes(extra),bytes(more)},
                                 {&instances,bytes(stream)}};
    require(upload.record(device,first.get(),initial,{atlas.get(),8,4,pixels,whole})==64 &&
            !instances.indices(),"Batch with optional index stream");
    require(SDL_SubmitGPUCommandBuffer(first.release()),"Submit first batch");
    auto* old_v=body.vertices();
    auto* old_i=body.indices();
    const auto cap=upload.capacity();

    auto second = acquire();
    const DynamicRect invalid[]{{7,1,3,1}};
    const DynamicWrite duplicate[]{initial[0],initial[0]};
    try {
        upload.record(device,second.get(),duplicate);
        throw std::runtime_error("Accepted duplicate target");
    } catch (const std::invalid_argument&) {}
    try {
        upload.record(device,second.get(),initial,{atlas.get(),8,4,pixels,invalid});
        throw std::runtime_error("Accepted invalid mask region");
    } catch (const std::invalid_argument&) {}
    vertices={11,12};
    std::array<Uint8,32> expected{};
    pixels.fill(253);
    const DynamicRect patches[]{{2,1,3,2},{7,3,1,1}};
    for (const auto r : patches) for (Uint32 y=r.y; y<r.y+r.h; ++y)
        for (Uint32 x=r.x; x<r.x+r.w; ++x) expected[8*y+x]=pixels[8*y+x]=Uint8(8*y+x);
    const DynamicWrite update{&body,bytes(vertices),{},bytes(extra)};
    require(upload.record(device,second.get(),{&update,1},{atlas.get(),8,4,pixels,patches})==28 &&
            body.vertices()==old_v && body.indices()==old_i && upload.capacity()==cap,
            "Reuse after failed batches");

    // One wait after two submissions. Check the untouched index and instance
    // streams as well as all unchanged texels around the two R8 patches.
    const SDL_GPUTransferBufferCreateInfo dl{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,64,0};
    auto drop = [device](SDL_GPUTransferBuffer* b) { SDL_ReleaseGPUTransferBuffer(device,b); };
    std::unique_ptr<SDL_GPUTransferBuffer,decltype(drop)> download(SDL_CreateGPUTransferBuffer(device,&dl),drop);
    require(bool(download),"Create readback");
    auto* copy=SDL_BeginGPUCopyPass(second.get());
    require(copy!=nullptr,"Begin readback");
    auto read = [&](SDL_GPUBuffer* b, Uint32 size, Uint32 offset) {
        const SDL_GPUBufferRegion src{b,0,size};
        const SDL_GPUTransferBufferLocation dst{download.get(),offset};
        SDL_DownloadFromGPUBuffer(copy,&src,&dst);
    };
    read(body.vertices(),16,0);
    read(body.indices(),8,16);
    read(instances.vertices(),8,24);
    const SDL_GPUTextureRegion src{atlas.get(),0,0,0,0,0,8,4,1};
    const SDL_GPUTextureTransferInfo dst{download.get(),32,8,4};
    SDL_DownloadFromGPUTexture(copy,&src,&dst);
    SDL_EndGPUCopyPass(copy);
    require(gpu.submit_and_wait(second.release()),"Submit second batch");
    auto* out=static_cast<const Uint8*>(SDL_MapGPUTransferBuffer(device,download.get(),false));
    require(out!=nullptr,"Map readback");
    constexpr Uint32 expected_mesh[]{11,12,3,4,5,6,91,92};
    const bool match=!std::memcmp(out,expected_mesh,sizeof(expected_mesh)) &&
                     !std::memcmp(out+32,expected.data(),expected.size());
    SDL_UnmapGPUTransferBuffer(device,download.get());
    require(match,"Dynamic readback mismatch");

    auto third=acquire();
    const std::array<Uint32,256> big{};
    const DynamicWrite grow{&body,bytes(big)};
    upload.record(device,third.get(),{&grow,1});
    require(body.vertex_capacity()>=sizeof(big) && body.indices()==old_i && upload.capacity()>=sizeof(big),
            "Independent buffer growth");
    require(gpu.submit_and_wait(third.release()),"Submit larger stream");
    upload.reset();
    body.reset();
    require(!upload.capacity() && !body.vertex_capacity() && !body.index_capacity() &&
            !body.vertices() && !body.indices(),"Reset buffers");
    std::puts("[PASS] Dynamic mesh, instance, append, R8 patches, retry, growth and reset");
}
} // namespace

int main() {
    try {
        require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
        Device gpu;
        gpu.open(nullptr,PresentMode::Offscreen,true);
        run(gpu);
    } catch (const std::exception& e) {
        std::fprintf(stderr,"[FAIL] %s\n",e.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
