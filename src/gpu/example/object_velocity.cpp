#include "gpu/object_velocity.hpp"
#include "gpu/scene.hpp"
#include "readback.hpp"

#include <cstdio>
#include <filesystem>

namespace {
using namespace forzero::gpu;
using gpu_example::require;

constexpr MotionMatrix translate(float x=0, float y=0, float z=0) {
    return {1,0,0,0, 0,1,0,0, 0,0,1,0, x,y,z,1};
}

void run(Device& device, const std::filesystem::path& dir) {
    auto* d=device.get();
    constexpr Uint32 w=64, h=32;
    auto release=[d](SDL_GPUTexture* image) { SDL_ReleaseGPUTexture(d,image); };
    auto texture=[&](SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage) {
        const SDL_GPUTextureCreateInfo info{SDL_GPU_TEXTURETYPE_2D,format,usage,w,h,1,1,SDL_GPU_SAMPLECOUNT_1,0};
        std::unique_ptr<SDL_GPUTexture,decltype(release)> image(SDL_CreateGPUTexture(d,&info),release);
        require(image!=nullptr,"Create target");
        return image;
    };
    auto velocity=texture(SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT,
                          SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    auto depth=texture(SDL_GPU_TEXTUREFORMAT_D32_FLOAT,SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    const SDL_GPUTransferBufferCreateInfo download{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,w*h*4,0};
    auto release_buffer=[d](SDL_GPUTransferBuffer* p){ SDL_ReleaseGPUTransferBuffer(d,p); };
    std::unique_ptr<SDL_GPUTransferBuffer,decltype(release_buffer)> pixels(
        SDL_CreateGPUTransferBuffer(d,&download),release_buffer);
    require(pixels!=nullptr,"Create readback buffer");

    Scene scene(d);
    Scene::Candidate upload(scene,256);
    constexpr float vertices[][3]{{-.25f,-.5f,.5f},{.25f,-.5f,.5f},{.25f,.5f,.5f},{-.25f,.5f,.5f}};
    constexpr Uint16 indices[]{0,1,2,0,2,3};
    const SurfaceMesh mesh{upload.buffer(SDL_GPU_BUFFERUSAGE_VERTEX,vertices,sizeof(vertices)),
                           upload.buffer(SDL_GPU_BUFFERUSAGE_INDEX,indices,sizeof(indices)),
                           SDL_GPU_INDEXELEMENTSIZE_16BIT};
    constexpr float oldVertices[][3]{{-.375f,-.5f,.5f},{.125f,-.5f,.5f},{.125f,.5f,.5f},{-.375f,.5f,.5f}};
    auto* old=upload.buffer(SDL_GPU_BUFFERUSAGE_VERTEX,oldVertices,sizeof(oldVertices));
    require(upload.advance(true),"Upload panel");
    scene.install(upload);

    ObjectVelocity objects;
    auto release_shader=[d](SDL_GPUShader* shader){ SDL_ReleaseGPUShader(d,shader); };
    using Shader=std::unique_ptr<SDL_GPUShader,decltype(release_shader)>;
    Shader vertex(device.load_shader(dir/"object_velocity.vert.spv",SDL_GPU_SHADERSTAGE_VERTEX,1,0),release_shader);
    Shader fragment(device.load_shader(dir/"object_velocity.frag.spv",SDL_GPU_SHADERSTAGE_FRAGMENT,0,0),release_shader);
    objects.create(d,vertex.get(),fragment.get(),sizeof(vertices[0]));
    vertex.reset();
    fragment.reset();

    const MotionPart actor{{1,18,1,2},42}, distant{{1,19,1,2},42};
    const MotionPart generated{{1,20,1,2},42,Deformation::Generated,false};
    enum class Case { Normal, Duplicate, Cancel, Rotation, Anchor, Paired };
    auto frame=[&](bool reuse, bool first, MotionPart part, Uint32 expected, Case mode=Case::Normal) {
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(&SDL_CancelGPUCommandBuffer)> cmd(
            SDL_AcquireGPUCommandBuffer(d),SDL_CancelGPUCommandBuffer);
        require(cmd!=nullptr,"Acquire commands");
        // Existing camera-only velocity is (+0.5,+0.5) everywhere. A flat
        // depth sample at 0.5 should reject the entire distant panel.
        SurfacePass clear;
        clear.begin(cmd.get(),{velocity.get(),depth.get(),{.5f,.5f,0,0},.5f});
        clear.end();
        auto camera=translate(first ? -.0625f : 0);
        auto model=first ? translate() : translate(.125f,.25f);
        if (first && mode==Case::Rotation) {
            // Revolve a component around its local origin. Perspective on
            // the previous frame varies across the quad, w = x + 1.71875.
            model={0,1,0,0, -1,0,0,0, 0,0,1,0, 0,0,0,1};
            camera[3]=1;
            camera[15]=1.71875f;
        }
        auto raster=camera;
        raster[12]+=(first ? -1.f : 1.f)/64.f;
        objects.begin(cmd.get(),velocity.get(),depth.get(),raster,camera,w,h,reuse);
        auto visible=[&] {
            if (mode==Case::Paired) {
                auto current=mesh;
                if (first) current.vertices=old;
                objects.add_anchor(part,model,current,{0,6,0},0,first ? nullptr : old);
            } else if (mode==Case::Anchor) objects.add_anchor(part,model,mesh,{0,6,0});
            else objects.add(part,model,mesh,{0,6,0},mode==Case::Rotation);
        };
        if (first) visible();
        objects.add(distant,translate(-.625f,0,-.25f),mesh,{0,6,0});
        objects.add(generated,translate(.625f),mesh,{0,6,0});
        objects.add({},translate(.625f),mesh,{0,6,0});
        if (!first) visible();
        if (mode==Case::Duplicate) visible();
        require(objects.end()==expected,"Matched draw count");
        if (mode==Case::Cancel) {
            require(SDL_CancelGPUCommandBuffer(cmd.release()),"Cancel frame");
            objects.invalidate();
            return;
        }
        auto* copy=SDL_BeginGPUCopyPass(cmd.get());
        require(copy!=nullptr,"Begin readback");
        SDL_GPUTextureRegion from{};
        from.texture=velocity.get();
        from.w=w; from.h=h; from.d=1;
        const SDL_GPUTextureTransferInfo to{pixels.get(),0,w,h};
        SDL_DownloadFromGPUTexture(copy,&from,&to);
        SDL_EndGPUCopyPass(copy);
        require(device.submit_and_wait(cmd.release()),"Submit object velocity");
        objects.commit();
        const auto* mapped=static_cast<const Uint16*>(SDL_MapGPUTransferBuffer(d,pixels.get(),false));
        require(mapped!=nullptr,"Map velocity");
        auto sample=[&](Uint32 x,Uint16 dx,Uint16 dy) {
            auto p=mapped+2*((h/2)*w+x);
            return p[0]==dx && p[1]==dy;
        };
        // Binary16 exact values. Translation + camera motion should give
        // (-6,+4) scene pixels regardless of the alternating half-pixel jitter.
        // With rotation the local sample (0,-.28125) went from
        // clip (.21875,0,*,2) to (.125,-.03125,*,1), i.e. (-0.5,-0.5).
        const bool center=expected!=2 ? sample(36,0x3800,0x3800) :
            mode==Case::Rotation ? sample(36,0xb800,0xb800) :
            mode==Case::Paired ? sample(36,0xc900,0x4400) : sample(36,0xc600,0x4400);
        const bool good=center && sample(12,0x3800,0x3800) && sample(52,0x3800,0x3800);
        SDL_UnmapGPUTransferBuffer(d,pixels.get());
        require(good,"Velocity direction, jitter cancellation and depth rejection");
    };
    frame(false,true,actor,0);
    frame(true,false,actor,2);
    auto changed=actor;
    ++changed.key.generation;
    frame(true,false,changed,1);
    ++changed.source;
    frame(true,false,changed,1);
    frame(true,false,changed,1,Case::Duplicate);
    frame(true,false,changed,1);
    frame(false,true,actor,0);
    frame(true,false,actor,2,Case::Cancel);
    frame(true,true,actor,0);
    frame(true,false,actor,2);
    frame(false,true,actor,0,Case::Rotation);
    frame(true,false,actor,2,Case::Rotation);
    auto procedural=generated;
    ++procedural.key.object;
    frame(false,true,procedural,0,Case::Anchor);
    frame(true,false,procedural,2,Case::Anchor);
    ++procedural.source;
    frame(true,false,procedural,1,Case::Anchor);
    procedural.corresponding_vertices=true;
    // The old local X is another four pixels left of the rigid prediction.
    frame(false,true,procedural,0,Case::Paired);
    frame(true,false,procedural,2,Case::Paired);
    ++procedural.key.generation;
    frame(true,false,procedural,1,Case::Paired);
    std::puts("[PASS] Object velocity, rotation, perspective, reorder, occlusion, jitter, generation, source, duplicates and cancellation");
}
} // namespace

int main(int argc,char** argv) {
    try {
        if (argc!=2) throw std::invalid_argument("Expected shader directory");
        require(SDL_Init(SDL_INIT_VIDEO),"Initialize SDL");
        forzero::gpu::Device device;
        device.open(nullptr,forzero::gpu::PresentMode::Offscreen,true);
        run(device,argv[1]);
    } catch (const std::exception& e) {
        std::fprintf(stderr,"[FAIL] %s\n",e.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
