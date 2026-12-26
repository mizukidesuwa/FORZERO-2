#pragma once

#include "app/verify_ride_ui.hpp"
#include "race/time_trial.hpp"
#include "tools/workshop_driver.hpp"
#include "world/traffic.hpp"
#include "world/traffic_flow.hpp"

#include <iostream>

namespace forzero {

// Race via the actual course list, then retry through the same key as a player.
// At fixed 60 Hz the UI driver runs before the next pair of 120 Hz simulation ticks.
struct TrafficRaceCheck : RideUiCheck {
    std::string course_id, course;
    std::optional<double> offset;
    bool wobble=false, lift=false, measure=false;
    bool cut_left=false;
    int touch_tick=-1;
    double gap=1e6, gate_time=-1, first_contact=-1;
    int gap_tick=-1;
    int stage=0, selected=0;
    std::vector<int> shots{0,360,540,660,780,900,1020,1260,1560};
    std::size_t shot=0;
    std::vector<double> initial;
    WorkshopRoute line;
    std::optional<WorkshopDriver> driver;
    bool right_lane=false, left_lane=false, brake_early=false, draw=false, delay=false;
    std::uint32_t first_nonce=0, retry_nonce=0;
    int first_density=0;

    static void release_gas() {
        SDL_Event e{};
        e.type=SDL_EVENT_KEY_UP;
        e.key.scancode=SDL_SCANCODE_W;
        push(e);
    }

    static void mouse_button(Uint32 type) {
        SDL_Event e{};
        e.type=type;
        e.button.button=SDL_BUTTON_LEFT;
        e.button.x=viewport.width()*.3f;
        e.button.y=viewport.height()*.5f;
        push(e);
    }

    // Guide the mouse stick along the official preview.
    // WorkshopDriver supplies a curvature-limited speed plan, never a rider pose.
    void follow(const Rider& r,const CustomRoute& route, bool cutting) {
        if (!driver) {
            release_gas();
            mouse_button(SDL_EVENT_MOUSE_BUTTON_DOWN);
            line.path.push_back({route.start_pos,0});
            for (const auto& p:route.preview) {
                const auto a=line.path.back();
                const double length=std::hypot(p.x-a.p.x,p.z-a.p.z);
                const int steps=int(std::ceil(length/.25));
                for (int i=1;i<=steps;++i) {
                    const double t=double(i)/steps;
                    line.path.push_back({{mix(a.p.x,p.x,t),0,mix(a.p.z,p.z,t)},a.distance+t*length});
                }
            }
            if (offset) {
                // Both steering and speed planning must follow the test line.
                // Leaving the speed planner on the centre line makes a wide
                // offset look like a permanent sharp turn.
                const WorkshopDriver centre(line);
                auto shifted=line.path;
                const double end=std::hypot(route.gates.at(1).pos.x-route.start_pos.x,
                                            route.gates.at(1).pos.z-route.start_pos.z)-12;
                auto ramp=[](double t) { t=clamp(t,0.,1.); return t*t*(3-2*t); };
                for (std::size_t i=1;i<shifted.size();++i) {
                    auto& sample=shifted[i];
                    const double d=sample.distance;
                    const double side=*offset*ramp((d-8)/36)*ramp((end-d)/36);
                    const double angle=centre.angle(d);
                    sample.p.x-=side*std::sin(angle);
                    sample.p.z+=side*std::cos(angle);
                    const auto& prev=shifted[i-1];
                    sample.distance=prev.distance+std::hypot(sample.p.x-prev.p.x,sample.p.z-prev.p.z);
                }
                line.path=std::move(shifted);
            }
            driver.emplace(line);
            while (line.path.at(driver->nearest).distance<r.travel-10) ++driver->nearest;
        }
        const bool slow=(brake_early && r.travel<49) || (lift && r.travel>=185 && r.travel<240);
        const auto control=driver->controls(r,slow ? 6. : 12.);
        const double d=line.path.at(driver->nearest).distance;
        double ahead=d+clamp(2.3+r.speed*.35,3.,7.);
        auto aim=driver->along(ahead);
        if (right_lane || left_lane || wobble) {
            const double end=offset ? std::hypot(route.gates.at(1).pos.x-route.start_pos.x,
                                                route.gates.at(1).pos.z-route.start_pos.z)-12 : 80;
            double side=left_lane ? -.74 : right_lane ? 1.48 : 0.;
            if (wobble) side+=.15*std::sin(ahead*.37);
            side*=clamp((ahead-8)/16,0,1)*clamp((end-ahead)/20,0,1);
            double angle=driver->angle(ahead);
            aim.x-=side*std::sin(angle);
            aim.z+=side*std::cos(angle);
        }
        const double error=wrap_angle(std::atan2(aim.z-r.position.z,aim.x-r.position.x)-r.heading-r.yaw_rate*.1);
        const double steer=cutting ? -1. : clamp(error*2.4,-1.,1.);
        const double radius=std::max(48.,std::min(viewport.width(),viewport.height())*.14);
        SDL_Event e{};
        e.type=SDL_EVENT_MOUSE_MOTION;
        e.motion.state=SDL_BUTTON_LMASK;
        e.motion.x=viewport.width()*.3f+float(radius*(.08*signum(steer)+.92*steer));
        e.motion.y=viewport.height()*.5f+float(radius*(cutting?-1.:control.brake?1.:control.gas?-1.:0.));
        push(e);
    }

    // Capture the values themselves. A copy of the live fleet could share later driver decisions.
    static std::vector<double> grid(const TrafficSystem& traffic) {
        std::vector<double> values;
        for (const auto& a:traffic.actors()) {
            values.insert(values.end(),{double(a.model),double(a.role),a.start,a.speed,a.offset,a.direction});
            for (double t:{-3.,-1.,0.}) {
                const auto p=traffic_position(a,t);
                values.push_back(p ? 1. : 0.);
                if (p) values.insert(values.end(),{p->point.x,p->point.z,p->forward.x,p->forward.z,p->opacity});
            }
        }
        return values;
    }

    // Opt in separately from frame timing. Post-step distance to the same
    // expanded oriented boxes as resolve(), at every second physics tick.
    double sample(int tick,const Rider& r,const TrafficSystem& traffic,WorldQuery& world) {
        if (first_contact<0 && r.traffic.touched()) first_contact=tick/120.;
        const double radius=r.traffic_radius();
        double nearest=INFINITY;
        for (const auto& a:traffic.actors()) {
            const auto p=traffic_position(a,tick/120.);
            if (!p || p->entering || p->opacity<a.collision_opacity) continue;
            const double x=p->point.x-r.position.x, z=p->point.z-r.position.z;
            const double u=std::abs(x*p->forward.x+z*p->forward.z)-a.half_l-radius;
            const double v=std::abs(x*p->forward.z-z*p->forward.x)-a.half_w-radius;
            const double dist=std::hypot(std::max(0.,u),std::max(0.,v));
            if (dist>=nearest || std::abs(traffic_elevation(world,*p)-r.position.y)>2.2) continue;
            nearest=dist;
            if (dist<gap) {
                gap=dist;
                gap_tick=tick;
            }
        }
        return nearest;
    }

    static void trace_contact(int tick,const DriveInput& input,const Rider& r,const TrafficSystem& traffic) {
        const auto& j=r.traffic.constraint;
        if (j.id<0 && (tick%24 || !r.traffic.active)) return;
        for (int i=0;i<r.traffic.active;++i) {
            const auto& b=r.traffic.bodies[i];
            const auto& a=traffic.actors().at(b.id);
            const bool hit=j.id==b.id;
            if (!hit && tick%24) continue;
            std::cout<<(hit ? "[CONTACT]" : "[RECOVERY]")<<" tick="<<tick<<" pair=rider/"<<a.kind<<'#'<<b.id;
            if (hit) std::cout<<" n="<<j.normal.x<<','<<j.normal.z<<" closing="<<j.approach
                              <<" Jn="<<j.impulse<<" Jt="<<j.tangent<<" push="<<j.correction;
            std::cout<<" rider="<<r.speed<<" lateral="<<r.lateral_speed<<" other="<<b.velocity.x<<','<<b.velocity.z
                     <<" offset="<<b.offset.x<<','<<b.offset.z<<" yaw="<<b.yaw<<" spin="<<b.spin
                     <<" steer="<<input.steering<<" gas="<<input.gas<<" brake="<<input.brake;
            if (a.motion) std::cout<<" reason="<<a.motion->reason<<" waiting_for="<<a.motion->waiting_for;
            std::cout<<'\n';
        }
    }

    static void trace(int tick,const Rider& r,const TrafficSystem& traffic,const TimeTrialSession& trial) {
        const auto g=trial.active_route().gates.at(1).pos;
        std::cout<<"[TRAFFIC] tick="<<tick<<" x="<<r.position.x<<" z="<<r.position.z
                 <<" kmh="<<3.6*r.speed<<" travel="<<r.travel<<" impacts="<<r.traffic.impacts
                 <<" contact="<<r.traffic.touched()<<" contacts="<<r.traffic.contacts
                 <<" active="<<r.traffic.active<<" peak_active="<<r.traffic.peak<<" retired="<<r.traffic.retired
                 <<" gate2_m="<<std::hypot(g.x-r.position.x,g.z-r.position.z)<<" next_gate="<<trial.next_gate();
        const double c=std::cos(r.heading),s=std::sin(r.heading);
        for (std::size_t i=0;i<traffic.actors().size();++i) {
            const auto& a=traffic.actors()[i];
            const auto p=traffic_position(a,tick/120.);
            if (!p || p->opacity<=0) continue;
            const double x=p->point.x-r.position.x,z=p->point.z-r.position.z;
            if (std::hypot(x,z)>80) continue;
            std::cout<<" | "<<a.kind<<'#'<<i<<" role="<<int(a.role)<<" ahead="<<c*x+s*z
                     <<" side="<<c*z-s*x<<" signal="<<p->signal<<" entering="<<p->entering
                     <<" mps="<<traffic_speed(a,tick/120.);
        }
        std::cout<<'\n';
    }

    void advance(const RideNavigation& nav,const std::vector<RouteLibraryEntry>& entries,int cursor,bool open,const TimeTrialSession& trial,
                 const Rider& rider,const TrafficSystem& traffic,WorldQuery& world,const std::string& dir,double elapsed_ms,
                 const std::vector<int>& capture_ticks) {
        capture.clear();
        if (elapsed_ms>120000) throw std::runtime_error("Traffic race timed out at stage "+std::to_string(stage));
        switch (stage) {
        case 0:
            if (!capture_ticks.empty()) shots=capture_ticks;
            for (std::size_t i=0;i<shots.size();++i)
                if (shots[i]<0 || shots[i]>5400 || shots[i]%2 || (i && shots[i]<=shots[i-1]))
                    throw std::runtime_error("Use increasing even race capture ticks from 0 to 5400");
            key(SDL_SCANCODE_L);
            break;
        case 1: case 8: {
            const auto target=std::find_if(entries.begin(),entries.end(),[&](const auto& e){return e.route.id==course;});
            if (!open || target==entries.end()) throw std::runtime_error("Unavailable traffic course "+course);
            selected=int(target-entries.begin());
            key(SDL_SCANCODE_HOME);
            for (int i=0;i<selected;++i) key(SDL_SCANCODE_DOWN);
            break;
        }
        case 2: case 9:
            if (!open || cursor!=selected) throw std::runtime_error("Wrong traffic course selection");
            key(SDL_SCANCODE_RETURN);
            break;
        case 3: case 5: case 10:
            if (trial.phase()!=TrialPhase::Countdown || trial.active_route().id!=course ||
                (trial.traffic_density()==0)!=traffic.actors().empty() || (draw && !traffic.dynamic()))
                throw std::runtime_error("Traffic race countdown or fleet mismatch");
            if (stage!=3 && trial.traffic_density()!=first_density)
                throw std::runtime_error("Traffic density changed between starts");
            if (stage==10) {
                if (trial.traffic_nonce()==first_nonce || grid(traffic)==initial)
                    throw std::runtime_error("Reselecting the same course failed to draw new traffic");
                std::cout<<"[PASS] "<<(course=="official-whut-morning-forward-1" ? "WHUT morning" : course)<<" ordinary draw, R retry and same-course reselection"
                         <<" first="<<first_nonce<<" retry="<<retry_nonce<<" next="<<trial.traffic_nonce()
                         <<" density="<<first_density<<" actors="<<traffic.actors().size()<<'\n';
                passed=true;
                return;
            }
            if (stage==5) {
                if (grid(traffic)!=initial) throw std::runtime_error("Retry changed the starting traffic");
                if (draw) {
                    retry_nonce=trial.traffic_nonce();
                    if (retry_nonce!=first_nonce) throw std::runtime_error("Retry changed the draw");
                    key(SDL_SCANCODE_ESCAPE);
                    break;
                }
                std::cout<<"[PASS] "<<(course=="official-whut-morning-forward-1" ? "WHUT morning" : course)<<" start, approach and retry, density="<<trial.traffic_density()
                         <<" actors="<<traffic.actors().size()<<'\n';
                passed=true;
                return;
            }
            initial=grid(traffic);
            first_nonce=trial.traffic_nonce();
            first_density=trial.traffic_density();
            if (!delay) key(SDL_SCANCODE_W,true);
            break;
        case 4: {
            if (trial.phase()!=TrialPhase::Countdown && trial.phase()!=TrialPhase::Racing)
                throw std::runtime_error("Interrupted traffic race");
            const int tick=trial.phase()==TrialPhase::Countdown ? -trial.countdown_ticks()
                                                               : int(std::lround(trial.elapsed_ms()*.12));
            if (tick>=0 && trial.next_gate()>=2 && gate_time<0) gate_time=tick/120.;
            if (measure && tick>=0) {
                sample(tick,rider,traffic,world);
                if (tick==1200 || tick==shots.back() || tick==int(std::round(gate_time*120)))
                    std::cout<<"[GAP] tick="<<tick<<" minimum_m="<<(gap_tick<0 ? -1 : gap)<<" at="<<gap_tick
                             <<" contact_s="<<first_contact<<" impacts="<<rider.traffic.impacts
                             <<" gate2_s="<<gate_time<<" travel="<<rider.travel<<'\n';
            }
            if (tick>=0 && tick%60==0) trace(tick,rider,traffic,trial);
            if (delay && tick==180) key(SDL_SCANCODE_W,true);
            if (cut_left && touch_tick<0 && rider.traffic.touched()) touch_tick=tick;
            const int since=touch_tick<0 ? -1 : tick-touch_tick;
            if (since==120 && (!rider.traffic.drive_blocked || std::abs(rider.speed)>.13))
                throw std::runtime_error("Missing stalled approach before steering");
            if (since==420) {
                const double room=sample(tick,rider,traffic,world);
                std::cout<<"[EXIT] tick="<<tick<<" clearance="<<room<<" speed="<<rider.speed
                         <<" impacts="<<rider.traffic.impacts<<'\n';
                if (room<.05 || rider.traffic.impacts!=1 || rider.speed<.25)
                    throw std::runtime_error("No active exit before resuming route guidance");
            }
            const bool early=right_lane || left_lane || brake_early || offset || wobble;
            if ((shots.back()>1680 || early) && tick<std::max(1680,shots.back()) &&
                (driver || rider.travel>=(early ? 6 : 80)))
                follow(rider,trial.active_route(),since>=120 && since<420);
            if (shot<shots.size() && tick+2>=shots[shot]) {
                if (tick+2!=shots[shot]) throw std::runtime_error("Skipped a race capture tick");
                if (!dir.empty()) capture=(std::filesystem::path(dir)/("race-"+std::to_string(shots[shot])+".bmp")).string();
                ++shot;
            }
            if (tick<std::max(1680,shots.back())) return;
            if (cut_left && since<420) throw std::runtime_error("Missing active exit check");
            if (!trial.next_gate() || rider.travel<35 || shot!=shots.size())
                throw std::runtime_error("Did not reach the station approach");
            if (shots.back()>=3000 && trial.next_gate()<2)
                throw std::runtime_error("Did not clear the second traffic gate");
            if (driver) mouse_button(SDL_EVENT_MOUSE_BUTTON_UP);
            else release_gas();
            key(SDL_SCANCODE_R);
            break;
        }
        case 6:
            if (!nav.root) throw std::runtime_error("Traffic race pause menu unavailable");
            click(nav,UiAction::Leave,false,viewport.width(),viewport.height());
            break;
        case 7:
            if (trial.phase()!=TrialPhase::FreeRide || nav.root || traffic.dynamic())
                throw std::runtime_error("Traffic race did not return to free ride");
            key(SDL_SCANCODE_L);
            break;
        }
        ++stage;
    }
};

} // namespace forzero
