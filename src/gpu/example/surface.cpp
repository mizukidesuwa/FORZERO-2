#include "gpu/scene.hpp"
#include "gpu/surface.hpp"
#include "readback.hpp"

#include <array>
#include <cstdio>
#include <filesystem>

namespace {
using namespace forzero::gpu;
using gpu_example::require;

void run(Device& gpu, const std::filesystem::path& dir) {
    auto* device = gpu.get();
    constexpr Uint32 size = 96;
    constexpr auto format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    SDL_GPUTextureCreateInfo depth_info{SDL_GPU_TEXTURETYPE_2D, format,
        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, size, size, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    auto free_texture = [device](SDL_GPUTexture* p) { SDL_ReleaseGPUTexture(device, p); };
    std::unique_ptr<SDL_GPUTexture, decltype(free_texture)> depth(
        SDL_CreateGPUTexture(device, &depth_info), free_texture);
    require(depth != nullptr, "Create depth target");
    SDL_GPUSamplerCreateInfo sampler_info{};
    auto free_sampler = [device](SDL_GPUSampler* p) { SDL_ReleaseGPUSampler(device, p); };
    std::unique_ptr<SDL_GPUSampler, decltype(free_sampler)> sampler(
        SDL_CreateGPUSampler(device, &sampler_info), free_sampler);
    require(sampler != nullptr, "Create material sampler");

    // A sloping panel in front of a larger wall. Submit the wall last.
    constexpr float vertices[][3]{
        {-.32f,-.32f,.8f}, {.32f,-.32f,1.2f}, {.32f,.32f,1.2f}, {-.32f,.32f,.8f},
        {-1.6f,-1.6f,2}, {1.6f,-1.6f,2}, {1.6f,1.6f,2}, {-1.6f,1.6f,2}
    };
    constexpr Uint16 indices[]{0,1,2, 0,2,3};
    constexpr Uint8 red[]{255,0,0,255}, white[]{255,255,255,255};
    Scene scene(device);
    Scene::Candidate upload(scene, 64);
    SurfaceMesh mesh{
        upload.buffer(SDL_GPU_BUFFERUSAGE_VERTEX, vertices, sizeof(vertices)),
        upload.buffer(SDL_GPU_BUFFERUSAGE_INDEX, indices, sizeof(indices)),
        SDL_GPU_INDEXELEMENTSIZE_16BIT
    };
    const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, 1, 1, 1, SDL_GPU_SAMPLECOUNT_1, 0};
    const SDL_GPUTextureSamplerBinding panel[]{ {upload.texture(info, white), sampler.get()} };
    const SDL_GPUTextureSamplerBinding wall[]{ {upload.texture(info, red), sampler.get()} };
    require(upload.advance(true), "Upload surfaces");
    scene.install(upload);

    auto free_shader = [device](SDL_GPUShader* p) { SDL_ReleaseGPUShader(device, p); };
    using Shader = std::unique_ptr<SDL_GPUShader, decltype(free_shader)>;
    Shader vs(gpu.load_shader(dir/"surface.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0), free_shader);
    Shader fs(gpu.load_shader(dir/"surface.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1), free_shader);
    SDL_GPUVertexBufferDescription stream{0, 3*sizeof(float), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    SDL_GPUVertexAttribute attr{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0};
    SurfacePipelineInfo config{vs.get(), fs.get(), {&stream, 1, &attr, 1}, gpu.output_format(), format};
    SurfacePipeline opaque, prepass, equal, lines;
    opaque.create(device, config);
    config.mode = SurfaceMode::Depth;
    prepass.create(device, config);
    config.primitive = SDL_GPU_PRIMITIVETYPE_LINELIST;
    lines.create(device,config);
    config.primitive = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    config.mode = SurfaceMode::Equal;
    equal.create(device, config);
    auto* previous = equal.get();
    config.fragment = nullptr;
    try {
        equal.create(device, config);
        throw std::runtime_error("Invalid replacement accepted");
    } catch (const std::invalid_argument&) {}
    if (equal.get() != previous) throw std::runtime_error("Lost original pipeline");
    vs.reset();
    fs.reset();

    enum class Path { Opaque, DepthEqual, MaskOnly };
    for (Path path : {Path::Opaque, Path::DepthEqual, Path::MaskOnly}) {
        const bool split = path != Path::Opaque;
        const float shift = split ? .4f : -.4f;
        // Perspective with reversed depth, clip w = view z.
        const MotionMatrix projection{1,0,0,0, 0,1,0,0, 0,0,0,1, shift,0,.25f,0};
        const float green[]{0,1,0,1}, neutral[]{1,1,1,1};
        gpu_example::render_and_check(gpu, size, size, [&](auto* cmd, auto* target) {
            SurfacePass pass;
            SurfaceTargets targets{target, depth.get(), {0,0,1,1}};
            pass.begin(cmd, targets);
            auto draw = [&](const SurfacePipeline& pipeline) {
                // In the last case leave the panel unshaded. Its depth must
                // occlude the wall, with the original clear colour intact.
                if (path != Path::MaskOnly || &pipeline != &equal) {
                    pass.bind(pipeline, {{}, panel});
                    float model[16]{};
                    pass.transform(motion_input({},projection),model);
                    pass.uniforms(model,sizeof(model),green,sizeof(green));
                    const auto a = pass.draw(mesh, IndexedDraw{0,6,0});
                    if (a.calls != 1 || a.triangles != 2) throw std::runtime_error("Panel draw count");
                }
                pass.bind(pipeline, {{}, wall});
                pass.uniforms(projection.data(), sizeof(projection), neutral, sizeof(neutral));
                const auto b = pass.draw(mesh, IndexedDraw{0,6,4});
                if (b.calls != 1 || b.triangles != 2)
                    throw std::runtime_error("Unexpected draw counts");
            };
            if (split) {
                draw(prepass);
                pass.end();
                targets.load = SDL_GPU_LOADOP_LOAD;
                pass.begin(cmd, targets);
                draw(equal);
            } else {
                draw(opaque);
                pass.bind(lines, {{},wall});
                pass.uniforms(projection.data(),sizeof(projection),neutral,sizeof(neutral));
                const auto wire=pass.draw(mesh,IndexedDraw{0,6,0});
                if (wire.calls != 1 || wire.triangles != 0) throw std::runtime_error("Line draw count");
            }
            pass.end();
        }, [=](const Uint8* pixels) {
            auto solid = [&](Uint32 x, int channel) {
                const auto* p = pixels + 4 * (size * (size/2) + x);
                return p[channel] == 255 && p[3] == 255 && p[0]+p[1]+p[2] == 255;
            };
            return solid(split ? 67 : 29, path == Path::MaskOnly ? 2 : 1) &&
                   solid(split ? 29 : 67, 0) && solid(split ? 0 : 95, 2);
        });
    }
    std::puts("[PASS] Perspective, occlusion, material rebinding and resumed depth-equal pass");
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
