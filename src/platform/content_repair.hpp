#pragma once
#include "world/map_manager.hpp"
#include <SDL3/SDL.h>
#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>
#endif

namespace forzero {
#ifdef SDL_PLATFORM_ANDROID
// Called from SDL's game thread, never the Android UI thread.
inline int repair_content() {
    auto* env=static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if(!env) return -1;
    auto activity=static_cast<jobject>(SDL_GetAndroidActivity());
    auto type=activity ? env->GetObjectClass(activity) : nullptr;
    auto method=type ? env->GetMethodID(type,"repairContent","()I") : nullptr;
    int result=method ? env->CallIntMethod(activity,method) : -1;
    if(env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        result=-1;
    }
    if(type) env->DeleteLocalRef(type);
    if(activity) env->DeleteLocalRef(activity);
    return result;
}
#endif

inline std::unique_ptr<LoadedMapBundle> load_start_bundle(const MapDescriptor& map,FlyoverClearance clearance) {
#ifdef SDL_PLATFORM_ANDROID
    try {
        return load_map_bundle(map,clearance);
    } catch(const std::exception& e) {
        if(map.explicit_mesh || !map.mesh_path.ends_with("/scene.fzmb")) throw;
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"Startup map: %s",e.what());
        if(repair_content()<0)
            throw std::runtime_error("地图修复失败，请检查剩余空间后重新启动。个人存档已保留。");
    }
    try {
        return load_map_bundle(map,clearance);
    } catch(const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"Map retry: %s",e.what());
        throw std::runtime_error("无法加载地图，请用完整安装包覆盖更新。请勿卸载或清除应用数据。");
    }
#else
    return load_map_bundle(map,clearance);
#endif
}
} // namespace forzero
