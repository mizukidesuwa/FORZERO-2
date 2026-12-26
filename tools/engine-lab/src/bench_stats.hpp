#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace forzero_lab {

struct SampleSummary {
    double median_ms = 0.0;
    double p95_ms = 0.0;
    double min_ms = 0.0;
    double max_ms = 0.0;
};

// Pure sample distribution summary shared across engine-lab benchmarks.
// Uses exact ceil(0.95 * n) - 1 index rule matching existing GLB/JSON baselines.
inline SampleSummary summarize_samples_ms(std::vector<double> samples_ms) {
    SampleSummary s;
    if (samples_ms.empty()) return s;
    std::sort(samples_ms.begin(), samples_ms.end());
    s.min_ms = samples_ms.front();
    s.max_ms = samples_ms.back();
    const std::size_t n = samples_ms.size();
    s.median_ms = (n % 2 == 1)
        ? samples_ms[n / 2]
        : 0.5 * (samples_ms[n / 2 - 1] + samples_ms[n / 2]);
    const std::size_t p95_idx = std::min(
        n - 1,
        static_cast<std::size_t>(std::ceil(0.95 * static_cast<double>(n))) - 1);
    s.p95_ms = samples_ms[p95_idx];
    return s;
}

} // namespace forzero_lab
