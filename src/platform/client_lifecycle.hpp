#pragma once

#include "race/player_profile.hpp"
#include <SDL3/SDL.h>
#include <atomic>
#include <mutex>
#include <optional>

namespace forzero {

// SDL can suspend the game thread before the next event pump. Only publish
// complete, safe checkpoints. The OS callback never reads a live world or GPU.
class ClientLifecycle {
    const ProfileFile& file_;
    std::mutex mutex_;
    std::optional<PlayerProfile> safe_;
    bool watching_=false;
    std::atomic_bool paused_{},trim_{},failed_{};
    static bool SDLCALL watch(void* data, SDL_Event* e) {
        auto& self=*static_cast<ClientLifecycle*>(data);
        if(e->type==SDL_EVENT_LOW_MEMORY) self.trim_=true;
        if(e->type==SDL_EVENT_WILL_ENTER_BACKGROUND || e->type==SDL_EVENT_TERMINATING) {
            self.paused_=true;
            try {
                std::lock_guard lock(self.mutex_);
                if(self.safe_ && !self.file_.save(*self.safe_)) self.failed_=true;
            } catch(...) { self.failed_=true; }
        }
        return true;
    }
public:
    explicit ClientLifecycle(const ProfileFile& file) : file_(file) {}
    void watch_background() {
        if(!watching_) watching_=SDL_AddEventWatch(watch,this);
    }
    void detach() {
        if(watching_) SDL_RemoveEventWatch(watch,this);
        watching_=false;
    }
    ~ClientLifecycle() { detach(); }
    bool checkpoint(const PlayerProfile& profile, bool save) {
        if(!file_.writable()) return false;
        if(!watching_) return !save || file_.save(profile);
        std::lock_guard lock(mutex_);
        safe_=profile;
        return !save || file_.save(*safe_);
    }
    bool mobile() const { return watching_; }
    bool pause() { return paused_.exchange(false); }
    bool trim() { return trim_.exchange(false); }
    bool failed() { return failed_.exchange(false); }
};
} // namespace forzero
