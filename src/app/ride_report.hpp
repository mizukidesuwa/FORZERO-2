#pragma once

#include "render/graphics.hpp"
#include <SDL3/SDL.h>
#if defined(SDL_PLATFORM_IOS) && defined(FORZERO_FSR31)
#include "fsr31/metal/forzero_metal.h"
#endif
#include <algorithm>
#include <array>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>
#include <vector>

namespace forzero {

// Measure start-to-start time, including pacing, against the preceding frame.
// One row per second or settings change. No disk I/O, location or user data.
class RideReport {
public:
    struct Mode {
        GraphicsMode requested, quality;
        int scale, limit;
        double target;
        FsrMode fsr;
        FsrAlgorithm algorithm;
        bool generation;
        int width,height;
        bool operator==(const Mode&) const = default;
    };
private:
    static constexpr unsigned capacity=600;
    struct Row {
        Mode mode{};
        unsigned segment=0,frames=0,generated=0,available=0,fsr1=0,fsr31=0;
        unsigned width=0,height=0,output_w=0,output_h=0;
        bool audio=false,playing=false,muted=false,signal=false;
        float volume=0;
        double duration=0,work=0,wait=0,p95=0,worst=0;
    };
    std::vector<Row> rows_{capacity};
    std::array<double,256> times_{};
    std::uint64_t serial_=0;
    unsigned segment_=0;
    bool connected_=false,pending_=false,open_=false;
    Row& current() { return rows_[serial_%capacity]; }
    void close() {
        if(!open_) return;
        auto& r=current();
        if(r.frames) {
            auto nth=times_.begin()+(r.frames*95-1)/100;
            std::nth_element(times_.begin(),nth,times_.begin()+r.frames);
            r.p95=*nth;
        }
        open_=false;
    }
public:
    void tick(double seconds) {
        if(!pending_) return;
        pending_=false;
        auto& r=current();
        const double ms=seconds*1000;
        times_[r.frames-1]=ms;
        r.duration+=ms;
        r.worst=std::max(r.worst,ms);
        if(r.duration>=1000 || r.frames==times_.size()) close();
    }

    void begin(bool riding,Mode mode) {
        if(!riding) {
            close();
            connected_=false;
            return;
        }
        if(open_ && current().mode!=mode) close();
        if(!connected_) ++segment_;
        connected_=true;
        if(!open_) {
            ++serial_;
            current()={};
            current().segment=segment_;
            current().mode=mode;
            open_=true;
        }
#if defined(SDL_PLATFORM_IOS) && defined(FORZERO_FSR31)
        static_assert(capacity==FZ_METAL_WINDOWS);
        FZ_SelectPresentationWindow(serial_);
#endif
    }

    template<class Renderer,class Audio>
    void finish(bool rendered,double work,double wait,unsigned generated,const Renderer& gpu,const Audio& audio) {
        if(!open_) return;
#if defined(SDL_PLATFORM_IOS) && defined(FORZERO_FSR31)
        FZ_SelectPresentationWindow(0);
#endif
        if(!rendered) return;
        auto& r=current();
        if(!r.frames) {
            r.width=gpu.last_width(); r.height=gpu.last_height();
            r.output_w=gpu.display_width(); r.output_h=gpu.display_height();
            r.audio=audio.active(); r.playing=audio.playing();
            r.muted=audio.is_muted(); r.volume=audio.volume();
        }
        ++r.frames;
        r.work+=work;
        r.wait+=wait;
        r.generated+=generated;
        r.available+=gpu.generation_available();
        r.fsr31+=gpu.fsr31_active();
        r.fsr1+=gpu.fsr_active() && !gpu.fsr31_active();
        r.signal|=audio.sent_signal();
        pending_=true;
    }

    // Called from the paused settings screen, after tick has timed the last ride frame.
    std::string csv(const char* version,int build) {
        close();
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<std::fixed<<std::setprecision(3);
        for(auto i=serial_>capacity?serial_-capacity+1:1;i<=serial_;++i) {
            const auto& r=rows_[i%capacity];
            if(!r.frames || !r.duration) continue;
            if(out.tellp()==0)
                out<<"version,build,platform,segment,sample,elapsed_ms,requested,quality,scale_pct,limit,target_fps,"
                       "fsr,algorithm,fsr1_frames,fsr31_frames,render_w,render_h,output_w,output_h,fg_request,"
                       "fg_available_frames,real_frames,generated_submits,real_fps,work_ms,swap_wait_ms,p95_ms,worst_ms,"
                       "presented,dropped,display_fps,gpu_samples,gpu_sum_ms,thermal,"
                       "audio_open,audio_running,muted,volume,audio_signal\n";
            const auto& m=r.mode;
            out<<version<<','<<build<<','<<SDL_GetPlatform()<<','<<r.segment<<','<<i<<','<<r.duration<<','
               <<graphics_names[int(m.requested)]<<','<<graphics_names[int(m.quality)]<<','<<m.scale<<','<<m.limit<<','
               <<1./m.target<<','<<fsr_names[int(m.fsr)]<<','<<fsr_algorithm_names[int(m.algorithm)]<<','
               <<r.fsr1<<','<<r.fsr31<<','<<r.width<<','<<r.height<<','<<r.output_w<<','<<r.output_h<<','
               <<m.generation<<','<<r.available<<','<<r.frames<<','<<r.generated<<','<<r.frames*1000./r.duration<<','
               <<r.work/r.frames<<','<<r.wait/r.frames<<','<<r.p95<<','<<r.worst<<',';
#if defined(SDL_PLATFORM_IOS) && defined(FORZERO_FSR31)
            const auto p=FZ_ReadPresentationWindow(i);
            if(p.serial==i) {
                out<<p.presented<<','<<p.dropped<<',';
                if(p.presented>1 && p.last>p.first) out<<(p.presented-1)/(p.last-p.first);
                out<<','<<p.gpu_samples<<',';
                if(p.gpu_samples) out<<p.gpu_ms;
                out<<','<<p.thermal;
            } else
#endif
            out<<",,,,,";
            out<<','<<r.audio<<','<<r.playing<<','<<r.muted<<','<<r.volume<<','<<r.signal<<'\n';
        }
        return out.str();
    }
};
} // namespace forzero
