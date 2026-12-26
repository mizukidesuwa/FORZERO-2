#include "app/ride_bindings.hpp"
#include "platform/client_lifecycle.hpp"
#include "race/time_trial.hpp"
#include "render/hud_overlay.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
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
    const std::string label = "gate \"A\"\\\b\f\x01";
    {
        CustomRoute route;
        route.name = label;
        route.gate_names = {label, "finish"};
        route.gates.resize(2);
        const auto route_path = dir.root / "routes" / "example.json";
        check(save_route_json(route, route_path.string()), "write escaped route");
        const auto read = load_route_json(route_path.string());
        check(read && read->name == label && read->gate_names == route.gate_names &&
              bytes(route_path).find("\\b\\f\\u0001") != std::string::npos, "route string escaping");
    }
    {
        const ProfileFile fresh(path.string(), p);
        check(!fresh.loaded() && fresh.writable(), "missing file treated as corrupt");
        ClientLifecycle desktop(fresh);
        p.last_map = "bloomsbury";
        p.last_route = label;
        check(desktop.checkpoint(p, true), "initial save");
    }
    {
        const ProfileFile current(path.string(), p);
        check(current.loaded() && p.last_map == "bloomsbury", "new profile not readable");
        check(p.last_route == label && bytes(path).find("\\b\\f\\u0001") != std::string::npos,
              "profile string escaping");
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
    check(p.audio_mix==AudioSettings{}, "legacy mix defaults");
    p.audio_mix.gains=audio_presets[2].gains;
    p.audio_mix.slots[2][Bell]={SlotMode::Original,60};
    p.audio_mix.slots[0][PersonalBest]={SlotMode::Silent,-1};
    check(legacy.save(p) && load_player_profile(path.string(),saved) &&
          saved.audio_mix==p.audio_mix, "mix and scoped sound settings");
    std::ofstream(path) << R"({"touchSwapped":true})";
    check(load_player_profile(path.string(), saved) && saved.touch_swapped, "legacy touch settings");
    for (const char* input : {"", "{\"schema\":", "[]", "null", "{}", R"({"unrelated":1})",
                              R"({"lastMap":0,"tuning":false,"parts":[]})",
                              R"({"schema":"forzero-profile-v9","lastMap":"whut"})",
                              R"({"schema":null,"tuning":{}})",
                              R"({"schema":"forzero-profile-v1","schema":"another"})"})
        check_protected(path, input);
    check(!ProfileFile(dir.root.string(), p).writable(), "directory treated as file");

    // Batch 4: RideBindings defaults (stick clicks unbound, west rewind, F3 intact), legacy migration,
    // custom persistence, clearing, collision checks, and HUD rendering.
    auto section_row_index = [](const RideBindings& b, bool controller) {
        const auto& rows = controller ? b.gamepad : b.keyboard;
        const int target = controller ? int(SDL_GAMEPAD_BUTTON_RIGHT_STICK) : int(SDL_SCANCODE_F3);
        for (int i = 0; i < int(rows.size()); ++i)
            if (rows[i].base == target) return i;
        return -1;
    };
    auto rewind_row_index = [](const RideBindings& b) {
        for (int i = 0; i < int(b.gamepad.size()); ++i)
            if (b.gamepad[i].base == SDL_GAMEPAD_BUTTON_LEFT_STICK) return i;
        return -1;
    };
    {
        RideBindings def;
        const int pad_sec = section_row_index(def, true);
        const int pad_rew = rewind_row_index(def);
        const int kb_sec = section_row_index(def, false);
        check(pad_sec >= 0 && pad_rew >= 0 && kb_sec >= 0, "binding rows present");
        check(def.gamepad[pad_sec].key == RideBindings::kUnbound &&
              def.gamepad[pad_sec].fallback == RideBindings::kUnbound, "R3 must be unbound by default");
        check(def.gamepad[pad_rew].key == SDL_GAMEPAD_BUTTON_WEST, "west button rewinds by default");
        check(def.keyboard[kb_sec].key == SDL_SCANCODE_F3, "keyboard F3 default intact");
        check(RideBindings::translate(def.gamepad, SDL_GAMEPAD_BUTTON_RIGHT_STICK) == -1,
              "default R3 must translate to ignored");
        check(RideBindings::translate(def.gamepad, SDL_GAMEPAD_BUTTON_INVALID) == -1,
              "invalid button must never match unbound entry");
        check(RideBindings::translate(def.gamepad, SDL_GAMEPAD_BUTTON_LEFT_STICK) == -1,
              "default L3 must translate to ignored");
        check(RideBindings::translate(def.gamepad, SDL_GAMEPAD_BUTTON_WEST) ==
              SDL_GAMEPAD_BUTTON_LEFT_STICK, "west button maps to the persisted rewind action");
        check(RideBindings::translate(def.keyboard, SDL_SCANCODE_F3) == SDL_SCANCODE_F3,
              "default F3 must still translate to segment practice");
        check(RideBindings::name(RideBindings::kUnbound, true) == "未绑定", "unbound label");
        check(def.save().empty(), "default bindings save empty");

        // Legacy empty profile and keyboard-only/other-gamepad custom profiles keep R3 unbound.
        const auto bind_path = dir.root / "bindings.json";
        PlayerProfile bp, loaded;
        bp.ride_bindings = "";
        check(save_player_profile(bp, bind_path.string()) && load_player_profile(bind_path.string(), loaded),
              "save/load empty bindings");
        RideBindings b_empty;
        b_empty.load(loaded.ride_bindings);
        check(b_empty.gamepad[pad_sec].key == RideBindings::kUnbound, "empty legacy keeps R3 unbound");
        check(b_empty.gamepad[pad_rew].key == SDL_GAMEPAD_BUTTON_WEST, "legacy default moves to west");

        RideBindings occupied;
        occupied.pad = true;
        occupied.load("1 " + std::to_string(SDL_GAMEPAD_BUTTON_RIGHT_STICK) + " " +
                      std::to_string(SDL_GAMEPAD_BUTTON_WEST));
        check(occupied.gamepad[pad_sec].key == SDL_GAMEPAD_BUTTON_WEST &&
              occupied.gamepad[pad_rew].key == RideBindings::kUnbound, "legacy custom west takes priority");
        check(!occupied.reset(pad_rew), "single reset cannot take west from another action");
        RideBindings restored;
        restored.load(occupied.save());
        check(restored.save() == occupied.save(), "custom west survives resave");
        check(occupied.reset(pad_sec) && occupied.reset(pad_rew) && occupied.save().empty(),
              "single reset restores rewind after west is freed");

        bp.ride_bindings = "0 " + std::to_string(SDL_SCANCODE_F3) + " " + std::to_string(SDL_SCANCODE_F6) +
                           " 1 " + std::to_string(SDL_GAMEPAD_BUTTON_DPAD_UP) + " " +
                           std::to_string(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) + " ";
        check(save_player_profile(bp, bind_path.string()) && load_player_profile(bind_path.string(), loaded),
              "save/load unrelated custom bindings");
        RideBindings b_other;
        b_other.load(loaded.ride_bindings);
        check(b_other.keyboard[kb_sec].key == SDL_SCANCODE_F6, "keyboard custom F6 preserved");
        check(b_other.gamepad[pad_sec].key == RideBindings::kUnbound, "unrelated legacy keeps R3 unbound");
        check(RideBindings::translate(b_other.gamepad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ==
              SDL_GAMEPAD_BUTTON_DPAD_UP, "other gamepad custom preserved");

        // Legacy explicitly customized segment practice (e.g. bound to LB) is preserved across reloads.
        bp.ride_bindings = "1 " + std::to_string(SDL_GAMEPAD_BUTTON_RIGHT_STICK) + " " +
                           std::to_string(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) + " ";
        check(save_player_profile(bp, bind_path.string()) && load_player_profile(bind_path.string(), loaded),
              "save/load legacy custom section binding");
        RideBindings b_leg;
        b_leg.load(loaded.ride_bindings);
        check(b_leg.gamepad[pad_sec].key == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "legacy LB preserved");
        check(RideBindings::translate(b_leg.gamepad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ==
              SDL_GAMEPAD_BUTTON_RIGHT_STICK, "custom LB triggers segment practice");
        check(RideBindings::translate(b_leg.gamepad, SDL_GAMEPAD_BUTTON_RIGHT_STICK) == -1,
              "original R3 ignored when bound to LB");
        bp.ride_bindings = b_leg.save();
        check(save_player_profile(bp, bind_path.string()) && load_player_profile(bind_path.string(), loaded),
              "resave custom section binding");
        RideBindings b_leg2;
        b_leg2.load(loaded.ride_bindings);
        check(b_leg2.gamepad[pad_sec].key == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "legacy LB survives resave");

        // Players can still explicitly opt back into R3, persist across reload, and later clear it.
        RideBindings b_r3;
        check(b_r3.bind(true, pad_sec, SDL_GAMEPAD_BUTTON_RIGHT_STICK), "explicit R3 opt-in allowed");
        check(RideBindings::translate(b_r3.gamepad, SDL_GAMEPAD_BUTTON_RIGHT_STICK) ==
              SDL_GAMEPAD_BUTTON_RIGHT_STICK, "explicit R3 triggers segment practice");
        check(!b_r3.bind(true, pad_rew, SDL_GAMEPAD_BUTTON_RIGHT_STICK), "R3 collision rejected");
        bp.ride_bindings = b_r3.save();
        check(save_player_profile(bp, bind_path.string()) && load_player_profile(bind_path.string(), loaded),
              "save/load explicit R3");
        RideBindings b_r3_reloaded;
        b_r3_reloaded.load(loaded.ride_bindings);
        check(b_r3_reloaded.gamepad[pad_sec].key == SDL_GAMEPAD_BUTTON_RIGHT_STICK,
              "explicit R3 persists across reload");

        // Single-row reset clears back to unbound without touching other custom bindings.
        b_r3_reloaded.pad = true;
        check(b_r3_reloaded.bind(true, pad_rew, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), "rewind rebind to LB");
        b_r3_reloaded.reset(pad_sec);
        check(b_r3_reloaded.gamepad[pad_sec].key == RideBindings::kUnbound, "single reset clears to unbound");
        check(b_r3_reloaded.gamepad[pad_rew].key == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
              "single reset preserves other binding");
        check(b_r3_reloaded.bind(true, pad_sec, RideBindings::kUnbound), "explicit clear allowed");
        check(b_r3_reloaded.bind(true, pad_rew, SDL_GAMEPAD_BUTTON_RIGHT_STICK), "freed R3 bindable elsewhere");
        b_r3_reloaded.reset();
        check(b_r3_reloaded.gamepad[pad_rew].key == SDL_GAMEPAD_BUTTON_WEST, "full reset restores west");
        check(b_r3_reloaded.gamepad[pad_sec].key == RideBindings::kUnbound, "full reset restores unbound");
        check(b_r3_reloaded.save().empty(), "full reset saves empty");

        // Malformed saved strings do not crash or clobber defaults.
        RideBindings b_bad;
        b_bad.load("garbage 1 8 2 8 9");
        check(b_bad.gamepad[pad_sec].key == RideBindings::kUnbound, "malformed string keeps unbound");

        // HUD decoration & layout for Bindings and Guide screens (unbound, custom, explicit R3).
        auto check_binding_hud = [&](const RideBindings& b, const std::string& expected_label) {
            HudState hs;
            hs.menu.open = true;
            hs.menu.options_open = true;
            hs.menu.section = SettingsPage::Bindings;
            hs.input.controller = true;
            auto copy = b;
            copy.pad = true;
            copy.decorate(hs);
            check(hs.shortcut("按左摇杆") == RideBindings::name(b.gamepad[pad_rew].key, true),
                  "guide rewind shortcut matches binding");
            check(hs.shortcut("按右摇杆") == expected_label, "guide shortcut matches binding");
            bool found_row = false;
            for (const auto& row : hs.input.binding_rows)
                if (row.name == "区间练习") found_row = (row.detail == expected_label);
            check(found_row, "bindings row label matches");
            for (auto [w, h] : {std::pair{1280, 720}, std::pair{390, 844}}) {
                std::vector<UiButton> btns;
                auto verts = build_game_hud(hs, w, h, &btns);
                check(!verts.empty() && !btns.empty(), "bindings HUD rendered");
                for (const auto& v : verts) check(std::isfinite(v.x) && std::isfinite(v.y), "bindings finite HUD");
            }
            hs.menu.section = SettingsPage::Guide;
            auto guide_verts = build_game_hud(hs, 1280, 720);
            check(!guide_verts.empty(), "guide HUD rendered");
            for (const auto& v : guide_verts) check(std::isfinite(v.x) && std::isfinite(v.y), "guide finite HUD");
        };
        check_binding_hud(def, "未绑定");
        check_binding_hud(restored, "左面键");
        check_binding_hud(b_leg, "左肩键");
        check_binding_hud(b_r3, "按右摇杆");
    }

    SDL_Quit();
    std::cout << "[PASS] New and legacy profiles, protected originals, exit, SDL background snapshots and RideBindings\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
