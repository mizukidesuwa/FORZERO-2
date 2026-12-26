#pragma once

#include "render/gltf_loader.hpp"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace forzero_lab {

inline constexpr float kGlbFloatTol = 1e-6f;
inline constexpr double kGlbBoundsTol = 1e-6;

struct GlbSample {
    std::string name;
    std::string category;
    std::filesystem::path path;
    bool expected_accept = true;
    bool real_asset = false;
    bool benchmark = false;
};

struct GlbRecord {
    std::string name;
    std::string category;
    std::string sample_sha256;
    std::uint64_t byte_size = 0;
    double uniform_scale = 1.0;
    bool expected_accept = true;
    bool actual_accept = false;
    std::string error;
    forzero::ExternalModel model;
};

struct GlbBaseline {
    std::string backend;
    std::string source_file;
    std::string source_sha256;
    std::string compiler;
    bool oversized_16mib_rejected = false;
    std::uint64_t cumulative_geom_bytes = 0;
    std::vector<GlbRecord> load_checks;
    std::vector<GlbRecord> records;
};

struct ModelDiff {
    bool ok = true;
    std::string first_diff;
    double max_abs_vertex_diff = 0.0;
    double max_abs_bounds_diff = 0.0;
};

struct BenchStats {
    double median_ms = 0.0;
    double p95_ms = 0.0;
    double min_ms = 0.0;
    double max_ms = 0.0;
    std::size_t peak_heap_bytes = 0;
};

std::string sha256_hex(std::span<const std::uint8_t> bytes);
std::string sha256_file_hex(const std::filesystem::path& path);
std::vector<std::uint8_t> read_file_bytes(const std::filesystem::path& path);
std::string json_escape(const std::string& s);
std::string compiler_id_string();
std::size_t model_geom_bytes(const forzero::ExternalModel& model);

// Generates all 28 original ENGINE-01 samples plus valid_unescaped_utf8_labels.glb (29 total).
std::vector<GlbSample> generate_glb_samples(
    const std::filesystem::path& repo_root,
    const std::filesystem::path& out_dir);

ModelDiff compare_models(
    const forzero::ExternalModel& ref,
    const forzero::ExternalModel& actual,
    const char* ref_label = "legacy",
    const char* actual_label = "cgltf");

BenchStats compute_bench_stats(std::vector<double> samples_ms, std::size_t peak_heap_bytes);

void write_glb_baseline(const std::filesystem::path& path, const GlbBaseline& baseline);
GlbBaseline read_glb_baseline(const std::filesystem::path& path);

} // namespace forzero_lab
