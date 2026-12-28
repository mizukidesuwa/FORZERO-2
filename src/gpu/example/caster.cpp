#include "gpu/caster.hpp"
#include "gpu/scene.hpp"
#include "gpu/shadow.hpp"
#include "readback.hpp"

#include <cstdio>
#include <filesystem>

namespace {
using namespace forzero::gpu;
using gpu_example::require;

void run(Device& gpu, const std::filesystem::path& dir) {
    auto* device = gpu.get();
    constexpr Uint32 size = 64;
    ShadowMaps maps;
    maps.resize(device, size, size);

    // The last draw covers both small quads. Only the two closer instances
    // should retain their depth. The corner stays at the pass clear value.
    constexpr float vertices[][3]{
        {-.8f,-.8f,.75f}, {.8f,-.8f,.75f}, {.8f,.8f,.75f}, {-.8f,.8f,.75f},
        {-.2f,-.2f,.25f}, {.2f,-.2f,.25f}, {.2f,.2f,.25f}, {-.2f,.2f,.25f}
    };
    constexpr float offsets[][2]{{0,0},{-.5f,0},{.5f,0}};
    constexpr Uint16 narrow[]{0,1,2,0,2,3};
    constexpr Uint32 wide[]{0,1,2,0,2,3};
    Scene scene(device);
    Scene::Candidate upload(scene, 128);
    auto* vb = upload.buffer(SDL_GPU_BUFFERUSAGE_VERTEX, vertices, sizeof(vertices));
    auto* instances = upload.buffer(SDL_GPU_BUFFERUSAGE_VERTEX, offsets, sizeof(offsets));
    const SurfaceMesh small{vb, upload.buffer(SDL_GPU_BUFFERUSAGE_INDEX, narrow, sizeof(narrow)),
                            SDL_GPU_INDEXELEMENTSIZE_16BIT, nullptr, instances};
    const SurfaceMesh large{vb, upload.buffer(SDL_GPU_BUFFERUSAGE_INDEX, wide, sizeof(wide)),
                            SDL_GPU_INDEXELEMENTSIZE_32BIT, nullptr, instances};
    require(upload.advance(true), "Upload casters");
    scene.install(upload);

    auto free_shader = [device](SDL_GPUShader* p) { SDL_ReleaseGPUShader(device, p); };
    using Shader = std::unique_ptr<SDL_GPUShader, decltype(free_shader)>;
    Shader vs(gpu.load_shader(dir/"caster.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0), free_shader);
    Shader fs(gpu.load_shader(dir/"caster.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0), free_shader);
    const SDL_GPUVertexBufferDescription streams[]{
        {0, 3*sizeof(float), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0},
        {1, 2*sizeof(float), SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0}
    };
    const SDL_GPUVertexAttribute attrs[]{
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0},
        {1, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 0}
    };
    CasterPipeline pipeline;
    pipeline.create(device, {vs.get(), fs.get(), {streams,2,attrs,2}});
    vs.reset();
    fs.reset();

    const SDL_GPUTransferBufferCreateInfo transfer{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, size*size*4, 0};
    auto release = [device](SDL_GPUTransferBuffer* p) { SDL_ReleaseGPUTransferBuffer(device, p); };
    std::unique_ptr<SDL_GPUTransferBuffer, decltype(release)> download(
        SDL_CreateGPUTransferBuffer(device, &transfer), release);
    require(download != nullptr, "Create depth download");
    std::unique_ptr<SDL_GPUCommandBuffer, decltype(&SDL_CancelGPUCommandBuffer)> commands(
        SDL_AcquireGPUCommandBuffer(device), SDL_CancelGPUCommandBuffer);
    require(commands != nullptr, "Acquire depth commands");
    const FarShadowRequest request{0,0,5,1};
    try {
        CasterPass pass(commands.get(), maps.prepare_far(commands.get(), request));
        constexpr float light[]{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        pass.uniforms(light, sizeof(light));
        pass.draw(pipeline, small, {0,3,4}, 2, 1);
        pass.draw(pipeline, small, {3,3,4}, 2, 1);
        pass.draw(pipeline, small, {0,6,4}, 0);
        maps.end();
        require(gpu.submit_and_wait(commands.release()), "Submit first casters");
        commands.reset(SDL_AcquireGPUCommandBuffer(device));
        require(commands != nullptr, "Acquire remaining depth commands");
        CasterPass rest(commands.get(), maps.resume_far(commands.get(), request));
        rest.uniforms(light, sizeof(light));
        rest.draw(pipeline, large, {0,6,0});
        if (pass.stats().calls != 2 || pass.stats().triangles != 4 ||
            rest.stats().calls != 1 || rest.stats().triangles != 2)
            throw std::runtime_error("Incorrect shadow draw counts");
        maps.end();
    } catch (...) {
        maps.abort();
        throw;
    }
    auto* copy = SDL_BeginGPUCopyPass(commands.get());
    require(copy != nullptr, "Begin depth copy");
    SDL_GPUTextureRegion region{};
    region.texture = maps.far_target();
    region.w = size;
    region.h = size;
    region.d = 1;
    const SDL_GPUTextureTransferInfo dst{download.get(), 0, size, size};
    SDL_DownloadFromGPUTexture(copy, &region, &dst);
    SDL_EndGPUCopyPass(copy);
    require(gpu.submit_and_wait(commands.release()), "Submit caster depth");
    const auto* depth = static_cast<const float*>(SDL_MapGPUTransferBuffer(device, download.get(), false));
    require(depth != nullptr, "Map caster depth");
    const auto* row = depth + size*(size/2);
    const bool valid = row[16] == .25f && row[48] == .25f && row[32] == .75f && depth[0] == 1.f;
    SDL_UnmapGPUTransferBuffer(device, download.get());
    if (!valid || maps.needs_far_update(request))
        throw std::runtime_error("Unexpected caster depth or cache state");
    std::puts("[PASS] Instanced shadow depth, base vertex, 16/32-bit ranges and occlusion");
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::invalid_argument("Expected shader directory");
        require(SDL_Init(SDL_INIT_VIDEO), "Initialize SDL");
        forzero::gpu::Device gpu;
        gpu.open(nullptr, forzero::gpu::PresentMode::Offscreen, true);
        run(gpu, argv[1]);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "[FAIL] %s\n", e.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
