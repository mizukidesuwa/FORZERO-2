#include "gpu/device.hpp"
#include "gpu/shadow.hpp"

#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
using namespace forzero::gpu;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void run(Device& gpu) {
    auto* device = gpu.get();
    ShadowMaps maps;
    maps.resize(device, 64, 128);
    auto* near_map = maps.near_target();
    auto* far_map = maps.far_target();
    check(near_map && far_map && near_map != far_map, "Missing shadow levels");

    // Real depth-only passes, with no geometry. The caller owns submission.
    auto frame = [&](FarShadowRequest request, bool update, bool abort = false) {
        check(maps.needs_far_update(request) == update, "Unexpected refresh decision");
        std::unique_ptr<SDL_GPUCommandBuffer, decltype(&SDL_CancelGPUCommandBuffer)> commands(
            SDL_AcquireGPUCommandBuffer(device), SDL_CancelGPUCommandBuffer);
        if (!commands) throw std::runtime_error(std::string("Acquire commands: ") + SDL_GetError());
        try {
            if (update) {
                maps.begin_far(commands.get(), request);
                request.force = false;
                check(maps.needs_far_update(request), "Far pass cached before end");
                if (abort) {
                    maps.abort();
                    return;
                }
                maps.end();
            }
            maps.begin_near(commands.get());
            maps.end();
        } catch (...) {
            maps.abort();
            throw;
        }
        if (!gpu.submit_and_wait(commands.release())) {
            maps.invalidate();
            throw std::runtime_error(std::string("Submit shadows: ") + SDL_GetError());
        }
        check(maps.needs_far_update(request) == !request.cache, "Unexpected cache state after pass");
    };

    const FarShadowRequest origin{1e8, -1e8, 5.0, 7};
    try {
        maps.begin_far(nullptr, origin);
        throw std::runtime_error("Accepted missing command buffer");
    } catch (const std::invalid_argument&) {}
    frame(origin, true);
    frame(origin, false);
    auto split = [&](bool cancel) {
        auto* cmd = SDL_AcquireGPUCommandBuffer(device);
        check(cmd!=nullptr,"Missing preparation commands");
        maps.prepare_far(cmd,origin);
        check(!maps.can_resume_far(origin),"Incomplete preparation");
        maps.end();
        check(maps.needs_far_update(origin) && maps.can_resume_far(origin),"Partial cache hit");
        auto changed=origin;
        ++changed.light_version;
        check(!maps.can_resume_far(changed),"Wrong light resumed");
        changed=origin;
        changed.x+=6;
        check(!maps.can_resume_far(changed),"Outdated centre resumed");
        changed=origin;
        changed.force=true;
        check(!maps.can_resume_far(changed),"Forced refresh resumed");
        changed=origin;
        changed.cache=false;
        check(!maps.can_resume_far(changed),"Disabled cache resumed");
        if (cancel) {
            maps.invalidate();
            SDL_CancelGPUCommandBuffer(cmd);
            check(!maps.can_resume_far(origin),"Cancelled preparation survived");
            return;
        }
        check(gpu.submit_and_wait(cmd),"Submit preparation");
        cmd=SDL_AcquireGPUCommandBuffer(device);
        changed=origin;
        changed.x+=1;
        maps.resume_far(cmd,changed);
        maps.end();
        check(gpu.submit_and_wait(cmd),"Submit completion");
        changed.x+=5;
        check(!maps.needs_far_update(origin) && maps.needs_far_update(changed),"Resume moved anchor");
    };
    split(true);
    split(false);
    auto moved = origin;
    moved.x += 3;
    moved.y += 4;
    frame(moved, false); // Exactly on the boundary. A hit must not move the anchor.
    moved.y += 0.00001;
    frame(moved, true);
    moved.light_version += std::uint64_t{1} << 40;
    frame(moved, true);
    moved.force = true;
    frame(moved, true);
    moved.force = false;
    frame(moved, false);

    maps.resize(device, 64, 128);
    check(maps.near_target() == near_map && maps.far_target() == far_map, "Replaced unchanged targets");
    try {
        maps.resize(device, 0, 256);
        throw std::runtime_error("Accepted empty shadow target");
    } catch (const std::invalid_argument&) {}
    check(maps.near_target() == near_map && maps.far_target() == far_map, "Lost targets on error");
    frame(moved, false);
    maps.resize(device, 96, 128);
    check(maps.near_target() != near_map && maps.far_target() == far_map, "Incorrect near resize");
    frame(moved, false);
    near_map = maps.near_target();
    maps.resize(device, 96, 256);
    check(maps.near_target() == near_map && maps.far_target() != far_map, "Incorrect far resize");
    frame(moved, true);

    moved.cache = false;
    frame(moved, true);
    moved.cache = true;
    frame(moved, true);
    maps.invalidate();
    frame(moved, true, true);
    frame(moved, true);
    maps.reset();
    check(!maps.near_target() && !maps.far_target() && maps.needs_far_update(moved), "Incomplete reset");
    maps.resize(device, 96, 256);
    frame(moved, true);
    std::puts("[PASS] Two shadow levels, selective resize, far cache boundaries and recovery");
}
} // namespace

int main() {
    try {
        if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
        forzero::gpu::Device gpu;
        gpu.open(nullptr, forzero::gpu::PresentMode::Offscreen, true);
        run(gpu);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "[FAIL] %s\n", e.what());
        SDL_Quit();
        return 1;
    }
    SDL_Quit();
    return 0;
}
