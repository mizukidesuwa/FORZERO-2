#include "readback.hpp"
#include "gpu/surface.hpp"
#include <SDL3/SDL.h>

#include <cstdio>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>

namespace {

using gpu_example::require;

void draw(forzero::gpu::Device& gpu, const forzero::gpu::SurfacePipeline& pipeline, Uint32 w, Uint32 h) {
    gpu_example::render_and_check(gpu, w, h, [&](auto* cmd, auto* target) {
        if (gpu.offscreen_target(w, h) != target)
            throw std::runtime_error("Same-size target was replaced");
        SDL_GPUColorTargetInfo output{};
        output.texture = target;
        output.load_op = SDL_GPU_LOADOP_CLEAR;
        output.clear_color = {0, 0, 1, 1};
        output.store_op = SDL_GPU_STOREOP_STORE;
        auto* pass = SDL_BeginGPURenderPass(cmd, &output, 1, nullptr);
        require(pass != nullptr, "Begin render pass");
        forzero::gpu::record_primitives(cmd,pass,pipeline,{3});
        SDL_EndGPURenderPass(pass);
    }, [=](const Uint8* pixels) {
        auto matches = [pixels](Uint32 i, Uint8 red, Uint8 blue) {
            const auto* p = pixels + i*4;
            return p[0] == red && p[1] == 0 && p[2] == blue && p[3] == 255;
        };
        return matches(0, 0, 255) && matches(w*h-1, 0, 255) && matches(w*(h/2)+w/2, 255, 0);
    });
    std::printf("[PASS] %ux%u target reuse and RGBA readback\n", unsigned(w), unsigned(h));
}

void run(forzero::gpu::Device& gpu, const std::filesystem::path& directory) {
    auto* device = gpu.get();
    auto release_shader = [device](SDL_GPUShader* p) { SDL_ReleaseGPUShader(device, p); };
    using Shader = std::unique_ptr<SDL_GPUShader, decltype(release_shader)>;
    Shader vs(gpu.load_shader(directory / "triangle.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0), release_shader);
    require(vs != nullptr, "Load vertex shader");
    Shader fs(gpu.load_shader(directory / "triangle.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0), release_shader);
    require(fs != nullptr, "Load fragment shader");
    using namespace forzero::gpu;
    SurfacePipeline pipeline;
    SurfacePipelineInfo info{vs.get(),fs.get(),{},gpu.output_format(),SDL_GPU_TEXTUREFORMAT_INVALID,
                             SurfaceMode::Overlay};
    pipeline.create(device,info);
    auto* previous=pipeline.get();
    try {
        info.mode=SurfaceMode::Additive;
        pipeline.create(device,info);
        throw std::runtime_error("Accepted a missing depth format");
    } catch (const std::invalid_argument&) {}
    require(previous==pipeline.get(),"Keep overlay after invalid replacement");
    vs.reset();
    fs.reset();
    draw(gpu, pipeline, 64, 64);
    draw(gpu, pipeline, 128, 32);
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::invalid_argument("Expected shader directory");
        require(SDL_Init(SDL_INIT_VIDEO), "Initialize SDL");
        forzero::gpu::Device gpu;
        try {
            gpu.open(nullptr, forzero::gpu::PresentMode::Vsync);
            throw std::runtime_error("Presentation allowed without a window");
        } catch (const std::invalid_argument&) {}
        gpu.open(nullptr, forzero::gpu::PresentMode::Offscreen, true);
        require(gpu.get() != nullptr, "Open GPU device");
        run(gpu, argv[1]);
        gpu.close();
        gpu.close();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[FAIL] %s\n", error.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
