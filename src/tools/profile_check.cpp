#include "platform/client_lifecycle.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace forzero;
namespace fs = std::filesystem;

namespace {
void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}

struct Scratch {
    fs::path root = fs::temp_directory_path() / ("forzero-profile-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() { check(fs::create_directory(root), "profile scratch"); }
    ~Scratch() { std::error_code ec; fs::remove_all(root, ec); }
};

std::string bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    check(bool(in), "original file missing");
    return {std::istreambuf_iterator<char>(in), {}};
}

void background(ClientLifecycle& client, SDL_EventType type) {
    SDL_Event event{};
    event.type = type;
    check(SDL_PushEvent(&event) && client.pause() && !client.failed(), "background event");
}

void check_protected(const fs::path& path, const std::string& input) {
    std::ofstream(path, std::ios::binary) << input;
    PlayerProfile p;
    p.last_map = "whut";
    const ProfileFile file(path.string(), p);
    check(!file.loaded() && !file.writable() && p.last_map == "whut", "bad profile accepted");
    ClientLifecycle client(file);
    check(!client.checkpoint(p, true) && bytes(path) == input, "desktop replaced original");
    client.watch_background();
    check(client.mobile() && !client.checkpoint(p, false), "unsafe snapshot accepted");
    background(client, SDL_EVENT_WILL_ENTER_BACKGROUND);
    background(client, SDL_EVENT_TERMINATING);
    check(!client.checkpoint(p, true) && !save_player_profile(p, path.string()) &&
          bytes(path) == input && !fs::exists(path.string()+".tmp"), "damaged file overwritten");
}
} // namespace

int main() try {
    Scratch dir;
    const auto path = dir.root / "profile.json";
    check(SDL_Init(SDL_INIT_EVENTS), "SDL events");
    PlayerProfile p, saved;
    {
        const ProfileFile fresh(path.string(), p);
        check(!fresh.loaded() && fresh.writable(), "missing file treated as corrupt");
        ClientLifecycle desktop(fresh);
        p.last_map = "bloomsbury";
        check(desktop.checkpoint(p, true), "initial save");
    }
    {
        const ProfileFile current(path.string(), p);
        check(current.loaded() && p.last_map == "bloomsbury", "new profile not readable");
        ClientLifecycle mobile(current);
        mobile.watch_background();
        p.last_map = "zzu";
        check(mobile.checkpoint(p, false), "checkpoint");
        p.last_map = "gdut";
        background(mobile, SDL_EVENT_WILL_ENTER_BACKGROUND);
        check(load_player_profile(path.string(), saved) && saved.last_map == "zzu", "live state leaked");
        check(mobile.checkpoint(p, false), "second checkpoint");
        background(mobile, SDL_EVENT_TERMINATING);
        check(load_player_profile(path.string(), saved) && saved.last_map == "gdut", "exit checkpoint");
    }
    std::ofstream(path) << R"({"tuning":{"gearTrim":0.25}})";
    const ProfileFile legacy(path.string(), p);
    check(legacy.loaded() && p.tuning.gear_trim == .25 && p.trail_tuning == p.tuning &&
          !load_player_profile(path.string(), saved, ProfileFormat::CurrentOnly), "legacy compatibility");
    check(legacy.save(p) && load_player_profile(path.string(), saved, ProfileFormat::CurrentOnly),
          "legacy upgrade");
    std::ofstream(path) << R"({"touchSwapped":true})";
    check(load_player_profile(path.string(), saved) && saved.touch_swapped, "legacy touch settings");
    for (const char* input : {"", "{\"schema\":", "[]", "null", "{}", R"({"unrelated":1})",
                              R"({"lastMap":0,"tuning":false,"parts":[]})",
                              R"({"schema":"forzero-profile-v9","lastMap":"whut"})",
                              R"({"schema":null,"tuning":{}})",
                              R"({"schema":"forzero-profile-v1","schema":"another"})"})
        check_protected(path, input);
    check(!ProfileFile(dir.root.string(), p).writable(), "directory treated as file");
    SDL_Quit();
    std::cout << "[PASS] New and legacy profiles, protected originals, exit and SDL background snapshots\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
