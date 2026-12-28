#pragma once

#include <SDL3/SDL.h>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>

namespace forzero {

// One user-initiated system picker at a time. The worker always receives a
// private, size-bounded local file, even for Android's non-seekable URIs.
// Jobs must not capture live game state. Apply runs only on the game thread
// and consumes its file before the scratch directory is removed.
class DocumentTransfer {
public:
    enum class Type { Archive, Story, Scene, Model, Skin, Sound, Playback, Sheet, Text, Map, Editor, Challenge, Result, Music, SoundPack, LegacyRide, Performance };
    using Operation=std::function<void(const std::filesystem::path&)>;
    DocumentTransfer(SDL_Window*,std::filesystem::path scratch,std::filesystem::path test_files={});
    ~DocumentTransfer();
    bool busy() const { return bool(request_); }
    void save(Type type,Operation write,std::string notice);
    void open(Type type,Operation read,Operation apply,std::string notice={});
    bool share_challenge(const std::string& json,bool result);
    std::optional<std::string> poll();
    void finish();
    static std::string input_name(Type type);
    std::string selected_stem() const;
private:
    struct Request;
    SDL_Window* window_;
    std::filesystem::path scratch_,test_files_;
    std::shared_ptr<Request> request_;
    std::future<void> worker_;
    Operation apply_;
    void start(Type,bool,Operation,Operation,std::string);
};
} // namespace forzero
