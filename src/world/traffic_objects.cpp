#include "world/light_ground.hpp"
#include "world/traffic_flow.hpp"
#include "sim/rider.hpp"
#include "world/work_barrier.hpp"
#include "world/traffic_near.hpp"

namespace forzero {
namespace {
using namespace rigid;

int cycle_at(const TrafficActor& a,double time) {
    return int(std::floor((time+a.start)/a.schedule->period));
}

void record(TrafficResponses::Track& track,int tick,const light::Instance* object,double duration) {
    auto& history=track.poses;
    while (!history.empty() && history.back().tick>=tick) history.pop_back();
    // A 19 s event plus the rewind window fits inside one period. Release
    // whole tracks outside the window instead of allocating on each tick.
    if ((history.empty() && !object && history.capacity()) ||
        (!history.empty() && history.back().tick<tick-32*TrafficResponses::hz))
        std::vector<TrafficResponses::Pose>().swap(history);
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
            if (light::pair(a,shape,b,shape) && state.add(track.id,cycle_at(actor,time),b))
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
        if (it!=history.begin() && (--it)->cycle==cycle_at(a,time)) return &*it;
        break;
    }
    return nullptr;
}

void TrafficSystem::step_objects(Rider& rider,double x,double z,double time,WorldQuery& world,
                                 const SimParams& params,bool collide,NearTraffic* cars) const {
    using namespace rigid;
    rider.traffic.bind(generation_);
    if (!responses_ || responses_->objects.empty()) return;
    auto& state=rider.traffic.objects;
    const auto& s=light::marker();
    const double dt=params.clock.physics_step;
    const int tick=int(std::lround(time*TrafficResponses::hz));
    auto expired=[&](const light::Instance& i){
        const auto& a=actors_[i.id];
        return i.cycle!=cycle_at(a,time) || !std::isfinite(traffic_distance(a,time));
    };
    state.retire(expired);
    const double c=std::cos(rider.heading),h=std::sin(rider.heading);
    const double kg=params.chassis_for(rider.vehicle).mass, radius=rider.traffic_radius();
    // Rounded leading envelope and narrower low tyre contact. Select the
    // earliest feature; both volumes refer to one chassis, never two hits.
    const auto from=rider.position+Vec3{c*.5,radius+.20,h*.5};
    const Vec3 to{x+c*.5,from.y,z+h*.5};
    const Vec3 low{0,-.4,0};
    const double range=radius+s.radius+std::sqrt(norm2(to-from));
    for (auto& track:responses_->objects) {
        const auto& a=actors_[track.id];
        auto live=state.find(track.id);
        double remaining=dt;
        auto step=[&] {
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
                    live=state.add(a.index,cycle_at(a,time),body);
                    if (live) live->hidden=true;
                }
                return;
            }
            light::Hit hit,tyre;
            const auto relative=to-body.velocity*dt;
            bool front=light::sweep(s,body,from,relative,radius,hit);
            if (light::sweep(s,body,from+low,relative+low,radius-.20,tyre) && (!front || tyre.fraction<hit.fraction))
                hit=tyre;
            else if (!front) return;
            const auto center=rider.position+(relative-from)*hit.fraction;
            contact::Body bike{{center.x,center.z},
                {c*rider.speed-h*rider.lateral_speed,h*rider.speed+c*rider.lateral_speed},
                rider.yaw_rate,kg,contact::Body::rectangle(kg,1.02,radius)};
            const bool fresh=!live || time-live->last>.2;
            const auto j=strike(bike,body,s.material,hit.point,hit.normal,fresh?.06:0,.21,hit.rise);
            if (j.normal<1e-8) return;
            if (!live) {
                live=state.add(a.index,cycle_at(a,time),body);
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
        step();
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
                        live=state.add(a.index,cycle_at(a,time),trial);
                        remaining=dt*(1-best.fraction);
                    } else if (live->body.sleeping) ++state.wakes;
                    live->body=trial;
                }
            }
        }
        if (live) light::integrate(live->body,s,remaining,params.terrain_contact.gravity,
                                  LightGround{world});
    }
    works::advance(rider.traffic.work,*responses_,actors_,rider,world,from,to,time,dt,params.terrain_contact.gravity,kg,collide,cars);
    neighbours(state,s,actors_,responses_->objects,time,world);
    for (auto& object:state.slots) {
        auto& b=object.body;
        light::project(b,s,to,radius,LightGround{world},collide && norm2(b.center-to)<range*range);
    }
    if (!rider.traffic.replaying)
        for (auto& track:responses_->objects)
            record(track,tick,state.find(track.id),actors_[track.id].schedule->duration());
    state.peak=std::max(state.peak,state.awake());
}
} // namespace forzero
