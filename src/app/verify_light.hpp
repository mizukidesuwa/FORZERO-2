#pragma once
#include "app/verify_ride_ui.hpp"
#include "tools/light_fixture.hpp"
#include <iostream>
#include <iomanip>

namespace forzero {
struct LightCheck : RideUiCheck {
    std::string mode;
    WorkType type=WorkType::Panel;
    int start=0,first=-1;
    bool rewinding=false,returned=false;
    bool intact_before_vehicle=false;
    void trace(int tick,double clock,double traffic,const DriveInput& in,const Rider& r,bool replay) {
        if (returned && tick-start==552 && !in.gas)
            throw std::runtime_error("First live rewind step lost the held accelerator");
        auto& w=r.traffic.work;
        if (mode=="barrier-rewind" && type==WorkType::Ballast && !w.breaks && w.strikes &&
            !r.traffic.object_hits) intact_before_vehicle=true;
        std::cout<<std::setprecision(17)<<"[step] "<<tick-start<<" "<<clock<<" "<<traffic<<" "<<replay
                 <<" "<<in.gas<<" "<<in.gas_pressure.value_or(-1)<<" "<<in.brake<<" "<<in.brake_pressure.value_or(-1)
                 <<" "<<in.digital_brake<<" "<<in.steering<<" "<<in.has_steering<<" "<<in.left<<" "<<in.right
                 <<" "<<in.sprint<<" "<<in.brake_press.value_or(-1)
                 <<" "<<r.speed<<" "<<r.position.x<<" "<<r.position.z<<" "<<r.heading<<" "<<r.yaw_rate
                 <<" "<<r.lateral_speed<<" "<<w.strikes<<" "<<w.breaks<<" "<<w.load<<" "<<r.traffic.objects.strikes;
        auto body=[](const auto& b){
            for (auto v:{b.center,b.velocity,b.momentum,b.frame.x,b.frame.y,b.frame.z})
                std::cout<<" "<<v.x<<" "<<v.y<<" "<<v.z;
            std::cout<<" "<<b.quiet<<" "<<b.sleeping;
        };
        for (auto& g:w.groups) for (int i=0;i<=int(g.broken);++i) body(g.bodies[i]);
        for (auto& i:r.traffic.objects.slots) body(i.body);
        std::cout<<std::setprecision(6)<<'\n';
    }
    void setup(TrafficSystem& traffic,MapWorldQuery& world,Rider& rider,const SimParams& params,
               int& ticks,const std::string& test) {
        type=test=="ballast" || test.starts_with("ballast-") ? WorkType::Ballast : WorkType::Panel;
        mode=type==WorkType::Ballast ? "barrier"+test.substr(7) : test;
        if (mode!="single" && mode!="graze" && mode!="array" && mode!="rewind" && mode!="empty" &&
            mode!="barrier" && mode!="barrier-pass" && mode!="barrier-graze" &&
            mode!="barrier-hold" && mode!="barrier-push" && mode!="barrier-rewind")
            throw std::runtime_error("Unknown light verification mode");
        start=ticks=work_start(traffic,world,rider,params,mode,type);
        std::cout<<"[light] start="<<start<<" mode="<<test<<" type="<<int(type)<<" v="<<rider.speed<<" map="<<world.campus()<<'\n';
    }

    void advance(const Rider& r,int ticks,double time,bool replay,const std::string& dir) {
        capture.clear();
        int tick=ticks-start;
        if (!tick) key(SDL_SCANCODE_W,true);
        auto& s=r.traffic.objects;
        const bool rewind=mode=="rewind" || mode=="barrier-rewind";
        if (rewind) {
            if (tick==456) key(SDL_SCANCODE_Z);
            // A fixed test frame runs two physics steps. Queue W during the
            // recorded lead-in so the first live step sees the held key.
            if (replay && !rewinding) {
                rewinding=true;
                key(SDL_SCANCODE_W,true);
            }
            if (rewinding && !returned && !replay) {
                if (tick!=552 || std::abs(time*120-start-96)>.01)
                    throw std::runtime_error("Wrong light-object takeover time");
                if (mode=="rewind" && !s.strikes)
                    throw std::runtime_error("Lost cones at takeover");
                if (mode=="barrier-rewind" && (r.traffic.work.strikes || first<=96))
                    throw std::runtime_error("Expected intact barrier at takeover");
                returned=true;
            }
        }
        if (mode.starts_with("barrier")) {
            auto& w=r.traffic.work;
            if (first<0 && w.strikes) {
                first=tick;
                if (!rewind && mode!="barrier-hold") {key(SDL_SCANCODE_W,false);key(SDL_SCANCODE_S,true);}
            }
            if (!dir.empty() && (!tick || tick==12 || tick==24 || tick==30 || tick==54 || tick==78 || tick==120 || tick==126 || (first>=0 && tick>=first && tick<=first+96 && (tick-first)%4==0)
                || tick==300 || tick==454 || tick==598 || (rewind && tick>=456 && tick<=648 && tick%8==0)))
                capture=(std::filesystem::path(dir)/("work-"+std::to_string(tick)+".bmp")).string();
            if (tick<(rewind?914:mode=="barrier-pass"?200:600)) return;
            std::cout<<"[work] first="<<first<<" peak="<<w.peak<<" load="<<w.load<<" breaks="<<w.breaks
                     <<" hits="<<w.strikes<<" vehicle_hits="<<r.traffic.object_hits<<" returned="<<returned<<std::endl;
            bool miss=mode=="barrier-pass";
            // Direct Trail approach and the longer rewind approach have
            // different contact speeds and lever arms. Check both regimes.
            bool broken=type==WorkType::Panel ? mode=="barrier" || rewind :
                        (mode=="barrier" && r.vehicle==VehicleId::Trail) || rewind;
            // The longer ballast approach now reaches the parked service
            // vehicle. Require the intact wheel phase AND secondary contact.
            if (type==WorkType::Ballast && rewind && (!intact_before_vehicle || !r.traffic.object_hits))
                throw std::runtime_error("Missing ballast transfer to traffic");
            if (mode=="barrier-hold" && w.strikes<2) throw std::runtime_error("Missing sustained contact");
            if (bool(w.strikes)==miss || w.breaks!=int(w.load>=1) ||
                (mode!="barrier-hold" && w.breaks!=int(broken)) || rewind!=returned || w.rejected)
                throw std::runtime_error("Unexpected barrier result");
            std::cout<<"[PASS] light "<<(type==WorkType::Ballast?"ballast"+mode.substr(7):mode)<<std::endl;
            passed=true;
            return;
        }
        if (first<0 && s.strikes) first=tick;
        if (tick%12==0 || tick==first || replay) {
            std::cout<<"[body] tick="<<tick<<" clock="<<time<<" replay="<<replay<<" v="<<r.speed
                     <<" lateral="<<r.lateral_speed<<" yaw="<<r.yaw_rate<<" actions="<<s.strikes
                     <<" active="<<s.awake()<<" slots="<<s.slots.size()<<" peak="<<s.peak;
            for (auto& i:s.slots) {
                auto& b=i.body;
                std::cout<<" id="<<i.id<<" xyz="<<b.center.x<<','<<b.center.y<<','<<b.center.z
                         <<" up="<<b.frame.y.x<<','<<b.frame.y.y<<','<<b.frame.y.z<<" sleep="<<b.sleeping
                         <<" last="<<i.last<<" J="<<i.last_impulse.normal<<','<<i.last_impulse.tangent;
            }
            std::cout<<std::endl;
        }
        if (!dir.empty() && (tick==0 || (first>=0 && tick<=first+72 && (tick-first)%6==0) ||
              tick==180 || (mode=="rewind" && (tick==456 || tick==518 || tick==552 || tick==570))))
            capture=(std::filesystem::path(dir)/("light-"+std::to_string(tick)+".bmp")).string();
        if (tick<(mode=="empty"?120:rewind?914:360)) return;
        // The faster glancing run clips one marker which in turn strikes
        // its neighbour. Direct wheel hits and secondary hits are distinct.
        const bool chain=mode=="graze" && r.vehicle==VehicleId::Trail;
        const int expected=mode=="empty"?0:mode=="array" || mode=="rewind"?4:chain?2:1;
        int direct=0;
        for (auto& i:s.slots) direct+=std::isfinite(i.last);
        if ((mode=="graze" || mode=="single") && direct!=1)
            throw std::runtime_error("Expected exactly one direct wheel hit");
        if (int(s.slots.size())!=expected || s.peak!=expected || s.rejected ||
            (mode=="rewind" && !returned)) throw std::runtime_error("Unexpected light object activity");
        std::cout<<"[PASS] light "<<mode<<" first="<<first<<" peak="<<s.peak<<" direct="<<direct
                 <<" rewind="<<returned<<'\n';
        passed=true;
    }
};
} // namespace forzero
