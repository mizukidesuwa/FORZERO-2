#pragma once

#include "core/json.hpp"
#include "career/runtime.hpp"
#include <filesystem>

namespace forzero {
// The same string map is used by conditions, effects and journal snapshots.
career::Facts story_facts(const JsonValue& row, std::string_view field);
// External story packages are data only. Validate all references before exposing
// the unmodified nodes to the runner. Throws std::runtime_error on failure.
JsonValue read_story(const std::filesystem::path& path);
void validate_archived_story(const std::filesystem::path& path);
// Validate before installing. Identical reimport is idempotent. Two works
// cannot silently compete for the same id/version progress journal.
void install_story(const std::filesystem::path& path,const std::filesystem::path& root);
} // namespace forzero
