#include "platform/memory_stats.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#include <dxgi1_4.h>
#elif defined(__ANDROID__)
#include <cstdio>
#include <cstring>
#elif defined(__APPLE__)
#include <mach/mach.h>
#endif

namespace forzero {

ProcessMemoryStats query_process_memory([[maybe_unused]] std::string_view adapter) {
    ProcessMemoryStats out;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        constexpr double kToMiB = 1.0 / (1024.0 * 1024.0);
        out.working_set_mb = static_cast<double>(pmc.WorkingSetSize) * kToMiB;
        out.peak_working_set_mb = static_cast<double>(pmc.PeakWorkingSetSize) * kToMiB;
        out.private_mb = static_cast<double>(pmc.PrivateUsage) * kToMiB;
        out.peak_commit_mb = static_cast<double>(pmc.PeakPagefileUsage) * kToMiB;
    }
    // Opt in only at measured loading boundaries, never in an ordinary frame.
    if (!adapter.empty()) {
        struct VideoMemory {
            IDXGIAdapter3* selected=nullptr;
            explicit VideoMemory(std::string_view name) {
                IDXGIFactory1* factory=nullptr;
                if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return;
                IDXGIAdapter1* item=nullptr;
                for (UINT i=0; SUCCEEDED(factory->EnumAdapters1(i,&item)); ++i) {
                    DXGI_ADAPTER_DESC1 desc{};
                    char label[512]{};
                    if (SUCCEEDED(item->GetDesc1(&desc)) &&
                        WideCharToMultiByte(CP_UTF8,0,desc.Description,-1,label,sizeof(label),nullptr,nullptr) &&
                        name==label) item->QueryInterface(IID_PPV_ARGS(&selected));
                    item->Release();
                    if (selected) break;
                }
                factory->Release();
            }
            ~VideoMemory() { if (selected) selected->Release(); }
        };
        // One renderer and one chosen adapter per measurement process.
        static const VideoMemory memory(adapter);
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (memory.selected) {
            if (SUCCEEDED(memory.selected->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info)))
                out.gpu_local_mb=info.CurrentUsage/1048576.;
            if (SUCCEEDED(memory.selected->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,&info)))
                out.gpu_nonlocal_mb=info.CurrentUsage/1048576.;
        }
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
