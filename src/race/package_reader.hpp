#pragma once

#include "core/json.hpp"
#include <filesystem>

namespace forzero {
// External story packages are data only. Validate all references before exposing
// the unmodified nodes to the runner. Throws std::runtime_error on failure.
JsonValue read_story(const std::filesystem::path& path);
} // namespace forzero
