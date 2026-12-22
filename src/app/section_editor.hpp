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
    bool begin(const PracticeSession& p,double dt) {
        if(p.source_size()<size_t(lead+span+2))return false;
        step=dt;
        limit=int(p.source_size())-1;
        first=p.is_section_drill()?int(p.section_start()):std::max(lead,limit-int(std::lround(4/dt)));
        last=p.is_section_drill()?int(p.section_end()):limit;
        cursor=first;
        open=true; end=playing=false;
        return true;
    }
    void set(int i) {
        playing=false;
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
