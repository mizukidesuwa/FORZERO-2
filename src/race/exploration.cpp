#include "race/exploration.hpp"
#include "world/map_library.hpp"
#include <cstdio>

namespace forzero {
namespace {
using namespace segments;

double horizontal(Vec3 a,Vec3 b) { return std::hypot(b.x-a.x,b.z-a.z); }
bool height_jump(Vec3 a,Vec3 b) { return std::abs(a.y-b.y)>horizontal(a,b)*.8+.4; }

// Direction alone can miss the ramps when a deck turns through a right angle.
// Only follow the physical surface from a known deck across an impossible
// drop, and only if that continuous surface rejoins the sampled route.
void connect_ramps(MapWorldQuery& world,std::vector<Vec3>& path) {
    auto follow=[&](auto first,auto end) {
        std::vector<double> heights;
        for(auto it=first;it!=end && it+1!=end;++it) {
            if(it->y<=(it+1)->y || !height_jump(*it,*(it+1)) ||
               it->y-world.ride_elevation(it->x,it->z)<=.4) continue;
            Vec3 previous=*it;
            heights.clear();
            for(auto j=it+1;j!=end;++j) {
                const auto deck=world.flyover_at(j->x,j->z);
                if(!deck) break;
                Vec3 p{j->x,*deck+kRoadY-kCityAsphalt,j->z};
                if(p.y<j->y-.4 || height_jump(previous,p)) break;
                heights.push_back(p.y);
                if(std::abs(p.y-j->y)<=.4) {
                    auto dst=it+1;
                    for(double y:heights) { dst->y=std::max(dst->y,y); ++dst; }
                    break;
                }
                previous=p;
            }
        }
    };
    follow(path.begin(),path.end());
    follow(path.rbegin(),path.rend());
}
std::uint64_t cell(double x,double z) {
    const auto coord=[](double v) { return std::uint32_t(std::int32_t(std::floor(v/32))); };
    return (std::uint64_t(coord(x))<<32) | coord(z);
}
std::size_t count(const ActivityProgress& progress,const std::string& key) {
    auto it=progress.discovered.find(key);
    return it==progress.discovered.end()?0:it->second.size();
}
std::string category(const Features& f) {
    if (f.grade<-.03) return "下坡";
    if (f.grade>.03) return "爬坡";
    if (f.curvature>.008) return "弯道";
    return "直道";
}
std::optional<double> pass(const RouteGate& gate, Vec3 a,Vec3 b) {
    const auto hit=crosses_gate(gate,a,b,0);
    if (hit && std::abs(mix(a.y,b.y,*hit)-gate.pos.y)<1.05) return hit;
    return {};
}
// Follow the sampled road between successive stations, not just the gates.
// Check the deck height along that same span, even at a crossing in plan.
bool on_span(const RouteGate& a,const RouteGate& b,Vec3 p) {
    const double dx=b.pos.x-a.pos.x,dz=b.pos.z-a.pos.z;
    const double x=p.x-a.pos.x,z=p.z-a.pos.z;
    const double t=clamp((dx*x+dz*z)/std::max(1e-10,dx*dx+dz*dz),0.,1.);
    const double width=mix(a.half_width,b.half_width,t);
    const double side_x=x-dx*t,side_z=z-dz*t;
    return side_x*side_x+side_z*side_z<=width*width &&
           std::abs(p.y-mix(a.pos.y,b.pos.y,t))<1.05;
}
bool advance_section(const Exploration::Section& road,std::size_t& next,Vec3 from,Vec3 to) {
    // A dense authored preview can place multiple stations inside one step.
    // Accept only those actually swept in increasing time order.
    double last=-1;
    while(next<road.gates.size()) {
        const auto& gate=road.gates[next];
        const auto hit=pass(gate,from,to);
        if(!hit) {
            if(!next) return false;
            const auto& previous=road.gates[next-1];
            return on_span(previous,gate,to) && !pass(previous,to,from) && !pass(gate,to,from);
        }
        if(*hit<=last) return false;
        last=*hit;
        ++next;
    }
    return true;
}
Vec3 road_position(MapWorldQuery& world,Vec3 p,Vec3 forward,bool elevated) {
    p.y=world.ride_elevation(p.x,p.z)+kRoadY;
    if(elevated)
        if(auto h=world.course_deck_at(p.x,p.z,forward)) p.y=std::max(p.y,*h+kRoadY-kCityAsphalt);
    return p;
}
bool raised_course(const CustomRoute& r) {
    return r.package_deck || std::any_of(r.gates.begin(),r.gates.end(),[](const auto& g){return g.rise>.4;});
}
} // namespace

std::string exploration_identity(const std::string& id,const std::string& revision) {
    const auto map=indexed_map(id,revision);
    return id+"@"+revision+(map?"#"+map->hash:"");
}

std::string exploration_identity(const MapDescriptor& map) {
    if(map.preview) {
        const auto at=map.id.find('@');
        if(at==std::string::npos) return {};
        if(auto local=indexed_map(map.id.substr(0,at),map.id.substr(at+1))) return map.id+"#"+local->hash;
        return {};
    }
    const auto revision=MapWorldQuery::published_revision(map.world_path,map.id);
    return revision.empty() ? "" : map.id+"@"+revision;
}

std::string exploration_percent(int found,int total) {
    if(total<=0 || found<0 || found>total) return {};
    const auto percent=100LL*found/total;
    return found && !percent ? "<1%" : std::to_string(percent)+"%";
}

std::string speed_section(const CustomRoute& r, VehicleId vehicle) {
    return exploration_identity(r.campus,r.map_revision)+'/'+(r.route_code.empty()?r.id:r.route_code)+
           (r.reversed?"/r/":"/f/")+std::to_string(r.laps)+(vehicle==VehicleId::Bike?"/bike":"/trail");
}

SpeedVerdict judge_speed(const SpeedResult& result,const CustomRoute& route,VehicleId vehicle,std::uint64_t expected) {
    const auto& m=result.metrics;
    if (!expected || expected!=result.attempt || result.rules!=SpeedResult::version ||
        result.section!=speed_section(route,vehicle) || !route.starts_before_gate ||
        m.gates<2 || std::size_t(m.gates)!=route.gates.size() ||
        !(m.elapsed_ms>0 && m.distance>0 && m.min_speed<=m.max_speed) ||
        !std::isfinite(m.elapsed_ms+m.distance+std::abs(m.min_speed)+std::abs(m.max_speed)))
        return SpeedVerdict::Incomplete;
    return m.min_speed*3.6>=speed_target(vehicle)?SpeedVerdict::Passed:SpeedVerdict::Slow;
}

namespace {
// Match the instrument precision except immediately below the threshold.
// Never round a failed 9.99 up to a passing 10.0.
std::string forward_kmh(double mps,int target) {
    const double kmh=mps*3.6;
    char text[32];
    std::snprintf(text,sizeof text,"%.1f",kmh<target ? std::min(kmh,target-.1) : kmh);
    return text;
}
std::string first_slow(const SpeedResult& result) {
    if (!result.first_slow_from) return "保速失败";
    const auto g=result.first_slow_from;
    return "第 "+std::to_string(g)+"→"+std::to_string(g+1)+" 门失速";
}
}

std::string speed_progress(const SpeedResult& result,VehicleId vehicle,double forward_mps,bool started) {
    if (result.verdict==SpeedVerdict::Slow) return first_slow(result);
    if (result.verdict!=SpeedVerdict::Pending) return "保速中断，计时继续";
    const auto target=std::to_string(speed_target(vehicle));
    if (!started) return "首门后前进 ≥ "+target+" km/h";
    return "前进 "+forward_kmh(forward_mps,speed_target(vehicle))+"  目标 "+target+" km/h";
}

std::string speed_caption(const SpeedResult& result,VehicleId vehicle,bool unranked) {
    if (unranked && result.verdict==SpeedVerdict::Passed) return "已达标，娱乐改装不计成就";
    switch (result.verdict) {
    case SpeedVerdict::Interrupted: return "保速中断  本局计时有效";
    case SpeedVerdict::Incomplete: return "保速未完成  门序或区间无效";
    case SpeedVerdict::Pending: return "保速挑战  按顺序通过所有门";
    default:
        return (result.verdict==SpeedVerdict::Passed?"保速达成":first_slow(result))+
            "  前进最低 "+forward_kmh(result.metrics.min_speed,speed_target(vehicle))+" km/h";
    }
}
bool collect_speed(ActivityProgress& progress,const SpeedResult& result,bool shared) {
    if (result.rules!=SpeedResult::version || !result.attempt || result.section.empty() ||
        result.verdict!=SpeedVerdict::Passed || !(result.metrics.elapsed_ms>0) ||
        !std::isfinite(result.metrics.elapsed_ms)) return false;
    const bool first=progress.discovered[shared?"@explore:1:friends":"@explore:1:solo"].insert(result.section).second;
    auto& best=progress.best_ms["@explore:1:speed:"+result.section];
    if (best>0 && best<=result.metrics.elapsed_ms) return first;
    best=result.metrics.elapsed_ms;
    return true;
}
void SpeedChallenge::begin(const CustomRoute& route,VehicleId vehicle,std::uint64_t attempt) {
    *this={};
    result.attempt=attempt;
    result.section=speed_section(route,vehicle);
    interval.gate_count=int(route.gates.size());
}
void SpeedChallenge::step(const CustomRoute& route,VehicleId vehicle,Vec3 before,Vec3 after,double speed,
                          double step_ms,std::optional<segments::Hit> hit) {
    if (interval.phase==Phase::Interrupted || interval.phase==Phase::Complete) return;
    const int previous=interval.metrics.gates;
    interval.sample(tick++,step_ms,before,after,speed,hit);
    if (interval.phase==Phase::Interrupted) { interrupt(); return; }
    result.metrics=interval.metrics;
    // A step touching the finish still belongs to the interval just ridden.
    if (!result.first_slow_from && result.metrics.min_speed*3.6<speed_target(vehicle))
        result.first_slow_from=std::max(1,previous);
    if (interval.phase==Phase::Complete) result.verdict=judge_speed(result,route,vehicle,result.attempt);
    else if (interval.metrics.min_speed*3.6<speed_target(vehicle)) result.verdict=SpeedVerdict::Slow;
}

bool Exploration::follows(MapWorldQuery& world,const CustomRoute& r,const Section& road) {
    if(r.campus!=world.campus() || r.map_revision!=world.map_revision() ||
       r.preview.size()<2 || road.gates.size()<2) return false;
    if(!road.course_id.empty()) return road.course_id==r.id;
    const bool elevated=raised_course(r);
    std::size_t next=0;
    Vec3 prev{};
    for(std::size_t j=1;j<r.preview.size();++j) {
        const Vec3 a=r.preview[j-1],b=r.preview[j];
        const Vec3 f{b.x-a.x,0,b.z-a.z};
        // Skip geometry well before the entrance without querying any heights.
        if(!next && !crosses_gate(road.gates.front(),a,b,0)) continue;
        const double d=horizontal(a,b);
        if(!(d<100000)) return false;
        if(!next) prev=road_position(world,a,f,elevated);
        const int n=int(std::ceil(d/2));
        for(int k=1;k<=n;++k) {
            const double t=double(k)/n;
            const auto p=road_position(world,{mix(a.x,b.x,t),0,mix(a.z,b.z,t)},f,elevated);
            if(!advance_section(road,next,prev,p)) next=0;
            if(next==road.gates.size()) return true;
            prev=p;
        }
    }
    return false;
}

void Exploration::prepare(MapWorldQuery& world,const WorkshopNetwork* graph,const std::vector<OfficialCourse>& courses) {
    *this={};
    map_=destination(world);
    key_="@explore:1:roads:"+exploration_identity(world.campus(),world.map_revision());
    struct Meta { std::string id,name; double half; };
    std::vector<Meta> meta;
    std::vector<Edge> edges;
    std::vector<std::size_t> starts;
    auto ground=[&](Vec3 p,Vec3 forward,bool elevated) {
        return road_position(world,p,forward,elevated);
    };
    if (graph) {
        if (!graph->matches(world)) { status_=Status::Invalid; return; }
        // Entrances include map spawns and prevalidated course starts. Never
        // connect a lower road to an overpass just because their XZs agree.
        std::vector<Vec3> origins;
        for (const auto& p:world.spawns()) origins.push_back(ground({p.x,0,p.z},{},false));
        for (const auto& c:courses) if (c.laps==1) origins.push_back(c.route.start_pos);
        for (std::size_t i=0;i<graph->edges_.size();++i) {
            const auto& e=graph->edges_[i];
            if (e.workshop_only) continue;
            Edge edge{e.from,e.to,{}};
            bool reachable=false;
            if (!(e.span>0 && e.span<100000 && e.half_width>0)) { status_=Status::Invalid; return; }
            const int n=int(std::ceil(e.span/6));
            Vec3 prev=graph->edge_point(i,e.start);
            for (int j=0;j<=n;++j) {
                const Vec3 p=graph->edge_point(i,mix(e.start,e.end,double(j)/n));
                const Vec3 f=j?Vec3{p.x-prev.x,0,p.z-prev.z}:e.entry;
                const auto q=ground(p,f,e.elevated);
                edge.path.push_back(q);
                if (!reachable)
                    for (const auto& o:origins)
                        if (std::abs(o.y-q.y)<1 && horizontal(o,q)<10) { reachable=true; break; }
                prev=p;
            }
            if (horizontal(edge.path.front(),edge.path.back())<1e-6 && n==1) continue;
            if (e.elevated) connect_ramps(world,edge.path);
            if (reachable) starts.push_back(edges.size());
            edges.push_back(std::move(edge));
            meta.push_back({e.id,e.name,e.half_width});
        }
    } else {
        // Fixed courses supply their own direction and launch. Missing samples
        // never produce straight-line links between otherwise isolated gates.
        for (const auto& c:courses) {
            const auto& r=c.route;
            if (c.laps!=1 || r.preview.size()<2 || r.gates.size()<2 || !r.starts_before_gate) continue;
            if (r.campus!=world.campus() || r.map_revision!=world.map_revision()) { status_=Status::Invalid; return; }
            if (horizontal(r.preview.front(),r.gates.front().pos)>r.gates.front().half_width+3) continue;
            Edge edge{2*edges.size(),2*edges.size()+1,{}};
            const bool elevated=raised_course(r);
            edge.path.push_back(ground(r.preview.front(),r.gates.front().forward,elevated));
            for (std::size_t i=1;i<r.preview.size();++i) {
                const auto a=r.preview[i-1],b=r.preview[i];
                const double d=horizontal(a,b);
                if (!(d<100000)) { status_=Status::Invalid; return; }
                const int n=int(std::ceil(d/6));
                for (int j=1;j<=n;++j) {
                    const double t=double(j)/n;
                    const auto p=ground({mix(a.x,b.x,t),0,mix(a.z,b.z,t)},{b.x-a.x,0,b.z-a.z},elevated);
                    edge.path.push_back(p);
                }
            }
            if (edge.path.size()<2) continue;
            if (elevated) connect_ramps(world,edge.path);
            starts.push_back(edges.size());
            edges.push_back(std::move(edge));
            meta.push_back({r.id,r.name,r.gates.front().half_width});
        }
    }
    const auto network=analyse(1,edges,starts,28,3,1);
    status_=network.status;
    for (const auto i:network.candidates) {
        const auto& path=edges[i].path;
        const auto& m=meta[i];
        const double half=clamp(m.half,2.,6.);
        // Subdivide long edges, retaining all intermediate samples. This
        // limits the distance to the next checkpoint on a bend or ramp.
        for (std::size_t a=1;a+2<path.size();) {
            Section section;
            double length=0;
            std::size_t b=a;
            while (b+2<path.size() && length<72) {
                length+=horizontal(path[b],path[b+1]);
                ++b;
            }
            if (length<16) break;
            bool safe=true;
            for (std::size_t j=a;j<=b;++j) {
                const Vec3 p=path[j],prev=path[j-1],next=path[j+1];
                const bool deck=p.y-world.ride_elevation(p.x,p.z)>.4;
                if (!finite(p) || horizontal(prev,next)<.001 ||
                    (!deck && (!world.in_bounds(p.x,p.z) || world.water_hazard_at(p.x,p.z,{}) ||
                                world.surface_kind_at(p.x,p.z,true,false)=="grass")) ||
                    height_jump(p,prev)) { safe=false; break; }
                section.gates.push_back(make_gate_from_pose(p,std::atan2(next.z-prev.z,next.x-prev.x),half));
            }
            if (safe) {
                const auto p=path[a];
                section.id=m.id+'/'+std::to_string(a);
                if(!graph) section.course_id=m.id;
                section.features=network.edges[i];
                section.features.length=length;
                section.features.grade=(path[b].y-p.y)/length;
                section.name=category(section.features)+"  "+m.name;
                for (double x:{p.x-half,p.x+half}) for (double z:{p.z-half,p.z+half}) {
                    auto& bucket=entrances_[cell(x,z)];
                    if (bucket.empty() || bucket.back()!=sections_.size()) bucket.push_back(sections_.size());
                }
                sections_.push_back(std::move(section));
            }
            a=b;
        }
    }
    active_.reserve(4);
}

Exploration::Discovery Exploration::step(Vec3 from,Vec3 to,std::uint64_t tick,ActivityProgress& progress,
                                       const Section* watched) {
    if (sections_.empty()) return {};
    if (!finite(from) || !finite(to) || horizontal(from,to)>2 || std::abs(from.y-to.y)>1.5) {
        reset(); return {};
    }
    if (tick!=expected_ || horizontal(previous_,from)>.01 || std::abs(previous_.y-from.y)>.01) reset();
    previous_=to;
    expected_=tick+1;
    Discovery discovered;
    if (auto it=entrances_.find(cell(to.x,to.z));it!=entrances_.end())
        for (const auto i:it->second)
            if (pass(sections_[i].gates.front(),from,to) &&
                std::none_of(active_.begin(),active_.end(),[&](auto a){return a.index==i;}))
                active_.push_back({i,0});
    std::erase_if(active_,[&](Active& active) {
        const auto& s=sections_[active.index];
        if(!advance_section(s,active.next,from,to)) return true;
        if (&s==watched) discovered.next=active.next;
        if(active.next<s.gates.size()) return false;
        if (progress.discovered[key_].insert(s.id).second) {
            if (&s==watched) discovered.first_visit=true;
            discovered.last=&s;
            ++discovered.added;
        }
        return true;
    });
    return discovered;
}
std::string Exploration::collection(const ActivityProgress& p) const {
    if (status_==Status::Invalid) return "路网无效，已停用发现";
    if (status_==Status::Unsupported) return "路网版本不支持";
    if (sections_.empty()) return "本图暂无可发现路段";
    return "本图路段 "+std::to_string(count(p,key_))+"  共 "+std::to_string(sections_.size())+
           "     送达地点 "+std::to_string(count(p,map_));
}
std::string Exploration::awards(const ActivityProgress& p) const {
    const auto solo=count(p,"@explore:1:solo"),friends=count(p,"@explore:1:friends");
    return std::string(count(p,key_)?"已获探路者":"首次发现获探路者")+
        "     保速达成  单人 "+std::to_string(solo)+"   好友 "+std::to_string(friends);
}
} // namespace forzero
