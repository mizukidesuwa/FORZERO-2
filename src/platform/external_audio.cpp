#include "platform/external_audio.hpp"
#include <SDL3/SDL.h>
#if defined(SDL_PLATFORM_WINDOWS)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <wrl/client.h>
#elif defined(SDL_PLATFORM_ANDROID)
#include <jni.h>
#elif defined(SDL_PLATFORM_IOS)
extern "C" bool FZOutsideAudio();
#endif

namespace forzero::audio {
bool outside_audio(bool opening,bool previous) {
#ifdef SDL_PLATFORM_WINDOWS
    (void)opening;
    struct Apartment {
        HRESULT state=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        ~Apartment() {if(SUCCEEDED(state)) CoUninitialize();}
    } apartment;
    using Microsoft::WRL::ComPtr;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> sessions;
    int count=0;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices))) ||
       FAILED(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,&device)) ||
       FAILED(device->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,nullptr,
                              reinterpret_cast<void**>(manager.GetAddressOf()))) ||
       FAILED(manager->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&count))) return previous;
    for(int i=0;i<count;++i) {
        ComPtr<IAudioSessionControl> session;
        ComPtr<IAudioSessionControl2> info;
        AudioSessionState state{};
        DWORD owner=0;
        if(FAILED(sessions->GetSession(i,&session)) || FAILED(session->GetState(&state)) ||
           state!=AudioSessionStateActive || FAILED(session.As(&info)) || info->IsSystemSoundsSession()==S_OK ||
           FAILED(info->GetProcessId(&owner)) || owner==GetCurrentProcessId()) continue;
        ComPtr<ISimpleAudioVolume> volume;
        BOOL muted=FALSE;
        float level=1;
        if(SUCCEEDED(session.As(&volume)) && ((SUCCEEDED(volume->GetMute(&muted)) && muted) ||
                                             (SUCCEEDED(volume->GetMasterVolume(&level)) && level==0))) continue;
        return true;
    }
    return false;
#elif defined(SDL_PLATFORM_ANDROID)
    // Once the SDL stream is open isMusicActive also sees our own audio.
    if(!opening) return previous;
    auto* env=static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if(!env || env->PushLocalFrame(3)<0) return previous;
    auto activity=static_cast<jobject>(SDL_GetAndroidActivity());
    auto type=activity?env->GetObjectClass(activity):nullptr;
    auto method=type?env->GetMethodID(type,"hasOutsideAudio","()Z"):nullptr;
    bool busy=method && env->CallBooleanMethod(activity,method);
    if(env->ExceptionCheck()) {env->ExceptionClear();busy=previous;}
    env->PopLocalFrame(nullptr);
    return busy;
#elif defined(SDL_PLATFORM_IOS)
    (void)previous;
    // SDL 3.4.18 defaults to Playback + MixWithOthers for output only.
    // The explicit "playback" hint would also interrupt other audio apps.
    (void)opening;
    return FZOutsideAudio();
#else
    (void)opening;
    return previous;
#endif
}
} // namespace forzero::audio
