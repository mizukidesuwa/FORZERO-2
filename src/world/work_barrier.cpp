#include "world/light_ground.hpp"
#include "world/work_barrier.hpp"
#include "world/traffic_near.hpp"
#include "sim/rider.hpp"

namespace forzero::works {
using namespace rigid;
namespace {
using Pose=TrafficResponses::WorkPose;
void record(TrafficResponses::WorkTrack& track,int tick,int period,WorkAssembly* g,bool hidden,const joint::Stack& s) {
    auto& h=track.poses;
    TrafficResponses::trim(h,tick,g || hidden,track.last);
    if (!g && !hidden) return;
    bool asleep=hidden || (g->bodies[0].sleeping && (!g->broken || g->bodies[1].sleeping));
    if (asleep && !h.empty() && h.back().cycle==period && h.back().sleeping) return;
    if (h.empty()) h.reserve(hidden?1:19*TrafficResponses::hz+1);
    Pose p{tick,period,{},{},hidden,asleep,g && g->broken};
    if (g) for (int i:{0,1}) {
        auto b=piece(*g,i,s);
        p.centers[i]=b.center;
        p.axes[i]=b.frame;
    }
    h.push_back(p);
}

void assess(WorkState& state,WorkAssembly& g,const Body& before,int hit,const joint::Stack& s) {
    auto& body=g.bodies[0];
    double load=s.load(before,body,hit);
    state.load=std::max(state.load,load);
    if (load<1) return;
    g.bodies[1]=s.child(body,1);
    g.bodies[0]=s.child(body,0);
    g.last[1]=g.last[0];
    g.broken=true;
    ++state.breaks;
}

// The four existing cone proxies against a welded or released section.
// Commit both trial bodies together. No second integration of a woken cone.
void markers(WorkState& state,WorkAssembly& g,light::State& cones,const TrafficResponses& history,
             const std::vector<TrafficActor>& actors,WorldQuery& world,double time,const joint::Stack& s) {
    const auto& shape=light::marker();
    for (auto& track:history.objects) {
        auto& a=actors[track.id];
        auto other=cones.find(track.id);
        if (other && other->hidden) continue;
        const bool split=g.broken;
        for (int slot=0;slot<=int(split);++slot) {
            auto& body=g.bodies[slot];
            if (body.sleeping && (!other || other->body.sleeping)) continue;
            auto route=traffic_route_pose(a,time,other?nullptr:&body.center);
            if (!route || route->entering || route->opacity<a.collision_opacity) continue;
            auto pos=other?other->body.center:route->point;
            if (std::abs(pos.x-body.center.x)>2 || std::abs(pos.z-body.center.z)>2) continue;
            auto cone=other?other->body:light::place(shape,traffic_ground(world,pos),route->forward);
            if (norm2(cone.center-body.center)>4) continue;
            double depth=1e-6;
            int hit=-1;
            light::Hit best;
            for (int i:{0,1}) {
                if (split && slot!=i) continue;
                auto box=piece(g,i,s);
                for (auto ball:shape.hull) {
                    auto center=cone.center+cone.frame.y*(ball.height-shape.height);
                    light::Hit test;
                    if (!light::sweep(s.part[i],box,center,center,ball.radius,test)) continue;
                    auto d=center-test.point;
                    double overlap=std::sqrt(std::max(0.,ball.radius*ball.radius-d.y*d.y))-std::hypot(d.x,d.z);
                    if (overlap>depth) {depth=overlap;hit=i;best=test;}
                }
            }
            if (hit<0) continue;
            auto& m=split?s.part[slot].material:s.whole.material;
            auto trial=body;
            auto j=exchange(cone,shape.material,trial,m,best.point,best.normal,.0,.24);
            if (j.normal<=0 && (cone.sleeping || trial.sleeping)) continue;
            if (!other) other=cones.add(track.id,cycle(a,time),cone);
            if (!other) continue;
            auto delta=Vec3{best.normal.x,0,best.normal.z}*(depth/(shape.material.mass+m.mass));
            other->body=cone;
            other->body.center=cone.center+delta*m.mass;
            auto before=body;
            body=trial;
            body.center=body.center-delta*shape.material.mass;
            if (!split) assess(state,g,before,hit,s);
        }
    }
}
} // namespace

void advance(WorkState& state,TrafficResponses& history,const std::vector<TrafficActor>& actors,
             Rider& host,WorldQuery& world,std::span<const Sweep> sweeps,double time,double dt,double gravity,NearTraffic* cars) {
    if (history.works.empty()) return;
    auto expired=[&](int id,int period){
        auto& a=actors[id];
        return cycle(a,time)!=period || !std::isfinite(traffic_distance(a,time));
    };
    state.retired+=int(std::erase_if(state.groups,[&](auto& g){return expired(g.id,g.cycle);}));
    std::erase_if(state.suppressed,[&](auto& item){return expired(item.first,item.second);});
    int awake=0;
    for (auto& track:history.works) {
        auto& a=actors[track.id];
        auto route=traffic_route_pose(a,time);
        int period=cycle(a,time);
        const auto& s=preset(track.type(period));
        auto key=std::pair{a.index,period};
        bool hidden=std::find(state.suppressed.begin(),state.suppressed.end(),key)!=state.suppressed.end();
        WorkAssembly* live=nullptr;
        for (auto& g:state.groups) if (g.id==a.index) live=&g;
        auto step=[&] {
            if (!route || hidden) return;
            auto p=anchor(a,*route);
            if (!live && std::none_of(sweeps.begin(),sweeps.end(),[&](const auto& u){
                return std::hypot(p.point.x-u.to.x,p.point.z-u.to.z)<=3+std::sqrt(norm2(u.to-u.from));
            })) {
                bool close=false;
                if (cars) for (int i=0;i<cars->count;++i) {
                    const auto& car=cars->cars[i];
                    if (p.point.x>=car.left-2 && p.point.x<=car.right+2 &&
                        p.point.z>=car.top-2 && p.point.z<=car.bottom+2) {close=true;break;}
                }
                if (!close) return;
            }
            WorkAssembly trial{a.index,period};
            if (!live) {
                trial.bodies[0]=placed(p,world,s);
                if (p.entering && (p.opacity<.02 || time+a.start-period*a.schedule->period+dt>=a.advance) &&
                    std::any_of(sweeps.begin(),sweeps.end(),[&](const auto& u){
                        return norm2(trial.bodies[0].center-u.rider->position)<1.8*1.8;
                    })) {
                    state.suppressed.push_back(key);
                    hidden=true;
                    return;
                }
            }
            bool solid=!p.entering && p.opacity>=a.collision_opacity;
            auto& g=live?*live:trial;
            double remaining=dt;
            if (solid) for (auto& sweep:sweeps) {
                auto [subject,from,to,c,h,kg,radius,collide]=sweep;
                if (!collide) continue;
                auto& r=*subject;
                const double range=2+std::sqrt(norm2(to-from))+std::abs(r.lean)*1.6;
                const bool split=g.broken;
                for (int slot=0;slot<=(split?1:0);++slot) {
                    auto& body=g.bodies[slot];
                    if (norm2(body.center-to)>std::pow(range+std::sqrt(norm2(body.velocity))*dt,2)) continue;
                    light::Hit best{};
                    int hit=-1;
                    for (int i:{0,1}) {
                        if (split && i!=slot) continue;
                        auto b=piece(g,i,s);
                        auto probe=[&](Vec3 dy,double width) {
                            light::Hit test;
                            if (light::sweep(s.part[i],b,from+dy,to+dy-b.velocity*dt,width,test)
                                && (hit<0 || test.fraction<best.fraction)) {
                                hit=i;
                                best=test;
                            }
                        };
                        probe({},radius);
                        probe({0,-.4,0},radius-.2);
                        if (std::abs(r.lean)>.01) for (const auto& part:rider_sections(r))
                            probe(part.offset-Vec3{c*.5,radius+.20,h*.5},part.radius);
                    }
                    if (hit<0) continue;
                    if (!live && state.groups.size()>=WorkState::capacity) {
                        ++state.rejected;
                        state.suppressed.push_back(key);
                        hidden=true;
                        return;
                    }
                    auto center=r.position+(to-from-body.velocity*dt)*best.fraction;
                    contact::Body bike{{center.x,center.z},{c*r.speed-h*r.lateral_speed,h*r.speed+c*r.lateral_speed},
                                       r.yaw_rate,kg,contact::Body::rectangle(kg,1.02,radius)};
                    bool fresh=time-g.last[slot]>.2;
                    auto before=body;
                    auto surface=s.sections[hit].surface;
                    auto j=strike(bike,body,split?s.part[slot].material:s.whole.material,best.point,best.normal,
                                  fresh?surface.restitution:0,surface.friction,best.rise);
                    if (j.normal<1e-8) {body=before;continue;}
                    if (!live) remaining*=1-best.fraction;
                    else if (before.sleeping) ++state.wakes;
                    ++state.strikes;
                    g.last[slot]=time;
                    if (fresh && j.approach>=.25) ++r.traffic.impacts;
                    r.speed=c*bike.velocity.x+h*bike.velocity.z;
                    r.lateral_speed=c*bike.velocity.z-h*bike.velocity.x;
                    r.yaw_rate=bike.spin;
                    if (!split) assess(state,g,before,hit,s);
                    if (!live) live=&state.groups.emplace_back(g);
                }
            }
            if (solid && cars) for (int k=0;k<cars->count;++k) {
                auto& car=cars->cars[k];
                const bool released=g.broken;
                for (int slot=0;slot<=int(released);++slot) {
                    contact::Patch best{};
                    double height=0;
                    int hit=-1;
                    for (int i:{0,1}) {
                        if (released && i!=slot) continue;
                        contact::Patch candidate;
                        double y;
                        if (cars->test(car,piece(g,i,s),s.sections[i].half,candidate,y) &&
                            (hit<0 || candidate.fraction<best.fraction)) {
                            best=candidate;
                            height=y;
                            hit=i;
                        }
                    }
                    if (hit<0) continue;
                    if (!live && state.groups.size()>=WorkState::capacity) {
                        ++state.rejected;
                        state.suppressed.push_back(key);
                        hidden=true;
                        return;
                    }
                    auto& body=g.bodies[slot];
                    auto before=body;
                    auto surface=s.sections[hit].surface;
                    auto& material=released?s.part[slot].material:s.whole.material;
                    if (!cars->strike(car,body,material,best,height,live?0:surface.restitution,surface.friction)) continue;
                    if (!live) remaining=dt*(1-best.fraction);
                    else if (before.sleeping) ++state.wakes;
                    if (!released) assess(state,g,before,hit,s);
                    if (!live) live=&state.groups.emplace_back(g);
                }
            }
            if (!live) return;
            *live=g;
            auto& b=live->bodies;
            for (int i=0;i<=int(live->broken);++i) {
                auto& shape=live->broken?s.part[i]:s.whole;
                light::integrate(b[i],shape,remaining,gravity,LightGround{world});
            }
            if (!p.entering && p.opacity>=a.collision_opacity)
                markers(state,*live,host.traffic.objects,history,actors,world,time,s);
            if (live->broken) joint::separate(s,b[0],b[1]);
            auto project=[&](int i) {
                const auto initial=b[i].center;
                for (auto& u:sweeps) {
                    bool touch=solid && u.collide && norm2(b[i].center-u.to)<4;
                    if (touch || u.rider==&host) light::project(b[i],live->broken?s.part[i]:s.whole,u.to,u.radius,
                                                               LightGround{world},touch);
                }
                return b[i].center-initial;
            };
            const auto delta=project(0);
            if (live->broken) {
                joint::Projection shift{delta,project(1)};
                // Only relative motion can undo separation. Project against
                // external constraints after each correction, never drift twice.
                for (int pass=0;pass<24 && norm2(shift.first-shift.second)>1e-10;++pass) {
                    if (!joint::separate(s,b[0],b[1],&shift)) break;
                    shift={project(0),project(1)};
                }
                awake+=!b[1].sleeping;
            }
            awake+=!b[0].sleeping;
        };
        step();
        if (!host.traffic.replaying) record(track,int(std::lround(time*TrafficResponses::hz)),period,live,hidden,s);
    }
    state.peak=std::max(state.peak,awake);
}
}
