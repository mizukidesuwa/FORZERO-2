#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>

namespace forzero::world_events {

// Simulation seconds are the sole time base. A discontinuity (for example a
// clock edit) starts another segment. The caller owns and branches the history.
struct Clock {
    double seconds{}, minute{}, minutes_per_second{};
    double at(double t) const {
        double m=std::fmod(minute+(t-seconds)*minutes_per_second,1440.);
        return m<0 ? m+1440. : m;
    }
};
inline double minute_at(std::span<const Clock> history,double time) {
    if (history.empty()) return NAN;
    const auto b=std::upper_bound(history.begin(),history.end(),time,
        [](double t,const Clock& c){return t<c.seconds;});
    return b==history.begin() ? history.front().minute : (b-1)->at(time);
}
inline int band(double minute,std::span<const int> starts) {
    if (!(minute>=0 && minute<1440)) return -1;
    return int(std::upper_bound(starts.begin(),starts.end(),minute)-starts.begin());
}

struct Point { double x{}, z{}; };
struct Footprint { Point center; double radius{}; };
struct Corridor { Point from,to; double radius{}; };
inline bool valid(Footprint p) {
    return std::isfinite(p.center.x) && std::isfinite(p.center.z) &&
           std::isfinite(p.radius) && p.radius>=0;
}
inline bool overlaps(Footprint a,Footprint b) {
    return std::hypot(a.center.x-b.center.x,a.center.z-b.center.z)<a.radius+b.radius;
}
inline bool obstructs(Footprint p,Corridor c) {
    if (!valid({c.from,c.radius}) || !valid({c.to,c.radius})) return true;
    const double dx=c.to.x-c.from.x,dz=c.to.z-c.from.z;
    const double d=dx*dx+dz*dz;
    const double t=d>0 ? std::clamp(((p.center.x-c.from.x)*dx+(p.center.z-c.from.z)*dz)/d,0.,1.) : 0;
    return overlaps(p,{{c.from.x+t*dx,c.from.z+t*dz},c.radius});
}

struct Preset { double period{}, duration{}; };
struct Window { double begin{},age{}; };
inline std::optional<Window> active(Preset p,double epoch,double now) {
    if (!(p.period>=p.duration && p.duration>0 && std::isfinite(p.period) &&
          std::isfinite(now-epoch))) return {};
    double age=std::fmod(now-epoch,p.period);
    if (age<0) age+=p.period;
    if (age>=p.duration) return {};
    return Window{now-age,age};
}
struct Lease {
    Footprint area{};
    double begin{},end{};
    bool occupied(double t) const { return begin<=t && t<end; }
};
enum class Phase { Idle, Started, Continuing, Blocked, Released, Invalid };
struct Decision { Phase phase; Lease lease; };
// Stable caller order establishes priority. Replaying a window never extends
// its deadline. The previous lease belongs to this candidate only.
inline Decision evaluate(bool enabled,Preset p,double epoch,double now,Footprint area,
                         Lease previous,std::span<const Lease> taken) {
    const auto window=active(p,epoch,now);
    if (!enabled || !window)
        return {previous.begin<previous.end ? Phase::Released : Phase::Idle,{}};
    if (!valid(area)) return {Phase::Invalid,{}};
    for (auto other:taken)
        if (other.occupied(now) && overlaps(other.area,area)) return {Phase::Blocked,{}};
    const bool same=previous.occupied(now) && std::abs(previous.begin-window->begin)<1e-7;
    return {same ? Phase::Continuing : Phase::Started,{area,window->begin,window->begin+p.duration}};
}

// A composition is atomic. Keep access to protected areas and uninterrupted
// sight lines even when the map contains several neighbouring types of place.
struct Candidate {
    std::uint32_t types{};
    Footprint bounds{};
    double height{},headroom{},slope{},max_slope{};
    bool supported{};
};
enum class Selection { Missing, Unsupported, Incompatible, Obstructed, Accepted };
inline Selection select(unsigned version,std::uint32_t type,Candidate c,
                        std::span<const Footprint> occupied,std::span<const Corridor> views) {
    if (version!=1) return Selection::Unsupported;
    if (!type) return Selection::Missing;
    if (!(type&c.types)) return Selection::Incompatible;
    if (!valid(c.bounds) || !c.supported || !(c.height>0 && c.headroom>=c.height &&
        c.slope>=0 && c.slope<=c.max_slope && std::isfinite(c.height+c.headroom+c.slope+c.max_slope)))
        return Selection::Obstructed;
    for (auto p:occupied) if (!valid(p) || overlaps(p,c.bounds)) return Selection::Obstructed;
    for (auto v:views) if (obstructs(c.bounds,v)) return Selection::Obstructed;
    return Selection::Accepted;
}
} // namespace forzero::world_events
