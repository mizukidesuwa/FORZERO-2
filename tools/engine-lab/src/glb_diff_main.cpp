#include "glb_backend.hpp"
#include "glb_bench.hpp"
#include "platform/memory_stats.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr const char* kProdBackend = "production_cgltf";
constexpr const char* kProdSource =
    "src/render/gltf_loader.cpp + third_party/cgltf/cgltf.h (cgltf v1.15, commit 360db1a95480fe102ae9c69b27c5d101167ff5ba)";

forzero_lab::BenchStats bench_production(
    const std::vector<std::uint8_t>& bytes,
    const std::string& label,
    int warmup,
    int rounds) {
    return forzero_lab::run_glb_benchmark(
        [&]() { return forzero::parse_glb_model(bytes, label, 1.0); },
        warmup,
        rounds);
}

} // namespace

int main(int argc, char** argv) {
    fs::path repo_root = fs::current_path();
    fs::path samples_dir;
    fs::path report_path;
    fs::path baseline_path;
    fs::path single_sample;
    bool require_baseline = false;
    std::map<std::string, fs::path> overrides;
    int warmup = 5;
    int rounds = 50;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--repo-root" && i + 1 < argc) repo_root = argv[++i];
        else if (arg == "--samples-dir" && i + 1 < argc) samples_dir = argv[++i];
        else if (arg == "--report" && i + 1 < argc) report_path = argv[++i];
        else if (arg == "--frozen-baseline" && i + 1 < argc) baseline_path = argv[++i];
        else if (arg == "--require-baseline") require_baseline = true;
        else if (arg == "--sample" && i + 1 < argc) single_sample = argv[++i];
        else if (arg == "--tamper-sample" && i + 1 < argc) {
            const std::string kv = argv[++i];
            const auto eq = kv.find('=');
            if (eq == std::string::npos || eq == 0 || eq + 1 >= kv.size()) {
                std::cerr << "Invalid --tamper-sample format; expected name=path\n";
                return 2;
            }
            overrides[kv.substr(0, eq)] = kv.substr(eq + 1);
        }
        else if (arg == "--warmup" && i + 1 < argc) warmup = std::stoi(argv[++i]);
        else if (arg == "--rounds" && i + 1 < argc) rounds = std::stoi(argv[++i]);
        else {
            std::cerr << "Unknown arg: " << arg << "\n";
            return 2;
        }
    }

    const bool has_baseline = !baseline_path.empty() && fs::is_regular_file(baseline_path);
    std::cout << "[GLB-VERIFY] production_backend=" << kProdBackend
              << " production_source=\"" << kProdSource << "\""
              << " legacy_baseline=" << (has_baseline ? "AVAILABLE" : "MISSING")
              << " float_tol=" << forzero_lab::kGlbFloatTol
              << " bounds_tol=" << forzero_lab::kGlbBoundsTol << "\n";

    if (require_baseline && !has_baseline) {
        std::cerr << "[FAIL] Frozen legacy baseline is MISSING (path=\"" << baseline_path.string()
                  << "\"). Refusing to compare production cgltf against itself.\n";
        return 1;
    }

    forzero_lab::GlbBaseline baseline;
    std::map<std::string, const forzero_lab::GlbRecord*> ref_by_name;
    std::map<std::string, const forzero_lab::GlbRecord*> load_ref_by_name;
    if (has_baseline) {
        baseline = forzero_lab::read_glb_baseline(baseline_path);
        if (baseline.backend != "legacy") {
            std::cerr << "[FAIL] Baseline backend must be 'legacy', got '" << baseline.backend << "'\n";
            return 1;
        }
        if (baseline.source_sha256 != FZ_LEGACY_GLB_SHA256) {
            std::cerr << "[FAIL] Unexpected legacy GLB baseline source SHA256\n";
            return 1;
        }
        std::cout << "[BASELINE] backend=" << baseline.backend
                  << " source_sha256=" << baseline.source_sha256
                  << " compiler=\"" << baseline.compiler << "\""
                  << " records=" << baseline.records.size() << "\n";
        for (const auto& r : baseline.records) ref_by_name[r.name] = &r;
        for (const auto& r : baseline.load_checks) load_ref_by_name[r.name] = &r;
    }

    // Single-sample replay mode against production loader (and optional baseline entry).
    if (!single_sample.empty()) {
        const auto bytes = forzero_lab::read_file_bytes(single_sample);
        bool prod_ok = false;
        std::string prod_err;
        forzero::ExternalModel prod_m;
        try {
            prod_m = forzero::parse_glb_model(bytes, single_sample.filename().string(), 1.0);
            prod_ok = true;
        } catch (const std::exception& e) {
            prod_err = e.what();
        }
        std::cout << "production_accept=" << prod_ok << " (" << prod_err << ")\n";
        if (has_baseline) {
            const auto key = single_sample.filename().string();
            const auto it = ref_by_name.find(key);
            if (it == ref_by_name.end()) {
                std::cerr << "[FAIL] Sample not found in frozen baseline: " << key << "\n";
                return 1;
            }
            const auto& ref = *it->second;
            std::cout << "legacy_accept=" << ref.actual_accept << " (" << ref.error << ")\n";
            if (ref.actual_accept != prod_ok) return 1;
            if (prod_ok) {
                const auto d = forzero_lab::compare_models(ref.model, prod_m, "legacy", "production_cgltf");
                std::cout << "match=" << d.ok << " max_vert_diff=" << d.max_abs_vertex_diff
                          << " max_bounds_diff=" << d.max_abs_bounds_diff
                          << " first_diff=" << d.first_diff << "\n";
                return d.ok ? 0 : 1;
            }
        }
        return prod_ok ? 0 : 1;
    }

    if (samples_dir.empty()) {
        std::cerr << "Specify --samples-dir <dir> or --sample <file>\n";
        return 2;
    }

    const auto samples = forzero_lab::generate_glb_samples(repo_root, samples_dir);
    int failures = 0;
    double global_max_vert_diff = 0.0;
    double global_max_bounds_diff = 0.0;
    std::uint64_t cum_prod_geom = 0;

    std::ostringstream json_cases;
    std::ostringstream json_bench;
    std::ostringstream json_load;
    bool first_case = true, first_bench = true, first_load = true;

    for (const auto& s : samples) {
        fs::path load_path = s.path;
        bool tampered = false;
        if (const auto ov = overrides.find(s.name); ov != overrides.end()) {
            load_path = ov->second;
            tampered = true;
        }
        const auto bytes = forzero_lab::read_file_bytes(load_path);
        const std::string sample_sha = forzero_lab::sha256_hex(bytes);

        bool prod_ok = false;
        std::string prod_err;
        forzero::ExternalModel prod_m;
        try {
            prod_m = forzero::parse_glb_model(bytes, s.name, 1.0);
            prod_ok = true;
            cum_prod_geom += forzero_lab::model_geom_bytes(prod_m);
        } catch (const std::exception& e) {
            prod_err = e.what();
        }

        std::string status = "PASS";
        std::string first_diff;
        double max_v = 0.0, max_b = 0.0;
        bool ref_present = false;
        bool ref_accept = false;
        std::string ref_err;

        if (prod_ok != s.expected_accept && !tampered) {
            status = "FAIL";
            first_diff = "production unexpected verdict: got " + std::string(prod_ok ? "ACCEPT" : "REJECT") +
                         " expected " + std::string(s.expected_accept ? "ACCEPT" : "REJECT") +
                         (prod_err.empty() ? "" : (" err=" + prod_err));
            ++failures;
        }

        if (has_baseline) {
            const auto it = ref_by_name.find(s.name);
            if (it == ref_by_name.end()) {
                status = "FAIL";
                first_diff = "missing in frozen legacy baseline: " + s.name;
                ++failures;
            } else {
                const auto& ref = *it->second;
                ref_present = true;
                ref_accept = ref.actual_accept;
                ref_err = ref.error;
                if (!tampered && ref.sample_sha256 != sample_sha) {
                    status = "FAIL";
                    first_diff = "sample SHA-256 mismatch vs baseline: baseline=" + ref.sample_sha256 +
                                 " actual=" + sample_sha;
                    ++failures;
                } else if (prod_ok != ref.actual_accept) {
                    status = "FAIL";
                    first_diff = "verdict mismatch: legacy=" + std::string(ref.actual_accept ? "ACCEPT" : "REJECT") +
                                 " production_cgltf=" + std::string(prod_ok ? "ACCEPT" : "REJECT") +
                                 " leg_err=(" + ref.error + ") prod_err=(" + prod_err + ")";
                    ++failures;
                } else if (prod_ok && ref.actual_accept) {
                    const auto d = forzero_lab::compare_models(ref.model, prod_m, "legacy", "production_cgltf");
                    max_v = d.max_abs_vertex_diff;
                    max_b = d.max_abs_bounds_diff;
                    global_max_vert_diff = std::max(global_max_vert_diff, max_v);
                    global_max_bounds_diff = std::max(global_max_bounds_diff, max_b);
                    if (!d.ok) {
                        status = "FAIL";
                        first_diff = d.first_diff;
                        ++failures;
                    }
                }
            }
        }

        std::cout << "[" << status << "] " << s.name << " (" << s.category << ", " << bytes.size() << "B"
                  << (tampered ? ", TAMPERED" : "") << ") production_cgltf=" << (prod_ok ? "ACCEPT" : "REJECT");
        if (ref_present) {
            std::cout << " legacy=" << (ref_accept ? "ACCEPT" : "REJECT");
            if (prod_ok && ref_accept) {
                std::cout << " submeshes=" << prod_m.submeshes.size()
                          << " max_vdiff=" << max_v << " max_bdiff=" << max_b;
            }
        }
        if (!first_diff.empty()) {
            std::cout << " DIFF: " << first_diff
                      << " | replay: " << argv[0] << " --frozen-baseline \"" << baseline_path.string()
                      << "\" --sample \"" << load_path.string() << "\"";
        }
        std::cout << "\n";

        if (!first_case) json_cases << ",\n";
        first_case = false;
        std::size_t total_verts = 0, total_idx = 0;
        if (prod_ok) {
            for (const auto& sm : prod_m.submeshes) {
                total_verts += sm.vertices.size() / 11;
                total_idx += sm.indices.size();
            }
        }
        json_cases << "    {\"name\":\"" << forzero_lab::json_escape(s.name) << "\","
                   << "\"category\":\"" << s.category << "\","
                   << "\"bytes\":" << bytes.size() << ","
                   << "\"sample_sha256\":\"" << sample_sha << "\","
                   << "\"tampered\":" << (tampered ? "true" : "false") << ","
                   << "\"expected_accept\":" << (s.expected_accept ? "true" : "false") << ","
                   << "\"legacy_accept\":" << (ref_present ? (ref_accept ? "true" : "false") : "null") << ","
                   << "\"production_accept\":" << (prod_ok ? "true" : "false") << ","
                   << "\"submeshes\":" << (prod_ok ? prod_m.submeshes.size() : 0) << ","
                   << "\"vertices\":" << total_verts << ","
                   << "\"indices\":" << total_idx << ","
                   << "\"max_vertex_diff\":" << max_v << ","
                   << "\"max_bounds_diff\":" << max_b << ","
                   << "\"legacy_error\":\"" << forzero_lab::json_escape(ref_err) << "\","
                   << "\"production_error\":\"" << forzero_lab::json_escape(prod_err) << "\","
                   << "\"status\":\"" << status << "\","
                   << "\"first_diff\":\"" << forzero_lab::json_escape(first_diff) << "\"}";

        if (s.benchmark && prod_ok && !tampered && overrides.empty()) {
            const auto st = bench_production(bytes, s.name, warmup, rounds);
            if (!first_bench) json_bench << ",\n";
            first_bench = false;
            json_bench << "    {\"name\":\"" << forzero_lab::json_escape(s.name) << "\","
                       << "\"bytes\":" << bytes.size() << ","
                       << "\"warmup\":" << warmup << ",\"rounds\":" << rounds << ","
                       << "\"production_cgltf\":{\"median_ms\":" << std::setprecision(6) << st.median_ms
                       << ",\"p95_ms\":" << st.p95_ms << ",\"min_ms\":" << st.min_ms
                       << ",\"max_ms\":" << st.max_ms << ",\"peak_heap_bytes\":" << st.peak_heap_bytes << "}}";
            std::cout << "[BENCH-PROD] " << s.name << " N=" << rounds
                      << " med=" << st.median_ms << "ms p95=" << st.p95_ms
                      << "ms cpp_heap=" << st.peak_heap_bytes << "B\n";
        }

        // Verify load_glb_model() directly (including uniform_scale=0.5 on dam-roadblock.glb)
        if (s.real_asset && overrides.empty()) {
            auto run_load_check = [&](const std::string& label, double scale) {
                bool lok = false;
                std::string lerr, ldiff;
                forzero::ExternalModel lm;
                try {
                    lm = forzero::load_glb_model(s.path.string(), scale);
                    lok = true;
                } catch (const std::exception& e) {
                    lerr = e.what();
                }
                std::string lst = lok ? "PASS" : "FAIL";
                if (!lok) ++failures;
                if (lok && has_baseline) {
                    const auto it = load_ref_by_name.find(label);
                    if (it == load_ref_by_name.end()) {
                        lst = "FAIL";
                        ldiff = "missing in baseline load_checks";
                        ++failures;
                    } else if (!it->second->actual_accept) {
                        lst = "FAIL";
                        ldiff = "legacy load_glb_model failed";
                        ++failures;
                    } else {
                        const auto d = forzero_lab::compare_models(it->second->model, lm, "legacy", "production_cgltf");
                        global_max_vert_diff = std::max(global_max_vert_diff, d.max_abs_vertex_diff);
                        global_max_bounds_diff = std::max(global_max_bounds_diff, d.max_abs_bounds_diff);
                        if (!d.ok) {
                            lst = "FAIL";
                            ldiff = d.first_diff;
                            ++failures;
                        }
                    }
                }
                std::cout << "[" << lst << "] load_glb_model " << label
                          << " scale=" << scale << (ldiff.empty() ? "" : (" DIFF: " + ldiff)) << "\n";
                if (!first_load) json_load << ",\n";
                first_load = false;
                json_load << "    {\"name\":\"" << forzero_lab::json_escape(label) << "\","
                          << "\"scale\":" << scale << ",\"status\":\"" << lst << "\","
                          << "\"error\":\"" << forzero_lab::json_escape(lerr) << "\","
                          << "\"first_diff\":\"" << forzero_lab::json_escape(ldiff) << "\"}";
            };
            run_load_check(s.name, 1.0);
            if (s.name == "dam-roadblock.glb") run_load_check(s.name + "@scale0.5", 0.5);
        }
    }

    // Cumulative geometry bytes parity check
    if (has_baseline && overrides.empty()) {
        if (!baseline.oversized_16mib_rejected || cum_prod_geom != baseline.cumulative_geom_bytes) {
            std::cerr << "[FAIL] Cumulative geometry bytes mismatch: legacy=" << baseline.cumulative_geom_bytes
                      << " production_cgltf=" << cum_prod_geom << "\n";
            ++failures;
        } else {
            std::cout << "[PASS] Cumulative geometry bytes parity: bytes=" << cum_prod_geom << "\n";
        }
    } else if (!has_baseline) {
        std::cout << "[INFO] Cumulative geometry bytes (production_cgltf only, baseline MISSING): bytes=" << cum_prod_geom << "\n";
    }

    // In-memory > 16 MiB raw GLB budget rejection check
    {
        std::vector<std::uint8_t> oversized(forzero::max_model_bytes + 4, 0);
        bool prod_rej = false;
        try {
            (void)forzero::parse_glb_model(oversized, "oversized_16mib", 1.0);
        } catch (const std::exception&) {
            prod_rej = true;
        }
        if (!prod_rej) {
            std::cerr << "[FAIL] >16 MiB raw GLB budget was not rejected by production loader\n";
            ++failures;
        } else {
            std::cout << "[PASS] invalid_over_16mib (in-memory, " << oversized.size() << "B) production_cgltf=REJECT\n";
        }
    }

    const auto proc_mem = forzero::query_process_memory();
    const std::string baseline_status = has_baseline ? "VERIFIED" : "MISSING";
    std::cout << "[STATS] production_backend=" << kProdBackend
              << " legacy_baseline_status=" << baseline_status
              << " cases=" << samples.size()
              << " max_vertex_diff=" << global_max_vert_diff
              << " max_bounds_diff=" << global_max_bounds_diff
              << " proc_peak_ws_mb=" << proc_mem.peak_working_set_mb
              << " failures=" << failures << "\n";

    if (!report_path.empty()) {
        fs::create_directories(report_path.parent_path());
        std::ofstream ofs(report_path, std::ios::trunc);
        ofs << "{\n"
            << "  \"task\": \"ENGINE-05\",\n"
            << "  \"production_backend\": \"" << kProdBackend << "\",\n"
            << "  \"production_source\": \"" << forzero_lab::json_escape(kProdSource) << "\",\n"
            << "  \"compiler\": \"" << forzero_lab::json_escape(forzero_lab::compiler_id_string()) << "\",\n"
            << "  \"legacy_baseline_status\": \"" << baseline_status << "\",\n"
            << "  \"legacy_baseline_path\": \"" << forzero_lab::json_escape(baseline_path.string()) << "\",\n"
            << "  \"legacy_source_sha256\": \"" << (has_baseline ? baseline.source_sha256 : "") << "\",\n"
            << "  \"float_tolerance\": " << forzero_lab::kGlbFloatTol << ",\n"
            << "  \"bounds_tolerance\": " << forzero_lab::kGlbBoundsTol << ",\n"
            << "  \"max_vertex_diff\": " << global_max_vert_diff << ",\n"
            << "  \"max_bounds_diff\": " << global_max_bounds_diff << ",\n"
            << "  \"cumulative_geom_bytes_production\": " << cum_prod_geom << ",\n"
            << "  \"cumulative_geom_bytes_legacy\": " << (has_baseline ? std::to_string(baseline.cumulative_geom_bytes) : "null") << ",\n"
            << "  \"failures\": " << failures << ",\n"
            << "  \"memory_measurement_note\": \"production cgltf uses standard C malloc/free (not captured by C++ operator new HeapScope); compare proc_peak_ws_mb / private_mb alongside cpp_heap bytes\",\n"
            << "  \"process_memory\": {\"working_set_mb\":" << proc_mem.working_set_mb
            << ",\"peak_working_set_mb\":" << proc_mem.peak_working_set_mb
            << ",\"private_mb\":" << proc_mem.private_mb
            << ",\"peak_commit_mb\":" << proc_mem.peak_commit_mb << "},\n"
            << "  \"cases\": [\n" << json_cases.str() << "\n  ],\n"
            << "  \"load_checks\": [\n" << json_load.str() << "\n  ],\n"
            << "  \"benchmarks\": [\n" << json_bench.str() << "\n  ]\n"
            << "}\n";
    }

    return failures == 0 ? 0 : 1;
}
