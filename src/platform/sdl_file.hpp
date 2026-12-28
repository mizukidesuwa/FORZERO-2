#pragma once

#include "core/path_utf8.hpp"
#include <SDL3/SDL.h>

namespace forzero::sdl_file {

// Android SDL resolves relative names under internal storage, bypassing the
// content directory selected by ClientPaths. Only resolve local files here.
inline std::string absolute_utf8(const std::filesystem::path& path) {
    std::error_code ec;
    const auto file=std::filesystem::absolute(path,ec);
    if(ec) {
        SDL_SetError("Cannot resolve local file path: %s",ec.message().c_str());
        return {};
    }
    return path_utf8(file);
}

inline SDL_Surface* load_png(const std::filesystem::path& path) {
    const auto file=absolute_utf8(path);
    return file.empty() ? nullptr : SDL_LoadPNG(file.c_str());
}

inline bool load_wav(const std::filesystem::path& path,SDL_AudioSpec* spec,Uint8** data,Uint32* size) {
    const auto file=absolute_utf8(path);
    return !file.empty() && SDL_LoadWAV(file.c_str(),spec,data,size);
}

} // namespace forzero::sdl_file
