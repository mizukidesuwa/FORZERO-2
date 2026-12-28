#include "world/light_ground.hpp"
#include "world/traffic_flow.hpp"
#include "sim/rider.hpp"
#include "world/work_barrier.hpp"
#include "world/traffic_near.hpp"

namespace forzero {
namespace {
using namespace rigid;

void record(TrafficResponses::Track& track,int tick,const light::Instance* object,double duration) {
    auto& history=track.poses;
    TrafficResponses::trim(history,tick,object!=nullptr,track.last);
    if (!object) return;
    if (history.empty()) history.reserve(std::size_t(duration*TrafficResponses::hz)+1);
    const auto& b=object->body;
    if (b.sleeping && !history.empty() && history.back().sleeping && history.back().cycle==object->cycle) return;
    history.push_back({tick,object->cycle,b.center-b.frame.y*light::marker().height,b.frame,b.sleeping,object->hidden});
}

// A moving object can also wake a neighbour still at its authored transform.
// Trial on copies: saturation must never transfer only half of an impulse.
void neighbours(light::State& state,const light::Shape& shape,const std::vector<TrafficActor>& actors,
                const std::vector<TrafficResponses::Track>& tracks,double time,WorldQuery& world) {
    for (std::size_t k=0;k<state.slots.size();++k) {
        if (state.slots[k].body.sleeping) continue;
        for (const auto& track:tracks) {
            auto& current=state.slots[k];
            if (current.id==track.id) continue;
            auto a=current.body;
            auto other=state.find(track.id);
            if (other) {
                if (other->hidden || (!other->body.sleeping && other < &current)) continue;
                light::pair(current.body,shape,other->body,shape);
                continue;
            }
            const auto& actor=actors[track.id];
            auto p=traffic_route_pose(actor,time,&a.center);
            if (!p || p->entering || p->opacity<actor.collision_opacity ||
                std::abs(a.center.x-p->point.x)>2*shape.radius || std::abs(a.center.z-p->point.z)>2*shape.radius) continue;
            auto b=light::place(shape,traffic_ground(world,p->point),p->forward);
            if (light::pair(a,shape,b,shape) && state.add(track.id,works::cycle(actor,time),b))
                state.slots[k].body=a;
        }
    }
}
} // namespace

rigid::Plane traffic_ground(WorldQuery& world,Vec3 p) {
    p.y=world.ride_elevation(p.x,p.z)+kRoadY;
    const double dx=world.rider_grade(p,0),dz=world.cross_grade(p,0);
    return {p,rigid::unit({-dx,1,-dz})};
}

const TrafficResponses::Pose* TrafficResponses::object_at(const TrafficActor& a,double time) const {
    for (const auto& track:objects) if (track.id==a.index) {
        const auto& history=track.poses;
        int tick=int(std::lround(time*hz));
        auto it=std::upper_bound(history.begin(),history.end(),tick,[](int t,const Pose& p){return t<p.tick;});
        if (it!=history.begin() && (--it)->cycle==works::cycle(a,time)) return &*it;
        break;
    }
    return nullptr;
}

// Site visits are sparse calendar intervals. During a lead-in we only
// sample them. On takeover, discard any later arrival or departure.
void TrafficSiteEvent::observe(double time,bool nearby) {
    while (!visits.empty() && visits.back().from>=time) visits.pop_back();
    if (!visits.empty() && visits.back().until>=time) {
        visits.back().until=nearby ? INFINITY : time;
    } else if (nearby && world_events::active(preset,epoch,time)) {
        visits.push_back({time,INFINITY,int(std::floor((time-epoch)/preset.period))});
    }
    while (!visits.empty() && visits.front().until<time-32) visits.erase(visits.begin());
    lease=sample(time);
}

void TrafficSystem::step_objects(Rider& rider,double x,double z,double time,WorldQuery& world,
                                 const SimParams& params,bool collide,NearTraffic* cars) const {
    using namespace rigid;
    rider.traffic.bind(generation_);
    if (!responses_ || responses_->objects.empty()) return;
    auto& state=rider.traffic.objects;
    if (calendar_ && calendar_->local && !rider.traffic.replaying && !(free_ && free_->replica)) {
        // 280 m encloses the largest draw range (232 m), chase camera
        // and the straight approach. Test detached parts independently.
        auto near=[&](Vec3 p) {
            if (free_) return free_->nearest(p,rider.position)<=280*280;
            double dx=p.x-rider.position.x,dz=p.z-rider.position.z;
            return dx*dx+dz*dz<=280*280;
        };
        for (std::size_t i=0;i<calendar_->sites.size();++i) {
            auto& site=calendar_->sites[i];
            if (!site.works) continue;
            auto belongs=[&](int id) {return actors_[id].work_site==int(i);};
            bool occupied=near({site.area.center.x,0,site.area.center.z});
            if (!occupied) for (const auto& obj:state.slots)
                if (!obj.hidden && belongs(obj.id) && near(obj.body.center)) {occupied=true;break;}
            if (!occupied) for (const auto& group:rider.traffic.work.groups)
                if (belongs(group.id) && (near(group.bodies[0].center) ||
                    (group.broken && near(group.bodies[1].center)))) {occupied=true;break;}
            site.observe(time,occupied);
        }
    }
    const auto& s=light::marker();
    const double dt=params.clock.physics_step;
    const int tick=int(std::lround(time*TrafficResponses::hz));
    auto expired=[&](const light::Instance& i){
        const auto& a=actors_[i.id];
        return i.cycle!=works::cycle(a,time) || !std::isfinite(traffic_distance(a,time));
    };
    state.retire(expired);
    // All rider sweeps are tested before the single integration per body.
    std::array<works::Sweep,4> inputs;
    int count=0;
    auto add=[&](Rider& r,bool local,const TrafficVisitor* before=nullptr) {
        const double c=std::cos(r.heading),h=std::sin(r.heading),radius=r.traffic_radius();
        auto from=r.position+Vec3{c*.5,radius+.20,h*.5};
        Vec3 to=local ? Vec3{x+c*.5,from.y,z+h*.5} : from+Vec3{c*r.speed*dt,0,h*r.speed*dt};
        if (before) {
            // Test the actual path between observations when the client
            // reports a strike missed during extrapolation. No body state
            // or impulse is accepted from the visitor.
            to=from;
            r.position=before->position;
            r.speed=before->speed;
            from=r.position+Vec3{c*.5,radius+.20,h*.5};
        }
        inputs[count++]={&r,from,to,c,h,params.chassis_for(r.vehicle).mass,radius,local?collide:true};
    };
    add(rider,true);
    if (free_) for (auto& g:free_->guests) add(g.rider,false,g.before_hit ? &*g.before_hit : nullptr);
    std::span<const works::Sweep> sweeps(inputs.data(),count);
    // Rounded leading envelope and narrower low tyre contact. Select the
    // earliest feature; both volumes refer to one chassis, never two hits.
    const Vec3 low{0,-.4,0};
    for (auto& track:responses_->objects) {
        const auto& a=actors_[track.id];
        auto live=state.find(track.id);
        double remaining=dt;
        auto step=[&](const works::Sweep& sweep) {
            auto [subject,from,to,c,h,kg,radius,collide]=sweep;
            auto& rider=*subject;
            const double range=radius+s.radius+std::sqrt(norm2(to-from))+std::abs(rider.lean)*1.6;
            if (!collide || (live && live->hidden)) return;
            auto p=traffic_route_pose(a,time,live ? nullptr : &to);
            if (!p || p->opacity<=0) return;
            auto pos=live ? live->body.center : p->point;
            if (std::abs(pos.x-to.x)>range || std::abs(pos.z-to.z)>range) return;
            auto body=live ? live->body : light::place(s,traffic_ground(world,pos),p->forward);
            if (norm2(body.center-to)>range*range && norm2(body.center-(to+low))>range*range) return;
            if (p->entering || p->opacity<a.collision_opacity) {
                // A new work period cannot put a base underneath a parked wheel.
                if (!live && p->entering && p->opacity<.02 && norm2(body.center-rider.position)<1.2*1.2) {
                    live=state.add(a.index,works::cycle(a,time),body);
                    if (live) live->hidden=true;
                }
                return;
            }
            light::Hit hit,tyre;
            const auto relative=to-body.velocity*dt;
            bool front=light::sweep(s,body,from,relative,radius,hit);
            if (light::sweep(s,body,from+low,relative+low,radius-.20,tyre) && (!front || tyre.fraction<hit.fraction))
                { hit=tyre; front=true; }
            if (std::abs(rider.lean)>.01) for (const auto& part:rider_sections(rider)) {
                const Vec3 shift=part.offset-Vec3{c*.5,radius+.20,h*.5};
                light::Hit test;
                if (light::sweep(s,body,from+shift,relative+shift,part.radius,test) &&
                    (!front || test.fraction<hit.fraction)) { hit=test; front=true; }
            }
            if (!front) return;
            const auto center=rider.position+(relative-from)*hit.fraction;
            contact::Body bike{{center.x,center.z},
                {c*rider.speed-h*rider.lateral_speed,h*rider.speed+c*rider.lateral_speed},
                rider.yaw_rate,kg,contact::Body::rectangle(kg,1.02,radius)};
            const bool fresh=!live || time-live->last>.2;
            const auto j=strike(bike,body,s.material,hit.point,hit.normal,fresh?.06:0,.21,hit.rise);
            if (j.normal<1e-8) return;
            if (!live) {
                live=state.add(a.index,works::cycle(a,time),body);
                if (!live) return; // Saturation: discard both halves of the trial.
                remaining=dt*(1-hit.fraction);
            } else if (live->body.sleeping) ++state.wakes;
            live->body=body;
            live->last=time;
            live->last_impulse=j;
            ++state.strikes;
            if (fresh && j.approach>=.25) ++rider.traffic.impacts;
            rider.speed=c*bike.velocity.x+h*bike.velocity.z;
            rider.lateral_speed=c*bike.velocity.z-h*bike.velocity.x;
            rider.yaw_rate=bike.spin;
        };
        for (auto& sweep:sweeps) step(sweep);
        if (cars && cars->count && (!live || !live->hidden)) {
            auto pose=traffic_route_pose(a,time);
            if (pose && !pose->entering && pose->opacity>=a.collision_opacity) {
                for (int i=0;i<cars->count;++i) {
                    auto& car=cars->cars[i];
                    const auto pos=live?live->body.center:pose->point;
                    if (pos.x<car.left-2 || pos.x>car.right+2 || pos.z<car.top-2 || pos.z>car.bottom+2) continue;
                    auto trial=live?live->body:light::place(s,traffic_ground(world,pos),pose->forward);
                    contact::Patch best{};
                    double height=0;
                    bool found=false;
                    for (auto ball:s.hull) {
                        auto proxy=trial;
                        proxy.center=trial.center+trial.frame.y*(ball.height-s.height);
                        contact::Patch hit;
                        double y;
                        if (cars->test(car,proxy,{ball.radius,ball.radius,ball.radius},hit,y) &&
                            (!found || hit.fraction<best.fraction)) {
                            best=hit;
                            height=y;
                            found=true;
                        }
                    }
                    if (!found) continue;
                    if (!live && state.slots.size()>=light::State::capacity) { ++state.rejected; continue; }
                    if (!cars->strike(car,trial,s.material,best,height,live?0:.06,.21)) continue;
                    if (!live) {
                        live=state.add(a.index,works::cycle(a,time),trial);
                        remaining=dt*(1-best.fraction);
                    } else if (live->body.sleeping) ++state.wakes;
                    live->body=trial;
                }
            }
        }
        if (live) light::integrate(live->body,s,remaining,params.terrain_contact.gravity,
                                  LightGround{world});
    }
    works::advance(rider.traffic.work,*responses_,actors_,rider,world,sweeps,time,dt,params.terrain_contact.gravity,cars);
    neighbours(state,s,actors_,responses_->objects,time,world);
    for (auto& object:state.slots) {
        auto& b=object.body;
        for (auto& sweep:sweeps) {
            const double range=sweep.radius+s.radius+std::sqrt(norm2(sweep.to-sweep.from));
            bool touch=sweep.collide && norm2(b.center-sweep.to)<range*range;
            if (touch || sweep.rider==&rider) light::project(b,s,sweep.to,sweep.radius,LightGround{world},touch);
        }
    }
    if (!rider.traffic.replaying)
        for (auto& track:responses_->objects)
            record(track,tick,state.find(track.id),actors_[track.id].schedule->duration());
    state.peak=std::max(state.peak,state.awake());
    if (free_) for (auto& g:free_->guests) if (g.before_hit) {
        g.rider.position=g.observed.position;
        if (!g.rider.traffic.impacts) g.rider.speed=g.observed.speed;
        g.before_hit.reset();
    }
}
} // namespace forzero
