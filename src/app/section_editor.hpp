#pragma once
#include "race/practice_session.hpp"
#include <algorithm>
#include <cmath>

namespace forzero {
// Lives only while the road is paused. Use the original ticks even when a trial kit is fitted.
struct SectionEditor {
    bool open=false,playing=false,end=false;
    int first=0,last=0,limit=0,cursor=0;
    double step=0,fraction=0;
    static constexpr int lead=PracticeSession::approach_ticks;
    static constexpr int span=PracticeSession::min_section_ticks;
    // Store the pre-step ticks on which real gates were crossed. Penalties
    // change the race clock, so split milliseconds cannot index the recording.
    std::vector<int> gate_ticks;
    // Keep the comparison that was available before this attempt. The PB
    // can be replaced by the run itself on the last physics step.
    std::vector<double> reference_ms;
    bool personal=false,official_column=false,replay_segments=false;
    // The full run can reveal a slower interval even after its physics
    // history has expired. Only range() may enable taking control.
    int slowest_gate=-1;
    std::optional<double> split_delta_ms;
    std::string selected_split;
    void reset_course(const RunRecord* best,const std::vector<double>* reference) {
        gate_ticks.clear();
        slowest_gate=-1;
        personal=best!=nullptr;
        official_column=false;
        replay_segments=false;
        reference_ms.clear();
        if(best) reference_ms=best->splits_ms;
        else if(reference) reference_ms=*reference;
        clear_selection();
    }
    void clear_selection() {
        selected_split.clear();
        split_delta_ms.reset();
    }
    void crossing(int gate,int tick) {
        gate_ticks.resize(gate+1,-1);
        gate_ticks[gate]=tick;
    }
    struct Range { int first,last; };
    std::optional<Range> range(const PracticeSession& p,int gate) const {
        if(gate<1 || gate>=int(gate_ticks.size()) || !p.source_size()) return {};
        const int start=p.source(0).sim_tick;
        const int a=gate_ticks[gate-1]-start,b=gate_ticks[gate]-start;
        if(a<lead || b<a+span || b>=int(p.source_size()) ||
           p.source(a).sim_tick!=gate_ticks[gate-1] || p.source(b).sim_tick!=gate_ticks[gate] ||
           std::abs(p.source(b).travel-p.source(a).travel)<1.) return {};
        return Range{a,b};
    }
    bool has_result_section(const PracticeSession& p) const {
        if(p.source_size()<size_t(lead+span+2)) return false;
        if(p.has_ride_segment() || std::abs(p.source(p.source_size()-1).travel-p.source(lead).travel)>=1.) return true;
        // A stop or a reversal near the line can hide all recent net motion.
        // Keep earlier, still complete gate pairs available for selection.
        for(int i=int(gate_ticks.size())-1;i>0;--i) if(range(p,i)) return true;
        return false;
    }
    void extend_to_ride(const PracticeSession& p) {
        while(first>lead && distance(p)<1.) --first;
        cursor=first;
    }
    std::optional<double> difference(const RunRecord& run,int gate) const {
        if(gate<1 || gate>=int(run.splits_ms.size()) || run.splits_ms.size()!=reference_ms.size()) return {};
        // The result table's delta is cumulative. The drill is just one interval.
        return (run.splits_ms[gate]-run.splits_ms[gate-1])-(reference_ms[gate]-reference_ms[gate-1]);
    }
    void review(const RunRecord& run) {
        slowest_gate=-1;
        double worst=0;
        for(int i=int(run.splits_ms.size())-1;i>0;--i) {
            if(auto delta=difference(run,i); delta && std::round(*delta)>0 && *delta>worst) {
                slowest_gate=i;
                worst=*delta;
            }
        }
    }
    int suggested(const PracticeSession& p,const RunRecord& run) const {
        int gate=-1;
        double worst=0;
        for(int i=int(gate_ticks.size())-1;i>0;--i) {
            if(!range(p,i)) continue;
            if(gate<0) gate=i;
            if(auto delta=difference(run,i); delta && std::round(*delta)>0 && *delta>worst) {
                gate=i;
                worst=*delta;
            }
        }
        return gate;
    }
    bool choose(const PracticeSession& p,const CustomRoute& route,const RunRecord& run,int gate) {
        const auto interval=range(p,gate);
        if(!interval) return false;
        first=cursor=interval->first;
        last=interval->last;
        const auto label=[&](int i) {
            if(i<int(route.gate_names.size()) && !route.gate_names[i].empty()) return route.gate_names[i];
            return "第 "+std::to_string(i-route.first_timed_gate()+1)+" 门";
        };
        selected_split=label(gate-1)+" → "+label(gate);
        split_delta_ms=difference(run,gate);
        return true;
    }
    bool begin(const PracticeSession& p,double dt) {
        if(p.source_size()<size_t(lead+span+2))return false;
        step=dt;
        clear_selection();
        limit=int(p.source_size())-1;
        first=p.is_section_drill()?int(p.section_start()):std::max(lead,limit-int(std::lround(4/dt)));
        last=p.is_section_drill()?int(p.section_end()):limit;
        cursor=first;
        open=true; end=playing=false;
        return true;
    }
    void set(int i) {
        playing=false;
        clear_selection();
        if(end) last=std::clamp(i,first+span,limit);
        else first=std::clamp(i,lead,last-span);
        cursor=end?last:first;
    }
    void drag(float t,bool start) {
        int i=lead+int(std::lround(std::clamp(t,0.f,1.f)*(limit-lead)));
        if(start)end=std::abs(last-i)<std::abs(first-i);
        set(i);
    }
    void toggle() {
        playing=!playing;
        if(playing){cursor=first;fraction=0;}
    }
    void update(double dt) {
        if(!open || !playing)return;
        fraction+=dt/step;
        cursor+=int(fraction); fraction-=int(fraction);
        if(cursor>=last){cursor=last;playing=false;}
    }
    double distance(const PracticeSession& p) const {
        return std::abs(p.source(last).travel-p.source(first).travel);
    }
    Rider preview(const PracticeSession& p,Rider copy) const {
        auto& r=p.source(cursor);
        copy.position=r.pos;copy.heading=r.heading;copy.lean=r.lean;
        copy.speed=r.speed;copy.travel=r.travel;copy.steering=r.steering;
        return copy;
    }
};
}
