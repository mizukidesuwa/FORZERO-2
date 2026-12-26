#pragma once
#include "world/map_limits.hpp"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace forzero {

// Saves in the root stay where they are. Each imported session gets its own
// folder under profiles/. Changing the startup choice never retargets a live
// game, including autosave, races, background checkpoints and editor undo.
class ProfileArchive {
public:
    explicit ProfileArchive(std::filesystem::path root);
    static constexpr std::uint64_t profile_bytes=512ull*1024*1024;
    // Leave room for the ZIP directory and compression overhead at the limit.
    static constexpr std::uint64_t max_bytes=profile_bytes+map_limits::library_bytes
        +map_limits::index_bytes+(8ull<<20);
    std::filesystem::path active() const;
    std::string current_label() const;
    std::string next_label() const;
    bool change_pending() const { return current_!=next_; }
    void cycle(int direction);
    void create();
    void backup(const std::filesystem::path& new_file) const;
    void restore(const std::filesystem::path& archive);

private:
    std::filesystem::path root_;
    std::string current_,next_;
    std::vector<std::string> choices() const;
    void choose(const std::string& id);
    void add_profile(const std::filesystem::path& archive);
};
} // namespace forzero
