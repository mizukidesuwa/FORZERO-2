#pragma once

#include "core/json.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace forzero_lab {

enum class JsonBackendKind {
    Legacy,
    Yyjson,
};

struct JsonBackendStats {
    std::uint64_t legacy_calls = 0;
    std::uint64_t candidate_parse_only_calls = 0;
    std::uint64_t candidate_full_calls = 0;
};

struct JsonParseMetrics {
    double parse_ms = 0.0;
    double convert_ms = 0.0;
    double total_ms = 0.0;
    std::size_t parse_peak_heap_bytes = 0;
    std::size_t total_peak_heap_bytes = 0;
};

bool yyjson_backend_compiled();
const char* json_backend_name(JsonBackendKind kind);
const char* default_json_backend_name();

JsonBackendStats& json_backend_stats();
void reset_json_backend_stats();

// Tier-1 wrapper exposing only FORZERO's JsonValue. Zero yyjson types leak here.
// Refuses silent fallback to legacy when candidate is disabled or fails.
forzero::JsonValue parse_json_with_backend(JsonBackendKind kind, std::string_view text);

// Parse-only benchmark entry for yyjson (no JsonValue construction).
// Throws if FZ_LAB_YYJSON is not enabled or input fails strict parsing.
JsonParseMetrics benchmark_yyjson_parse_only(std::string_view text);

// Full yyjson parse + convert to forzero::JsonValue with separate phase timings & peak heap.
JsonParseMetrics benchmark_yyjson_full(std::string_view text, forzero::JsonValue* out_value = nullptr);

} // namespace forzero_lab
