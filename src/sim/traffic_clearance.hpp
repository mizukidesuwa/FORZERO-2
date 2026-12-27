#pragma once

#include <algorithm>
#include <cmath>
#include <span>

namespace forzero::clearance {

// Metres and seconds. The caller projects all boxes into this driver's
// forward/side axes and owns the trajectory, clock and neighbour selection.
struct Driver {
    double half_l, half_w, speed, cruise;
    double road_half_width, lane; // nominal side coordinate from road centre
    double shift=0, headway=1;    // extra offset from the nominal path, seconds
};
struct Obstacle {
    double front, side, dy; // centre relative to actual driver, ground height difference
    double half_l, half_w;
    double speed, lateral=0; // projected world velocity, oncoming is negative
    bool passable=false;     // may go around this obstruction, never jump a queue
    int id=-2;
};
struct Result {
    double limit, target, room; // desired speed, extra offset, usable channel width
    int waiting_for=-2;
    bool blocked=false, passing=false;
    double brake=3.8;
    bool approaching=false; // decelerate first, still in the original lane
};

inline constexpr double lateral_rate=1.3, max_slope=.5;

inline Result solve(const Driver& d,std::span<const Obstacle> traffic) {
    constexpr double edge=.18, separation=.28, stop=.85, reaction=.2;
    const double border=std::max(0.,d.road_half_width-edge);
    Result out{d.cruise,0,2*border};
    auto gap=[&](const Obstacle& b){return b.front-b.half_l-d.half_l;};
    auto tail=[&](const Obstacle& b){return b.front+b.half_l+d.half_l;};
    auto span=[&](const Obstacle& b){return b.half_w+d.half_w+separation;};
    auto layers=[](const Obstacle& b){return std::abs(b.dy)<=2.2;};
    const double look=std::max(6.,2*d.cruise+4);
    const Obstacle* obstruction=nullptr;
    for (const auto& b:traffic) {
        if (!b.passable || !layers(b) || tail(b)<-.5 || gap(b)>look ||
            std::abs(b.side+d.shift)>=span(b)) continue;
        if (!obstruction || gap(b)<gap(*obstruction)) obstruction=&b;
    }
    // Search outwards from the blocked lane in both directions. A group of
    // staggered pieces can extend the required offset. Do not cross a moving
    // lane or an occupied shoulder to reach a gap on the other side.
    double reserve=0;
    if (obstruction && border>=d.half_w) {
        const auto& first=*obstruction;
        const double pass_speed=std::clamp(d.cruise,1.,4.5);
        double clear=tail(first);
        for (const auto& b:traffic)
            if (b.passable && layers(b) && gap(b)<=look && std::abs(b.side+d.shift)<span(b))
                clear=std::max(clear,tail(b));
        const double approach=std::max(0.,clear)/pass_speed+std::max(0.,pass_speed-d.speed)/3.3;
        out.room=0;
        const double inward=d.lane<0 ? 1. : -1.;
        for (double sign:{inward,-inward}) {
            double near=sign*(first.side+d.shift)+first.half_w+separation;
            double far=border-sign*d.lane;
            bool extended;
            do {
                extended=false;
                for (const auto& b:traffic) {
                    if (!layers(b) || tail(b)<-.5 || gap(b)>clear) continue;
                    const double centre=sign*(b.side+d.shift);
                    if (b.passable && centre-b.half_w-separation<near+2*d.half_w &&
                        centre+b.half_w+separation>near) {
                        near=centre+b.half_w+separation;
                        extended=true;
                    }
                }
            } while (extended && near+2*d.half_w<=far);
            const double candidate=near+d.half_w;
            for (const auto& b:traffic) {
                if (!b.passable || !layers(b) || tail(b)<-.5 || gap(b)>clear) continue;
                const double centre=sign*(b.side+d.shift);
                if (centre>candidate) far=std::min(far,centre-b.half_w-separation);
                // Already beside a piece. Stay on this side until the rear clears.
                if (gap(b)<.3 && sign*b.side>0 && centre<candidate) far=0;
            }
            // When waiting for opposing traffic leave enough forward travel
            // to steer out from rest without sliding sideways in place.
            const double runway=candidate/max_slope;
            if (far-near>=2*d.half_w && (reserve==0 || runway<reserve)) reserve=runway;
            // Before committing, require an extra second of clearance.
            // Retain one decision interval of margin once already moving out.
            const double merge=candidate/lateral_rate+reaction+(sign*d.shift>0 ? 0 : 1);
            const double window=approach+merge;
            for (const auto& b:traffic) {
                if (b.passable || !layers(b)) continue;
                // Reserve the approach, the pass itself and time to merge.
                // Include a faster neighbour coming up from behind.
                if (tail(b)<-.5 && b.speed>=0 && std::abs(b.side+d.shift)<span(b) &&
                    std::abs(b.lateral)<.2) continue;
                if (gap(b)+std::min(0.,b.speed)*window>clear+stop+merge*d.cruise ||
                    tail(b)+std::max(0.,b.speed-d.speed)*window<-.5) continue;
                const double centre=sign*(b.side+d.shift);
                const double a=centre+std::min(0.,sign*b.lateral*window)-b.half_w-separation;
                const double z=centre+std::max(0.,sign*b.lateral*window)+b.half_w+separation;
                if (z>std::min(0.,sign*d.shift)-d.half_w) far=std::min(far,a);
            }
            const double width=std::max(0.,far-near);
            if (!out.passing) out.room=std::max(out.room,width);
            if (std::abs(first.side)<span(first)-1e-6 &&
                gap(first)<.25+std::abs(sign*candidate-d.shift)/max_slope) continue;
            if (width<2*d.half_w || (out.passing &&
                std::abs(sign*candidate-d.shift)>=std::abs(out.target-d.shift))) continue;
            out.passing=true;
            out.target=sign*candidate;
            out.room=width;
            // Minimise time in the borrowed lane. Leave three decisions
            // of approach beyond the distance needed to steer out.
            out.approaching=d.shift==0 && gap(first)>runway+3*reaction*pass_speed;
        }
    }
    // A neighbour alongside can also delay our return after the obstruction.
    if (!out.passing && d.shift!=0) {
        for (const auto& b:traffic) {
            if (!layers(b) || gap(b)>d.speed*reaction+.5 || tail(b)<-.5) continue;
            if (d.shift>0 && b.side<0) out.target=std::max(out.target,std::min(d.shift,d.shift+b.side+span(b)));
            if (d.shift<0 && b.side>0) out.target=std::min(out.target,std::max(d.shift,d.shift+b.side-span(b)));
        }
    }
    const double delta=out.target-d.shift;
    for (const auto& b:traffic) {
        if (!layers(b) || b.front<=0) continue;
        const double width=span(b);
        const bool here=std::abs(b.side)<width-1e-6;
        const bool there=std::abs(b.side-delta)<width-1e-6;
        if (!here && !there) continue;
        const double wait=&b==obstruction && !out.passing ? reserve : 0;
        const double distance=std::max(0.,gap(b)-stop-wait);
        const double lead=std::max(0.,b.speed);
        double desired;
        if (out.passing && b.passable && !there) {
            // Reach lateral clearance before the front bumper arrives.
            desired=std::min(4.5,std::max(0.,gap(b)-.25)/(reaction+std::abs(delta)/lateral_rate));
        } else {
            const double follow=distance/std::max(.4,d.headway);
            const double damped=follow+.35*std::min(0.,lead-d.speed);
            desired=std::min(std::sqrt(lead*lead+6*distance),std::max(.5*follow,damped));
            if (b.speed<0) desired=std::min(desired,.45*distance);
            // Settle by remaining distance. A speed-only threshold can cause
            // a stopped queue to inch forward on alternate decision ticks.
            desired=distance<=.1 ? 0 : std::max(.10,desired);
        }
        if (desired<d.speed && distance<d.speed*reaction+(d.speed*d.speed-lead*lead)/7.6)
            out.brake=7;
        if (desired<out.limit) {
            out.limit=desired;
            out.waiting_for=b.id;
            out.blocked=desired==0;
        }
    }
    return out;
}

inline double next_speed(const Driver& d,const Result& r,double dt=.2) {
    return std::clamp(r.limit,d.speed-r.brake*dt,d.speed+1.65*dt);
}
inline double next_shift(const Driver& d,const Result& r,double dt=.2) {
    if (r.approaching) return d.shift;
    const double step=dt*std::min(lateral_rate,max_slope*next_speed(d,r,dt));
    return std::clamp(r.target,d.shift-step,d.shift+step);
}
} // namespace forzero::clearance
