#pragma once

#include "core/json.hpp"
#include <filesystem>

namespace forzero {
// External story packages are data only. Validate all references before exposing
// the unmodified nodes to the runner. Throws std::runtime_error on failure.
JsonValue read_story(const std::filesystem::path& path);
// Validate before installing. Identical reimport is idempotent. Two works
// cannot silently compete for the same id/version progress journal.
void install_story(const std::filesystem::path& path,const std::filesystem::path& root);
} // namespace forzero
