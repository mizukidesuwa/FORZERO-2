#pragma once
#include "app/verify_ride_ui.hpp"
#include "app/verify_free_traffic.hpp"
#include "tools/light_fixture.hpp"
#include <iostream>
#include <iomanip>

namespace forzero {
struct LightCheck : RideUiCheck {
    FreeTrafficCheck flow;
    std::string mode;
    WorkType type=WorkType::Panel;
    int start=0,first=-1;
    bool rewinding=false,returned=false;
    bool intact_before_vehicle=false;
    // Compare different approaches to the same service stop on the live
    // calendar. Only the start pose and SDL inputs differ between runs.
    const TrafficSystem* site_traffic=nullptr;
    int cone=-1,fade=-1,gone=-1,depart=-1,retired=-1;
    int section_frames=0,takeovers=0,retry=-1;
    bool moved=false,departed=false;
    light::State checkpoint;
    struct VehicleSample { int id; Vec3 point; double speed,shift,delay; };
    std::vector<VehicleSample> vehicles;
    Vec3 parked;
    void setup_site(TrafficSystem& traffic,MapWorldQuery& world,Rider& r,const SimParams& params,int& ticks) {
        traffic.reset("sparse",{},false,0,"course",3,1234,3,"forward:1:day:none",0,720);
        const auto& actors=traffic.actors();
        for (const auto& a:actors) {
            if (a.role!=TrafficActor::Cone || a.work_site<0) continue;
            cone=a.index;
            const auto& car=actors.at(cone-1);
            const auto& tail=actors.at(cone+3);
            if (car.role!=TrafficActor::Pilot || !tail.barrier || tail.work_site!=a.work_site)
                throw std::runtime_error("Invalid service stop");
            start=ticks=int(std::lround((a.advance+.2-a.start)/params.clock.physics_step));
            const double t=start*params.clock.physics_step;
            const auto p=traffic_position(tail,t).value();
            const auto target=traffic_position(car,t).value().point;
            parked=target;
            const double x=p.point.x-6*p.forward.x,z=p.point.z-6*p.forward.z;
            double heading=std::atan2(target.z-z,target.x-x);
            if (mode=="site-pass") heading-=std::copysign(.24,a.offset);
            relocate_rider(r,{x,world.ride_elevation(x,z)+kRoadY,z},heading,params);
            r.speed=0;
            site_traffic=&traffic;
            std::cout<<"[site] mode="<<mode<<" map="<<world.campus()<<" start="<<start<<" pilot="<<car.index
                     <<" period="<<a.schedule->period<<" dwell="<<a.schedule->duration()<<'\n';
            return;
        }
        throw std::runtime_error("No scheduled work site");
    }
    std::vector<VehicleSample> sample_vehicles(double time) const {
        std::vector<VehicleSample> result;
        for (const auto& a:site_traffic->actors()) if (a.motion) {
            if (auto p=traffic_position(a,time))
                result.push_back({a.index,p->point,traffic_speed(a,time),a.motion->shift(time),time-a.motion->local(time)});
        }
        return result;
    }
    void compare_checkpoint(const light::State& state,double time) const {
        using namespace rigid;
        if (checkpoint.slots.empty() || checkpoint.slots.size()!=state.slots.size())
            throw std::runtime_error("Missing checkpoint cones");
        for (const auto& saved:checkpoint.slots) {
            auto it=std::find_if(state.slots.begin(),state.slots.end(),[&](const auto& i){return i.id==saved.id;});
            auto p=traffic_position(site_traffic->actors().at(saved.id),time);
            const auto& b=saved.body;
            if (it==state.slots.end() || saved.cycle!=it->cycle || !p || !p->orientation ||
                norm2(it->body.center-b.center)>1e-12 || norm2(it->body.frame.y-b.frame.y)>1e-12 ||
                norm2(it->body.frame.x-b.frame.x)>1e-12 ||
                norm2(p->point-(b.center-b.frame.y*light::marker().height))>1e-12 ||
                norm2(p->orientation->x-b.frame.x)>1e-12 || norm2(p->orientation->y-b.frame.y)>1e-12)
                throw std::runtime_error("Site cone physics or presentation changed at takeover");
        }
        // Compare the selected pre-step time, before the first new decision
        // can legitimately change motion on the abandoned branch.
        const auto current=sample_vehicles(time);
        if (vehicles.empty() || current.size()!=vehicles.size())
            throw std::runtime_error("Incomplete traffic sample at takeover");
        int delayed=0,moving=0;
        for (std::size_t i=0;i<current.size();++i) {
            const auto& a=vehicles[i];
            const auto& b=current[i];
            if (a.id!=b.id || norm2(a.point-b.point)>1e-12 || std::abs(a.speed-b.speed)>1e-6 ||
                std::abs(a.shift-b.shift)>1e-6 || std::abs(a.delay-b.delay)>1e-6)
                throw std::runtime_error("Vehicle changed at takeover: "+std::to_string(a.id));
            delayed+=a.delay>.01;
            moving+=a.speed>.1;
        }
        std::cout<<"[site] restored="<<current.size()<<" moving="<<moving<<" delayed="<<delayed<<'\n';
    }
    bool section_done(const light::State& state,int tick,double time,bool replay) {
        // Ride out from rest, select the last four seconds and re-enter
        // twice. Use a frame guard since the trim editor freezes physics.
        if (++section_frames>240) throw std::runtime_error("Site section timed out");
        if (section_frames==1) key(SDL_SCANCODE_F3);
        else if (section_frames==2) key(SDL_SCANCODE_RETURN);
        else if (replay) rewinding=true;
        else if (rewinding) {
            rewinding=false;
            std::cout<<"[site] section_takeover="<<++takeovers<<" clock_tick="<<time*120-start<<std::endl;
            if (std::abs(time*120-start-4559)>.01) throw std::runtime_error("Wrong site section start");
            compare_checkpoint(state,time);
            if (takeovers==2) return true;
            retry=tick+60;
            key(SDL_SCANCODE_W,true);
        } else if (tick==retry) key(SDL_SCANCODE_R);
        return false;
    }
    Vec3 displaced;
    int target=-1,wakes=0,again=-1;
    double outbound=0,departure=0;
    bool returning=false;
    // Continue down the road, turn into the road centre, then aim for the
    // actual resting place. Send only normal mouse-stick events.
    bool ride_back(const Rider& r,int tick,double time,const std::string& dir) {
        auto& state=r.traffic.objects;
        if (tick==5040) {
            key(SDL_SCANCODE_S,false);
            double far=1;
            for (auto& obj:state.slots) {
                auto& b=obj.body;
                auto p=traffic_route_pose(site_traffic->actors()[obj.id],time);
                if (!p || obj.hidden || !b.sleeping) continue;
                double d=std::hypot(b.center.x-p->point.x,b.center.z-p->point.z);
                if (d>far) {far=d;target=obj.id;displaced=b.center;}
            }
            if (target<0) throw std::runtime_error("Missing displaced marker");
            outbound=r.heading;
            departure=r.travel;
            wakes=state.wakes;
            auto e=input_event();
            e.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.button=SDL_BUTTON_LEFT;
            e.button.x=viewport.width()*.3f;
            e.button.y=viewport.height()*.5f;
            push(e);
            std::cout<<"[turn] id="<<target<<" displacement="<<far<<std::endl;
        }
        const double dx=displaced.x-r.position.x,dz=displaced.z-r.position.z;
        const double delta=wrap_angle(r.heading-outbound);
        if (std::abs(delta)>2.35) returning=true;
        double desired=returning ? std::atan2(dz,dx) : outbound;
        const double error=wrap_angle(desired-r.heading-r.yaw_rate*.14);
        const double steer=!returning && r.travel-departure>=13 ? -1. : clamp(2.5*error,-1.,1.);
        const double radius=std::max(48.,std::min(viewport.width(),viewport.height())*.14);
        auto e=input_event();
        e.type=SDL_EVENT_MOUSE_MOTION;
        e.motion.state=SDL_BUTTON_LMASK;
        e.motion.x=viewport.width()*.3f+float(radius*(.08*signum(steer)+.92*steer));
        e.motion.y=viewport.height()*.5f+float(radius*(r.speed<3.4?-1.:r.speed>4.?1.:0.));
        push(e);
        for (auto& obj:state.slots) if (obj.id==target && returning && state.wakes>wakes &&
            obj.last>time-.05 && !obj.body.sleeping && again<0) again=tick;
        if (tick%120==0 || tick==again)
            std::cout<<"[turn] tick="<<tick<<" distance="<<std::hypot(dx,dz)<<" heading_delta="<<delta
                     <<" speed="<<r.speed<<" wakes="<<state.wakes<<" contact="<<again<<std::endl;
        if (!dir.empty() && (tick%240==0 || tick==again || (again>=0 && tick==again+36)))
            capture=(std::filesystem::path(dir)/("turn-"+std::to_string(tick)+".bmp")).string();
        if (tick>=7800) throw std::runtime_error("Failed to revisit sleeping marker");
        return again>=0 && tick>=again+48;
    }
    void advance_site(const Rider& r,int tick,double time,bool replay,const std::string& dir) {
        const auto& actors=site_traffic->actors();
        const auto& car=actors.at(cone-1);
        const bool wait=mode=="site-wait",pass=mode=="site-pass",rewind=mode=="site-rewind";
        if (!tick && !wait) key(SDL_SCANCODE_W,true);
        const auto& s=r.traffic;
        const bool hit=first<0 && s.constraint.id==car.index && s.contacts;
        if (hit) first=tick;
        if (hit || (pass && !moved && r.travel>=22)) {
            moved=true;
            key(SDL_SCANCODE_W,false);
            key(SDL_SCANCODE_S,true);
        }
        // Cycle from third person to the rider-facing camera after passing.
        if (mode=="site-return" && tick>=5040 && !ride_back(r,tick,time,dir)) return;
        if (mode!="site-return" && !wait && (tick==960 || tick==970)) key(SDL_SCANCODE_V);
        if (mode=="site-section") {
            if (tick==4800) { key(SDL_SCANCODE_S,false);key(SDL_SCANCODE_W,true); }
            if (tick>=5040 && !section_done(s.objects,tick,time,replay)) return;
        }
        if (rewind) {
            if (tick==1560) key(SDL_SCANCODE_Z);
            if (replay) rewinding=true;
            if (rewinding && !returned && !replay) {
                std::cout<<"[site] rewind_tick="<<time*120-start<<std::endl;
                if (std::abs(time*120-start-1199)>.01 || !s.objects.strikes)
                    throw std::runtime_error("Wrong site takeover time or missing cone contacts");
                compare_checkpoint(s.objects,time);
                returned=true;
            }
        }
        const double age=time+actors.at(cone).start;
        double opacity=1;
        int visible=0;
        for (int i=0;i<4;++i) {
            auto p=traffic_position(actors.at(cone+i),time);
            opacity=std::min(opacity,p?p->opacity:0.);
            visible+=p && p->opacity>0;
        }
        const double distance=traffic_distance(car,time)-car.at;
        if (!departed && distance>3) if (auto p=traffic_position(car,time))
            departed=std::hypot(p->point.x-parked.x,p->point.z-parked.z)>3;
        if (fade<0 && opacity<.999999) fade=tick;
        if (gone<0 && !visible) gone=tick;
        if (depart<0 && std::isfinite(distance) && distance>.01) depart=tick;
        if (retired<0 && s.objects.strikes && s.objects.slots.empty()) retired=tick;
        bool event=hit || tick==fade || tick==gone || tick==depart || tick==retired;
        if (event || tick%120==0 || (age>=17.7 && age<=19.2 && tick%12==0))
            std::cout<<"[site] tick="<<tick<<" age="<<age<<" replay="<<replay<<" travel="<<r.travel
                     <<" contacts="<<s.contacts<<" hits="<<s.objects.strikes<<" slots="<<s.objects.slots.size()
                     <<" awake="<<s.objects.awake()<<" visible="<<visible<<" opacity="<<opacity
                     <<" pilot_progress="<<distance<<'\n';
        if (!dir.empty() && (event || !tick || tick==480 || tick==1200 || tick==1380 ||
                             tick==1440 || tick==1680 || tick==2040 || tick==4800))
            capture=(std::filesystem::path(dir)/("site-"+std::to_string(tick)+".bmp")).string();
        if (tick<5040) return;
        std::cout<<"[site] pilot_contact="<<first<<" fade="<<fade<<" gone="<<gone<<" depart="<<depart
                 <<" retired="<<retired<<" returned="<<returned<<" peak="<<s.objects.peak<<std::endl;
        if ((first>=0)!=(!wait && !pass) || (wait && std::abs(r.travel)>.01) ||
            (pass && (!moved || s.objects.strikes)) || rewind!=returned)
            throw std::runtime_error("Wrong approach at service stop");
        if (fade>=0 || gone>=0 || retired>=0 || depart<0 || !departed || visible!=4)
            throw std::runtime_error("Work site did not outlive the service stop");
        std::cout<<"[PASS] light "<<mode<<std::endl;
        passed=true;
    }
    void trace(int tick,double clock,double traffic,const DriveInput& in,const Rider& r,bool replay) {
        if (flow.fleet) return;
        if (site_traffic) {
            // Both selections count from the last recorded pre-step tick.
            if (!replay && ((mode=="site-rewind" && tick-start==1560-1-360) ||
                            (mode=="site-section" && tick-start==5040-1-480))) {
                checkpoint=r.traffic.objects;
                vehicles=sample_vehicles(traffic);
            }
            return;
        }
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
        if (mode=="free-brake" || mode=="free-hold" || mode=="free-cut")
            return flow.setup(traffic,world,rider,params,ticks,mode);
        if (mode=="site-return" || mode=="site-hit" || mode=="site-wait" || mode=="site-pass" || mode=="site-rewind" || mode=="site-section")
            return setup_site(traffic,world,rider,params,ticks);
        if (mode!="single" && mode!="graze" && mode!="array" && mode!="rewind" && mode!="empty" &&
            mode!="barrier" && mode!="barrier-pass" && mode!="barrier-graze" &&
            mode!="barrier-hold" && mode!="barrier-push" && mode!="barrier-rewind")
            throw std::runtime_error("Unknown light verification mode");
        start=ticks=work_start(traffic,world,rider,params,mode,type);
        std::cout<<"[light] start="<<start<<" mode="<<test<<" type="<<int(type)<<" v="<<rider.speed<<" map="<<world.campus()<<'\n';
    }

    void advance(const Rider& r,int ticks,double time,bool replay,const std::string& dir) {
        capture.clear();
        if (flow.fleet) {
            flow.advance(r,ticks,time,dir);
            capture=flow.capture;
            passed=flow.passed;
            return;
        }
        int tick=ticks-start;
        if (site_traffic) return advance_site(r,tick,time,replay,dir);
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
