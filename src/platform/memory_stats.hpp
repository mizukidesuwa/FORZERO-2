#pragma once

namespace forzero {

struct ProcessMemoryStats {
    double working_set_mb = 0.0;
    double peak_working_set_mb = 0.0;
    double private_mb = 0.0;
};

ProcessMemoryStats query_process_memory();

} // namespace forzero
