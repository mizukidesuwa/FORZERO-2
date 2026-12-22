#pragma once
#include <string_view>

namespace forzero {

struct ProcessMemoryStats {
    double working_set_mb = 0.0;
    double peak_working_set_mb = 0.0;
    double private_mb = 0.0;
    double peak_commit_mb = 0.0;
    // Per-process DXGI video-memory usage. Never add these to CPU totals.
    double gpu_local_mb = -1, gpu_nonlocal_mb = -1;
};

ProcessMemoryStats query_process_memory(std::string_view adapter={});

} // namespace forzero
