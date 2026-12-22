#pragma once
#include "race/career.hpp"
#include "race/tuning_io.hpp"
#include "online/friends_district.hpp"
#include <algorithm>
#include <array>
#include <istream>
#include <tuple>

namespace forzero::room_rules {

// FORZERO-6 src/data/shared-rules.cjs, src/data/tuning-190.cjs.
constexpr int capacity=4, head_start_ms=6000, duration_ms=120000;
constexpr int cloak_ms=4500, cooldown_ms=22000, fresh_ms=650;
enum Phase { Lobby, Race, Between, Done, Tuning };
enum Format { Single, BestOfThree, League, Blind, Chase, District };
constexpr int rounds[]={1,3,5,3,3,2};
constexpr const char* formats[]={"单场决胜","三局两胜","五轮积分赛","盲盒随机","多人捉人","街区捉人"};

// An older POSE can end after gate progress. A partial extension is invalid.
inline bool read_motion(std::istream& in,GhostMotion& m) {
    if (!in) return false;
    m={};
    if (in.eof() || (in>>std::ws).eof()) return true;
    if (!(in>>m.lean>>m.pitch>>m.stand>>m.tuck>>m.pedal>>m.front>>m.rear>>m.foot)) return false;
    return (in.eof() || (in>>std::ws).eof()) && std::abs(m.lean)<=4 && std::abs(m.pitch)<=4 &&
        m.stand>=0 && m.stand<=1 && m.tuck>=0 && m.tuck<=1 && std::abs(m.pedal)<=7 &&
        std::abs(m.front)<=1 && std::abs(m.rear)<=1 && m.foot>=0 && m.foot<=1;
}

struct Player {
    bool here=false,ready=false,stock=false,offline=false;
    int cloak_start=-1;
    int result=0,wins=0,points=0,finishes=0,total=0;
    BikeParts parts{};
    DrivingTuning tuning{};
};
struct State {
    int version=1,phase=Lobby,format=Single,round=0,traffic=0,mode=0;
    bool collision=false,illegal=false,random_budget=false;
    RideSky sky{};
    int tuning=0,cap=0,hunter=-1;
    int minimum=300,maximum=700,custom=-1;
    int limit() const { return random_budget?cap:custom>=0?custom:budget_class_limit(budget); }
    bool valid_limits() const {
        return minimum>=0 && maximum>=minimum && custom>=-1 &&
            (!random_budget || (phase!=Tuning && phase!=Race) || (cap>=minimum && cap<=maximum));
    }
    BudgetClass budget=BudgetClass::Open;
    VehicleId vehicle=VehicleId::Bike;
    std::array<Player,capacity> players{};
    DistrictRound district{};
    bool tag() const { return format==Chase || format==District; }
    int lead() const { return format==District?district_lead:head_start_ms; }
    int duration() const { return format==District?district_limit:duration_ms; }
    int seconds() const { return tuning?tuning:random_budget?30:0; }
    bool before_tuning() const { return seconds() && (phase==Lobby || phase==Between); }
    bool accepts(const BikeParts& parts,const DrivingTuning& setup={}) const {
        if (sanitize_parts(vehicle,parts)!=parts) return false;
        if (setup.assembly) {
            if (vehicle!=setup.assembly->vehicle || !valid_assembly(*setup.assembly)) return false;
            const auto resolved=resolve_assembly(*setup.assembly);
            if (!resolved.rideable || resolved.parts!=parts || setup.rear_tyre!=resolved.rear_tyre || setup.drive_ratio!=0) return false;
        }
        if (before_tuning()) return true;
        const auto cost=build_cost(vehicle,parts,BudgetClass::Open,setup);
        return (illegal || !cost.illegal) && (limit()<0 || cost.total_price<=limit());
    }
    int next_hunter() const {
        for (int i=1;i<=capacity;++i)
            if (players[(hunter+i)%capacity].here) return (hunter+i)%capacity;
        return -1;
    }
    int count() const {
        return int(std::count_if(players.begin(),players.end(),[](auto& p){return p.here;}));
    }
    bool online() const {
        return count()>=2 && std::none_of(players.begin(),players.end(),[](auto& p){return p.here && p.offline;});
    }
    bool startable() const {
        return (phase==Lobby || phase==Between || phase==Tuning) && online() &&
            std::all_of(players.begin(),players.end(),[](auto& p) { return !p.here || p.ready; });
    }
    void reset_ready() {
        ++version;
        for (auto& p:players) p.ready=false;
    }
    // At the tuning deadline only riders with an eligible, confirmed build
    // keep their parts. The temporary stock build is never saved to a profile.
    void begin_round() {
        ++version;
        ++round;
        if (tag()) hunter=next_hunter();
        if (format==District) {
            district={};
            district.runner=next_hunter();
        }
        phase=Race;
        for (auto& p:players) {
            p.result=p.here?0:(p.result?-1:0);
            p.cloak_start=-1;
            p.stock=p.here && (!p.ready || !accepts(p.parts,p.tuning));
            if (p.stock) { p.parts={}; p.tuning={}; p.ready=true; }
        }
    }
    auto score(int i) const {
        auto& p=players[i];
        const bool points=format==League || format==Blind || format==Chase;
        return std::make_tuple(points?p.points:p.wins,points?p.wins:p.points,p.finishes,format==District?0:-p.total);
    }

    // FORZERO-6 server/room-rules.cjs tally and settle. Equal times share rank.
    bool settle_chase(int elapsed) {
        auto& h=players[hunter];
        int caught=0,remaining=0,last=0;
        for (int i=0;i<capacity;++i) if (i!=hunter) {
            auto& p=players[i];
            if (p.result>0) { ++caught; last=std::max(last,p.result); }
            if (p.here && !p.result) ++remaining;
        }
        const bool timeout=elapsed>=duration_ms || h.result<0;
        if (remaining && !timeout) return false;
        if (h.result>=0) {
            h.points+=caught*2;
            if (!timeout && caught) {
                ++h.points; ++h.wins; ++h.finishes;
                h.total+=last;
                h.result=last;
            }
        }
        for (int i=0;i<capacity;++i) if (i!=hunter) {
            auto& p=players[i];
            if (p.result>0) {
                p.points+=p.result>=60000;
                p.total+=p.result;
            } else if (p.here && !p.result) {
                p.points+=3; ++p.wins; ++p.finishes;
                p.result=duration_ms; p.total+=duration_ms;
            }
        }
        phase=round==rounds[Chase] || count()<2 ? Done : Between;
        reset_ready();
        return true;
    }
    // Both riders swap roles after the first leg. A split match stays tied.
    bool settle_district(int elapsed) {
        auto& h=players[hunter];
        auto& r=players[district.runner];
        if (!h.result && !r.result && elapsed<district_limit && district.exit<0) return false;
        const int t=std::clamp(elapsed,1,district_limit);
        district.winner=h.result<0 || district.exit>=0?district.runner:hunter;
        if (!h.result) h.result=t;
        if (r.result>=0) r.result=t;
        auto& winner=players[district.winner];
        ++winner.wins; ++winner.points; ++winner.finishes;
        winner.total+=t;
        phase=round==rounds[District] || count()<2?Done:Between;
        reset_ready();
        return true;
    }
    bool settle(int elapsed) {
        if (phase!=Race) return false;
        if (format==Chase) return settle_chase(elapsed);
        if (format==District) return settle_district(elapsed);
        for (auto& p:players) if (p.here && !p.result) return false;
        int roster=0;
        for (auto& p:players) if (p.here || p.result) ++roster;
        std::array<int,capacity> wins{};
        for (int i=0;i<capacity;++i) {
            auto& p=players[i];
            if (p.result>0) {
                int ahead=0;
                for (auto& other:players) if (other.result>0 && other.result<p.result) ++ahead;
                p.wins+=ahead==0;
                p.points+=roster-ahead;
                ++p.finishes;
                p.total+=p.result;
            }
            wins[i]=p.wins;
        }
        std::sort(wins.begin(),wins.end(),std::greater<>());
        int left=rounds[format]-round;
        phase=(!left || count()<2 || (format==BestOfThree && wins[0]>wins[1]+left)) ? Done : Between;
        reset_ready();
        return true;
    }
};
// FORZERO-6 src/race/chase-contact.js and online-chase.js.
struct ChaseLock {
    int target=-1, sampled=0, held=0;
    bool step(int id,double distance,int now) {
        held=(target==id && id>=0 && now>=sampled && now-sampled<=450)?held+now-sampled:0;
        sampled=now;
        target=id;
        return id>=0 && (distance<=.85 || held>=650);
    }
};
inline bool clear_sight(MapWorldQuery& world,Vec3 a,Vec3 b,double distance,double reach=3.5) {
    if (distance>reach || std::abs(a.y-b.y)>1.6) return false;
    int steps=std::max(2,int(std::ceil(distance/.7)));
    for (int i=1;i<steps;++i) {
        const double t=double(i)/steps;
        if (world.is_camera_blocked(mix(a.x,b.x,t),mix(a.z,b.z,t),0,mix(a.y,b.y,t)+1.1)) return false;
    }
    return true;
}

} // namespace forzero::room_rules
