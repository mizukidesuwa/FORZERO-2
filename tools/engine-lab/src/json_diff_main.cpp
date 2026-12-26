#include "bench_stats.hpp"
#include "heap_tracker.hpp"
#include "json_backend.hpp"
#include "json_escape.hpp"
#include "platform/memory_stats.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using SteadyClock = std::chrono::steady_clock;

namespace {

std::string json_escape(const std::string& s) {
    return forzero_lab::json_escape_content(s);
}

std::string read_file_text(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Cannot open JSON file: " + p.string());
    const auto sz = ifs.tellg();
    ifs.seekg(0, std::ios::beg);
    std::string text(static_cast<std::size_t>(sz), '\0');
    if (sz > 0 && !ifs.read(text.data(), sz)) throw std::runtime_error("Cannot read JSON file: " + p.string());
    return text;
}

void write_file_bytes(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
}

bool same_double_bits(double a, double b) {
    if (a == 0.0 && b == 0.0) {
        return std::signbit(a) == std::signbit(b);
    }
    std::uint64_t ba = 0, bb = 0;
    std::memcpy(&ba, &a, sizeof(ba));
    std::memcpy(&bb, &b, sizeof(bb));
    return ba == bb;
}

struct TreeDiff {
    bool ok = true;
    std::string detail;
};

TreeDiff compare_trees(const forzero::JsonValue& a, const forzero::JsonValue& b, const std::string& path = "$") {
    if (a.type != b.type) {
        return {false, path + ": type mismatch legacy=" + std::to_string(static_cast<int>(a.type)) +
                       " yyjson=" + std::to_string(static_cast<int>(b.type))};
    }
    switch (a.type) {
        case forzero::JsonValue::Type::Null:
            return {};
        case forzero::JsonValue::Type::Bool:
            if (a.bool_val != b.bool_val) return {false, path + ": bool mismatch"};
            return {};
        case forzero::JsonValue::Type::Number:
            if (!same_double_bits(a.num_val, b.num_val)) {
                std::ostringstream os;
                os << path << ": number mismatch legacy=" << std::setprecision(17) << a.num_val
                   << " (neg=" << std::signbit(a.num_val) << ") yyjson=" << b.num_val
                   << " (neg=" << std::signbit(b.num_val) << ")";
                return {false, os.str()};
            }
            return {};
        case forzero::JsonValue::Type::String:
            if (a.str_val != b.str_val) {
                return {false, path + ": string mismatch len legacy=" + std::to_string(a.str_val.size()) +
                               " yyjson=" + std::to_string(b.str_val.size())};
            }
            return {};
        case forzero::JsonValue::Type::Array:
            if (a.arr_val.size() != b.arr_val.size()) {
                return {false, path + ": array size legacy=" + std::to_string(a.arr_val.size()) +
                               " yyjson=" + std::to_string(b.arr_val.size())};
            }
            for (std::size_t i = 0; i < a.arr_val.size(); ++i) {
                auto d = compare_trees(a.arr_val[i], b.arr_val[i], path + "[" + std::to_string(i) + "]");
                if (!d.ok) return d;
            }
            return {};
        case forzero::JsonValue::Type::Object:
            if (a.obj_val.size() != b.obj_val.size()) {
                return {false, path + ": object size legacy=" + std::to_string(a.obj_val.size()) +
                               " yyjson=" + std::to_string(b.obj_val.size())};
            }
            for (std::size_t i = 0; i < a.obj_val.size(); ++i) {
                if (a.obj_val[i].first != b.obj_val[i].first) {
                    return {false, path + ": key order[" + std::to_string(i) + "] legacy='" +
                                   a.obj_val[i].first + "' yyjson='" + b.obj_val[i].first + "'"};
                }
                auto d = compare_trees(a.obj_val[i].second, b.obj_val[i].second, path + "." + a.obj_val[i].first);
                if (!d.ok) return d;
                // Confirm find() first-match semantics agree.
                const auto* fa = a.find(a.obj_val[i].first);
                const auto* fb = b.find(a.obj_val[i].first);
                if ((fa == nullptr) != (fb == nullptr)) {
                    return {false, path + ": find(" + a.obj_val[i].first + ") null mismatch"};
                }
            }
            return {};
    }
    return {};
}

struct DistStats {
    double median_ms = 0.0;
    double p95_ms = 0.0;
    double min_ms = 0.0;
    double max_ms = 0.0;
    std::size_t peak_heap = 0;
};

DistStats summarize(std::vector<double> vals, std::size_t peak_heap) {
    const auto stats = forzero_lab::summarize_samples_ms(std::move(vals));
    return {stats.median_ms, stats.p95_ms, stats.min_ms, stats.max_ms, peak_heap};
}

struct BoundaryCase {
    std::string name;
    std::string category;
    std::string text;
    bool strict_rfc8259_delta = false; // Known legacy-permissive vs strict RFC 8259 difference
    std::string note;
};

std::vector<BoundaryCase> build_boundary_cases(const fs::path& samples_dir) {
    std::vector<BoundaryCase> cases;
    auto add = [&](const std::string& name, const std::string& cat, const std::string& text,
                   bool rfc_delta = false, const std::string& note = "") {
        write_file_bytes(samples_dir / (name + ".json"), text);
        cases.push_back({name, cat, text, rfc_delta, note});
    };

    // Ordering & duplicate keys (find() must return first)
    add("key_order_duplicates", "semantics", R"({"z":1,"a":10,"m":2,"a":20,"a":30})");
    // Negative zero normalization
    add("negative_zero", "numbers", R"({"i":-0,"f":-0.0,"e":-0e0,"ne":-0.0e+5})");
    // Floating-point edge cases & subnormals
    add("float_edges", "numbers", R"([0.1,0.30000000000000004,1e-308,5e-324,1.7976931348623157e308,-1.7976931348623157e308,3.141592653589793])");
    // Integer boundaries (exact vs >2^53 rounding to double)
    add("int_boundaries", "numbers", R"([0,-1,2147483647,-2147483648,4294967295,9007199254740992,9007199254740993,9223372036854775807,-9223372036854775808,18446744073709551615])");
    // Valid Unicode escapes, surrogate pairs, CJK UTF-8
    add("unicode_valid", "unicode", "{\"cjk\":\"武理南湖赶早八-广工大潭\",\"emoji\":\"\\uD83D\\uDE00\",\"esc\":\"\\b\\f\\n\\r\\t\\\"\\\\\\/\\u0041\"}");
    // Non-RFC-8259 edge cases (classify legacy vs yyjson strictness explicitly)
    add("unicode_lone_high_surrogate", "unicode_edge", "\"\\uD800\"", true,
        "Legacy emits non-standard 3-byte CESU-8 for lone surrogate; strict yyjson rejects per RFC 8259");
    add("unicode_unpaired_surrogate", "unicode_edge", "\"\\uD800\\u0041\"", true,
        "Legacy emits lone high surrogate + 'A'; strict yyjson rejects per RFC 8259");
    add("raw_control_char_in_string", "unicode_edge", std::string("\"a\x01""b\""), true,
        "Legacy accepts unescaped U+0001 control byte; strict yyjson rejects per RFC 8259");
    add("invalid_utf8_byte", "unicode_edge", std::string("\"\xFF\xFE\""), true,
        "Legacy passes raw invalid UTF-8 bytes; strict yyjson rejects per RFC 8259");

    // Depth limits (256 accept, 257 reject)
    add("depth_arr_256", "depth", std::string(256, '[') + "1" + std::string(256, ']'));
    add("depth_arr_257", "depth", std::string(257, '[') + "1" + std::string(257, ']'));
    {
        std::string open, close;
        for (int i = 0; i < 256; ++i) { open += "{\"k\":"; close += "}"; }
        add("depth_obj_256", "depth", open + "0" + close);
        add("depth_obj_257", "depth", "{\"k\":" + open + "0" + close + "}");
    }

    // Invalid syntax
    add("invalid_empty", "invalid", "");
    add("invalid_ws_only", "invalid", "   \n\t ");
    add("invalid_trailing_comma_arr", "invalid", "[1,2,]");
    add("invalid_trailing_comma_obj", "invalid", "{\"a\":1,}");
    add("invalid_leading_zero", "invalid", "01");
    add("invalid_plus_sign", "invalid", "+1");
    add("invalid_leading_dot", "invalid", ".5");
    add("invalid_trailing_dot", "invalid", "1.");
    add("invalid_nan", "invalid", "NaN");
    add("invalid_inf", "invalid", "Infinity");
    add("invalid_overflow_1e309", "invalid", "1e309");
    add("invalid_trailing_garbage", "invalid", "{} extra");
    add("invalid_single_quotes", "invalid", "'hello'");
    add("invalid_unquoted_key", "invalid", "{a:1}");
    add("invalid_truncated_string", "invalid", "\"abc");
    add("invalid_truncated_array", "invalid", "[1,2");
    add("invalid_truncated_object", "invalid", "{\"a\":1");
    add("invalid_bad_unicode_hex", "invalid", "\"\\u123G\"");

    return cases;
}

} // namespace

int main(int argc, char** argv) {
    fs::path repo_root = fs::current_path();
    fs::path samples_dir;
    fs::path report_path;
    int warmup = 5;
    int rounds_large = 30;
    int rounds_small = 80;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--repo-root" && i + 1 < argc) repo_root = argv[++i];
        else if (arg == "--samples-dir" && i + 1 < argc) samples_dir = argv[++i];
        else if (arg == "--report" && i + 1 < argc) report_path = argv[++i];
        else if (arg == "--warmup" && i + 1 < argc) warmup = std::stoi(argv[++i]);
        else if (arg == "--rounds-large" && i + 1 < argc) rounds_large = std::stoi(argv[++i]);
        else if (arg == "--rounds-small" && i + 1 < argc) rounds_small = std::stoi(argv[++i]);
        else {
            std::cerr << "Unknown arg: " << arg << "\n";
            return 2;
        }
    }

    if (samples_dir.empty()) {
        std::cerr << "Specify --samples-dir <dir>\n";
        return 2;
    }

    forzero_lab::reset_json_backend_stats();
    const bool has_yy = forzero_lab::yyjson_backend_compiled();
    std::cout << "[ENGINE-03] default_backend=" << forzero_lab::default_json_backend_name()
              << " yyjson_compiled=" << (has_yy ? "true" : "false") << "\n";

    // Curated real repo datasets (strictly NO private player saves).
    const std::vector<std::pair<std::string, std::string>> real_files = {
        {"traffic/zzu.json", "assets/traffic/zzu.json"},
        {"traffic/whut.json", "assets/traffic/whut.json"},
        {"traffic/gdut.json", "assets/traffic/gdut.json"},
        {"traffic/yuehai.json", "assets/traffic/yuehai.json"},
        {"traffic/bloomsbury.json", "assets/traffic/bloomsbury.json"},
        {"traffic/shunde2.json", "assets/traffic/shunde2.json"},
        {"traffic/tai-tam-tuk.json", "assets/traffic/tai-tam-tuk.json"},
        {"maps/bloomsbury/workshop.json", "assets/maps/bloomsbury/workshop.json"},
        {"maps/yuehai/workshop.json", "assets/maps/yuehai/workshop.json"},
        {"maps/bloomsbury/official.json", "assets/maps/bloomsbury/official.json"},
        {"maps/yuehai/official.json", "assets/maps/yuehai/official.json"},
        {"maps/hk-dam-r5.json", "baselines/hk-dam-r5/world-tai-tam-tuk-r5.json"},
        {"tuning/params.json", "baselines/hk-dam-r5/params.json"},
        {"garage/classic.json", "assets/garage/classic.json"},
        {"garage/shared.json", "assets/garage/shared.json"},
        {"ugc/story/example.json", "tools/story/example.json"},
        {"ugc/story/cases.json", "tools/story/cases.json"},
        {"ugc/story/letters.json", "tools/story/letters.json"},
        {"ugc/skin/example.json", "tools/skin/example.json"},
        {"ugc/skin/reference.json", "tools/skin/reference.json"},
        {"playback/friend.ghost.json", "tools/playback/friend.ghost.json"},
        {"playback/workshop.ghost.json", "tools/playback/workshop.ghost.json"},
        {"playback/reference.json", "tools/playback/reference.json"},
    };

    const std::vector<std::pair<std::string, std::string>> jsonl_files = {
        {"replay/queries-standard-day.jsonl", "baselines/hk-dam-r5/queries-standard-day.jsonl"},
        {"replay/trace-standard-day.jsonl", "baselines/hk-dam-r5/trace-standard-day.jsonl"},
        {"replay/drive_inputs.jsonl", "baselines/hk-dam-r5/drive_inputs.jsonl"},
    };

    int failures = 0;
    int compat_deltas = 0;
    std::ostringstream json_real, json_jsonl, json_boundary, json_bench;
    bool first_real = true, first_jsonl = true, first_bnd = true, first_bench = true;

    // 1. Real JSON files (diff + benchmark)
    for (const auto& [label, rel] : real_files) {
        const fs::path p = repo_root / rel;
        if (!fs::is_regular_file(p)) continue;
        const std::string text = read_file_text(p);
        bool leg_ok = false, yy_ok = false;
        std::string leg_err, yy_err, status = "PASS", diff_msg;
        forzero::JsonValue leg_v, yy_v;
        try {
            leg_v = forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Legacy, text);
            leg_ok = true;
        } catch (const std::exception& e) { leg_err = e.what(); }

        if (has_yy) {
            try {
                yy_v = forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Yyjson, text);
                yy_ok = true;
            } catch (const std::exception& e) { yy_err = e.what(); }

            if (leg_ok != yy_ok) {
                status = "FAIL"; diff_msg = "verdict mismatch"; ++failures;
            } else if (leg_ok) {
                const auto td = compare_trees(leg_v, yy_v);
                if (!td.ok) {
                    status = "FAIL"; diff_msg = td.detail; ++failures;
                } else {
                    const std::string ser_leg = forzero::to_json_string(leg_v);
                    const std::string ser_yy = forzero::to_json_string(yy_v);
                    if (ser_leg != ser_yy) {
                        status = "FAIL"; diff_msg = "to_json_string byte mismatch"; ++failures;
                    }
                }
            }
        }

        std::cout << "[" << status << "] " << label << " (" << text.size() << "B)"
                  << (diff_msg.empty() ? "" : (" DIFF: " + diff_msg)) << "\n";

        if (!first_real) json_real << ",\n";
        first_real = false;
        json_real << "    {\"name\":\"" << json_escape(label) << "\",\"bytes\":" << text.size()
                  << ",\"legacy_ok\":" << (leg_ok ? "true" : "false")
                  << ",\"yyjson_ok\":" << (has_yy ? (yy_ok ? "true" : "false") : "null")
                  << ",\"status\":\"" << status << "\",\"diff\":\"" << json_escape(diff_msg) << "\"}";

        // Benchmark representative real files (>= 5 KiB or tuning/ugc)
        const bool is_large = text.size() >= 256 * 1024;
        const int rounds = is_large ? rounds_large : rounds_small;
        if (leg_ok && (text.size() >= 1000 || label == "tuning/params.json")) {
            for (int w = 0; w < warmup; ++w) {
                volatile auto t = forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Legacy, text).type;
                (void)t;
            }
            std::vector<double> leg_ms; leg_ms.reserve(static_cast<std::size_t>(rounds));
            std::size_t leg_peak = 0;
            for (int r = 0; r < rounds; ++r) {
                forzero_lab::HeapScope heap;
                const auto t0 = SteadyClock::now();
                auto v = forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Legacy, text);
                const auto t1 = SteadyClock::now();
                leg_peak = std::max(leg_peak, heap.peak_bytes());
                volatile auto t = v.type; (void)t;
                leg_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
            }
            const auto leg_st = summarize(std::move(leg_ms), leg_peak);

            if (!first_bench) json_bench << ",\n";
            first_bench = false;
            json_bench << "    {\"name\":\"" << json_escape(label) << "\",\"bytes\":" << text.size()
                       << ",\"warmup\":" << warmup << ",\"rounds\":" << rounds
                       << ",\"legacy\":{\"median_ms\":" << std::setprecision(6) << leg_st.median_ms
                       << ",\"p95_ms\":" << leg_st.p95_ms << ",\"min_ms\":" << leg_st.min_ms
                       << ",\"max_ms\":" << leg_st.max_ms << ",\"peak_heap_bytes\":" << leg_st.peak_heap << "}";

            if (has_yy && yy_ok) {
                // Phase A: yyjson pure parse
                for (int w = 0; w < warmup; ++w) (void)forzero_lab::benchmark_yyjson_parse_only(text);
                std::vector<double> po_ms; po_ms.reserve(static_cast<std::size_t>(rounds));
                std::size_t po_peak = 0;
                for (int r = 0; r < rounds; ++r) {
                    const auto m = forzero_lab::benchmark_yyjson_parse_only(text);
                    po_ms.push_back(m.parse_ms);
                    po_peak = std::max(po_peak, m.parse_peak_heap_bytes);
                }
                const auto po_st = summarize(std::move(po_ms), po_peak);

                // Phase B: yyjson full (parse + convert to JsonValue + free doc)
                for (int w = 0; w < warmup; ++w) {
                    forzero::JsonValue tmp;
                    (void)forzero_lab::benchmark_yyjson_full(text, &tmp);
                }
                std::vector<double> fl_parse_ms, fl_conv_ms, fl_tot_ms;
                fl_parse_ms.reserve(static_cast<std::size_t>(rounds));
                fl_conv_ms.reserve(static_cast<std::size_t>(rounds));
                fl_tot_ms.reserve(static_cast<std::size_t>(rounds));
                std::size_t fl_parse_peak = 0, fl_tot_peak = 0;
                for (int r = 0; r < rounds; ++r) {
                    forzero::JsonValue tmp;
                    const auto m = forzero_lab::benchmark_yyjson_full(text, &tmp);
                    fl_parse_ms.push_back(m.parse_ms);
                    fl_conv_ms.push_back(m.convert_ms);
                    fl_tot_ms.push_back(m.total_ms);
                    fl_parse_peak = std::max(fl_parse_peak, m.parse_peak_heap_bytes);
                    fl_tot_peak = std::max(fl_tot_peak, m.total_peak_heap_bytes);
                }
                const auto fp_st = summarize(std::move(fl_parse_ms), fl_parse_peak);
                const auto fc_st = summarize(std::move(fl_conv_ms), fl_tot_peak);
                const auto ft_st = summarize(std::move(fl_tot_ms), fl_tot_peak);

                json_bench << ",\"yyjson_parse_only\":{\"median_ms\":" << po_st.median_ms
                           << ",\"p95_ms\":" << po_st.p95_ms << ",\"peak_heap_bytes\":" << po_st.peak_heap << "}"
                           << ",\"yyjson_full\":{\"parse_median_ms\":" << fp_st.median_ms
                           << ",\"convert_median_ms\":" << fc_st.median_ms
                           << ",\"total_median_ms\":" << ft_st.median_ms
                           << ",\"total_p95_ms\":" << ft_st.p95_ms
                           << ",\"total_min_ms\":" << ft_st.min_ms
                           << ",\"total_max_ms\":" << ft_st.max_ms
                           << ",\"parse_peak_heap_bytes\":" << fl_parse_peak
                           << ",\"total_peak_heap_bytes\":" << fl_tot_peak << "}";

                if (is_large) {
                    std::cout << "[BENCH] " << label << " N=" << rounds
                              << " legacy_med=" << leg_st.median_ms << "ms(" << leg_st.peak_heap << "B)"
                              << " yy_only=" << po_st.median_ms << "ms(" << po_st.peak_heap << "B)"
                              << " yy_full=" << ft_st.median_ms << "ms[p=" << fp_st.median_ms
                              << "+c=" << fc_st.median_ms << "](" << fl_tot_peak << "B)\n";
                }
            }
            json_bench << "}";
        }
    }

    // 2. Replay JSONL line-by-line differential check + timing
    for (const auto& [label, rel] : jsonl_files) {
        const fs::path p = repo_root / rel;
        if (!fs::is_regular_file(p)) continue;
        std::ifstream ifs(p, std::ios::binary);
        std::vector<std::string> lines;
        std::string line;
        while (std::getline(ifs, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) lines.push_back(std::move(line));
        }
        std::string status = "PASS", diff_msg;
        std::size_t line_idx = 0;
        const auto tl0 = SteadyClock::now();
        for (; line_idx < lines.size(); ++line_idx) {
            const auto lv = forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Legacy, lines[line_idx]);
            if (has_yy) {
                const auto yv = forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Yyjson, lines[line_idx]);
                const auto td = compare_trees(lv, yv);
                if (!td.ok) {
                    status = "FAIL";
                    diff_msg = "line " + std::to_string(line_idx + 1) + ": " + td.detail;
                    ++failures;
                    break;
                }
                if (forzero::to_json_string(lv) != forzero::to_json_string(yv)) {
                    status = "FAIL";
                    diff_msg = "line " + std::to_string(line_idx + 1) + ": re-serialize mismatch";
                    ++failures;
                    break;
                }
            }
        }
        const auto tl1 = SteadyClock::now();
        const double check_ms = std::chrono::duration<double, std::milli>(tl1 - tl0).count();
        std::cout << "[" << status << "] " << label << " lines=" << lines.size()
                  << " checked_in=" << check_ms << "ms"
                  << (diff_msg.empty() ? "" : (" DIFF: " + diff_msg)) << "\n";

        // Separate timing for JSONL (5 rounds after 1 warmup)
        double leg_jsonl_med = 0.0, yy_po_med = 0.0, yy_full_med = 0.0;
        if (status == "PASS") {
            const int jrounds = 5;
            std::vector<double> t_leg, t_po, t_full;
            for (int r = -1; r < jrounds; ++r) {
                const auto a0 = SteadyClock::now();
                for (const auto& ln : lines) {
                    auto v = forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Legacy, ln);
                    volatile auto t = v.type; (void)t;
                }
                const auto a1 = SteadyClock::now();
                if (r >= 0) t_leg.push_back(std::chrono::duration<double, std::milli>(a1 - a0).count());
                if (has_yy) {
                    double po_sum = 0.0, fl_sum = 0.0;
                    for (const auto& ln : lines) {
                        po_sum += forzero_lab::benchmark_yyjson_parse_only(ln).parse_ms;
                        forzero::JsonValue tmp;
                        fl_sum += forzero_lab::benchmark_yyjson_full(ln, &tmp).total_ms;
                    }
                    if (r >= 0) { t_po.push_back(po_sum); t_full.push_back(fl_sum); }
                }
            }
            leg_jsonl_med = summarize(t_leg, 0).median_ms;
            if (has_yy) {
                yy_po_med = summarize(t_po, 0).median_ms;
                yy_full_med = summarize(t_full, 0).median_ms;
                std::cout << "[BENCH-JSONL] " << label << " N=5 lines=" << lines.size()
                          << " legacy_med=" << leg_jsonl_med << "ms yy_only_sum=" << yy_po_med
                          << "ms yy_full_sum=" << yy_full_med << "ms\n";
            }
        }
        if (!first_jsonl) json_jsonl << ",\n";
        first_jsonl = false;
        json_jsonl << "    {\"name\":\"" << json_escape(label) << "\",\"lines\":" << lines.size()
                   << ",\"status\":\"" << status << "\",\"diff\":\"" << json_escape(diff_msg) << "\","
                   << "\"legacy_median_ms\":" << leg_jsonl_med
                   << ",\"yyjson_parse_only_median_ms\":" << yy_po_med
                   << ",\"yyjson_full_median_ms\":" << yy_full_med << "}";
    }

    // 3. Synthetic boundary & invalid input suite
    const auto bcases = build_boundary_cases(samples_dir);
    for (const auto& bc : bcases) {
        bool leg_ok = false, yy_ok = false;
        std::string leg_err, yy_err, status = "PASS", detail;
        forzero::JsonValue leg_v, yy_v;
        try {
            leg_v = forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Legacy, bc.text);
            leg_ok = true;
        } catch (const std::exception& e) { leg_err = e.what(); }

        if (has_yy) {
            try {
                yy_v = forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Yyjson, bc.text);
                yy_ok = true;
            } catch (const std::exception& e) { yy_err = e.what(); }

            if (leg_ok != yy_ok) {
                if (bc.strict_rfc8259_delta) {
                    status = "COMPAT_DELTA_DOCUMENTED";
                    detail = bc.note;
                    ++compat_deltas;
                } else {
                    status = "FAIL";
                    detail = "verdict mismatch legacy=" + std::string(leg_ok ? "ACCEPT" : "REJECT") +
                             " yyjson=" + std::string(yy_ok ? "ACCEPT" : "REJECT") +
                             " leg_err=(" + leg_err + ") yy_err=(" + yy_err + ")";
                    ++failures;
                }
            } else if (leg_ok) {
                const auto td = compare_trees(leg_v, yy_v);
                if (!td.ok) {
                    if (bc.strict_rfc8259_delta) {
                        status = "COMPAT_DELTA_DOCUMENTED";
                        detail = td.detail + " | " + bc.note;
                        ++compat_deltas;
                    } else {
                        status = "FAIL";
                        detail = td.detail;
                        ++failures;
                    }
                } else {
                    const std::string sl = forzero::to_json_string(leg_v);
                    const std::string sy = forzero::to_json_string(yy_v);
                    if (sl != sy) {
                        status = "FAIL";
                        detail = "to_json_string mismatch legacy='" + sl + "' yyjson='" + sy + "'";
                        ++failures;
                    }
                }
            }
        }

        // Extra assertion on duplicate key find() semantics
        if (bc.name == "key_order_duplicates" && leg_ok) {
            const auto* f_leg = leg_v.find("a");
            if (!f_leg || f_leg->as_int() != 10) {
                status = "FAIL"; detail = "legacy find('a') != 10"; ++failures;
            }
            if (has_yy && yy_ok) {
                const auto* f_yy = yy_v.find("a");
                if (!f_yy || f_yy->as_int() != 10) {
                    status = "FAIL"; detail = "yyjson find('a') != 10"; ++failures;
                }
            }
        }

        std::cout << "[" << status << "] boundary/" << bc.name
                  << " legacy=" << (leg_ok ? "ACCEPT" : "REJECT");
        if (has_yy) std::cout << " yyjson=" << (yy_ok ? "ACCEPT" : "REJECT");
        if (!detail.empty()) std::cout << " | " << detail;
        std::cout << "\n";

        if (!first_bnd) json_boundary << ",\n";
        first_bnd = false;
        json_boundary << "    {\"name\":\"" << json_escape(bc.name) << "\","
                      << "\"category\":\"" << bc.category << "\","
                      << "\"legacy_accept\":" << (leg_ok ? "true" : "false") << ","
                      << "\"yyjson_accept\":" << (has_yy ? (yy_ok ? "true" : "false") : "null") << ","
                      << "\"legacy_error\":\"" << json_escape(leg_err) << "\","
                      << "\"yyjson_error\":\"" << json_escape(yy_err) << "\","
                      << "\"status\":\"" << status << "\","
                      << "\"detail\":\"" << json_escape(detail) << "\"}";
    }

    // Verify disabled backend refuses silent fallback
    if (!has_yy) {
        bool threw = false;
        try {
            (void)forzero_lab::parse_json_with_backend(forzero_lab::JsonBackendKind::Yyjson, "{}");
        } catch (const std::exception&) {
            threw = true;
        }
        if (!threw) {
            std::cerr << "[FAIL] Disabled yyjson backend did not throw\n";
            ++failures;
        } else {
            std::cout << "[PASS] Disabled yyjson backend refuses silent fallback\n";
        }
    }

    const auto proc_mem = forzero::query_process_memory();
    const auto& st = forzero_lab::json_backend_stats();
    std::cout << "[STATS] backend_default=" << forzero_lab::default_json_backend_name()
              << " legacy_calls=" << st.legacy_calls
              << " yyjson_parse_only_calls=" << st.candidate_parse_only_calls
              << " yyjson_full_calls=" << st.candidate_full_calls
              << " compat_deltas=" << compat_deltas
              << " failures=" << failures
              << " proc_peak_ws_mb=" << proc_mem.peak_working_set_mb << "\n";

    if (!report_path.empty()) {
        fs::create_directories(report_path.parent_path());
        std::ofstream ofs(report_path, std::ios::trunc);
        ofs << "{\n"
            << "  \"task\": \"ENGINE-03\",\n"
            << "  \"default_backend\": \"" << forzero_lab::default_json_backend_name() << "\",\n"
            << "  \"yyjson_compiled\": " << (has_yy ? "true" : "false") << ",\n"
            << "  \"legacy_calls\": " << st.legacy_calls << ",\n"
            << "  \"yyjson_parse_only_calls\": " << st.candidate_parse_only_calls << ",\n"
            << "  \"yyjson_full_calls\": " << st.candidate_full_calls << ",\n"
            << "  \"compat_deltas_documented\": " << compat_deltas << ",\n"
            << "  \"failures\": " << failures << ",\n"
            << "  \"memory_measurement_note\": \"peak_heap_bytes uses scoped global operator new/delete + yyjson_alc callbacks; total_peak_heap_bytes captures simultaneous yyjson_doc + JsonValue live bytes before yyjson_doc_free()\",\n"
            << "  \"process_memory\": {\"working_set_mb\":" << proc_mem.working_set_mb
            << ",\"peak_working_set_mb\":" << proc_mem.peak_working_set_mb
            << ",\"private_mb\":" << proc_mem.private_mb
            << ",\"peak_commit_mb\":" << proc_mem.peak_commit_mb << "},\n"
            << "  \"real_files\": [\n" << json_real.str() << "\n  ],\n"
            << "  \"jsonl_files\": [\n" << json_jsonl.str() << "\n  ],\n"
            << "  \"boundary_cases\": [\n" << json_boundary.str() << "\n  ],\n"
            << "  \"benchmarks\": [\n" << json_bench.str() << "\n  ]\n"
            << "}\n";
    }

    return failures == 0 ? 0 : 1;
}
