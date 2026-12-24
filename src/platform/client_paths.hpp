#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <stdexcept>

namespace forzero {

// Never write saves into the iOS bundle or Android's replaceable asset directory.
struct ClientPaths {
    std::string saves="saves";
    std::string shaders;

    ClientPaths() {
        namespace fs=std::filesystem;
#ifdef SDL_PLATFORM_ANDROID
        const auto* dir=SDL_GetAndroidInternalStoragePath();
        if (!dir) throw std::runtime_error(SDL_GetError());
        fs::current_path(fs::path(dir)/"content");
        saves=(fs::path(dir)/"saves").string();
        shaders="shaders";
#elif defined(SDL_PLATFORM_IOS)
        const char* base=SDL_GetBasePath();
        if (!base) throw std::runtime_error(SDL_GetError());
        fs::current_path(fs::path(base)/"content");
        char* dir=SDL_GetPrefPath("Forzero","Ride");
        if(!dir) throw std::runtime_error(SDL_GetError());
        saves=(fs::path(dir)/"saves").string();
        SDL_free(dir);
        shaders="shaders";
#else
        // A portable build keeps runtime data next to the executable.
        if(const auto* base=SDL_GetBasePath()) {
            const fs::path executable{std::u8string(reinterpret_cast<const char8_t*>(base))};
            if(fs::exists(executable/"baselines/hk-dam-r5/params.json")) {
                fs::current_path(executable);
                shaders="shaders";
            } else if(fs::exists(executable/"../baselines/hk-dam-r5/params.json") &&
                      fs::exists(executable/"shaders/hud.vert.spv")) {
                if (!fs::exists("baselines/hk-dam-r5/params.json")) fs::current_path(executable/"..");
                shaders=(executable/"shaders").string();
            }
        }
#endif
    }
};
} // namespace forzero
