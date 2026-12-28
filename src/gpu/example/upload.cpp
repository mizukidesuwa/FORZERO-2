#include "gpu/device.hpp"
#include "gpu/scene.hpp"
#include "gpu/upload.hpp"
#include <SDL3/SDL.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

namespace {

using forzero::gpu::Device;
using forzero::gpu::Upload;

// The last mesh page shares space with the first row. Each layer spans pages.
constexpr Uint32 page = 64, mesh_bytes = 288, width = 8, height = 5, layers = 2;
constexpr Uint32 stride = width * 4, layer_bytes = stride * height;
using Data = std::array<Uint8, mesh_bytes + layers * layer_bytes>;

void require(bool ok, const char* action) {
    if (!ok) throw std::runtime_error(std::string(action) + ": " + SDL_GetError());
}

void readback(Device& gpu, SDL_GPUBuffer* mesh, SDL_GPUTexture* texture, const Data& source, const char* stage) {
    auto* device = gpu.get();
    const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, Uint32(source.size()), 0};
    auto release = [device](SDL_GPUTransferBuffer* p) { SDL_ReleaseGPUTransferBuffer(device, p); };
    std::unique_ptr<SDL_GPUTransferBuffer, decltype(release)> download(
        SDL_CreateGPUTransferBuffer(device, &info), release);
    require(download != nullptr, "Create download buffer");
    std::unique_ptr<SDL_GPUCommandBuffer, decltype(&SDL_CancelGPUCommandBuffer)> cmd(
        SDL_AcquireGPUCommandBuffer(device), SDL_CancelGPUCommandBuffer);
    require(cmd != nullptr, "Acquire download commands");
    auto* copy = SDL_BeginGPUCopyPass(cmd.get());
    require(copy != nullptr, "Begin download");
    const SDL_GPUBufferRegion vertices{mesh, 0, mesh_bytes};
    const SDL_GPUTransferBufferLocation dst{download.get(), 0};
    SDL_DownloadFromGPUBuffer(copy, &vertices, &dst);
    for (Uint32 layer = 0; layer < layers; ++layer) {
        const SDL_GPUTextureRegion image{texture, 0, layer, 0, 0, 0, width, height, 1};
        const SDL_GPUTextureTransferInfo pixels{download.get(), mesh_bytes + layer * layer_bytes, width, height};
        SDL_DownloadFromGPUTexture(copy, &image, &pixels);
    }
    SDL_EndGPUCopyPass(copy);
    require(gpu.submit_and_wait(cmd.release()), "Submit download");
    const void* bytes = SDL_MapGPUTransferBuffer(device, download.get(), false);
    require(bytes != nullptr, "Map download");
    const auto* actual = static_cast<const Uint8*>(bytes);
    std::size_t offset = 0;
    while (offset < source.size() && actual[offset] == source[offset]) ++offset;
    if (offset != source.size()) {
        std::fprintf(stderr, "Readback %s, %s, byte %zu: got %u, expected %u\n", stage,
                     offset < mesh_bytes ? "mesh" : "RGBA array", offset,
                     unsigned(actual[offset]), unsigned(source[offset]));
    }
    SDL_UnmapGPUTransferBuffer(device, download.get());
    if (offset != source.size()) throw std::runtime_error("Mesh or RGBA array readback mismatch");
}

void run(Device& gpu) {
    auto* device = gpu.get();
    const SDL_GPUBufferCreateInfo buffer_info{SDL_GPU_BUFFERUSAGE_VERTEX, mesh_bytes, 0};
    auto release_mesh = [device](SDL_GPUBuffer* p) { SDL_ReleaseGPUBuffer(device, p); };
    using Mesh = std::unique_ptr<SDL_GPUBuffer, decltype(release_mesh)>;
    Mesh mesh(SDL_CreateGPUBuffer(device, &buffer_info), release_mesh);
    require(mesh != nullptr, "Create mesh buffer");
    const SDL_GPUTextureCreateInfo image_info{SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREUSAGE_SAMPLER, width, height, layers, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    auto release_texture = [device](SDL_GPUTexture* p) { SDL_ReleaseGPUTexture(device, p); };
    std::unique_ptr<SDL_GPUTexture, decltype(release_texture)> image(
        SDL_CreateGPUTexture(device, &image_info), release_texture);
    require(image != nullptr, "Create RGBA array");

    Data source{};
    Upload empty(device, page);
    if (!empty.advance() || empty.block_count() || empty.staging_bytes())
        throw std::runtime_error("Empty upload queued work");
    for (auto slots : {std::size_t{0}, Upload::ring_size+1}) {
        try {
            (void)empty.advance(false, slots);
            throw std::runtime_error("Accepted invalid page count");
        } catch (const std::invalid_argument&) {}
    }
    bool rejected = false;
    try {
        Upload invalid(device, page);
        invalid.texture(image.get(), source.data(), page / 4 + 1, 1, 1, 4, false);
    } catch (const std::exception&) {
        rejected = true;
    }
    if (!rejected) throw std::runtime_error("Accepted a texture row larger than a page");

    Upload broken(device, page);
    broken.texture_rows(image.get(), source.data(), [](const void*, Uint8*, Uint32, Uint32) {
        throw std::runtime_error("Row decode failed");
    }, width, height, layers, 4, false);
    try {
        broken.finish();
        throw std::logic_error("Ignored row decode failure");
    } catch (const std::runtime_error& e) {
        if (std::string(e.what()) != "Row decode failed") throw;
    }
    try {
        broken.finish();
        throw std::runtime_error("Resumed a failed batch");
    } catch (const std::logic_error&) {}

    enum class Mode { Blocking, Serial, Nonblocking };
    Upload::Retirement retirement(device);
    // Warm up the serial page, reuse it for different data, then switch
    // back to nonblocking staging without keeping a second pool.
    Uint32 pattern = 0;
    for (Mode mode : {Mode::Blocking, Mode::Serial, Mode::Serial, Mode::Serial, Mode::Nonblocking}) {
        ++pattern;
        for (Uint32 i = 0; i < source.size(); ++i) source[i] = Uint8((i * 37 + pattern) % 251);
        {
            Upload upload(device, page, &retirement);
            upload.write(mesh.get(), source.data(), mesh_bytes);
            const auto* pixels = source.data() + mesh_bytes;
            if (mode != Mode::Nonblocking) {
                upload.texture(image.get(), pixels, width, height, layers, 4, false);
                if (mode == Mode::Serial) upload.finish_serial();
                else upload.finish();
            } else {
                upload.texture_rows(image.get(), pixels, [](const void* data, Uint8* dst, Uint32 row, Uint32 count) {
                    std::memcpy(dst, static_cast<const Uint8*>(data) + row * stride, count * stride);
                }, width, height, layers, 4, false);
                if (upload.advance()) throw std::runtime_error("Exceeded nonblocking page budget");
                const auto start = SDL_GetTicks();
                while (!upload.advance()) {
                    if (SDL_GetTicks() - start > 5000) throw std::runtime_error("Upload stalled");
                    SDL_Delay(1);
                }
            }
            const auto bytes = upload.staging_bytes();
            const auto pages = bytes / page;
            if (upload.block_count() != (source.size() + page - 1) / page ||
                bytes % page || !pages || pages > Upload::ring_size ||
                (mode == Mode::Serial && pages != 1) ||
                (mode == Mode::Blocking && pages != Upload::ring_size))
                throw std::runtime_error("Unexpected upload block or staging size");
        }
        // The next command on this queue must see every copy, even after
        // releasing the nonblocking uploader and its in-flight staging pages.
        readback(gpu, mesh.get(), image.get(), source,
                 mode == Mode::Blocking ? "blocking" : mode == Mode::Serial ? "serial" : "nonblocking");
        retirement.collect();
        if (retirement.pending()) throw std::runtime_error("Page fence retained after readback");
    }

    // Force the preceding fence to signal during row generation, so the
    // third submission must recycle a page on fast and slow devices alike.
    struct Rows { SDL_GPUDevice* device; const Uint8* data; } rows{device,source.data()+mesh_bytes};
    for (auto i = mesh_bytes; i < source.size(); ++i) source[i] ^= 0x5a;
    Upload reuse(device, page);
    reuse.texture_rows(image.get(), &rows, [](const void* data, Uint8* dst, Uint32 row, Uint32 count) {
        const auto& src = *static_cast<const Rows*>(data);
        require(SDL_WaitForGPUIdle(src.device), "Finish earlier test page");
        std::memcpy(dst, src.data + row * stride, count * stride);
    }, width, height, layers, 4, false);
    if (reuse.advance() || !reuse.advance() || reuse.staging_bytes() > 2 * page)
        throw std::runtime_error("Signalled upload pages were not recycled");
    readback(gpu, mesh.get(), image.get(), source, "page reuse");
    std::puts("[PASS] Paged mesh and RGBA uploads, fence reuse and readback");
}

void replace_scene(Device& gpu) {
    using forzero::gpu::Scene;
    Scene scene(gpu.get()), other(gpu.get());
    const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D_ARRAY, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREUSAGE_SAMPLER, width, height, layers, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    auto reject = [](Scene& target, Scene::Candidate& candidate) {
        try { target.install(candidate); }
        catch (const std::logic_error&) { return; }
        throw std::runtime_error("Installed invalid scene candidate");
    };
    Data a{}, b{};
    for (Uint32 i = 0; i < a.size(); ++i) {
        a[i] = Uint8(i * 17);
        b[i] = Uint8(i * 23 + 1);
    }
    Scene::Candidate initial(scene, page);
    auto* mesh = initial.buffer(SDL_GPU_BUFFERUSAGE_VERTEX, a.data(), mesh_bytes);
    auto* image = initial.texture(info, a.data() + mesh_bytes);
    reject(scene, initial);
    if (initial.bytes() != a.size() || !initial.advance(true) || initial.staging_bytes() != page)
        throw std::runtime_error("Unexpected blocking scene upload budget");
    reject(other, initial);
    scene.install(initial);
    reject(scene, initial);
    if (scene.bytes() != a.size() || scene.texture_count() != 1 || scene.buffer_count() != 1)
        throw std::runtime_error("Scene resource accounting mismatch");

    {
        Scene::Candidate canceled(scene, page);
        canceled.buffer(SDL_GPU_BUFFERUSAGE_VERTEX, b.data(), mesh_bytes);
        if (canceled.advance()) throw std::runtime_error("Expected a partial replacement");
        reject(scene, canceled);
    }
    readback(gpu, mesh, image, a, "after cancellation");
    {
        Scene::Candidate failed(scene, page);
        failed.buffer(SDL_GPU_BUFFERUSAGE_VERTEX, b.data(), mesh_bytes);
        failed.texture_rows(info, b.data(), [](const void*, Uint8*, Uint32, Uint32) {
            throw std::runtime_error("Scene decode failed");
        });
        try {
            (void)failed.advance(true);
            throw std::logic_error("Ignored scene decode failure");
        } catch (const std::runtime_error& e) {
            if (std::string(e.what()) != "Scene decode failed") throw;
        }
        reject(scene, failed);
    }
    readback(gpu, mesh, image, a, "after decode failure");

    {
        Scene::Candidate invalid(scene, page);
        auto bad = info;
        bad.num_levels = 2; // mip generation requires a color target
        try {
            invalid.texture(bad, b.data() + mesh_bytes);
            throw std::runtime_error("Invalid scene texture accepted");
        } catch (const std::invalid_argument&) {}
        try {
            (void)invalid.advance();
            throw std::runtime_error("Enqueued a failed candidate");
        } catch (const std::logic_error&) {}
        reject(scene, invalid);
    }
    Scene::Candidate next(scene, page);
    auto* new_mesh = next.buffer(SDL_GPU_BUFFERUSAGE_VERTEX, b.data(), mesh_bytes);
    auto* new_image = next.texture(info, b.data() + mesh_bytes);
    const auto start = SDL_GetTicks();
    const auto planned = next.block_count();
    if (planned <= Upload::ring_size) throw std::runtime_error("Expected a multi-round upload");
    while (!next.advance(false, 2)) {
        if (SDL_GetTicks() - start > 5000) throw std::runtime_error("Scene upload stalled");
        SDL_Delay(1);
    }
    if (!next.staging_bytes() || next.staging_bytes() % page ||
        next.staging_bytes() > 2 * page || next.block_count() != planned)
        throw std::runtime_error("Unexpected interactive scene upload budget");
    next.release_staging();
    readback(gpu, mesh, image, a, "before replacement");
    scene.install(next);
    readback(gpu, new_mesh, new_image, b, "after replacement");
    Scene::Candidate empty(scene);
    if (!empty.advance() || empty.staging_bytes()) throw std::runtime_error("Unexpected empty scene upload");
    scene.install(empty);
    if (scene.bytes() || scene.texture_count() || scene.buffer_count())
        throw std::runtime_error("Old scene resources retained");
    std::puts("[PASS] Scene replacement, cancellation, decode failure and retirement");
}

} // namespace

int main() {
    try {
        require(SDL_Init(SDL_INIT_VIDEO), "Initialize SDL");
        Device gpu;
        gpu.open(nullptr, forzero::gpu::PresentMode::Offscreen, true);
        run(gpu);
        replace_scene(gpu);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[FAIL] %s\n", error.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
