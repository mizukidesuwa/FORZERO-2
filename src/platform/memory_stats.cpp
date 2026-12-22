#include "platform/memory_stats.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__ANDROID__)
#include <cstdio>
#include <cstring>
#elif defined(__APPLE__)
#include <mach/mach.h>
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
#elif defined(__ANDROID__)
    if(auto* file=std::fopen("/proc/self/status","r")) {
        char line[256];
        while (std::fgets(line,sizeof(line),file)) {
            double kib=0;
            if(std::sscanf(line,"VmRSS: %lf",&kib)==1) out.working_set_mb=kib/1024.;
            if(std::sscanf(line,"VmHWM: %lf",&kib)==1) out.peak_working_set_mb=kib/1024.;
        }
        std::fclose(file);
    }
#elif defined(__APPLE__)
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t count=MACH_TASK_BASIC_INFO_COUNT;
    if(task_info(mach_task_self(),MACH_TASK_BASIC_INFO,reinterpret_cast<task_info_t>(&info),&count)==KERN_SUCCESS) {
        out.working_set_mb=info.resident_size/(1024.*1024.);
        out.peak_working_set_mb=info.resident_size_max/(1024.*1024.);
    }
#endif
    return out;
}

} // namespace forzero
