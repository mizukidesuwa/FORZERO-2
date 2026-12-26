#pragma once

#include "glb_backend.hpp"
#include "heap_tracker.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <utility>
#include <vector>

namespace forzero_lab {

// Compile-time shared benchmark harness for independent GLB loader targets.
// Keeps parser symbol linkage and target isolation strictly intact with zero
// heap-allocated callable wrapper or virtual dispatch overhead.
template <typename ParseFn>
BenchStats run_glb_benchmark(ParseFn&& parse_fn, int warmup, int rounds) {
    using SteadyClock = std::chrono::steady_clock;

    for (int i = 0; i < warmup; ++i) {
        volatile std::size_t g = parse_fn().submeshes.size();
        (void)g;
    }
    std::vector<double> times;
    times.reserve(static_cast<std::size_t>(rounds));
    std::size_t max_peak = 0;
    for (int i = 0; i < rounds; ++i) {
        HeapScope heap;
        const auto t0 = SteadyClock::now();
        auto model = parse_fn();
        const auto t1 = SteadyClock::now();
        max_peak = std::max(max_peak, heap.peak_bytes());
        volatile std::size_t g = model.submeshes.size();
        (void)g;
        times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    return compute_bench_stats(std::move(times), max_peak);
}

} // namespace forzero_lab
