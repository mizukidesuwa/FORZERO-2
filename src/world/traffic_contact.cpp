#include "sim/rider.hpp"
#include "sim/planar_contact.hpp"
#include "world/traffic_flow.hpp"
#include "world/traffic_near.hpp"
#include <span>

namespace forzero {

double traffic_elevation(WorldQuery& query, const TrafficPose& pose) {
    return query.road_elevation(pose.point.x, pose.point.z, pose.forward);
}

// src/data/traffic.js impact.mass and onlineContactRules.bodies
static double mass(const std::string& kind) {
    if (kind == "bike") return 1;
    if (kind == "shared") return 1.05;
    if (kind == "ebike") return 1.35;
    if (kind == "service") return 4;
    if (kind == "shuttle") return 7;
    if (kind == "bus") return 38;
    if (kind == "cab") return 14;
    return 13;
}

bool traffic_impact(Rider& r, const std::string& kind, double vx, double vz, double nx, double nz, bool supported) {
    auto& s = r.traffic;
    double fx = std::cos(r.heading), fz = std::sin(r.heading);
    double dx = vx - r.speed * fx - s.kick_x, dz = vz - r.speed * fz - s.kick_z;
    double closing = dx * nx + dz * nz;
    if (closing < .25) return false;
    double other = mass(kind), self = r.vehicle == VehicleId::Trail ? 1.6 : 1;
    double normal = closing * 1.12 * other / (self + other);
    double friction = clamp(dz * nx - dx * nz, -normal * .17, normal * .17);
    double ux = s.kick_x + normal * nx - friction * nz, uz = s.kick_z + normal * nz + friction * nx;
    double rolling = clamp(r.speed + (ux * fx + uz * fz), std::min(0., r.speed), std::max(r.speed, 15.));
    double x = ux - (rolling - r.speed) * fx, z = uz - (rolling - r.speed) * fz;
    r.speed = rolling;
    double factor = std::min(1., 9 / std::max(.001, std::hypot(x, z)));
    s.kick_x = x * factor;
    s.kick_z = z * factor;
    if (supported && normal >= 6.1) {
        r.lift_velocity = std::max(r.lift_velocity, std::min(4.2, 1.55 + (normal - 6.1) * .27));
        s.landing = true;
    }
    return true;
}

void advance_traffic_impact(Rider& rider, double& dx, double& dz, double dt, bool grounded) {
    auto& s = rider.traffic;
    if (!s.kick_x && !s.kick_z) return;
    dx += s.kick_x * dt;
    dz += s.kick_z * dt;
    double decay = std::exp(-(grounded ? 4.8 : .85) * dt);
    s.kick_x *= decay;
    s.kick_z *= decay;
    if (std::hypot(s.kick_x, s.kick_z) < .04) s.kick_x = s.kick_z = 0;
}

namespace {
struct Box {
    double x, z, fx, fz, ex, ez;
    Box(const TrafficActor& a, const TrafficPose& p, double radius)
        : x(p.point.x), z(p.point.z), fx(p.forward.x * a.direction), fz(p.forward.z * a.direction),
          ex(a.half_l + radius), ez(a.half_w + radius) {}
    double front(double px, double pz) const { return (px - x) * fx + (pz - z) * fz; }
    double side(double px, double pz) const { return -(px - x) * fz + (pz - z) * fx; }
    bool overlaps(double px, double pz) const { return std::abs(front(px, pz)) < ex && std::abs(side(px, pz)) < ez; }
    double gap(double px,double pz) const {
        return std::max(std::abs(front(px,pz))-ex,std::abs(side(px,pz))-ez);
    }
};

// Select one deepest contact, keeping the chassis centre for the impulse.
Vec2 rider_contact(const Rider& r,Box& box,const TrafficActor& actor,double road,
                   double x,double z) {
    Vec2 point{x,z};
    double best=box.gap(x,z),shrink=0;
    if (best>1.6 || std::abs(r.lean)<.01) return point;
    for (const auto& [offset,radius]:rider_sections(r)) {
        const double height=r.position.y+offset.y-road;
        if (height<-radius || (actor.height>0 && height>actor.height+radius)) continue;
        const double gap=box.gap(x+offset.x,z+offset.z)+r.traffic_radius()-radius;
        if (gap<best) {
            best=gap;
            shrink=r.traffic_radius()-radius;
            point={x+offset.x,z+offset.z};
        }
    }
    box.ex-=shrink; box.ez-=shrink;
    return point;
}

TrafficBody* find_body(TrafficContact& s, int id) {
    for (int j=0;j<s.active;++j) if (s.bodies[j].id==id) return &s.bodies[j];
    return nullptr;
}

TrafficPose displaced(TrafficPose p, const TrafficBody& b) {
    p.point.x+=b.offset.x;
    p.point.z+=b.offset.z;
    const auto f=p.forward;
    const double c=std::cos(b.yaw), s=std::sin(b.yaw);
    p.forward={c*f.x-s*f.z,f.y,s*f.x+c*f.z};
    return p;
}

bool room_to_return(const TrafficActor& car, const TrafficPose& current, const TrafficPose& next,
                    Rider& rider, const std::vector<TrafficActor>& fleet, double time, WorldQuery& world,
                    const FreeTraffic* local) {
    const Box old(car,current,0), box(car,next,0);
    auto closer = [&](double x,double z,double margin) {
        const double gap=box.gap(x,z);
        return gap<margin && gap<old.gap(x,z)-1e-8;
    };
    if (closer(rider.position.x,rider.position.z,rider.traffic_radius()+.05)) return false;
    if (local) for (auto& g:local->guests)
        if (closer(g.rider.position.x,g.rider.position.z,g.rider.traffic_radius()+.05)) return false;
    const double y=traffic_elevation(world,current);
    for (const auto& a:fleet) {
        if (&a==&car) continue;
        if (a.role==TrafficActor::Cone) {
            if (auto object=rider.traffic.objects.find(a.index)) {
                auto event=traffic_route_pose(a,time);
                if (!event || event->entering || event->opacity<a.collision_opacity) continue;
                const auto c=object->body.center;
                if (!object->hidden && closer(c.x,c.z,light::marker().radius) && std::abs(c.y-y)<2.2) return false;
                continue;
            }
        }
        auto p=traffic_route_pose(a,time,&next.point);
        if (!p || p->entering || p->opacity<a.collision_opacity) continue;
        if (auto b=find_body(rider.traffic,a.index)) *p=displaced(*p,*b);
        if (closer(p->point.x,p->point.z,std::hypot(a.half_l,a.half_w)) &&
            std::abs(traffic_elevation(world,*p)-y)<2.2) return false;
    }
    return true;
}

// Control forces act between impulses. Track a moving reference with bounded
// acceleration, not by replacing a struck vehicle's velocity with path speed.
bool integrate(TrafficBody& b, Rider& rider, const std::vector<TrafficActor>& fleet,
               double time, double dt, WorldQuery& world,const FreeTraffic* local) {
    const auto& a=fleet[b.id];
    auto p=traffic_route_pose(a,time), old=traffic_route_pose(a,time-dt);
    if (!p || !old || p->entering || p->opacity<=0) return false;
    const auto current=displaced(*old,b);
    // Return to the far-field model only outside both the visible and
    // decision ranges, for both the real pose and its route reference.
    auto far=[&](const TrafficPose& pose) {
        if (local) return !local->replica && local->nearest(pose.point,rider.position)>280*280;
        return std::hypot(pose.point.x-rider.position.x,pose.point.z-rider.position.z)>280;
    };
    if (far(current) && far(*p)) return false;
    const Vec2 base{(p->point.x-old->point.x)/dt,(p->point.z-old->point.z)/dt};
    const double turn=std::atan2(old->forward.x*p->forward.z-old->forward.z*p->forward.x,
                                 old->forward.x*p->forward.x+old->forward.z*p->forward.z)/dt;
    const double distance=std::hypot(b.offset.x,b.offset.z);
    const double settle=std::min(1.8,1.25/std::max(.001,distance));
    const bool parked=std::hypot(base.x,base.z)<.01;
    auto steer = [&](double gain) {
        auto next=b;
        const bool brake=time<b.brake_until && !parked;
        const double dx=brake?-b.velocity.x:base.x-b.velocity.x-gain*settle*b.offset.x;
        const double dz=brake?-b.velocity.z:base.z-b.velocity.z-gain*settle*b.offset.z;
        const double rate=std::min(1.,(parked || brake?7.:4.5)*dt/std::max(1e-9,std::hypot(dx,dz)));
        next.velocity.x+=dx*rate;
        next.velocity.z+=dz*rate;
        next.spin+=clamp(turn-gain*clamp(b.yaw*2.4,-1.,1.)-b.spin,-14*dt,14*dt);
        next.offset.x+=(next.velocity.x-base.x)*dt;
        next.offset.z+=(next.velocity.z-base.z)*dt;
        next.yaw=wrap_angle(b.yaw+(next.spin-turn)*dt);
        return next;
    };
    auto next=steer(1);
    const auto reference=displaced(*p,b);
    if ((distance>1e-6 || std::abs(b.yaw)>1e-6) &&
        !room_to_return(a,reference,displaced(*p,next),rider,fleet,time,world,local))
        next=steer(0);
    const auto candidate=displaced(*p,next);
    const Box box(a,candidate,0);
    bool clear=true;
    for (double f:{-box.ex,box.ex}) for (double s:{-box.ez,box.ez}) {
        const double x=box.x+box.fx*f-box.fz*s,z=box.z+box.fz*f+box.fx*s;
        if (!world.safe_to_ride(x,z,false,false)) clear=false;
    }
    if (!clear) {
        // Stop at the last legal pose. A later step can steer away.
        next.offset={current.point.x-p->point.x,current.point.z-p->point.z};
        next.yaw=wrap_angle(b.yaw-turn*dt);
        next.velocity={};
        next.spin=0;
    }
    b=next;
    return time<std::max(b.last_contact,b.last_reaction)+.8 || std::hypot(b.offset.x,b.offset.z)>.0001 ||
           std::abs(b.yaw)>.0001 || std::hypot(b.velocity.x-base.x,b.velocity.z-base.z)>.01 ||
           std::abs(b.spin-turn)>.01;
}

void collide(Rider& rider, TrafficBody& state, const Box& box, const TrafficActor& a,
             double x, double z, Vec2 section, Vec2 n, double push, double time, const SimParams& params) {
    auto& s=rider.traffic;
    const double c=std::cos(rider.heading), h=std::sin(rider.heading);
    const double kg=params.chassis_for(rider.vehicle).mass;
    const double other=mass(a.kind)*params.chassis_for(VehicleId::Bike).mass;
    const double radius=rider.traffic_radius();
    contact::Body bike{{x,z},{c*rider.speed-h*rider.lateral_speed,h*rider.speed+c*rider.lateral_speed},
                       rider.yaw_rate,kg,contact::Body::rectangle(kg,1.02,radius)};
    contact::Body car{{box.x,box.z},state.velocity,state.spin,other,
                      contact::Body::rectangle(other,a.half_l,a.half_w)};
    const double u=clamp(box.front(section.x,section.z),-a.half_l,a.half_l);
    const double v=clamp(box.side(section.x,section.z),-a.half_w,a.half_w);
    const Vec2 point{box.x+box.fx*u-box.fz*v,box.z+box.fz*u+box.fx*v};
    const bool fresh=time-state.last_contact>.78;
    // First test a sticking tyre contact. The ground can balance only a
    // bounded linear and angular impulse in one step. If the brake slips,
    // discard the trial and solve once with both finite masses.
    const double dt=params.clock.physics_step;
    auto solve_pair=[&] {
        if (std::hypot(car.velocity.x,car.velocity.z)<1e-8 && std::abs(car.spin)<1e-8) {
            auto trial=bike, held=car;
            held.mass=held.inertia=INFINITY;
            const auto reaction=contact::solve(trial,held,point,n,0,.17);
            const double jx=n.x*reaction.normal-n.z*reaction.tangent;
            const double jz=n.z*reaction.normal+n.x*reaction.tangent;
            const double torque=(point.x-box.x)*jz-(point.z-box.z)*jx;
            if (std::hypot(jx,jz)<=7*other*dt && std::abs(torque)<=14*car.inertia*dt) {
                bike=trial;
                return reaction;
            }
        }
        return contact::solve(bike,car,point,n,fresh?.08:0,.17);
    };
    const auto j=solve_pair();
    s.constraint={state.id,n,j.approach,j.normal,j.tangent,push};
    s.drive_blocked=c*n.x+h*n.z<0;
    ++s.contacts;
    if (fresh && j.approach>=.25) ++s.impacts;
    state.last_contact=time;
    state.velocity=car.velocity;
    state.spin=car.spin;
    rider.speed=c*bike.velocity.x+h*bike.velocity.z;
    rider.lateral_speed=c*bike.velocity.z-h*bike.velocity.x;
    rider.yaw_rate=bike.spin;
    if (fresh && std::min(j.approach,j.normal/kg)>params.traction.collision_speed) recover_impact(rider,.25,params);
}
} // namespace

double NearTraffic::Car::elevation(WorldQuery& world) {
    if (!std::isfinite(ground)) {
        TrafficPose p{{center.x,kRoadY,center.z},{forward.x,0,forward.z}};
        ground=traffic_elevation(world,p)+kRoadY;
    }
    return ground;
}

contact::SweepBox NearTraffic::Car::box() const {
    return {center,forward,travel,actor->half_l,actor->half_w};
}

void NearTraffic::add(const TrafficActor& a,const TrafficPose& p,TrafficBody* live) {
    if (count==int(std::size(cars))) { ++state.saturated; return; }
    const double len=std::sqrt(p.forward.x*p.forward.x+p.forward.z*p.forward.z);
    if (len<1e-8) return;
    const Vec2 f{p.forward.x/len,p.forward.z/len};
    const double margin=live?dt*(std::abs(live->velocity.x)+std::abs(live->velocity.z)):dt*(2*a.speed+2);
    const double x=p.point.x,z=p.point.z;
    const double dx=a.half_l*std::abs(f.x)+a.half_w*std::abs(f.z)+margin;
    const double dz=a.half_l*std::abs(f.z)+a.half_w*std::abs(f.x)+margin;
    auto& car=cars[count++];
    car={&a,live,{x,z},f,{},x-dx,x+dx,z-dz,z+dz,INFINITY};
    // Freeze travel before any impulse. Later pairs read the updated
    // velocity but cannot retroactively sweep it across the last tick.
    auto v=live?live->velocity:mobile(car).velocity;
    car.travel={v.x*dt,v.z*dt};
}

contact::Body NearTraffic::mobile(Car& c) {
    const auto& a=*c.actor;
    const double kg=unit_mass*mass(a.kind);
    contact::Body b{c.center,{},0,kg,contact::Body::rectangle(kg,a.half_l,a.half_w)};
    if (c.live) {
        b.velocity=c.live->velocity;
        b.spin=c.live->spin;
    } else if (auto p=traffic_route_pose(a,time-dt)) {
        double dx=c.center.x-p->point.x,dz=c.center.z-p->point.z;
        // A schedule wrap is not physical travel across the map.
        if (dx*dx+dz*dz<4) {
            b.velocity={dx/dt,dz/dt};
            b.spin=std::atan2(p->forward.x*c.forward.z-p->forward.z*c.forward.x,
                              p->forward.x*c.forward.x+p->forward.z*c.forward.z)/dt;
        }
    }
    return b;
}

bool NearTraffic::available(int needed) {
    if (state.active+needed<=int(state.bodies.size())) return true;
    ++state.saturated;
    return false;
}

void NearTraffic::commit(Car& c,const contact::Body& b,Vec2 correction) {
    if (!c.live) {
        c.live=&state.bodies[state.active++];
        *c.live={};
        c.live->id=c.actor->index;
        state.peak=std::max(state.peak,state.active);
    }
    c.live->velocity=b.velocity;
    c.live->spin=b.spin;
    c.live->last_reaction=time;
    c.center.x+=correction.x;
    c.center.z+=correction.z;
    c.live->offset.x+=correction.x;
    c.live->offset.z+=correction.z;
}

void NearTraffic::resolve() {
    if (count<2) return;
    // Sort indices, keeping stable actor order for solving and for objects.
    int order[48];
    for (int i=0;i<count;++i) {
        int j=i;
        while (j && cars[order[j-1]].left>cars[i].left) {
            order[j]=order[j-1];
            --j;
        }
        order[j]=i;
    }
    struct Pair {int a,b;};
    Pair pairs[64];
    int n=0;
    for (int i=0;i<count;++i) {
        auto& a=cars[order[i]];
        for (int j=i+1;j<count;++j) {
            auto& b=cars[order[j]];
            // Brief look-ahead for a vehicle approaching displaced traffic.
            // Free riding has no RaceFlow clock to change; brake locally.
            const double extra=state.active?4.:0.;
            if (b.left>a.right+extra) break;
            const double gap=std::max({b.left-a.right,b.top-a.bottom,a.top-b.bottom});
            if (gap>extra || (gap>0 && !a.live && !b.live)) continue;
            if (std::abs(a.elevation(world)-b.elevation(world))>2.2) continue;
            if (n==int(std::size(pairs))) { ++state.saturated; break; }
            pairs[n++]={std::min(order[i],order[j]),std::max(order[i],order[j])};
        }
    }
    state.pair_peak=std::max(state.pair_peak,n);
    if (!n) return;
    std::sort(pairs,pairs+n,[](auto x,auto y){return x.a==y.a?x.b<y.b:x.a<y.a;});
    for (auto [i,j]:std::span(pairs,n)) {
        auto& a=cars[i];
        auto& b=cars[j];
        auto first=mobile(a),second=mobile(b);
        auto x=a.box(),y=b.box();
        contact::Patch hit;
        if (!contact::sweep(x,y,hit)) {
            if (!a.live && !b.live) continue;
            auto brake=[&](Car& car,const contact::Body& body,const contact::Body& lead,
                           contact::SweepBox self,contact::SweepBox other) {
                self.forward.x*=car.actor->direction;
                self.forward.z*=car.actor->direction;
                const double v=contact::SweepBox::dot(body.velocity,self.forward);
                const Vec2 d{lead.center.x-body.center.x,lead.center.z-body.center.z};
                const double ahead=contact::SweepBox::dot(d,self.forward);
                const double closing=v-contact::SweepBox::dot(lead.velocity,self.forward);
                const bool waiting=car.live && car.live->brake_until>time && std::abs(closing)<.15;
                if ((!waiting && (v<.1 || closing<=0)) || ahead<=0 ||
                    ahead-self.length-other.radius(self.forward)>.25+closing*.55 ||
                    std::abs(contact::SweepBox::dot(d,self.side()))>self.width+other.radius(self.side())+.08) return;
                if (!car.live && available(1)) commit(car,body,{});
                if (car.live) car.live->brake_until=time+.12;
            };
            brake(a,first,second,x,y);
            brake(b,second,first,y,x);
            continue;
        }
        const int ai=a.live?int(a.live-state.bodies.data()):-1;
        const int bi=b.live?int(b.live-state.bodies.data()):-1;
        bool fresh=ai<0 || bi<0 || !a.live->cooldown[bi];
        auto impulse=contact::solve(first,second,hit.point,hit.normal,fresh?.08:0,.17);
        if (impulse.normal<=1e-8 && ((!a.live && !b.live) || hit.depth<1e-5)) continue;
        if (!available(int(!a.live)+int(!b.live))) continue;
        // Project by inverse mass, with no energy bias. Limit correction of
        // an already overlapping spawn; retain full swept stopping distance.
        const double push=hit.fraction>0?hit.depth:std::min(.08,hit.depth);
        const double d=push/(first.mass+second.mass);
        const Vec2 u{hit.normal.x*d,hit.normal.z*d};
        commit(a,first,{u.x*second.mass,u.z*second.mass});
        commit(b,second,{-u.x*first.mass,-u.z*first.mass});
        a.live->cooldown[b.live-state.bodies.data()]=b.live->cooldown[a.live-state.bodies.data()]=94;
        if (impulse.normal>1e-8) {
            ++state.exchanges;
            // Braking is an external force on later steps. Never clip one
            // participant's share of the impulse to hold a parked vehicle.
            auto hold=[&](Car& car,double sign) {
                if (sign*contact::SweepBox::dot(car.forward,hit.normal)*car.actor->direction<-.6)
                    car.live->brake_until=time+.15;
            };
            hold(a,1);
            hold(b,-1);
        }
    }
}

bool NearTraffic::test(Car& car,const rigid::Body& body,Vec3 half,contact::Patch& hit,double& height) {
    auto p=body.center;
    const auto& f=body.frame;
    const double r=half.x+half.y+half.z;
    if (p.x+r+std::abs(body.velocity.x)*dt<car.left || p.x-r-std::abs(body.velocity.x)*dt>car.right ||
        p.z+r+std::abs(body.velocity.z)*dt<car.top || p.z-r-std::abs(body.velocity.z)*dt>car.bottom) return false;
    const double y=car.elevation(world);
    auto extent=[&](Vec3 n) {
        auto v=f.local(n);
        return half.x*std::abs(v.x)+half.y*std::abs(v.y)+half.z*std::abs(v.z);
    };
    const double dy=extent({0,1,0});
    if (p.y+dy<y-.04 || p.y-dy>y+(car.actor->height>0?car.actor->height:1.5)) return false;
    height=clamp(p.y,y,y+1.);
    Vec3 axis=std::abs(f.x.y)<.95?f.x:f.z;
    axis.y=0;
    axis=rigid::unit(axis);
    const Vec2 travel{body.velocity.x*dt,body.velocity.z*dt};
    contact::SweepBox piece{{p.x+travel.x,p.z+travel.z},{axis.x,axis.z},travel,
                            extent(axis),extent({-axis.z,0,axis.x})};
    return contact::sweep(car.box(),piece,hit);
}

bool NearTraffic::strike(Car& car,rigid::Body& body,const rigid::Material& material,const contact::Patch& hit,
                         double height,double bounce,double friction) {
    auto vehicle=mobile(car);
    auto trial=body;
    const auto j=rigid::strike(vehicle,trial,material,{hit.point.x,height,hit.point.z},hit.normal,bounce,friction);
    if (j.normal<1e-8 || !available(!car.live)) return false;
    // Remove only the penetration left after the object's upcoming
    // drift. The terrain pass still runs exactly once in the owning loop.
    const auto n=hit.normal;
    const double drift=((trial.velocity.x-body.velocity.x)*n.x+(trial.velocity.z-body.velocity.z)*n.z)
                       *dt*(1-hit.fraction);
    // A rotating part squeezed against another obstacle can repeatedly
    // change support face. Limit positional repair to 5 cm per step.
    const double depth=clamp(hit.depth+drift,0.,.05);
    const double shift=depth/(material.mass+vehicle.mass);
    commit(car,vehicle,{n.x*shift*material.mass,n.z*shift*material.mass});
    trial.center.x-=n.x*shift*vehicle.mass;
    trial.center.z-=n.z*shift*vehicle.mass;
    body=trial;
    ++state.object_hits;
    return true;
}

void TrafficSystem::resolve(Rider& rider, double& x, double& z, double time, WorldQuery& query,
                            const SimParams& params, const std::function<bool(double, double)>& may_ride) const {
    auto& s = rider.traffic;
    const auto previous = rider.position;
    s.bind(generation_);
    if (actors_.empty()) return;
    const double radius = rider.traffic_radius(), now = time * 1000;
    bool blocked = false;
    const Vec3 target{x, previous.y, z};
    NearTraffic local{s,query,time,params.clock.physics_step,params.chassis_for(VehicleId::Bike).mass};
    std::span<FreeTraffic::Guest> guests;
    if (free_) guests=free_->guests;
    auto& region=s.region;
    if (responses_) {
        for (int j=0;j<s.active;) {
            if (integrate(s.bodies[j],rider,actors_,time,params.clock.physics_step,query,free_.get())) ++j;
            else {
                s.bodies[j]=s.bodies[--s.active];
                for (int k=0;k<s.active;++k) {
                    auto& cd=s.bodies[k].cooldown;
                    cd.at(j)=cd.at(s.active);
                    cd.at(s.active)=0;
                }
                region.since=-INFINITY;
                ++s.retired;
            }
        }
        for (int i=0;i<s.active;++i)
            for (auto& t:s.bodies[i].cooldown) if (t) --t;
        for (auto& g:guests) {
            auto& cache=g.rider.traffic.region;
            auto p=g.rider.position;
            if (cache.since!=region.since || std::abs(p.x-cache.center.x)>4 || std::abs(p.z-cache.center.z)>4)
                region.since=-INFINITY;
        }
        if (time<region.since || time-region.since>=.1-1e-9 ||
            std::abs(x-region.center.x)>4 || std::abs(z-region.center.z)>4) {
            region.since=time;
            region.center={x,z};
            for (auto& g:guests) {
                g.rider.traffic.region.since=time;
                g.rider.traffic.region.center={g.rider.position.x,g.rider.position.z};
            }
            region.size=0;
            region.overflow=false;
            for (const auto& a:actors_) {
                if (a.role==TrafficActor::Cone) continue;
                if (!a.path->bounds.empty() && !find_body(s,a.index)) {
                    double d=traffic_distance(a,time);
                    if (d>=a.path->length) {
                        // With no entrance grace a loop may reappear inside
                        // the cache interval. Keep it eligible for sampling.
                        if (a.grace && a.fade>0) continue;
                    } else {
                        auto& b=a.path->bounds[std::size_t(d/TrafficPath::block)];
                        const double extra=a.motion ? std::abs(a.motion->shift(time)) : 0;
                        const double guard=38+std::abs(a.offset)+std::abs(a.shift)+a.speed*.2+extra;
                        auto close=[&](Vec3 q) {
                            return q.x>=b.left-guard && q.x<=b.right+guard && q.z>=b.top-guard && q.z<=b.bottom+guard;
                        };
                        if (!close(target) && std::none_of(guests.begin(),guests.end(),
                            [&](auto& g){return close(g.rider.position);})) continue;
                    }
                }
                if (region.size==int(region.ids.size())) { region.overflow=true; break; }
                region.ids[region.size++]=a.index;
            }
        }
    }
    const bool filtered=responses_ && !region.overflow;
    const int count=filtered?region.size:int(actors_.size());
    bool contacted=false;
    std::array<bool,3> touched{};
    for (int k=0;k<count;++k) {
        const int i=filtered?region.ids[k]:k;
        const auto& a = actors_[i];
        if (a.role==TrafficActor::Cone) continue;
        auto live=find_body(s,int(i));
        auto p = traffic_route_pose(a,time,responses_ ? nullptr : &target);
        if (live && p) *p=displaced(*p,*live);
        if (!p || p->entering || p->opacity < a.collision_opacity) continue;
        const double range=std::max(std::abs(p->point.x-target.x),std::abs(p->point.z-target.z));
        if (responses_) {
            auto close=[&](Vec3 q) {return std::max(std::abs(p->point.x-q.x),std::abs(p->point.z-q.z))<=32;};
            if (range>32 && std::none_of(guests.begin(),guests.end(),[&](auto& g){return close(g.rider.position);})) continue;
            local.add(a,*p,live);
            // Solve one vehicle contact per rider against the same live body.
            // Only the local rider receives pose correction on this machine.
            auto touch=[&](Rider& r,double tx,double tz) {
                Box b(a,*p,r.traffic_radius());
                const double length=std::hypot(b.fx,b.fz);
                if (length<1e-8) return false;
                b.fx/=length;
                b.fz/=length;
                // Keep a foot down across sub-centimetre gaps from rocking on
                // the brakes. This does not enable an impulse across the gap.
                if (live && time-live->last_contact<.1 && b.gap(tx,tz)<.01 && r.pivot_time>0)
                    r.traffic.drive_blocked=true;
                if (b.gap(tx,tz)>1.6) return false;
                const double road=traffic_elevation(query,*p);
                const auto point=rider_contact(r,b,a,road,tx,tz);
                if (!b.overlaps(point.x,point.z) || std::abs(road-r.position.y)>2.2) return false;
                const double lf=b.front(point.x,point.z),lr=b.side(point.x,point.z),pen_f=b.ex-std::abs(lf),pen_r=b.ez-std::abs(lr);
                const bool side=pen_r<=pen_f;
                const double sign=(side?lr:lf)>=0 ? 1 : -1;
                const double nx=sign*(side?-b.fz:b.fx),nz=sign*(side?b.fx:b.fz);
                if (!live && local.available(1)) {
                    live=&s.bodies[s.active++];
                    *live={};
                    live->id=int(i);
                    const double dt=params.clock.physics_step;
                    if (auto before=traffic_route_pose(a,time-dt)) {
                        live->velocity={(p->point.x-before->point.x)/dt,(p->point.z-before->point.z)/dt};
                        live->spin=std::atan2(before->forward.x*p->forward.z-before->forward.z*p->forward.x,
                                              before->forward.x*p->forward.x+before->forward.z*p->forward.z)/dt;
                    }
                    s.peak=std::max(s.peak,s.active);
                    if (local.count && local.cars[local.count-1].actor==&a) local.cars[local.count-1].live=live;
                }
                const double push=std::min(pen_f,pen_r)+1e-9;
                if (live) collide(r,*live,b,a,tx,tz,point,{nx,nz},push,time,params);
                if (&r!=&rider) return true;
                if (may_ride(x+nx*push,z+nz*push)) {
                    x+=nx*push;
                    z+=nz*push;
                } else {
                    x=previous.x;
                    z=previous.z;
                }
                return true;
            };
            if (!contacted && range<=10) contacted=touch(rider,x,z);
            for (std::size_t j=0;j<guests.size();++j) if (!touched[j]) {
                auto& guest=guests[j];
                auto& r=guest.rider;
                if (!live && guest.before_hit && close(r.position)) {
                    // A packet can span the whole impact. The remote counter
                    // only requests a check; a real overlap with a recent
                    // route pose is still required. Move the contact point
                    // into today's vehicle frame, never rewind the solver.
                    auto& in=*guest.before_hit;
                    const double prior=r.speed;
                    r.speed=in.speed;
                    const double travel=r.speed*params.clock.physics_step;
                    const double tx=r.position.x+travel*std::cos(in.heading);
                    const double tz=r.position.z+travel*std::sin(in.heading);
                    for (int k=0;k<=16 && !touched[j];++k) {
                        auto old=traffic_route_pose(a,time-k*params.clock.physics_step);
                        if (!old || old->entering || old->opacity<a.collision_opacity) break;
                        if (std::hypot(p->point.x-old->point.x,p->point.z-old->point.z)>5) break;
                        touched[j]=touch(r,tx+p->point.x-old->point.x,tz+p->point.z-old->point.z);
                    }
                    if (touched[j]) { guest.before_hit.reset(); continue; }
                    r.speed=prior;
                }
                const double travel=r.speed*params.clock.physics_step;
                touched[j]=touch(r,r.position.x+travel*std::cos(r.heading),r.position.z+travel*std::sin(r.heading));
            }
            continue;
        }
        if (range>10) continue;
        Box b(a,*p,radius);
        if (b.gap(x,z)>1.6) continue;
        const double road=traffic_elevation(query,*p);
        const auto point=rider_contact(rider,b,a,road,x,z);
        if (!b.overlaps(point.x,point.z) || std::abs(road-previous.y)>2.2) continue;
        double lf = b.front(point.x,point.z), lr = b.side(point.x,point.z), pen_f = b.ex - std::abs(lf), pen_r = b.ez - std::abs(lr);
        bool side = pen_r <= pen_f;
        double sign = (side ? lr : lf) >= 0 ? 1 : -1;
        double nx = sign * (side ? -b.fz : b.fx), nz = sign * (side ? b.fx : b.fz);
        // Separate inbound riders only to the surface. Reapplying a 6 cm
        // impact offset every step made a stationary contact oscillate.
        const double hx=std::cos(rider.heading), hz=std::sin(rider.heading);
        const bool inward=rider.speed*(nx*hx+nz*hz)<0;
        double push = std::min(pen_f, pen_r) + (inward?1e-9:.06);
        double px = x + nx * push, pz = z + nz * push;
        if (lf > 0 && !side && a.speed > 0) {
            if (s.bumper != int(i) || now - s.last > 220 || now < s.last) {
                s.bumper = int(i);
                s.since = now;
                s.side = lr < 0 ? -1 : 1;
            } else if (now - s.since >= 1700) {
                for (int attempt = 0; attempt < 2; attempt++) {
                    double sx = px - b.fz * s.side * .046, sz = pz + b.fx * s.side * .046;
                    if (may_ride(sx, sz)) {
                        px = sx;
                        pz = sz;
                        break;
                    }
                    if (!attempt) s.side = -s.side;
                }
            }
            s.last = now;
        }
        if (may_ride(px, pz) && !b.overlaps(point.x+px-x,point.z+pz-z)) {
            x = px;
            z = pz;
        } else {
            blocked = true;
            if (may_ride(previous.x, previous.z)) {
                x = previous.x;
                z = previous.z;
            }
        }
        if (s.vehicle_until.size() != actors_.size()) s.vehicle_until.assign(actors_.size(), -INFINITY);
        if (now < s.vehicle_until[i]) {
            s.vehicle_until[i] = now + 780;
        } else if (now >= s.global_until) {
            double speed = a.speed;
            if (a.motion) speed = traffic_speed(a, time);
            else if (a.schedule) {
                double before = traffic_distance(a, time - .015), after = traffic_distance(a, time + .015);
                if (std::isfinite(before) && std::isfinite(after)) speed = std::abs(after - before) / .03;
            }
            auto deck = query.flyover_at(x, z);
            bool room = !deck || (rider.has_terrain_contact && rider.terrain_contact.over_deck) ||
                        *deck - previous.y > 1.9 + 4.2 * 4.2 / (2 * params.terrain_contact.gravity);
            bool launch = !blocked && room && (!rider.has_terrain_contact || rider.terrain_contact.grounded_support);
            const double approach=(b.fx*speed-std::cos(rider.heading)*rider.speed)*nx+
                                  (b.fz*speed-std::sin(rider.heading)*rider.speed)*nz;
            if (traffic_impact(rider, a.kind, b.fx * speed, b.fz * speed, nx, nz, launch)) {
                if (approach>params.traction.collision_speed) recover_impact(rider,.25,params);
                s.global_until = now + (rider.lift_velocity > 0 ? 1100 : 160);
                s.vehicle_until[i] = now + 780;
                ++s.impacts;
            }
        }
        break;
    }
    if (responses_) {
        local.resolve();
        step_objects(rider,x,z,time,query,params,true,&local);
        responses_->record(time,s);
    }
    if (!blocked) {
        s.blocked_since = -1;
        return;
    }
    if (std::hypot(x - previous.x, z - previous.z) >= .04) return;
    if (s.blocked_since < 0) s.blocked_since = now;
    if (now - s.blocked_since < 960) return;
    // The native query exposes indexed centreline segments. Recover only to a
    // traversable point free of every vehicle, including fading ones.
    double best = INFINITY, px = x, pz = z, heading = rider.heading;
    for (auto road : query.nearby_roads(x, z, 10)) {
        double dx = road.end_x - road.x, dz = road.end_z - road.z;
        double t = clamp(((x - road.x) * dx + (z - road.z) * dz) / std::max(1e-8, dx * dx + dz * dz), 0, 1);
        double tx = road.x + t * dx, tz = road.z + t * dz, d = std::hypot(tx - x, tz - z);
        if (d < best) {
            best = d;
            px = tx;
            pz = tz;
            heading = std::atan2(dz, dx);
        }
    }
    if (!std::isfinite(best) || !may_ride(px, pz)) return;
    for (auto& a : actors_) {
        auto p = traffic_position(a, time);
        if (p && Box(a, *p, radius).overlaps(px, pz)) return;
    }
    x = px;
    z = pz;
    rider.heading = heading;
    rider.speed = 0;
    clear_motion(rider, params);
    s.kick_x = s.kick_z = 0;
    s.blocked_since = -1;
    s.global_until = now + 160;
}

} // namespace forzero
