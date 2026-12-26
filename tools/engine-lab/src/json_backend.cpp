#include "json_backend.hpp"
#include "heap_tracker.hpp"

#include <chrono>
#include <cmath>
#include <stdexcept>
#include <string>

#ifdef FZ_LAB_YYJSON
#include "yyjson.h"
#endif

namespace forzero_lab {
namespace {

JsonBackendStats g_stats{};
using SteadyClock = std::chrono::steady_clock;

double ms_between(SteadyClock::time_point t0, SteadyClock::time_point t1) {
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

} // namespace

bool yyjson_backend_compiled() {
#ifdef FZ_LAB_YYJSON
    return true;
#else
    return false;
#endif
}

const char* json_backend_name(JsonBackendKind kind) {
    switch (kind) {
        case JsonBackendKind::Legacy: return "legacy";
        case JsonBackendKind::Yyjson: return "yyjson";
    }
    return "unknown";
}

const char* default_json_backend_name() {
#ifdef FZ_LAB_YYJSON
    return "yyjson";
#else
    return "legacy";
#endif
}

JsonBackendStats& json_backend_stats() {
    return g_stats;
}

void reset_json_backend_stats() {
    g_stats = JsonBackendStats{};
}

#ifdef FZ_LAB_YYJSON
namespace {

constexpr int kMaxDepth = 256;

void* yy_realloc(void* ctx, void* ptr, std::size_t /*old_size*/, std::size_t size) {
    return tracked_realloc(ctx, ptr, size);
}

yyjson_alc make_tracked_alc() {
    yyjson_alc alc{};
    alc.malloc = &tracked_malloc;
    alc.realloc = &yy_realloc;
    alc.free = &tracked_free;
    alc.ctx = nullptr;
    return alc;
}

forzero::JsonValue convert_val(yyjson_val* v, int depth) {
    switch (yyjson_get_type(v)) {
        case YYJSON_TYPE_NULL:
            return forzero::JsonValue::make_null();
        case YYJSON_TYPE_BOOL:
            return forzero::JsonValue::make_bool(yyjson_get_bool(v));
        case YYJSON_TYPE_NUM: {
            const double d = yyjson_get_num(v);
            if (!std::isfinite(d)) {
                throw std::runtime_error("yyjson: non-finite number rejected");
            }
            return forzero::JsonValue::make_number(d);
        }
        case YYJSON_TYPE_STR: {
            const char* s = yyjson_get_str(v);
            const std::size_t n = yyjson_get_len(v);
            return forzero::JsonValue::make_string(std::string(s, n));
        }
        case YYJSON_TYPE_ARR: {
            if (depth + 1 > kMaxDepth) {
                throw std::runtime_error("yyjson: JSON nesting depth exceeded");
            }
            forzero::JsonValue::Array arr;
            arr.reserve(yyjson_arr_size(v));
            std::size_t idx = 0, max_idx = 0;
            yyjson_val* elem = nullptr;
            yyjson_arr_foreach(v, idx, max_idx, elem) {
                arr.push_back(convert_val(elem, depth + 1));
            }
            return forzero::JsonValue::make_array(std::move(arr));
        }
        case YYJSON_TYPE_OBJ: {
            if (depth + 1 > kMaxDepth) {
                throw std::runtime_error("yyjson: JSON nesting depth exceeded");
            }
            forzero::JsonValue::Object obj;
            obj.reserve(yyjson_obj_size(v));
            std::size_t idx = 0, max_idx = 0;
            yyjson_val* key = nullptr;
            yyjson_val* val = nullptr;
            yyjson_obj_foreach(v, idx, max_idx, key, val) {
                // Preserve exact source key order and duplicate keys so JsonValue::find()
                // continues returning the first match identically to legacy parser.
                obj.emplace_back(
                    std::string(yyjson_get_str(key), yyjson_get_len(key)),
                    convert_val(val, depth + 1));
            }
            return forzero::JsonValue::make_object(std::move(obj));
        }
        default:
            throw std::runtime_error("yyjson: unsupported value type");
    }
}

yyjson_doc* read_strict(std::string_view text, yyjson_alc* alc) {
    if (text.empty()) {
        throw std::runtime_error("yyjson: empty JSON input");
    }
    yyjson_read_err err{};
    yyjson_doc* doc = yyjson_read_opts(
        const_cast<char*>(text.data()),
        text.size(),
        YYJSON_READ_NOFLAG,
        alc,
        &err);
    if (!doc) {
        throw std::runtime_error(
            std::string("yyjson: parse error code ") + std::to_string(err.code) +
            " at pos " + std::to_string(err.pos) + ": " + (err.msg ? err.msg : "unknown"));
    }
    return doc;
}

} // namespace
#endif

forzero::JsonValue parse_json_with_backend(JsonBackendKind kind, std::string_view text) {
    if (kind == JsonBackendKind::Legacy) {
        ++g_stats.legacy_calls;
        return forzero::parse_json(text);
    }
#ifdef FZ_LAB_YYJSON
    ++g_stats.candidate_full_calls;
    yyjson_alc alc = make_tracked_alc();
    yyjson_doc* doc = read_strict(text, &alc);
    try {
        forzero::JsonValue out = convert_val(yyjson_doc_get_root(doc), 0);
        yyjson_doc_free(doc);
        return out;
    } catch (...) {
        yyjson_doc_free(doc);
        throw;
    }
#else
    throw std::runtime_error("yyjson backend is disabled (build with -DFZ_LAB_YYJSON=ON); refusing silent fallback");
#endif
}

JsonParseMetrics benchmark_yyjson_parse_only(std::string_view text) {
#ifdef FZ_LAB_YYJSON
    ++g_stats.candidate_parse_only_calls;
    JsonParseMetrics m;
    yyjson_alc alc = make_tracked_alc();
    HeapScope heap;
    const auto t0 = SteadyClock::now();
    yyjson_doc* doc = read_strict(text, &alc);
    const auto t1 = SteadyClock::now();
    m.parse_peak_heap_bytes = heap.peak_bytes();
    yyjson_doc_free(doc);
    const auto t2 = SteadyClock::now();
    m.parse_ms = ms_between(t0, t1);
    m.total_ms = ms_between(t0, t2);
    m.total_peak_heap_bytes = heap.peak_bytes();
    return m;
#else
    (void)text;
    throw std::runtime_error("yyjson backend is disabled (build with -DFZ_LAB_YYJSON=ON)");
#endif
}

JsonParseMetrics benchmark_yyjson_full(std::string_view text, forzero::JsonValue* out_value) {
#ifdef FZ_LAB_YYJSON
    ++g_stats.candidate_full_calls;
    JsonParseMetrics m;
    yyjson_alc alc = make_tracked_alc();
    HeapScope heap;
    const auto t0 = SteadyClock::now();
    yyjson_doc* doc = read_strict(text, &alc);
    const auto t1 = SteadyClock::now();
    m.parse_peak_heap_bytes = heap.peak_bytes();
    forzero::JsonValue val;
    try {
        val = convert_val(yyjson_doc_get_root(doc), 0);
    } catch (...) {
        yyjson_doc_free(doc);
        throw;
    }
    const auto t2 = SteadyClock::now();
    m.total_peak_heap_bytes = heap.peak_bytes();
    yyjson_doc_free(doc);
    const auto t3 = SteadyClock::now();
    m.parse_ms = ms_between(t0, t1);
    m.convert_ms = ms_between(t1, t2);
    m.total_ms = ms_between(t0, t3);
    if (out_value) *out_value = std::move(val);
    return m;
#else
    (void)text;
    (void)out_value;
    throw std::runtime_error("yyjson backend is disabled (build with -DFZ_LAB_YYJSON=ON)");
#endif
}

} // namespace forzero_lab
