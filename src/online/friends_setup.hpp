#pragma once

#include "online/friends_rules.hpp"

#include <iomanip>
#include <sstream>

namespace forzero::room_rules {

// These are the start conditions approved by all riders. Time spent in the
// lobby is separate so a reconnect cannot alter the race's weather or clock.
inline void write_sky(std::ostream& out,const RideSky& sky) {
    out<<' '<<std::setprecision(17)<<sky.minute<<' '<<sky.day_minutes<<' '<<int(sky.mode)
       <<' '<<sky.phase<<' '<<sky.wind.speed<<' '<<sky.wind.direction<<' '<<sky.wind.gusts;
}

inline bool read_sky(std::istream& in,RideSky& sky) {
    int mode;
    if (!(in>>sky.minute>>sky.day_minutes>>mode>>sky.phase
          >>sky.wind.speed>>sky.wind.direction>>sky.wind.gusts)) return false;
    if (!(sky.minute>=0 && sky.minute<1440 && sky.phase>=0 && sky.phase<RideSky::period) ||
        std::find(day_lengths.begin(),day_lengths.end(),sky.day_minutes)==day_lengths.end() ||
        mode<0 || mode>=int(sky_names.size()) || sky.wind.speed<0 || sky.wind.speed>15 ||
        sky.wind.direction<0 || sky.wind.direction>=8) return false;
    sky.mode=SkyMode(mode);
    return true;
}

// The receiver recomputes price, legal parts, and rideability. Allow no
// silent fallback to stock gear when decoding another rider's setup.
inline void write_build(std::ostream& out,const BikeParts& parts,const DrivingTuning& t) {
    for (int i=0;i<5;++i) out<<' '<<parts.slot(i);
    out<<std::setprecision(17);
    for (int i=0;i<4;++i) out<<' '<<t.param(i);
    out<<' '<<(t.rear_tyre.empty()?"-":t.rear_tyre)<<' '<<t.front_brake_share<<' '<<t.drive_ratio;
    if(!t.assembly) { out<<" 0"; return; }
    out<<' '<<t.assembly->items.size()<<' '<<t.assembly->engaged;
    const auto& springs=t.assembly->suspension;
    if(springs[0]!=SpringTrim{} || springs[1]!=SpringTrim{}) {
        out<<" springs";
        for(auto trim:springs) out<<' '<<trim.stiffness<<' '<<trim.damping;
    }
    for (const auto& item:t.assembly->items) out<<' '<<item.mount<<' '<<item.key<<' '<<item.teeth;
}

inline bool read_build(std::istream& in,const State& room,BikeParts& parts,DrivingTuning& result) {
    DrivingTuning t;
    BikeParts chosen;
    for (int i=0;i<5;++i) if (!(in>>chosen.slot(i))) return false;
    for (int i=0;i<4;++i)
        if (!(in>>t.param(i)) || !(std::abs(t.param(i))<=1)) return false;
    int count;
    if (!(in>>t.rear_tyre>>t.front_brake_share>>t.drive_ratio>>count) ||
        count<0 || count>8+max_sprockets) return false;
    if(t.rear_tyre=="-") t.rear_tyre.clear();
    if (!t.rear_tyre.empty()) {
        auto keys=slot_option_keys(room.vehicle,0);
        if (std::find(keys.begin(),keys.end(),t.rear_tyre)==keys.end()) return false;
    }
    if (t.front_brake_share!=0 && !(t.front_brake_share>=.3 && t.front_brake_share<=.9)) return false;
    if (t.drive_ratio!=0 && !(t.drive_ratio>=1.8832 && t.drive_ratio<=2.3968)) return false;
    if (room.vehicle==VehicleId::Trail && (t.drive_ratio || (!count && (!t.rear_tyre.empty() || t.front_brake_share))))
        return false;
    if (count) {
        auto& kit=t.assembly.emplace();
        kit.vehicle=room.vehicle;
        if (!(in>>kit.engaged)) return false;
        for (int i=0;i<count;++i) {
            auto& item=kit.items.emplace_back();
            if (!(in>>item.mount)) return false;
            if (!i && item.mount=="springs" && room.vehicle==VehicleId::Trail) {
                for(auto& trim:kit.suspension) if(!(in>>trim.stiffness>>trim.damping)) return false;
                if(!(in>>item.mount)) return false;
            }
            if (!(in>>item.key>>item.teeth)) return false;
        }
    }
    if(!room.accepts(chosen,t)) return false;
    parts=std::move(chosen);
    result=std::move(t);
    return true;
}
} // namespace forzero::room_rules
