#include "glb_backend.hpp"
#include "glb_bench.hpp"
#include "platform/memory_stats.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

forzero_lab::BenchStats bench_legacy(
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
    fs::path out_bin;
    fs::path out_json;
    fs::path source_file;
    int warmup = 5;
    int rounds = 50;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--repo-root" && i + 1 < argc) repo_root = argv[++i];
        else if (arg == "--samples-dir" && i + 1 < argc) samples_dir = argv[++i];
        else if (arg == "--out-bin" && i + 1 < argc) out_bin = argv[++i];
        else if (arg == "--out-json" && i + 1 < argc) out_json = argv[++i];
        else if (arg == "--source-file" && i + 1 < argc) source_file = argv[++i];
        else if (arg == "--warmup" && i + 1 < argc) warmup = std::stoi(argv[++i]);
        else if (arg == "--rounds" && i + 1 < argc) rounds = std::stoi(argv[++i]);
        else {
            std::cerr << "Unknown arg: " << arg << "\n";
            return 2;
        }
    }
    if (samples_dir.empty() || out_bin.empty() || source_file.empty()) {
        std::cerr << "Usage: forzero_lab_legacy_glb_ref --repo-root <dir> --samples-dir <dir> --source-file <legacy.cpp> --out-bin <bin> [--out-json <json>] [--warmup N] [--rounds N]\n";
        return 2;
    }

    forzero_lab::GlbBaseline baseline;
    baseline.backend = "legacy";
    baseline.source_file = source_file.string();
    baseline.source_sha256 = forzero_lab::sha256_file_hex(source_file);
    if (baseline.source_sha256 != FZ_LEGACY_GLB_SHA256) {
        std::cerr << "[FAIL] --source-file does not match the compiled legacy GLB loader\n";
        return 1;
    }
    baseline.compiler = forzero_lab::compiler_id_string();

    const auto samples = forzero_lab::generate_glb_samples(repo_root, samples_dir);
    int failures = 0;
    std::ostringstream json_cases;
    std::ostringstream json_bench;
    bool first_case = true, first_bench = true;

    for (const auto& s : samples) {
        const auto bytes = forzero_lab::read_file_bytes(s.path);
        forzero_lab::GlbRecord rec;
        rec.name = s.name;
        rec.category = s.category;
        rec.sample_sha256 = forzero_lab::sha256_hex(bytes);
        rec.byte_size = bytes.size();
        rec.uniform_scale = 1.0;
        rec.expected_accept = s.expected_accept;

        try {
            rec.model = forzero::parse_glb_model(bytes, s.name, 1.0);
            rec.actual_accept = true;
            baseline.cumulative_geom_bytes += forzero_lab::model_geom_bytes(rec.model);
        } catch (const std::exception& e) {
            rec.actual_accept = false;
            rec.error = e.what();
        }

        const bool ok = (rec.actual_accept == rec.expected_accept);
        if (!ok) ++failures;
        std::cout << "[" << (ok ? "PASS" : "FAIL") << "] legacy " << rec.name
                  << " (" << rec.category << ", " << rec.byte_size << "B) "
                  << (rec.actual_accept ? "ACCEPT" : "REJECT");
        if (rec.actual_accept) {
            std::cout << " submeshes=" << rec.model.submeshes.size();
        } else if (!rec.error.empty()) {
            std::cout << " err=\"" << rec.error << "\"";
        }
        std::cout << "\n";

        if (!first_case) json_cases << ",\n";
        first_case = false;
        std::size_t total_verts = 0, total_idx = 0;
        if (rec.actual_accept) {
            for (const auto& sm : rec.model.submeshes) {
                total_verts += sm.vertices.size() / 11;
                total_idx += sm.indices.size();
            }
        }
        json_cases << "    {\"name\":\"" << forzero_lab::json_escape(rec.name) << "\","
                   << "\"category\":\"" << rec.category << "\","
                   << "\"bytes\":" << rec.byte_size << ","
                   << "\"sample_sha256\":\"" << rec.sample_sha256 << "\","
                   << "\"expected_accept\":" << (rec.expected_accept ? "true" : "false") << ","
                   << "\"actual_accept\":" << (rec.actual_accept ? "true" : "false") << ","
                   << "\"submeshes\":" << (rec.actual_accept ? rec.model.submeshes.size() : 0) << ","
                   << "\"vertices\":" << total_verts << ","
                   << "\"indices\":" << total_idx << ","
                   << "\"error\":\"" << forzero_lab::json_escape(rec.error) << "\"}";

        if (s.benchmark && rec.actual_accept) {
            const auto st = bench_legacy(bytes, s.name, warmup, rounds);
            if (!first_bench) json_bench << ",\n";
            first_bench = false;
            json_bench << "    {\"name\":\"" << forzero_lab::json_escape(s.name) << "\","
                       << "\"bytes\":" << rec.byte_size << ","
                       << "\"warmup\":" << warmup << ",\"rounds\":" << rounds << ","
                       << "\"median_ms\":" << std::setprecision(6) << st.median_ms << ","
                       << "\"p95_ms\":" << st.p95_ms << ","
                       << "\"min_ms\":" << st.min_ms << ","
                       << "\"max_ms\":" << st.max_ms << ","
                       << "\"peak_heap_bytes\":" << st.peak_heap_bytes << "}";
            std::cout << "[BENCH-LEGACY] " << s.name << " N=" << rounds
                      << " med=" << st.median_ms << "ms p95=" << st.p95_ms
                      << "ms heap=" << st.peak_heap_bytes << "B\n";
        }

        if (s.real_asset) {
            forzero_lab::GlbRecord lr;
            lr.name = s.name;
            lr.category = "load_glb_model";
            lr.sample_sha256 = rec.sample_sha256;
            lr.byte_size = rec.byte_size;
            lr.uniform_scale = 1.0;
            lr.expected_accept = true;
            try {
                lr.model = forzero::load_glb_model(s.path.string(), 1.0);
                lr.actual_accept = true;
            } catch (const std::exception& e) {
                lr.actual_accept = false;
                lr.error = e.what();
                ++failures;
            }
            baseline.load_checks.push_back(std::move(lr));

            if (s.name == "dam-roadblock.glb") {
                forzero_lab::GlbRecord sr;
                sr.name = s.name + "@scale0.5";
                sr.category = "load_glb_model_scale";
                sr.sample_sha256 = rec.sample_sha256;
                sr.byte_size = rec.byte_size;
                sr.uniform_scale = 0.5;
                sr.expected_accept = true;
                try {
                    sr.model = forzero::load_glb_model(s.path.string(), 0.5);
                    sr.actual_accept = true;
                } catch (const std::exception& e) {
                    sr.actual_accept = false;
                    sr.error = e.what();
                    ++failures;
                }
                baseline.load_checks.push_back(std::move(sr));
            }
        }

        baseline.records.push_back(std::move(rec));
    }

    // In-memory >16 MiB raw GLB budget rejection check
    {
        std::vector<std::uint8_t> oversized(forzero::max_model_bytes + 4, 0);
        try {
            (void)forzero::parse_glb_model(oversized, "oversized_16mib", 1.0);
            baseline.oversized_16mib_rejected = false;
            ++failures;
        } catch (const std::exception&) {
            baseline.oversized_16mib_rejected = true;
        }
        std::cout << "[" << (baseline.oversized_16mib_rejected ? "PASS" : "FAIL")
                  << "] legacy invalid_over_16mib (" << oversized.size() << "B) "
                  << (baseline.oversized_16mib_rejected ? "REJECT" : "ACCEPT") << "\n";
    }

    forzero_lab::write_glb_baseline(out_bin, baseline);
    const auto proc_mem = forzero::query_process_memory();

    std::cout << "[FROZEN] backend=" << baseline.backend
              << " source_sha256=" << baseline.source_sha256
              << " cases=" << baseline.records.size()
              << " load_checks=" << baseline.load_checks.size()
              << " cumulative_geom_bytes=" << baseline.cumulative_geom_bytes
              << " proc_peak_ws_mb=" << proc_mem.peak_working_set_mb
              << " failures=" << failures
              << " out_bin=" << out_bin.string() << "\n";

    if (!out_json.empty()) {
        fs::create_directories(out_json.parent_path());
        std::ofstream ofs(out_json, std::ios::trunc);
        ofs << "{\n"
            << "  \"backend\": \"" << baseline.backend << "\",\n"
            << "  \"source_file\": \"" << forzero_lab::json_escape(baseline.source_file) << "\",\n"
            << "  \"source_sha256\": \"" << baseline.source_sha256 << "\",\n"
            << "  \"compiler\": \"" << forzero_lab::json_escape(baseline.compiler) << "\",\n"
            << "  \"cases_count\": " << baseline.records.size() << ",\n"
            << "  \"load_checks_count\": " << baseline.load_checks.size() << ",\n"
            << "  \"oversized_16mib_rejected\": " << (baseline.oversized_16mib_rejected ? "true" : "false") << ",\n"
            << "  \"cumulative_geom_bytes\": " << baseline.cumulative_geom_bytes << ",\n"
            << "  \"failures\": " << failures << ",\n"
            << "  \"baseline_bin\": \"" << forzero_lab::json_escape(out_bin.string()) << "\",\n"
            << "  \"memory_measurement_note\": \"peak_heap_bytes uses scoped global operator new/delete; proc_peak_ws_mb from GetProcessMemoryInfo\",\n"
            << "  \"process_memory\": {\"working_set_mb\":" << proc_mem.working_set_mb
            << ",\"peak_working_set_mb\":" << proc_mem.peak_working_set_mb
            << ",\"private_mb\":" << proc_mem.private_mb
            << ",\"peak_commit_mb\":" << proc_mem.peak_commit_mb << "},\n"
            << "  \"cases\": [\n" << json_cases.str() << "\n  ],\n"
            << "  \"benchmarks\": [\n" << json_bench.str() << "\n  ]\n"
            << "}\n";
    }

    return failures == 0 ? 0 : 1;
}
