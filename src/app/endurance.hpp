#pragma once
#include "tools/course_guide.hpp"
#include "platform/memory_stats.hpp"
#include <chrono>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <SDL3/SDL.h>
#ifdef SDL_PLATFORM_ANDROID
#include "platform/android_thermal.hpp"
#endif
#include <memory>
#include <numeric>

namespace forzero {

// Drive the actual client at wall-clock speed. Each pass starts on the longest
// forward single-lap official route. The controller only supplies rider inputs.
class EnduranceRide {
    int seconds_=0, passes_=0, recoveries_=0, last_report_=0, skips_=0;
    double travel_=0, stalled_=0, prior_ms_=0;
    std::vector<double> frames_;
    WorkshopRoute line_;
    std::unique_ptr<WorkshopDriver> driver_;
    CustomRoute route_;
public:
    bool enabled() const {return seconds_>0;}
    void configure(int seconds) {
        if(seconds<=0 || seconds>86400) throw std::runtime_error("Invalid endurance duration");
        seconds_=seconds;
    }
    void begin(const std::vector<OfficialCourse>& courses, VehicleId vehicle) {
        const OfficialCourse* selected=nullptr;
        for(const auto& c:courses) {
            if (!c.reverse && c.laps==1 && c.route.official &&
                (!selected || c.route.length_m>selected->route.length_m)) selected=&c;
        }
        if(!selected) throw std::runtime_error("No endurance route");
        route_=selected->route;
        line_=course_guide(*selected,vehicle);
        std::cout<<"[RIDE] route="<<route_.id<<" duration="<<seconds_<<"s"<<std::endl;
    }

    template<class Start>
    DriveInput next(const Rider& rider, double dt, Start start) {
        if (driver_) {
            travel_+=std::abs(rider.speed)*dt;
            stalled_=std::abs(rider.speed)<.3 ? stalled_+dt : 0.;
            if (line_.path.back().distance-line_.path[driver_->nearest].distance<.55) {
                ++passes_;
                driver_.reset();
            } else if(stalled_>8.) {
                ++recoveries_;
                driver_.reset();
            }
        }
        if(!driver_) {
            start(route_);
            driver_=std::make_unique<WorkshopDriver>(line_);
            stalled_=0;
        }
        return driver_->controls(rider,10.8);
    }

    bool sample(double elapsed_ms,int ticks,bool rendered,double gpu_mb) {
        if (rendered) {
            if (prior_ms_>0) frames_.push_back(elapsed_ms-prior_ms_);
            prior_ms_=elapsed_ms;
        } else ++skips_;
        const auto t=int(elapsed_ms*.001);
        const bool done=t>=seconds_;
        if(t<last_report_+60 && !done) return false;
        if (frames_.empty()) throw std::runtime_error("No rendered frames during endurance check");
        auto m=query_process_memory();
        std::sort(frames_.begin(),frames_.end());
        auto sample=[&](double q){ return frames_[std::size_t((frames_.size()-1)*q)]; };
        std::ostringstream report;
        report<<std::fixed<<std::setprecision(2)<<"[RIDE] second="<<t<<" ticks="<<ticks
                 <<" metres="<<travel_<<" passes="<<passes_<<" recoveries="<<recoveries_
                 <<" frames="<<frames_.size()<<" skipped="<<skips_
                 <<" p50="<<sample(.5)<<" p95="<<sample(.95)<<" p99="<<sample(.99)<<" max="<<frames_.back()
                 <<" ws="<<m.working_set_mb<<" priv="<<m.private_mb<<" peak="<<m.peak_working_set_mb
                 <<" staticGPU="<<gpu_mb;
#ifdef SDL_PLATFORM_ANDROID
        const auto thermal=android_thermal_status();
        report<<" thermal=";
        if (thermal<0) report<<"unknown";
        else report<<thermal;
#endif
        std::cout<<report.str()<<std::endl;
        frames_.clear();
        skips_=0;
        last_report_=t;
        return done;
    }
};
} // namespace forzero
