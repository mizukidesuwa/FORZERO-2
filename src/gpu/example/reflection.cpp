#include "gpu/device.hpp"
#include "gpu/reflection.hpp"

#include <cstdio>
#include <memory>
#include <stdexcept>

namespace {
using namespace forzero::gpu;

void check(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

void run(Device& gpu) {
    // A 64 x 32 scissor at the top right in a 128 x 64 viewport.
    struct Point { double x,y,z; };
    constexpr std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    ReflectionRegion region;
    SDL_Rect bounds{};
    check(!region.scissor(128,64,0,0,bounds),"Empty region");
    region.add(identity, {{{-1,-1,2},{1,-1,2},{1,1,2},{-1,1,2}}});
    check(!region.scissor(128,64,0,0,bounds),"Receiver behind near plane");
    region.add(identity, {{{-1,0,2},{1,0,0},{1,1,0},{-1,1,2}}});
    check(region.scissor(128,64,0,0,bounds) && bounds.x==64 && bounds.y==0 &&
          bounds.w==64 && bounds.h==32,"Near-plane clipping");
    check(region.scissor(128,64,0,4,bounds) && bounds.x==60 && bounds.h==36,"Filter margin");
    ReflectionRegion strip;
    strip.add(identity, {{{0,0,0},{2,-1,0},{2,0,0},{0,.5,0}}});
    check(strip.scissor(128,64,0,0,bounds) && bounds.x==64 && bounds.y==16 &&
          bounds.w==64 && bounds.h==32,"Offscreen corner enlarged the reflection");
    ReflectionRegion full;
    full.add(identity, {{{-2,-2,0},{2,-2,0},{2,2,0},{-2,2,0}}});
    check(full.scissor(128,64,0,0,bounds) && bounds.w==128 && bounds.h==64,"Enclosing receiver lost");
    const SDL_Rect rect{64,0,64,32};
    const ReflectionClip clip(identity,128,64,rect,.05);
    auto inside=[&](Point p) { return clip.intersects(p,p); };
    check(inside({.4,.6,.5}) && !inside({-.3,.6,.4}) && !inside({.3,-.3,.8}),"Clip orientation");
    check(inside({-.05,-.05,.1}) && clip.intersects(Point{-1,-1,.2},Point{.2,.2,.3}),"Edge lost");

    PlanarReflection mirror;
    const ReflectionView view{{0,1,0},{0,0,1},5,1};
    const ReflectionLimits limits{.5,.25,.99};
    auto update=[&](const ReflectionView& v) { return mirror.needs_update(v,limits); };
    check(!mirror.target() && update(view),"Unused reflection allocated");
    auto* device=gpu.get();
    const auto format=gpu.output_format();
    mirror.resize(device,format,128,64);
    auto* target=mirror.target();
    check(target && update(view),"Missing target");
    auto record=[&](bool abandon) {
        std::unique_ptr<SDL_GPUCommandBuffer,decltype(&SDL_CancelGPUCommandBuffer)> commands(
            SDL_AcquireGPUCommandBuffer(device),SDL_CancelGPUCommandBuffer);
        check(commands!=nullptr,"Acquire reflection commands");
        mirror.begin(commands.get(),view,rect,{.25f,0,.5f,1});
        check(update(view),"Premature cache hit");
        if (abandon) {
            mirror.abort();
            return;
        }
        mirror.end();
        if (!gpu.submit_and_wait(commands.release())) {
            mirror.invalidate();
            throw std::runtime_error("Submit reflection");
        }
    };
    record(false);
    mirror.resize(device,format,128,64);
    check(mirror.target()==target && !update(view),"Lost reusable target");
    auto next=view;
    next.eye[0]=.25;
    check(!update(next),"Translation boundary");
    next.eye[0]+=.001;
    check(update(next),"Moving view");
    next=view;
    next.forward={1,0,0};
    check(update(next),"Turning view");
    next=view;
    next.seconds+=.5;
    check(update(next),"Expired view");
    next.seconds=4;
    check(update(next),"Clock rewind");
    next=view;
    ++next.light_version;
    check(update(next),"Changed light");
    try {
        mirror.resize(device,format,0,32);
        throw std::runtime_error("Empty target accepted");
    } catch (const std::invalid_argument&) {}
    check(mirror.target()==target && !update(view),"Failed resize lost cache");
    mirror.invalidate();
    check(update(view),"Changed scene");
    record(true);
    check(update(view),"Aborted pass cached");
    record(false);
    mirror.resize(device,format,64,32);
    check(mirror.target()!=target && update(view),"Stale cache after resize");
    mirror.reset();
    check(!mirror.target() && update(view),"Disabled target retained");
    std::puts("[PASS] Scissored reflection, reuse, camera changes, abort and reset");
}
}

int main() {
    try {
        if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
        forzero::gpu::Device gpu;
        gpu.open(nullptr,forzero::gpu::PresentMode::Offscreen,true);
        run(gpu);
    } catch (const std::exception& e) {
        std::fprintf(stderr,"[FAIL] %s\n",e.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
