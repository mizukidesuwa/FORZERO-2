#include "platform/memory_stats.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#endif

namespace forzero {

ProcessMemoryStats query_process_memory() {
    ProcessMemoryStats out;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        constexpr double kToMiB = 1.0 / (1024.0 * 1024.0);
        out.working_set_mb = static_cast<double>(pmc.WorkingSetSize) * kToMiB;
        out.peak_working_set_mb = static_cast<double>(pmc.PeakWorkingSetSize) * kToMiB;
        out.private_mb = static_cast<double>(pmc.PrivateUsage) * kToMiB;
    }
#endif
    return out;
}

} // namespace forzero
