#include "world/traffic_flow.hpp"
#include "sim/rider.hpp"
#include "world/work_barrier.hpp"

#include <iomanip>
#include <sstream>

namespace forzero {
namespace {
constexpr int hz = TrafficMotion::hz;
constexpr int first_tick = -3*hz;
// Keep absolute phases exact with integer arithmetic. After a very long run
// compact the in-memory history to a rolling window for roadside playback.
constexpr std::size_t max_changes = 40000;
constexpr int max_tick = 7*24*3600*hz;

double path_speed(const TrafficActor& a, double local) {
    if (!a.schedule) return a.speed;
    const auto& s = *a.schedule;
    double t = std::fmod(a.start + a.direction*local,s.period);
    if (t < 0) t += s.period;
    if (t >= s.duration()) return 0;
    auto b = std::upper_bound(s.rows.begin()+1,s.rows.end(),t,
                              [](double v,const auto& r){return v < r.time;});
    const auto& prev = *(b-1);
    return (b->distance-prev.distance)/(b->time-prev.time);
}
} // namespace

double TrafficMotion::global(double local_time) const {
    // Invert at the point the timetable crossed this departure, not now.
    const double phase=local_time*hz*100;
    auto k=std::lower_bound(changes.begin(),changes.end(),phase,
                            [](const Key& key,double value){return key.phase<value;});
    if (k==changes.begin()) return local_time*100/cruise;
    --k;
    return (k->tick+(phase-k->phase)/std::max(1,k->rate))/hz;
}

double TrafficMotion::shift(double time) const {
    const double tick=time*hz;
    if (steering.empty() || tick<steering.front().tick) return 0;
    auto k=std::upper_bound(steering.begin(),steering.end(),tick,
                            [](double v,const Steering& s){return v<s.tick;});
    --k;
    return mix(k->from,k->to,std::min(1.,tick-k->tick));
}

void TrafficMotion::steer(int tick,double target) {
    const double from=steering.empty()?0:steering.back().to;
    if (from==target && (steering.empty()?wait_until<tick:wait_until==steering.back().until)) return;
    steering.push_back({tick,wait_until,from,target,wait_at});
    if (steering.size()>256) steering.erase(steering.begin(),steering.begin()+64);
}

void TrafficMotion::truncate(int tick) {
    while (!rider_ahead.empty() && rider_ahead.back().first>=tick) rider_ahead.pop_back();
    if (!rider_ahead.empty()) rider_ahead.back().last=std::min(rider_ahead.back().last,tick-1);
    while (!changes.empty() && changes.back().tick>=tick) changes.pop_back();
    while (!steering.empty() && steering.back().tick>=tick) steering.pop_back();
    wait_until=steering.empty()?std::numeric_limits<int>::min():steering.back().until;
    wait_at=steering.empty()?0:steering.back().stop;
    waiting_for=-2;
    reason="cruise";
}

double TrafficMotion::local(double time) const {
    double tick = time*hz;
    if (changes.empty() || tick < changes.front().tick) return time*cruise*.01;
    auto it = changes.end();
    if (tick < changes.back().tick)
        it = std::upper_bound(changes.begin(),it,tick,[](double v,const Key& k){return v < k.tick;});
    const auto& k = *(it-1);
    return (k.phase + (tick-k.tick)*k.rate) / (100.*hz);
}

void TrafficMotion::change(int tick, int next) {
    int phase = tick*cruise;
    if (!changes.empty()) {
        const auto& k = changes.back();
        phase = k.phase + (tick-k.tick)*k.rate;
    }
    changes.push_back({tick,phase,next});
}

double traffic_speed(const TrafficActor& a, double time) {
    if (a.responses) if (auto sample=a.responses->at(a.index,time))
        return std::hypot(sample->vx,sample->vz);
    if (!a.motion) return path_speed(a,time);
    double local = a.motion->local(time);
    return path_speed(a,local) * ((a.motion->local(time+.001)-local)*1000);
}

namespace {
using Agent = RaceFlow::Agent;

// All drivers read the same snapshot. Yield to an occupied lane first,
// then to through traffic. Break ties by arrival time and stable fleet order.
void observe(Agent& me, const TrafficActor& car, const Agent& other, const TrafficActor& vehicle, int tick) {
    const auto& p = me.pose.point;
    const auto& q = other.pose.point;
    double x = q.x-p.x, z = q.z-p.z;
    double front = x*me.fx + z*me.fz, side = z*me.fx - x*me.fz;
    double dot = me.fx*other.fx + me.fz*other.fz;
    double cross = me.fx*other.fz - me.fz*other.fx;
    double length = vehicle.half_l;
    double width = vehicle.half_w;
    double span = car.half_w + width + .35;
    const double gap = front-car.half_l-length;
    const double headway = car.motion->headway;
    auto limit = [&](double value, const char* reason) {
        if (value>=me.limit) return;
        me.limit=value;
        car.motion->reason=reason;
        car.motion->waiting_for=int(other.id);
    };
    // Before leaving the kerb, check the space *after* pulling out. Keep
    // room for a passing bicycle if opposing traffic will arrive during the
    // manoeuvre. Once rolling into the lane, avoid stopping diagonally.
    if (car.role==TrafficActor::Depart && me.progress>=0 && me.progress<1 &&
        dot<-.86 && front>0 && other.speed>.4) {
        double merge=10-me.progress;
        double until=(front-merge-length)/other.speed;
        double lateral=std::abs(side+(merge-front)*cross/dot-car.shift);
        double channel=lateral-car.half_w-width;
        if (until>-.8 && until<merge/(car.speed*.55)+headway &&
            channel<1.04+.45*headway) limit(0,"merge");
    }
    // A passing rider beside a pulling-out vehicle owns that space until clear.
    if ((car.role==TrafficActor::Pilot || car.role==TrafficActor::Pass || car.role==TrafficActor::Depart) &&
        dot>.76 && gap<0 && front>-(other.speed*2.4+length+car.half_l) &&
        other.speed>me.speed+.4 && std::abs(side)<span+std::abs(car.shift)) {
        double toward = car.shift * side;
        // The indicator blinks, the intention does not. Once committed,
        // keep moving instead of freezing halfway across the lane.
        if ((car.role==TrafficActor::Depart && toward>0 && me.progress>=0 && me.progress<1) ||
            (car.role!=TrafficActor::Depart &&
             ((toward<0 && me.progress>=0 && me.progress<5) ||
              (toward>0 && me.progress>=-45 && me.progress<-36))))
            limit(0,"passing");
    }
    if (front<=0) return;
    if (std::abs(side)<span && (dot>.78 || other.speed<.4)) {
        // Maintain a personal time gap and enough room to brake behind a queue.
        double lead = std::max(0.,other.speed*dot);
        double room = std::max(0.,gap-.85);
        double follow = std::min(std::sqrt(lead*lead + 6*room),
                                  room/headway + std::min(0.,lead-me.speed)*.35);
        limit(std::max(0.,follow),"following");
        return;
    }
    if (std::abs(cross)<.18) {
        if (dot<0 && std::abs(side)<span && gap<me.speed*2+5)
            limit(std::max(0.,(gap-1.)*.45),"oncoming");
        return;
    }
    // Intersect the forward rays. Use time intervals, not just proximity:
    // an early arrival clears the junction rather than stopping mid-crossing.
    const double theirs = -side/cross;
    const double ours = front + dot*theirs;
    if (ours<0 || theirs < -length || other.speed<.4 || ours>car.speed*3.6+5) return;
    const double a = ours/std::max(1.,me.speed);
    const double b = theirs/other.speed;
    if (std::abs(cross)>.55 && b>=0 && b<4.2 && vehicle.role!=TrafficActor::Yield) {
        // Look beyond the tangent intersection. A long vehicle turning onto
        // the other approach sweeps the inside corner well before its centre
        // reaches that intersection. Reserve a full approach width there.
        const auto f=car.path->forward(me.distance+car.direction*(ours+2.5));
        const double bend=car.direction*(me.fx*f.x+me.fz*f.z);
        bool yielding=car.role==TrafficActor::Yield && me.progress>=-2 && me.progress<14;
        if (yielding || (bend<.80 && vehicle.role==TrafficActor::Through)) {
            const double reserve=car.half_l+width+clamp(car.path->width,3.8,5.)+
                                 (bend<.8 ? .95 : 0.);
            // Include the tail swinging out as the driver straightens.
            // The timetable already knows about low turn speeds and stops.
            const double clear=ours+car.half_l+width+1.+(bend<.8 ? car.half_l+2. : 0.);
            const double window=b-length/other.speed-.65*headway;
            if (window>0) {
                double future=traffic_distance(car,double(tick)/hz+window);
                double travel=car.direction*(future-me.distance);
                if (std::isfinite(travel) && travel>clear) return;
            }
            auto& m=*car.motion;
            if (ours>=reserve-.65 || tick<m.wait_until) {
                if (tick>=m.wait_until) m.wait_at=me.distance+car.direction*std::max(0.,ours-reserve);
                m.wait_until=tick+hz;
                m.waiting_for=int(other.id);
                m.reason="turn";
                return;
            }
            // Committed. A real obstruction is still handled by the
            // occupied-lane and emergency braking checks above.
            if (me.speed>.4 && b>a+.4) return;
        }
    }
    if (b>3.8 || b+(length+car.half_w+1)/other.speed+.7 < ours/std::max(1.,me.limit) ||
        b>a+(car.half_l+width+1)/std::max(1.,me.speed)+headway) return;
    bool yield = car.role==TrafficActor::Yield, priority = vehicle.role==TrafficActor::Yield;
    if (theirs>length+1 && (yield!=priority ? priority : a+.25<b || (std::abs(a-b)<=.25 && me.id<other.id)))
        return;
    const double stop = ours - car.half_l - (width+.9)/std::abs(cross);
    if (stop>0) limit(std::min(stop,std::sqrt(5*stop)),"crossing");
}

// Snapshot all roadside shapes before issuing any orders. The marker on
// the barrier actor and the two physical sections are independent objects.
void construction(FreeTraffic& local,const std::vector<TrafficActor>& fleet,double time,WorldQuery& world) {
    using namespace rigid;
    local.blocks.clear();
    if (fleet.empty() || !fleet.front().responses) return;
    for (const auto& track:fleet.front().responses->objects) {
        const auto& a=fleet[track.id];
        auto p=traffic_route_pose(a,time);
        if (!p || p->entering || p->opacity<a.collision_opacity) continue;
        if (auto marker=traffic_position(a,time)) {
            auto pos=marker->point;
            auto axes=marker->orientation.value_or(rigid::Frame{});
            if (!marker->orientation) pos.y=traffic_elevation(world,*marker);
            local.blocks.push_back({pos+axes.y*.43,{.27,.43,.27},axes,a.index});
        }
        if (!a.barrier) continue;
        auto saved=works::sample(a,time);
        if (saved && saved->hidden) continue;
        const auto& shape=works::preset(works::track_for(a).type(works::cycle(a,time)));
        rigid::Body body;
        if (!saved) body=works::placed(works::anchor(a,*p),world,shape);
        for (int i:{0,1}) {
            auto part=saved ? rigid::Body{} : shape.child(body,i);
            local.blocks.push_back({saved?saved->centers[i]:part.center,shape.sections[i].half,
                                    saved?saved->axes[i]:part.frame,a.index});
        }
    }
}

// Only consider the last off-map decision before an entrance. Inactive
// commute bands must keep advancing even while a different trip queues.
bool due(const TrafficActor& a,double time) {
    const double now=a.motion->local(time);
    auto inside=[&](double t) {
        if (a.schedule) return std::isfinite(a.schedule->distance(a.start+a.direction*t));
        const double period=a.path->length+a.reentry;
        double d=std::fmod(a.start+a.direction*t*a.speed,period);
        return (d<0?d+period:d)<a.path->length;
    };
    return !inside(now) && inside(now+1./hz);
}

bool gate_blocked(FreeTraffic& local,const std::vector<TrafficActor>& fleet,const TrafficActor& a,const Rider& rider,WorldQuery& world) {
    const auto d=a.direction>0?0.:a.path->length;
    auto entry=a.path->along(d),f=a.path->forward(d);
    entry.x-=f.z*a.offset;
    entry.z+=f.x*a.offset;
    if (local.nearest(entry,rider.position)>280*280) return false;
    const double ground=world.road_elevation(entry.x,entry.z,f);
    auto occupies=[&](Vec3 p,double y,double l,double w) {
        const double x=p.x-entry.x,z=p.z-entry.z;
        const double front=(x*f.x+z*f.z)*a.direction;
        return std::abs(y-ground)<2.2 && std::abs(z*f.x-x*f.z)<a.half_w+w+.35 &&
               front>-(l+a.half_l+1) && front<l+a.half_l+1.25*a.speed+1;
    };
    if (occupies(rider.position,rider.position.y,1.02,rider.traffic_radius())) return true;
    for (auto& g:local.guests)
        if (occupies(g.rider.position,g.rider.position.y,1.02,g.rider.traffic_radius())) return true;
    for (auto& b:local.blocks)
        if (occupies(b.center,b.center.y,1,1)) return true;
    for (auto& b:local.decisions.nearby) {
        const auto& peer=fleet[b.id];
        if (occupies(b.pose.point,b.elevation,peer.half_l,peer.half_w)) return true;
    }
    for (auto p:local.admitted) if (occupies(p,p.y,a.half_l,a.half_w)) return true;
    entry.y=ground;
    local.admitted.push_back(entry);
    return false;
}

void drive_nearby(FreeTraffic& local,const std::vector<TrafficActor>& fleet,Agent& me,
                  double brake,int tick,WorldQuery& world) {
    const auto& car=fleet[me.id];
    auto& motion=*car.motion;
    const double time=double(tick)/hz;
    const auto pos=me.pose.point;
    auto& obstacles=local.obstacles;
    obstacles.clear();
    auto project=[&](Vec3 p,double y,Vec3 half,const rigid::Frame& axes,double vx,double vz,bool passable,int id) {
        const double x=p.x-pos.x,z=p.z-pos.z;
        if (std::abs(x)>180 || std::abs(z)>180 || std::abs(y-me.elevation)>2.2) return;
        auto extent=[&](double dx,double dz) {
            auto dot=[&](Vec3 v){return std::abs(v.x*dx+v.z*dz);};
            return half.x*dot(axes.x)+half.y*dot(axes.y)+half.z*dot(axes.z);
        };
        obstacles.push_back({x*me.fx+z*me.fz,z*me.fx-x*me.fz,y-me.elevation,
                             extent(me.fx,me.fz),extent(-me.fz,me.fx),
                             vx*me.fx+vz*me.fz,vz*me.fx-vx*me.fz,passable,id});
    };
    for (const auto& b:local.blocks) project(b.center,b.center.y,b.half,b.axes,0,0,true,b.id);
    auto vehicle=[&](const Agent& a,double l,double w,int id) {
        rigid::Frame axes{{a.fx,0,a.fz},{0,1,0},{-a.fz,0,a.fx}};
        project(a.pose.point,a.elevation,{l,0,w},axes,a.fx*a.speed,a.fz*a.speed,false,id);
    };
    // Extended observation is needed only for a possible pass. Use the
    // same sorted snapshot for both nearby leaders and oncoming traffic.
    const double shift=motion.shift(time);
    const bool passing=shift!=0 || std::any_of(obstacles.begin(),obstacles.end(),[&](const auto& b){
        return b.passable && std::abs(b.side)<car.half_w+b.half_w+1 && std::abs(b.front)<50;
    });
    const double reach=passing?180.:46.;
    auto& nearby=local.decisions.nearby;
    auto first=std::lower_bound(nearby.begin(),nearby.end(),pos.x-reach,
                                [](const Agent& a,double x){return a.pose.point.x<x;});
    for (auto it=first;it!=nearby.end() && it->pose.point.x<=pos.x+reach;++it) {
        if (it->id==me.id || std::abs(it->pose.point.z-pos.z)>reach) continue;
        auto& other=fleet[it->id];
        vehicle(*it,other.half_l,other.half_w,int(it->id));
    }
    const auto center=car.path->along(me.distance);
    const double lane=(pos.z-center.z)*me.fx-(pos.x-center.x)*me.fz-shift;
    clearance::Driver driver{car.half_l,car.half_w,me.speed,me.base,car.path->width,
                             lane,shift,motion.headway};
    auto command=clearance::solve(driver,obstacles);
    if (command.passing) {
        // Check the vehicle corners at successive road sections. A path
        // width alone cannot certify the ground at bends and bridge edges.
        const double side=car.direction*(lane+command.target);
        const double look=std::max(6.,2*driver.cruise+4)+car.half_l;
        bool clear=true;
        for (double u=-car.half_l;clear && u<=look;u+=2) {
            double d=me.distance+u*car.direction;
            auto p=car.path->along(d),f=car.path->forward(d,car.loop);
            if (car.direction*(me.fx*f.x+me.fz*f.z)<.92) {clear=false;break;}
            const double ground=world.road_elevation(p.x,p.z,f);
            for (double off:{side-car.half_w,side+car.half_w}) {
                const double x=p.x-f.z*off,z=p.z+f.x*off;
                if (!world.safe_to_ride(x,z,false,false) ||
                    std::abs(world.road_elevation(x,z,f)-ground)>.7) {clear=false;break;}
            }
        }
        if (!clear) {
            driver.road_half_width=0;
            command=clearance::solve(driver,obstacles);
        }
    }
    if (command.passing) motion.reason="passing";
    if (!command.passing && command.limit<me.limit && command.waiting_for!=-2) {
        motion.waiting_for=command.waiting_for;
        motion.reason="obstruction";
    }
    command.limit=std::min(command.limit,me.limit);
    command.brake=std::max(command.brake,brake);
    motion.steer(tick,clearance::next_shift(driver,command));
    me.limit=clearance::next_speed(driver,command);
}

// The rider never reserves an intersection or a lateral channel. Treat only
// sustained occupancy ahead as a leader, after all vehicle priority decisions.
double follow_rider(Agent& me,const TrafficActor& car,const Rider& rider,double fx,double fz,int tick,
                    TrafficMotion::Occupancy* guest=nullptr) {
    const double x=rider.position.x-me.pose.point.x,z=rider.position.z-me.pose.point.z;
    const double front=x*me.fx+z*me.fz,side=z*me.fx-x*me.fz;
    const double dot=fx*me.fx+fz*me.fz,cross=fz*me.fx-fx*me.fz;
    const double speed=rider.speed*dot-rider.lateral_speed*cross;
    const double lateral=rider.speed*cross+rider.lateral_speed*dot;
    if (front<=car.half_l || front>90 || std::abs(side)>car.half_w ||
        std::abs(rider.position.y-me.elevation)>=2.2 || dot<.92 ||
        std::abs(lateral)>1 || speed<-.1) return 0;
    auto& m=*car.motion;
    auto& seen=m.rider_ahead;
    if (guest) {
        if (guest->last!=tick-1) guest->first=tick;
        guest->last=tick;
    } else if (seen.empty() || seen.back().last!=tick-1) {
        // At most one new interval every other decision. Keep the full
        // rewind window and the start of any interval spanning its edge.
        if (seen.size()>=128) seen.erase(seen.begin(),seen.begin()+32);
        seen.push_back({tick,tick});
    } else seen.back().last=tick;
    constexpr int settle=3; // Four observations spanning 0.6 seconds at 5 Hz.
    if (tick-(guest?guest->first:seen.back().first)<settle || speed>=car.speed*m.cruise*.01) return 0;

    const clearance::Driver driver{car.half_l,car.half_w,me.speed,me.limit,0,0,0,m.headway};
    const clearance::Obstacle leader{front,side,0,1.02,rider.traffic_radius(),std::max(0.,speed)};
    const auto command=clearance::solve(driver,{&leader,1});
    if (command.limit>=me.limit) return 0;
    me.limit=command.limit;
    m.reason="following";
    m.waiting_for=-1;
    return command.brake;
}

void decide(RaceFlow& flow, const std::vector<TrafficActor>& fleet, int tick, const Rider& rider, WorldQuery& world,
            FreeTraffic* local=nullptr) {
    auto& agents = flow.nearby;
    agents.clear();
    double time = double(tick)/hz;
    const double fx=std::cos(rider.heading),fz=std::sin(rider.heading);
    if (local) {
        construction(*local,fleet,time,world);
        local->gates.clear();
        local->admitted.clear();
    }
    auto apply = [&](const TrafficActor& car,int rate) {
        auto& m=*car.motion;
        if (rate==m.rate()) return;
        m.change(tick,rate);
        ++flow.changes;
        if (local && m.changes.size()>256) {
            // Keep the key preceding every departure that can still be
            // sampled, including a delayed trip straddling a band change.
            const double lookback=car.departure_band>=0 ? car.schedule->duration() : 6.;
            const double oldest=(m.local(time-32)-lookback)*hz*100;
            if (m.changes[64].phase<oldest)
                m.changes.erase(m.changes.begin(),m.changes.begin()+64);
        } else if (!local && flow.changes>max_changes && m.changes.size()>256)
            m.changes.erase(m.changes.begin(),m.changes.end()-128);
    };
    for (std::size_t i=0;i<fleet.size();++i) {
        auto& a = fleet[i];
        if (!a.motion) continue;
        auto& m = *a.motion;
        auto pose = traffic_position(a,time);
        // The decision precedes this tick's physics. Use the latest
        // completed displacement on the current route, never a future pose.
        const auto* sample=a.responses->at(int(i),time);
        if (pose && !sample) {
            const double last=time-1./TrafficResponses::hz;
            sample=a.responses->at(int(i),last);
            if (sample) pose=traffic_position(a,last);
        }
        if (!pose) {
            if (local) {
                if (due(a,time)) local->gates.push_back(int(i));
                else apply(a,m.cruise);
                m.steer(tick,0);
                continue;
            }
            // Hold an off-map departure if its entrance would be in close view.
            const auto& gate = a.direction>0?a.path->rows.front().point:a.path->rows.back().point;
            const double distance = std::hypot(gate.x-rider.position.x,gate.z-rider.position.z);
            apply(a,distance<85 ? 0 : m.cruise);
            continue;
        }
        double dx = pose->point.x - rider.position.x, dz = pose->point.z - rider.position.z;
        double square = local ? local->nearest(pose->point,rider.position) : dx*dx+dz*dz;
        if (square>280*280) {
            if (local) {
                double shift=m.shift(time);
                m.steer(tick,shift-clamp(shift,-clearance::lateral_rate/hz,clearance::lateral_rate/hz));
                apply(a,std::min(m.cruise,m.rate()+std::max(1,int(165/(hz*a.speed)))));
                if (square>460*460) continue;
            } else {apply(a,m.cruise); continue;}
        }
        double base = path_speed(a,m.local(time));
        // Look through a dwell when checking whether the lane is free to leave.
        double distance=traffic_distance(a,time);
        agents.push_back({i,*pose,pose->forward.x*a.direction,pose->forward.z*a.direction,
                          base*m.rate()*.01,a.speed*m.cruise*.01,base,
                          a.role==TrafficActor::None ? 0 : (distance-a.at)*a.direction,
                          traffic_elevation(world,*pose),distance});
        auto& agent = agents.back();
        if (local && !m.steering.empty() && (m.shift(time)!=0 || m.shift(time-1./hz)!=0)) {
            const auto f=a.path->forward(distance,a.loop);
            agent.fx=f.x*a.direction;
            agent.fz=f.z*a.direction;
        }
        if (tick>=m.wait_until) {
            m.waiting_for=-2;
            m.reason=base==0 ? "dwell" : "cruise";
        }
        if (sample) {
            agent.speed=std::hypot(sample->vx,sample->vz);
            if (agent.speed>.4) {
                agent.fx=sample->vx/agent.speed;
                agent.fz=sample->vz/agent.speed;
            }
        }
    }
    std::sort(agents.begin(),agents.end(),[](const Agent& a,const Agent& b) {
        return a.pose.point.x<b.pose.point.x || (a.pose.point.x==b.pose.point.x && a.id<b.id);
    });
    for (auto& a:agents) {
        for (auto* b=&a+1;b!=agents.data()+agents.size();++b) {
            if (b->pose.point.x-a.pose.point.x>46) break;
            if (std::abs(b->pose.point.z-a.pose.point.z)>46) continue;
            if (std::abs(a.elevation-b->elevation)>2.2) continue;
            observe(a,fleet[a.id],*b,fleet[b->id],tick);
            observe(*b,fleet[b->id],a,fleet[a.id],tick);
        }
    }
    if (local) for (int id:local->gates) {
        auto& a=fleet[id];
        auto& m=*a.motion;
        bool hold=gate_blocked(*local,fleet,a,rider,world);
        apply(a,hold?0:m.cruise);
        m.reason=hold?"entrance":"cruise";
    }
    for (auto& agent:agents) {
        if (local && local->nearest(agent.pose.point,rider.position)>280*280)
            continue;
        auto& a = fleet[agent.id];
        auto& m = *a.motion;
        if (tick<m.wait_until) {
            double room=std::max(0.,(m.wait_at-agent.distance)*a.direction);
            agent.limit=std::min({agent.limit,std::sqrt(5*room),1.7*room});
        }
        double brake=follow_rider(agent,a,rider,fx,fz,tick);
        if (local) {
            for (auto& g:local->guests) {
                auto& r=g.rider;
                brake=std::max(brake,follow_rider(agent,a,r,std::cos(r.heading),std::sin(r.heading),
                                                 tick,&g.seen[agent.id]));
            }
            // Dwell duration is timetable time, even when a driver has
            // reached the stop late. Restart from the first moving segment.
            if (agent.base<=0) {apply(a,m.cruise); continue;}
            drive_nearby(*local,fleet,agent,brake,tick,world);
            apply(a,std::clamp(int(std::round(100*agent.limit/agent.base)),0,m.cruise));
            continue;
        }
        int desired = std::min(m.cruise,int(std::round(100*agent.limit/std::max(1.,agent.base))));
        // Bounded acceleration. A stationary queue must be able to start again.
        int up = std::max(1,int(100*1.65/(hz*a.speed)));
        int down = std::max(1,int(100*(desired==0?7:std::max(brake,3.8))/(hz*a.speed)));
        apply(a,std::clamp(desired,m.rate()-down,m.rate()+up));
    }
}
} // namespace

void TrafficSystem::share_riders(std::span<const TrafficVisitor> peers) {
    if (!free_ || free_->replica) return;
    auto& guests=free_->guests;
    std::erase_if(guests,[&](const auto& g) {
        return std::none_of(peers.begin(),peers.end(),[&](auto& p){return p.seat==g.seat;});
    });
    for (auto& p:peers) {
        if (p.seat<0 || p.seat>3) continue;
        auto it=std::find_if(guests.begin(),guests.end(),[&](const auto& g){return g.seat==p.seat;});
        if (it==guests.end()) {
            if (guests.size()>=3) continue;
            auto& g=guests.emplace_back();
            g.seat=p.seat;
            g.seen.resize(actors_.size(),{0,-2});
            it=guests.end()-1;
        }
        auto& r=it->rider;
        it->before_hit.reset();
        if (p.sample) {
            if (p.sample==it->observed.sample) {
                // The same 15 Hz packet can be sampled eight times. After a
                // contact keep the solved velocity until a new observation.
                if (r.traffic.impacts || r.traffic.contacts) continue;
            } else {
                auto& old=it->observed;
                if (old.sample && p.impacts>old.impacts && !r.traffic.impacts && old.moto==p.moto &&
                    std::hypot(p.position.x-old.position.x,p.position.z-old.position.z)<10)
                    it->before_hit=old;
                old=p;
                r.traffic.impacts=r.traffic.contacts=0;
            }
        }
        r.position=p.position;
        r.heading=p.heading;
        r.lean=p.lean; r.stand=p.stand; r.tuck=p.tuck;
        r.speed=p.speed;
        r.lateral_speed=r.yaw_rate=0;
        r.vehicle=p.moto?VehicleId::Trail:VehicleId::Bike;
    }
}

void TrafficSystem::advance_free(double seconds,const Rider& rider,WorldQuery& world) const {
    if (!free_ || free_->replica || rider.traffic.replaying || !std::isfinite(seconds)) return;
    auto& local=*free_;
    const int step=int(std::lround(seconds*TrafficResponses::hz));
    constexpr int stride=TrafficResponses::hz/hz;
    const int tick=int(std::floor(seconds*hz+1e-7));
    // A takeover between decisions keeps the last command, never the
    // future of the abandoned branch. Preview/reconstruction only sample.
    if (step<local.last_step) {
        const int cut=tick+(step%stride!=0);
        for (auto& a:actors_) if (a.motion) a.motion->truncate(cut);
    }
    if (step==local.last_step) return;
    local.last_step=step;
    if (step%stride==0) decide(local.decisions,actors_,tick,rider,world,&local);
}

void TrafficSystem::advance(double seconds, const Rider& rider, WorldQuery& world) {
    if (!flow_ || flow_->next>max_tick) return;
    while (flow_->next<=seconds*hz+1e-7 && flow_->next<=max_tick) {
        decide(*flow_,actors_,flow_->next,rider,world);
        ++flow_->next;
    }
}

bool TrafficSystem::has_full_race_history() const {
    if (free_ || calendar_ || (flow_ && flow_->changes>max_changes)) return false;
    return !responses_ || (!responses_->truncated && responses_->objects.empty() && responses_->works.empty());
}

// The optional P1 tail carries relative poses and velocities in 1e-5 SI
// units. Old plans keep their exact bytes. No imported sample drives the
// rider. A mismatched traffic asset disables the overlay.
std::string TrafficSystem::race_record() const {
    if (!flow_ || flow_->changes>max_changes || (responses_ && responses_->truncated)) return {};
    const auto& f=*flow_;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::setprecision(17)<<'R'<<f.version<<' '<<f.revision<<' '<<f.seed<<' '<<density_<<' '
       <<f.spawn.x<<' '<<f.spawn.z<<' '<<f.heading<<' '<<actors_.size();
    for (auto& a:actors_) {
        const auto& keys=a.motion->changes;
        out<<' '<<keys.size();
        int prev=first_tick;
        for (auto k:keys) {
            out<<' '<<k.tick-prev<<' '<<k.rate;
            prev=k.tick;
        }
    }
    if (responses_ && !responses_->samples.empty()) {
        out<<" P1 "<<responses_->samples.size();
        int prev=0;
        for (const auto& k:responses_->samples) {
            if (k.tick<prev || std::hypot(k.x,k.z)>99.999 || std::hypot(k.vx,k.vz)>99.999) return {};
            out<<' '<<k.tick-prev<<' '<<k.id;
            for (double v:{k.x,k.z,k.yaw,k.vx,k.vz}) out<<' '<<std::llround(v*100000);
            prev=k.tick;
            if (out.tellp()>350000) return {};
        }
    }
    return std::move(out).str();
}

bool TrafficSystem::restore_race(const std::string& data) {
    if (!scene_ || data.size()>350000) return false;
    std::istringstream in(data);
    in.imbue(std::locale::classic());
    std::string version;
    std::uint32_t revision,seed;
    Vec3 spawn;
    int density;
    std::size_t count;
    double heading;
    if (!(in>>version>>revision>>seed>>density>>spawn.x>>spawn.z>>heading>>count) ||
        (version!="R2" && version!="R3" && version!="R4") || density<1 || density>3 || std::abs(spawn.x)>1e6 || std::abs(spawn.z)>1e6 ||
        std::abs(heading)>1e6) return false;
    TrafficSystem copy=*this;
    copy.form_race(density,spawn,heading,seed,version[1]-'0');
    if (!copy.flow_ || copy.flow_->revision!=revision || copy.actors_.size()!=count) return false;
    for (auto& a:copy.actors_) {
        int tick=first_tick, n;
        if (!(in>>n) || n<0 || copy.flow_->changes+n>max_changes) return false;
        for (int i=0;i<n;++i) {
            int delta,rate;
            if (!(in>>delta>>rate) || delta<(i?1:0) || delta>max_tick-tick ||
                rate<0 || rate>a.motion->cruise || rate==a.motion->rate()) return false;
            tick+=delta;
            a.motion->change(tick,rate);
        }
        copy.flow_->changes+=n;
    }
    if (!(in>>std::ws).eof()) {
        std::string tag;
        int n, tick=0, group=0;
        if (!copy.responses_ || !(in>>tag>>n) || tag!="P1" || n<1 || n>int(TrafficResponses::capacity)) return false;
        auto& track=*copy.responses_;
        for (int i=0;i<n;++i) {
            int delta,id,x,z,yaw,vx,vz;
            if (!(in>>delta>>id>>x>>z>>yaw>>vx>>vz) || id<0 || id>=int(count) ||
                delta<0 || delta>max_tick*TrafficResponses::hz/hz-tick ||
                std::hypot(x,z)>10000000 || std::abs(double(yaw))>314160 || std::hypot(vx,vz)>10000000) return false;
            tick+=delta;
            group=delta ? 1 : group+1;
            if (group>8 || track.at(id,double(tick)/TrafficResponses::hz)) return false;
            track.affected[id]=true;
            track.samples.push_back({tick,id,x/1e5,z/1e5,yaw/1e5,vx/1e5,vz/1e5});
        }
        if (!(in>>std::ws).eof()) return false;
    }
    copy.flow_->next=max_tick+1;
    *this=std::move(copy);
    return true;
}
} // namespace forzero
