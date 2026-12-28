#pragma once

#include <SDL3/SDL.h>
#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>

namespace forzero {

// PowerManager.THERMAL_STATUS_* (0..6), not a temperature. A failed query
// must stay distinguishable from a device reporting no throttling (0).
inline int android_thermal_status() {
    if (SDL_GetAndroidSDKVersion()<29) return -1;
    auto* env=static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if (!env || env->ExceptionCheck()) return -1;
    if (env->PushLocalFrame(8)<0) {
        env->ExceptionClear();
        return -1;
    }
    auto activity=static_cast<jobject>(SDL_GetAndroidActivity());
    auto type=activity && !env->ExceptionCheck() ? env->GetObjectClass(activity) : nullptr;
    auto service=type ? env->GetMethodID(type,"getSystemService","(Ljava/lang/String;)Ljava/lang/Object;") : nullptr;
    auto name=service ? env->NewStringUTF("power") : nullptr;
    auto power=name ? env->CallObjectMethod(activity,service,name) : nullptr;
    auto manager=power && !env->ExceptionCheck() ? env->GetObjectClass(power) : nullptr;
    auto query=manager ? env->GetMethodID(manager,"getCurrentThermalStatus","()I") : nullptr;
    int status=query ? env->CallIntMethod(power,query) : -1;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        status=-1;
    }
    env->PopLocalFrame(nullptr);
    return status>=0 && status<=6 ? status : -1;
}

} // namespace forzero
#endif
