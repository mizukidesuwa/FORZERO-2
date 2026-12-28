#pragma once
#include "app/verify_ride_ui.hpp"
#include "sim/rider.hpp"
#include "world/map_world_query.hpp"
#include "world/traffic_flow.hpp"
#include <iostream>

namespace forzero {

// Start on a clear straight from the actual fleet. After setup the rider is
// controlled solely by SDL input, with no changes to paths or traffic state.
struct FreeTrafficCheck : RideUiCheck {
    const TrafficSystem* fleet=nullptr;
    int id=-1,brake=-1,stop=-1,release=-1,impact=-1;
    std::string mode;
    bool gas=false,holding=false;
    Vec3 last;
    double initial=0,minimum=INFINITY,peak_step=0,peak_shift=0;

    void setup(TrafficSystem& t,MapWorldQuery& world,Rider& r,const SimParams& params,int& ticks,const std::string& test) {
        mode=test;
        holding=mode=="free-hold";
        t.reset("sparse",{},false,0,"course",3,1234,3,"forward:1:day:none",0,720);
        for (const auto& a:t.actors()) {
            if (!a.motion || a.role!=TrafficActor::None || a.speed<5 || a.speed>14 ||
                a.path->width+std::abs(a.offset)<2*a.half_w+.52+.28+.18) continue;
            const auto p=traffic_position(a,0);
            if (!p || p->entering || p->opacity<.99) continue;
            const double d=traffic_distance(a,0);
            const auto f=p->forward;
            const double dx=f.x*a.direction,dz=f.z*a.direction;
            const bool cut=mode=="free-cut";
            const double approach=cut?a.half_l+.52+.7*traffic_speed(a,0):42;
            const double side=cut?2.45:0;
            const double x=p->point.x+approach*dx-side*dz,z=p->point.z+approach*dz+side*dx;
            if (!world.safe_to_ride(x,z,true,true) || world.flyover_at(x,z)) continue;
            bool clear=true;
            for (int m=0;m<=90;m+=3) {
                double along=d+m*a.direction;
                auto g=a.path->forward(along);
                if (along<20 || along>a.path->length-20 || f.x*g.x+f.z*g.z<.9999 ||
                    !world.safe_to_ride(p->point.x+dx*m,p->point.z+dz*m,true,true)) clear=false;
            }
            for (const auto& b:t.actors()) if (b.index!=a.index)
                if (auto q=traffic_position(b,0);q && std::hypot(q->point.x-x,q->point.z-z)<48) clear=false;
            if (!clear) continue;
            relocate_rider(r,{x,world.ride_elevation(x,z)+kRoadY,z},cut?std::atan2(-dx,dz):std::atan2(dz,dx),params);
            r.speed=cut?3.5:holding?0:1.2;
            ticks=0;
            fleet=&t;
            id=a.index;
            initial=traffic_speed(a,0);
            last=p->point;
            std::cout<<"[flow] map="<<world.campus()<<" mode="<<mode<<" id="<<id<<" kind="<<a.kind
                     <<" width="<<a.path->width<<" speed="<<initial<<" entry="<<approach<<std::endl;
            return;
        }
        throw std::runtime_error("No clear free-traffic approach");
    }
    void advance(const Rider& r,int tick,double time,const std::string& dir) {
        capture.clear();
        if (tick==0 || tick==8) key(SDL_SCANCODE_V);
        const auto& a=fleet->actors().at(id);
        auto p=traffic_position(a,time);
        if (!p || p->opacity<.99) throw std::runtime_error("Lost approaching traffic");
        const double speed=traffic_speed(a,time);
        const double dx=r.position.x-p->point.x,dz=r.position.z-p->point.z;
        const double front=(dx*p->forward.x+dz*p->forward.z)*a.direction;
        const double side=dz*p->forward.x-dx*p->forward.z;
        const double gap=std::max(std::abs(front)-a.half_l-1.02,std::abs(side)-a.half_w-r.traffic_radius());
        const double step=std::hypot(p->point.x-last.x,p->point.z-last.z);
        last=p->point;
        minimum=std::min(minimum,gap);
        peak_step=std::max(peak_step,step);
        const double shift=a.motion->shift(time);
        peak_shift=std::max(peak_shift,std::abs(shift));
        if (brake<0 && speed<initial-.1) brake=tick;
        if (stop<0 && speed<.08) stop=tick;
        if (mode=="free-cut") {
            if (impact<0) {
                if (peak_shift>.001 || std::abs(time-a.motion->local(time))>1e-6)
                    throw std::runtime_error("Vehicle yielded before crossing contact");
                if (r.traffic.contacts) {
                    // A render frame may span two physics steps. The constraint
                    // resets each step, but the struck body keeps the contact time.
                    const auto& state=r.traffic;
                    const bool struck=std::any_of(state.bodies.begin(),state.bodies.begin()+state.active,
                        [&](const TrafficBody& b){return b.id==id && time-b.last_contact<.05;});
                    std::cout<<"[flow] impact="<<tick<<" car="<<id<<" struck="<<struck
                             <<" impacts="<<state.impacts<<" lateral="<<r.lateral_speed<<std::endl;
                    if (!struck || !state.impacts) throw std::runtime_error("Unexpected crossing contact");
                    impact=tick;
                }
            }
        } else if (!holding) {
            if (gap<2.5) {
                holding=true;
                if (gas) key(SDL_SCANCODE_W,false);
                key(SDL_SCANCODE_S,true);
            } else if (gas ? r.speed>1.15 : r.speed<.75) {
                gas=!gas;
                key(SDL_SCANCODE_W,gas);
            }
        } else if (stop>=0 && tick==stop+120) {
            release=tick;
            key(SDL_SCANCODE_S,false);
            key(SDL_SCANCODE_W,true);
        }
        bool event=!tick || tick==brake || tick==stop || tick==release || tick==impact;
        if (event || tick%60==0)
            std::cout<<"[flow] tick="<<tick<<" gap="<<gap<<" front="<<front<<" speed="<<speed
                     <<" rider="<<r.speed<<" delay="<<time-a.motion->local(time)
                     <<" shift="<<shift<<" reason="<<a.motion->reason<<'\n';
        if (!dir.empty() && (event || tick==30 || tick%240==0 || (impact>=0 && tick==impact+12) ||
                             (release>=0 && tick==release+180)))
            capture=(std::filesystem::path(dir)/("flow-"+std::to_string(tick)+".bmp")).string();
        if (mode=="free-cut") {
            if (impact<0 && tick>=180) throw std::runtime_error("Missing crossing contact");
            if (impact<0 || tick<impact+48) return;
            std::cout<<"[PASS] light free-cut impact="<<impact<<" contacts="<<r.traffic.contacts<<std::endl;
            passed=true;
            return;
        }
        if (tick<2600 && (release<0 || tick<release+420)) return;
        std::cout<<"[flow] brake="<<brake<<" stop="<<stop<<" release="<<release
                 <<" min_gap="<<minimum<<" max_step="<<peak_step<<" peak_shift="<<peak_shift<<std::endl;
        if (minimum<=0 || peak_step>(a.speed+2)/60 || r.traffic.contacts || brake<0 || release<0 || speed<2)
            throw std::runtime_error("Unsafe or incomplete free-traffic manoeuvre");
        if (stop<=brake || peak_shift>.01 || r.travel<4 || time-a.motion->local(time)<1)
            throw std::runtime_error("Free-traffic braking or restart failed");
        std::cout<<"[PASS] light "<<mode<<std::endl;
        passed=true;
    }
};
} // namespace forzero
