#include "world/traffic.hpp"
#include "world/map_traffic.hpp"
#include "world/traffic_flow.hpp"
#include "world/traffic_sites.hpp"
#include "world/cell_index.hpp"
#include "sim/world_query.hpp"
#include "core/json.hpp"

#include <array>
#include <fstream>
#include <sstream>
#include <random>
#include <stdexcept>

namespace forzero {

static double wrap(double d, double period) { return std::fmod(std::fmod(d, period) + period, period); }

int TrafficCalendar::band(double minute) {
    constexpr std::array starts{390,540,690,810,1020,1200};
    return world_events::band(minute,starts);
}

void TrafficSystem::sync_events(double time,double minute) {
    if (!calendar_ || (free_ && free_->replica) || !std::isfinite(time) || !std::isfinite(minute)) return;
    minute=wrap(minute,1440);
    auto& changes=calendar_->changes;
    while (!changes.empty() && changes.back().seconds>time) changes.pop_back();
    if (changes.empty() || TrafficCalendar::band(changes.back().minute)!=TrafficCalendar::band(minute)) {
        if (!changes.empty() && changes.back().seconds==time) changes.pop_back();
        // Even a six-minute day needs almost 59 hours to fill this buffer.
        // Do not synthesize a departure time for a lost part of a long clip.
        if (changes.size()>=4096) {
            changes.erase(changes.begin(),changes.begin()+512);
            calendar_->truncated=true;
        }
        changes.push_back({time,minute,0});
    }
    // The site filter has already eliminated all permanent spatial conflicts.
    for (auto& event:calendar_->sites) event.lease=event.sample(time);
}

double traffic_distance(const TrafficActor& a, double time) {
    if (a.work_site>=0) {
        // Drawing, impact retirement and both light-body solvers enter here.
        // Historical samples never mutate the live lease.
        return a.calendar->sites[a.work_site].sample(time).occupied(time) ? a.at : INFINITY;
    }
    if (a.motion) time = a.motion->local(time);
    if (a.departure_band>=0) {
        const auto& table=*a.schedule;
        const auto trip=world_events::active({table.period,table.duration()},-a.start,time);
        if (!trip || a.calendar->at(a.motion ? a.motion->global(trip->begin) : trip->begin)!=a.departure_band) return INFINITY;
    }
    return a.schedule ? a.schedule->distance(a.start + a.direction * time)
                      : wrap(a.start + a.direction * a.speed * time, a.path->length + a.reentry);
}

static double ease(double t) {
    t = clamp(t, 0, 1);
    return t * t * (3 - 2 * t);
}

// A queue may stop inside the first few metres of a link. Invert the
// piecewise-linear clock so grace still expires while the vehicle waits.
static double entry_age(const TrafficActor& a, double time, double distance_in) {
    if (!a.motion) return distance_in / a.speed;
    const auto& m = *a.motion;
    double local = m.local(time), elapsed = distance_in / a.speed;
    if (a.schedule) {
        const auto& s = *a.schedule;
        double t = wrap(a.start + a.direction*local,s.period);
        elapsed = a.direction > 0 ? t : s.duration()-t;
    }
    if (elapsed >= 6) return 5.5; // max rate 109%
    return time-m.global(local-elapsed);
}

// Mirrors world/traffic.js locateTraffic and campus-events.js eventMotion.
std::optional<TrafficPose> traffic_route_pose(const TrafficActor& a, double time, const Vec3* nearby) {
    const auto& path = *a.path;
    double d = traffic_distance(a, time);
    if (d >= path.length) return {};
    if (nearby && !path.bounds.empty()) {
        const auto& b = path.bounds[std::size_t(d / TrafficPath::block)];
        double margin = 10 + std::abs(a.offset) + std::abs(a.shift) + (a.motion ? std::abs(a.motion->shift(time)) : 0);
        if (nearby->x < b.left - margin || nearby->x > b.right + margin ||
            nearby->z < b.top - margin || nearby->z > b.bottom + margin) return {};
    }
    Vec3 p = path.along(d), f = path.forward(d, a.loop);
    double offset = a.offset, slope = 0, opacity = 1;
    bool signal = false, entering = false;
    if (a.motion && a.motion->turning_signal) {
        auto aim = path.forward(d+a.direction*std::min(15.,2.5*a.speed));
        signal = f.x*aim.x+f.z*aim.z < .84 && std::sin(time*kTau*1.35)>0;
    } else if (a.role == TrafficActor::Cone) {
        double age = wrap(time + a.start, a.schedule->period);
        const auto* visit=a.work_site>=0 ? a.calendar->sites[a.work_site].retained(time) : nullptr;
        if (visit) age=time+a.start-visit->cycle*a.schedule->period;
        opacity = ease((visit ? age : std::min(age,a.schedule->duration()-age))/1.2);
        entering = age + 1e-9 < a.advance;
    } else if (a.role != TrafficActor::None) {
        double gap = (a.at - d) * a.direction;
        auto lateral = [&](double g) {
            if (a.role == TrafficActor::Depart)
                return a.offset + a.shift * ease(-g / 10) * ease((g+55)/28);
            return mix(a.offset, a.offset + a.shift, ease((42 - g) / 22) * ease((g + 25) / 22));
        };
        offset = lateral(gap);
        if (a.role == TrafficActor::Pilot || a.role == TrafficActor::Pass || a.role == TrafficActor::Depart)
            slope = lateral(gap - .5) - lateral(gap + .5);
        signal = a.signal >= 0 && a.role != TrafficActor::Through && gap < a.speed * a.advance &&
                 gap > (a.role==TrafficActor::Depart ? -12 : -25) &&
                 std::sin(time * kTau * 1.35) > 0;
    }
    if (a.motion && !a.motion->steering.empty()) {
        const double shift=a.motion->shift(time);
        offset+=a.direction*shift;
        // The last decision interval supplies a continuous heading on
        // takeover too. Reserve part of the lateral margin for the nose.
        const double lateral=(shift-a.motion->shift(time-1./TrafficMotion::hz))*TrafficMotion::hz;
        const double limit=.16/std::max(.5,a.half_l);
        slope+=clamp(lateral/std::max(1.,a.speed),-limit,limit);
    }
    p = {p.x - f.z * offset, .042, p.z + f.x * offset};
    if (slope) {
        double h = std::atan2(f.z, f.x) + std::atan(slope);
        f = {std::cos(h), 0, std::sin(h)};
    }
    double age = time - a.reveal;
    if (a.fade > 0) {
        double in = a.direction > 0 ? d : path.length - d;
        double out = a.direction > 0 ? path.length - d : d;
        if (a.grace && a.speed > 0) {
            age = std::min(age, entry_age(a,time,in));
            opacity = std::min(opacity, out / a.fade);
        } else
            opacity = std::min(opacity, std::min(in, out) / a.fade);
    }
    int mesh = signal ? a.signal : a.pedal >= 0 && int(d / 2) % 2 ? a.pedal : a.model;
    return TrafficPose{p, f, clamp(std::min(opacity, age / 1.65), 0, 1), entering || age < 5.5, signal, mesh, {}};
}

const TrafficResponses::Sample* TrafficResponses::at(int id, double time) const {
    if (id<0 || std::size_t(id)>=affected.size() || !affected[id] || samples.empty()) return nullptr;
    const int tick=int(std::lround(time*hz));
    if (tick>samples.back().tick || tick<samples.front().tick) return nullptr;
    auto end=samples.end();
    if (tick<samples.back().tick)
        end=std::upper_bound(samples.begin(),end,tick,[](int t,const Sample& s){return t<s.tick;});
    while (end!=samples.begin() && (--end)->tick==tick)
        if (end->id==id) return &*end;
    return nullptr;
}

void TrafficResponses::record(double time, const TrafficContact& s) {
    if (s.replaying) return;
    const int tick=int(std::lround(time*hz));
    // A copy of a rider may be stepped twice at the same time. On takeover
    // the new branch replaces the discarded future, even with no live body.
    while (!samples.empty() && samples.back().tick>=tick) samples.pop_back();
    if (samples.size()+s.active>capacity) {
        samples.erase(samples.begin(),samples.begin()+capacity/5);
        truncated=true;
    }
    for (int i=0;i<s.active;++i) {
        const auto& b=s.bodies[i];
        affected[b.id]=true;
        samples.push_back({tick,b.id,b.offset.x,b.offset.z,b.yaw,b.velocity.x,b.velocity.z});
    }
}

std::optional<TrafficPose> traffic_position(const TrafficActor& a, double time, const Vec3* nearby) {
    if (a.role==TrafficActor::Cone && a.responses) {
        if (auto sample=a.responses->object_at(a,time)) {
            if (sample->hidden) return {};
            auto p=traffic_route_pose(a,time);
            if (p) {
                p->point=sample->origin;
                p->forward=sample->orientation.x;
                p->orientation=sample->orientation;
            }
            return p;
        }
    }
    auto sample=a.responses ? a.responses->at(a.index,time) : nullptr;
    auto pose=traffic_route_pose(a,time,sample ? nullptr : nearby);
    if (pose && sample) {
        pose->point.x+=sample->x;
        pose->point.z+=sample->z;
        const double c=std::cos(sample->yaw), s=std::sin(sample->yaw);
        auto& f=pose->forward;
        f={c*f.x-s*f.z, f.y, s*f.x+c*f.z};
    }
    return pose;
}

// Reuse the existing 24 m path bounds. Only motor routes actually assigned
// to the ride contribute. Snapshots share the immutable shortlist.
struct TrafficSystem::Roadside {
    static constexpr double reach=5.0;
    static int cell(double v) { return int(std::floor(v/32.)); }
    struct Block {
        const TrafficPath* path;
        std::size_t index,first,last;
    };
    std::vector<Block> blocks;
    CellIndex cells;
};

void TrafficSystem::index_roadside() {
    auto roads=std::make_shared<Roadside>();
    std::vector<const TrafficPath*> seen;
    for (const auto& actor:actors_) {
        const auto* path=actor.path.get();
        if (!path || actor.role==TrafficActor::Cone || actor.kind=="bike" ||
            actor.kind=="shared" || actor.kind=="ebike" ||
            std::find(seen.begin(),seen.end(),path)!=seen.end()) continue;
        seen.push_back(path);
        const auto& rows=path->rows;
        std::size_t first=1,last=1;
        for (std::size_t i=0;i<path->bounds.size();++i) {
            while (first+1<rows.size() && rows[first].distance<i*TrafficPath::block) ++first;
            while (last+1<rows.size() && rows[last].distance<(i+1)*TrafficPath::block) ++last;
            roads->blocks.push_back({path,i,first,last});
        }
    }
    if (roads->blocks.empty()) return;
    roads->cells.build(roads->blocks.size(),[&](auto i) {
        const auto& b=roads->blocks[i];
        const auto& box=b.path->bounds[b.index];
        const double r=b.path->width+Roadside::reach;
        return CellIndex::Bounds{Roadside::cell(box.left-r),Roadside::cell(box.right+r),
                                 Roadside::cell(box.top-r),Roadside::cell(box.bottom+r)};
    });
    roadside_=std::move(roads);
}

bool TrafficSystem::following_roadside(Vec3 p,double heading,WorldQuery& world) const {
    if (!roadside_) return false;
    const auto ids=roadside_->cells.at(CellIndex::key(Roadside::cell(p.x),Roadside::cell(p.z)));
    if (ids.empty() || !world.outside_carriageway(p.x,p.z)) return false;
    const double c=std::cos(heading),s=std::sin(heading);
    for (auto id:ids) {
        const auto& block=roadside_->blocks[id];
        const auto& path=*block.path;
        const auto& box=path.bounds[block.index];
        const double r=path.width+Roadside::reach;
        if (p.x<box.left-r || p.x>box.right+r || p.z<box.top-r || p.z>box.bottom+r) continue;
        for (auto i=block.first;i<=block.last;++i) {
            const auto& a=path.rows[i-1].point;
            const auto& b=path.rows[i].point;
            const double dx=b.x-a.x,dz=b.z-a.z,l2=dx*dx+dz*dz;
            const double along=(p.x-a.x)*dx+(p.z-a.z)*dz,dot=c*dx+s*dz;
            if (l2<1e-8 || along<0 || along>l2 || dot*dot<.5*l2) continue;
            const double side=(p.x-a.x)*dz-(p.z-a.z)*dx;
            if (side*side>r*r*l2 || side*side<path.width*path.width*l2) continue;
            const double t=along/l2,len=std::sqrt(l2);
            const double y=world.road_elevation(a.x+t*dx,a.z+t*dz,{dx/len,0,dz/len});
            if (std::abs(p.y-y)<1.05) return true;
        }
    }
    return false;
}

void TrafficSystem::enable_contacts() {
    if (actors_.empty()) return;
    responses_=std::make_shared<TrafficResponses>(actors_.size());
    for (std::size_t i=0;i<actors_.size();++i) {
        actors_[i].responses=responses_;
        actors_[i].index=int(i);
        if (actors_[i].barrier) responses_->works.push_back({int(i),{},
            actors_[i].ballast_first ? WorkType::Ballast : WorkType::Panel});
        if (actors_[i].role==TrafficActor::Cone) responses_->objects.push_back({int(i),{}});
    }
}

void TrafficSystem::fork_contacts() {
    if (!responses_) return;
    auto saved=responses_;
    enable_contacts();
    *responses_=*saved;
    if (free_) {
        free_=std::make_shared<FreeTraffic>(*free_);
        for (auto& a:actors_) if (a.motion) a.motion=std::make_shared<TrafficMotion>(*a.motion);
    }
    if (calendar_) {
        calendar_=std::make_shared<TrafficCalendar>(*calendar_);
        for (auto& a:actors_) if (a.calendar) a.calendar=calendar_;
    }
}

namespace {
using Actor = TrafficActor;
using Fleet = std::vector<Actor>;
using Schedule = TrafficSchedule;

// 6.x stream(key), using the same unsigned 32-bit arithmetic and UTF-16 code units.
struct Stream {
    std::uint32_t state = 2166136261u;
    explicit Stream(const std::string& seed) {
        for (std::size_t i = 0; i < seed.size();) {
            unsigned c = static_cast<unsigned char>(seed[i++]);
            int n = c < 128 ? 0 : c < 224 ? 1 : c < 240 ? 2 : 3;
            if (n) c &= 127u >> (n + 1);
            while (n-- && i < seed.size()) c = (c << 6) | (seed[i++] & 63);
            if (c > 65535) c = 0xd800 + ((c - 65536) >> 10);
            state = (state ^ c) * 16777619u;
        }
    }
    double operator()() {
        state = state * 1664525u + 1013904223u;
        return state / 4294967296.;
    }
};

Actor body(const JsonValue& j) {
    Actor a;
    a.kind = j.at("kind").as_string();
    a.half_l = j.number_or("halfL", 2.15);
    a.half_w = j.number_or("halfW", .92);
    a.height = j.number_or("height", 0);
    a.model = j.at("model").as_int();
    a.pedal = j.at("pedal").as_int();
    a.lod = j.at("lod").as_int();
    a.signal = j.at("signal").as_int();
    return a;
}

struct Source {
    Actor actor;
    int counts[3]{};
    bool one_way = false, formation = false, park = false, individual_speed = false;
    double lane = 0, gap = 0, sight = 0, sight_dot = 0;
    void road_density(int available) {
        counts[0]=park ? 3 : 4;
        counts[1]=park ? 5 : 7;
        counts[2]=available;
        gap=park ? 27 : 20;
    }
};

bool start_clear(const Actor& a, Vec3 spawn, double countdown, double heading, double sight, double dot) {
    for (double t = -countdown; t <= 2; t += .25) {
        auto p = traffic_position(a, t);
        if (!p) continue;
        double x = p->point.x - spawn.x, z = p->point.z - spawn.z;
        double range = std::hypot(x, z);
        if (range < (a.schedule ? 31 : 28) + a.speed * .125 ||
            (t == -countdown && range < sight && x * std::cos(heading) + z * std::sin(heading) > range * dot))
            return false;
    }
    return true;
}

void road_group(Fleet& fleet, const std::vector<Source>& group, Stream& rnd, int tier, bool race, Vec3 spawn,
                double countdown, double heading) {
    const Source& src = group.front();
    int count = std::min(int(group.size()), src.counts[tier]);
    double speed = src.actor.speed, cycle = src.actor.path->length + src.actor.reentry;
    double plus = speed * (.86 + rnd() * .25), minus = speed * (.86 + rnd() * .25);
    int first = rnd() < .5 ? -1 : 1, buses = 0;
    auto begin = fleet.size();
    for (int i = 0; i < count; i++) {
        bool pair = !src.formation && i % 3 == 1 && (tier == 1 || rnd() < .38) && fleet.size() > begin;
        int direction = pair ? int(fleet.back().direction) : i % 2 ? -first : first;
        std::vector<const Actor*> pool;
        for (const auto& v : group)
            if (v.actor.direction == direction && (v.actor.kind != "bus" || buses < 1)) pool.push_back(&v.actor);
        if (pool.empty()) continue;
        Actor a = *pool[std::size_t(rnd() * pool.size())];
        double pace = direction == 1 ? plus : minus;
        a.speed = src.individual_speed ? a.speed*(pace/speed) : pace;
        for (int j = 0; j < 30; j++) {
            a.start = wrap(pair && !j ? fleet.back().start + direction * (src.park ? 29 : 22) : rnd() * cycle, cycle);
            if (std::any_of(fleet.begin() + begin, fleet.end(), [&](const Actor& b) {
                    double d = std::abs(a.start - b.start);
                    return direction == b.direction && std::min(d, cycle - d) < src.gap;
                }))
                continue;
            if (race && !start_clear(a, spawn, countdown, heading, src.sight, src.sight_dot)) continue;
            fleet.push_back(a);
            buses += a.kind == "bus";
            break;
        }
    }
}

void commute(Fleet& fleet, const Source& src, Stream& rnd, int tier, bool race, Vec3 spawn, double countdown,
             double heading) {
    int count = src.counts[tier], flip = rnd() < .5 ? 1 : -1;
    int forward = src.one_way ? count : (count + int(flip == 1)) / 2;
    Actor a = src.actor;
    for (int sign : {1, -1}) {
        a.direction = sign * flip;
        a.offset = a.direction * src.lane;
        int n = a.direction == 1 ? forward : count - forward;
        if (!n) continue;
        double period = a.schedule->period, spacing = period / n, phase = rnd() * period, previous = 0;
        for (int i = 0; i < n; i++) {
            bool pair = i % 3 == 1 && a.half_w < .5 && rnd() < (tier == 2 ? .86 : .38);
            previous = pair ? previous + 8 / a.speed : phase + spacing * (i + (rnd() - .5) * .14);
            a.start = std::fmod(previous, period);
            if (!race || start_clear(a, spawn, countdown, heading, 110, .66)) fleet.push_back(a);
        }
    }
}

// Event routes choose a stop or junction for this session. Rebuild the speed
// profile only at formation time, retaining the repeated distance at each dwell.
std::shared_ptr<Schedule> timetable(const TrafficPath& path, double speed, double stop, double dwell) {
    auto table = std::make_shared<Schedule>();
    int n = int(std::ceil(path.length / 3.5)), station = stop ? int(std::round(n * stop)) : -1;
    double step = path.length / n, time = 0;
    table->rows.push_back({0, 0});
    for (int i = 1; i <= n; i++) {
        double d = i * step;
        auto a = path.forward(d - 3.5), b = path.forward(d + 3.5);
        double bend = clamp(a.x * b.x + a.z * b.z, 0, 1);
        double brake = station < 0 ? 1 : std::min(1., std::sqrt(std::abs(i - .5 - station) * step / 18));
        time += step / (speed * std::min(brake, mix(.45, 1, bend)));
        table->rows.push_back({time, d});
        if (i == station) table->rows.push_back({time += dwell, d});
    }
    table->period = time + 42 / speed;
    return table;
}

std::size_t dwell_index(const Schedule& schedule) {
    auto& rows = schedule.rows;
    for (std::size_t i = 1; i < rows.size(); i++)
        if (rows[i - 1].distance == rows[i].distance) return i;
    return rows.size();
}

bool safe_site(const TrafficPath& path, double at, bool works, std::vector<world_events::Lease>& reserved) {
    if (path.width < 4.5 || path.width - 1.12 < (works ? 3.6 : 3.2) ||
        std::min(at, path.length - at) < 38 + (works ? 21 : 12))
        return false;
    auto p = path.along(at), f = path.forward(at);
    // A site locks its full approach area for the entire plan, independent
    // of individual service windows. Preserve the original 145 m spacing.
    auto claim=world_events::evaluate(true,{1,1},0,0,{{p.x,p.z},72.5},{},reserved);
    if (claim.phase!=world_events::Phase::Started) return false;
    for (double d = at - 42; d <= at + 25; d += 3.5) {
        auto g = path.forward(d);
        if (g.x * f.x + g.z * f.z < .99) return false;
    }
    reserved.push_back(claim.lease);
    return true;
}

double priority_wait(const Fleet& major, Vec3 junction, double time) {
    auto occupies = [&](const Actor& a, double t) {
        double d = traffic_distance(a, t);
        if (d > a.path->length) return false;
        auto p = a.path->along(d), f = a.path->forward(d);
        return std::hypot(p.x - f.z * a.offset - junction.x, p.z + f.x * a.offset - junction.z) < a.half_l + 3.2;
    };
    double wait = 0;
    for (int slot = 0; slot < 5; slot++) {
        double t = time + wait;
        if (!std::any_of(major.begin(), major.end(), [&](const Actor& a) {
                return occupies(a, t) || occupies(a, t - .5) || occupies(a, t + .5);
            }))
            break;
        wait += 2.6;
    }
    return wait;
}

struct District {
    std::vector<std::shared_ptr<const TrafficPath>> paths;
    JsonValue rules;
    TrafficSites live, history;
    bool authored=false;

    void populate(Fleet& major, int tier, int tide, const std::string& seed, int race_version = 0,
                  const std::shared_ptr<TrafficCalendar>& calendar={},bool timed=false) const {
        if (rules.is_null()) return;
        const auto& sites = race_version==2 || race_version==3 ? history : live;
        Fleet events;
        std::vector<world_events::Lease> reserved;
        double cycle = tier == 0 ? 130 : tier == 1 ? 86 : 63;
        auto driver = [&](const char* kind, int path_id, Actor::Role role, double speed, double start,
                          double lane, double at, double shift, double advance) -> Actor& {
            const auto& models = rules.at("bodies").as_array();
            auto it = std::find_if(models.begin(), models.end(),
                                   [&](const auto& b) { return b.at("kind").as_string() == kind; });
            if (it == models.end()) throw std::runtime_error("Missing traffic event vehicle");
            Actor& a = events.emplace_back(body(*it));
            a.path = paths.at(path_id);
            a.speed = speed;
            a.start = start;
            a.offset = lane;
            a.role = role;
            a.at = at;
            a.shift = shift;
            a.advance = advance;
            a.grace = true;
            a.fade = 18;
            a.collision_opacity = .7;
            return a;
        };
        for (auto& site : rules.at("sites").as_array()) {
            Stream rnd(seed + site.at("via").as_string());
            auto& path = *paths.at(site.at("path").as_int());
            auto& choices = site.at("allow").as_array();
            double total = 0;
            for (auto& choice : choices) total += choice.as_string() == "works" ? 3 : 5;
            double roll = rnd() * total;
            bool works = false;
            for (auto& choice : choices) {
                works = choice.as_string() == "works";
                if ((roll -= works ? 3 : 5) <= 0) break;
            }
            double fraction = site.at("fraction").as_number();
            if (!authored) fraction += (rnd() - .5) * .08;
            // A travelling race must not encounter cones materialising on the road.
            if (race_version && works) continue;
            double at = path.length * fraction;
            if (!safe_site(path, at, works, reserved)) continue;
            bool service = works || (path.width < 5.5 && rnd() < .6);
            double lane = path.width - 1.12, advance = works ? 7 : 6, dwell = works ? 19 : 9,
                   cooldown = works ? 60 : 40;
            auto pilot = timetable(path, 6, fraction, dwell);
            auto index = dwell_index(*pilot);
            if (index == pilot->rows.size()) continue;
            auto stop = pilot->rows[index - 1];
            if (authored) {
                // Keep the timetable's stop time but do not round an authored
                // location to the nearest 3.5 m knot.
                stop.distance=pilot->rows[index-1].distance=pilot->rows[index].distance=at;
            }
            double period = std::max(cycle, pilot->duration() + cooldown), phase = rnd() * period;
            driver(service ? "service" : "shuttle", site.at("path").as_int(), Actor::Pilot, 6, stop.time - phase,
                   std::max(2.55, lane - 3.2), stop.distance, std::min(3.2, lane - 2.55), advance)
                .schedule = pilot;
            if (works) {
                for (int i = 0; i < 4; i++) {
                    double d = stop.distance - (i + 1) * 3.8;
                    auto& cone = driver("service", site.at("path").as_int(), Actor::Cone, 0, -phase, lane - (3 - i) * .28, d, 0, advance);
                    cone.kind = "cone";
                    if (calendar) {
                        cone.calendar=calendar;
                        cone.work_site=int(calendar->sites.size());
                    }
                    cone.barrier = i==3;
                    cone.ballast_first = authored && site.at("ballast").as_bool();
                    cone.model = cone.lod = rules.at("cone").as_int();
                    cone.half_l = cone.half_w = .27;
                    cone.height = .9;
                    cone.grace = false;
                    cone.schedule = std::make_shared<Schedule>(Schedule{{{0, d}, {dwell, d}}, period});
                }
            } else {
                auto slow = timetable(path, 4.75, 0, 0), fast = timetable(path, 8.4, 0, 0);
                period = std::max({period, slow->duration() + cooldown, fast->duration() + cooldown});
                slow->period = fast->period = period;
                driver("shared", site.at("path").as_int(), Actor::Pass, 4.75, at / 4.75 - phase - 3, lane, stop.distance,
                       std::max(-3.2, 2.55 - lane), advance)
                    .schedule = slow;
                driver("ebike", site.at("path").as_int(), Actor::Through, 8.4, at / 8.4 - phase - 1.5, 1.18, stop.distance, 0, advance)
                    .schedule = fast;
            }
            pilot->period = period;
            if (calendar) {
                const auto center=path.along(stop.distance);
                calendar->sites.push_back({{{center.x,center.z},works?18.:8.},{period,dwell},phase,{},{},works});
            }
        }
        auto wave = [&](const JsonValue& group, bool trip,int band=-1) {
            auto& choices = group.as_array();
            Stream rnd(seed + choices.at(0).at("via").as_string());
            auto& road = choices.at(std::size_t(rnd() * choices.size()));
            auto& path = *paths.at(road.at("path").as_int());
            double turn = road.at("turn").as_number(), lane = std::min(2.55, path.width - 1.12);
            double speed = std::find(sites.slow.begin(),sites.slow.end(),road.at("path").as_int())!=sites.slow.end() ? 3.1 : 5.6;
            double phase = rnd() * cycle, gap = tier == 2 ? 1.85 : 2.3;
            auto table = timetable(path, speed, (turn - 9) / path.length, 2.2);
            auto index = dwell_index(*table);
            auto cross =
                std::find_if(table->rows.begin(), table->rows.end(), [&](auto r) { return r.distance >= turn; });
            double period = table->period = table->duration() + 36;
            int groups = std::max(1, int(table->duration() / cycle));
            for (int g = 0; g < groups; g++) {
                double wait = 0;
                for (int i = 0; i < (trip ? 2 : 1) + tier; i++) {
                    double start = phase - i * (gap + 2.2) + g * period / groups;
                    auto& a =
                        driver(i % 2 ? "ebike" : "shared", road.at("path").as_int(), Actor::Yield, speed, start, lane, turn - 9, 0, 5.5);
                    a.schedule = table;
                    if (band>=0) {
                        a.departure_band=band;
                        a.calendar=calendar;
                    }
                    if (index == table->rows.size() || cross == table->rows.end()) continue;
                    a.at = table->rows[index].distance;
                    double arrival = wrap(cross->time - start, period);
                    if (i == 0) wait = priority_wait(major, path.along(turn), arrival);
                    if (!wait || arrival < 6 + wait || period - arrival < 6 + wait) continue;
                    auto delayed = std::make_shared<Schedule>(*table);
                    for (auto j = index; j < delayed->rows.size(); j++) delayed->rows[j].time += wait;
                    a.schedule = delayed;
                }
            }
        };
        if (auto trips=rules.find("trips"); trips && !trips->as_array().empty()) {
            if (timed) {
                const auto& groups=trips->as_array();
                if (groups.size()!=7) throw std::runtime_error("Invalid commute timetable");
                for (int i=0;i<7;++i) wave(groups[i],true,i);
            } else wave(trips->as_array().at(tide),true);
        }
        for (auto& gate : rules.at("gates").as_array()) wave(gate, false);
        // The first site retains its R2/R3 streams and draw order. Each
        // additional site has independent clocks, unrelated to the rider.
        for (std::size_t n=0;race_version && n<sites.stations.size();++n) {
            const auto& site=sites.stations[n];
            const std::string suffix=n ? ":"+std::to_string(n) : "";
            Stream rnd(seed+":station"+suffix);
            const double service_roll=rnd(), crossing=rnd();
            const auto& path=*paths.at(site.out);
            if (service_roll<.66) {
                const double at=site.at;
                // For the early service a later departure means a longer
                // layover. Shifting the arrival would place the parked rider
                // ahead of the shuttle, blocking its approach to the stop.
                const bool early=service_roll<.32;
                auto table=timetable(path,6,at/path.length,5+rnd()*5+(early ? site.phase : 0));
                auto i=dwell_index(*table);
                const auto stop=table->rows.at(i-1);
                const double arrival=early ? rnd()*1.3-1.5 :
                                     site.phase+(service_roll<.48 ? rnd()*1.8 : 25+rnd()*42);
                // Preserve the kerb inset on wider roads, including the
                // parked bike's approach to the overtaking gap.
                const double extra=path.width-4.3;
                driver("shuttle",site.out,Actor::Pilot,6,stop.time-arrival,
                       1.46+extra,stop.distance,1.68,7).schedule=table;
                if (early) {
                    auto bike=timetable(path,5.25,(at-15)/path.length,9+site.phase);
                    auto departure=bike->rows.at(dwell_index(*bike));
                    driver("ebike",site.out,Actor::Depart,5.25,departure.time-(site.phase+.3+rnd()*2.8),
                           2.96+extra,departure.distance,-2.16,4).schedule=bike;
                }
            }
            if (crossing<.74) {
                const auto& cross=*paths.at(site.cross);
                const int sign=crossing<.4 ? -1 : 1;
                const double speed=4.9+rnd()*1.7;
                auto table=timetable(cross,speed,(site.through-sign*10)/cross.length,1.6+rnd()*2);
                auto i=dwell_index(*table);
                double depart=site.phase+7+rnd()*14;
                auto& bike=driver("ebike",site.cross,Actor::Yield,speed,
                                  table->rows.at(sign<0 ? i-1 : i).time-sign*depart,sign*2.,
                                  table->rows.at(i).distance,0,4);
                bike.direction=sign;
                bike.schedule=table;
            }
            if (race_version<3) continue;
            const auto& back=*paths.at(site.back);
            const double stop=site.reverse;
            Stream service(seed+":inbound"+suffix);
            // Independent of the outbound wave and of the rider's
            // position. Late services can also meet a slower rider.
            double arrival=site.phase-2+service()*(tier==0 ? 53 : tier==1 ? 30 : 21);
            const bool shuttle=service()<.36;
            double speed=shuttle ? 5.8 : 5.2+service()*2.4;
            double lane=shuttle ? 1.65+service()*.55 : 1.21+service()*1.2;
            auto inbound_trip=[&](const char* kind,double pace,double offset,double due) {
                auto table=timetable(back,pace,0,0);
                auto it=std::lower_bound(table->rows.begin(),table->rows.end(),stop,
                    [](auto r,double d){return r.distance<d;});
                const auto prev=it-1;
                double phase=mix(prev->time,it->time,(stop-prev->distance)/(it->distance-prev->distance));
                driver(kind,site.back,Actor::Through,pace,phase-due,offset,stop,0,0).schedule=table;
            };
            inbound_trip(shuttle ? "shuttle" : "ebike",speed,lane,arrival);
            if (service()<(tier==2 ? .52 : .2)) {
                double gap=2.4+service()*3.6;
                double pace=6.2+service()*1.6;
                inbound_trip("ebike",pace,lane,arrival+gap);
            }
        }
        if (rules.bool_or("leftHand", false))
            for (auto& a : events) {
                a.offset = -a.offset;
                a.shift = -a.shift;
            }
        major.insert(major.end(), events.begin(), events.end());
    }
};
} // namespace

struct TrafficSystem::Scene {
    std::string id;
    std::uint32_t revision, combined;
    bool extended=false;
    District district;
    std::vector<Source> lines;
    std::vector<std::vector<Source>> groups;
};

static void index_path(TrafficPath& path) {
    for (double d = 0; d <= path.length; d += TrafficPath::block) {
        auto p = path.along(d), q = path.along(d + TrafficPath::block);
        path.bounds.push_back({std::min(p.x,q.x), std::max(p.x,q.x), std::min(p.z,q.z), std::max(p.z,q.z)});
    }
    for (auto& row : path.rows) {
        auto& b = path.bounds[std::min(path.bounds.size()-1, std::size_t(row.distance / TrafficPath::block))];
        b.left = std::min(b.left,row.point.x);
        b.right = std::max(b.right,row.point.x);
        b.top = std::min(b.top,row.point.z);
        b.bottom = std::max(b.bottom,row.point.z);
    }
}

TrafficSystem TrafficSystem::from_map(const MapTraffic& data) {
    TrafficSystem system;
    auto scene=std::make_shared<Scene>();
    scene->id=data.identity;
    scene->revision=2166136261u;
    for (unsigned char c:data.identity) scene->revision=(scene->revision^c)*16777619u;
    auto& district=scene->district;
    district.rules=data.events;
    district.authored=true;
    for (const auto& vehicles:data.groups) {
        if (vehicles.empty() || !vehicles.front().path) throw std::runtime_error("交通路线缺少车型或路径");
        auto path=std::make_shared<TrafficPath>(*vehicles.front().path);
        index_path(*path);
        district.paths.push_back(path);
        auto& group=scene->groups.emplace_back();
        for (const auto& vehicle:vehicles) {
            auto& src=group.emplace_back();
            src.individual_speed=true;
            src.actor=vehicle;
            src.actor.path=path;
            src.road_density(int(vehicles.size()));
        }
    }
    std::vector<world_events::Lease> reserved;
    if (!district.rules.is_null())
        for (const auto& site:district.rules.at("sites").as_array()) {
            const auto& path=*district.paths.at(site.at("path").as_int());
            if (!safe_site(path,path.length*site.at("fraction").as_number(),true,reserved))
                throw std::runtime_error("施工点不满足道路宽度、端距、直线或间距要求");
        }
    system.scene_=std::move(scene);
    return system;
}

void TrafficSystem::load(const std::string& directory, const std::string& map_id) {
    std::ifstream file(directory + '/' + map_id + ".json", std::ios::binary);
    std::ostringstream bytes;
    bytes << file.rdbuf();
    const auto data = std::move(bytes).str();
    auto json = parse_json(data);
    if (json.at("id").as_string() != map_id) throw std::runtime_error("Traffic map mismatch");
    auto scene = std::make_shared<Scene>();
    scene->id = map_id;
    scene->revision = 2166136261u;
    for (unsigned char c : data) scene->revision = (scene->revision ^ c) * 16777619u;
    auto& district = scene->district;
    for (auto& value : json.at("paths").as_array()) {
        auto path = std::make_shared<TrafficPath>();
        path->length = value.at("length").as_number();
        path->width = value.number_or("width", 0);
        auto& rows = value.at("rows").as_array();
        if (rows.size() < 8 || rows.size() % 4 || path->length <= 0) throw std::runtime_error("Invalid traffic path");
        path->rows.reserve(rows.size() / 4);
        for (std::size_t i = 0; i < rows.size(); i += 4)
            path->rows.push_back(
                {rows[i].as_number(), {rows[i + 1].as_number(), rows[i + 2].as_number(), rows[i + 3].as_number()}});
        index_path(*path);
        district.paths.push_back(path);
    }
    if (auto events = json.find("events")) district.rules = *events;
    district.history=TrafficSites::historical(scene->revision);
    std::ifstream sites(directory+"/stations/"+map_id+".json",std::ios::binary);
    if (sites) {
        std::ostringstream raw;
        raw<<sites.rdbuf();
        const auto extension=std::move(raw).str();
        district.live=TrafficSites::read(parse_json(extension),scene->revision,district.rules,district.paths);
        scene->extended=true;
        scene->combined=scene->revision;
        for (unsigned char c:extension) scene->combined=(scene->combined^c)*16777619u;
    } else {
        // Original installations retain the exact R3 behaviour. No new
        // services are inferred on maps without station authoring.
        district.live=district.history;
    }
    for (auto& j : json.at("templates").as_array()) {
        Source src;
        auto& a = src.actor;
        a = body(j);
        a.path = district.paths.at(j.at("path").as_int());
        a.speed = j.at("speed").as_number();
        a.direction = j.number_or("direction", 1);
        a.offset = j.number_or("offset", 0);
        a.loop = j.bool_or("loop", false);
        a.fade = j.number_or("terminalFade", 0);
        a.reentry = j.number_or("reentryDistance", 0);
        a.collision_opacity = j.number_or("collisionOpacity", 0);
        if (auto s = j.find("schedule")) {
            auto schedule = std::make_shared<Schedule>();
            auto& rows = s->at("times").as_array();
            schedule->period = s->at("period").as_number();
            if (rows.size() < 4 || rows.size() % 2 || schedule->period <= 0)
                throw std::runtime_error("Invalid timetable");
            for (std::size_t i = 0; i < rows.size(); i += 2)
                schedule->rows.push_back({rows[i].as_number(), rows[i + 1].as_number()});
            a.schedule = schedule;
            src.lane = j.at("lane").as_number();
            src.one_way = j.bool_or("oneWay", false);
            for (int i = 0; i < 3; i++) src.counts[i] = j.at("counts").as_array().at(i).as_int();
            scene->lines.push_back(src);
        } else {
            src.park = j.bool_or("park", false);
            src.road_density(int(json.at("templates").as_array().size()));
            if (auto f = j.find("formation")) {
                src.formation = true;
                src.counts[0] = f->at("sparse").as_int();
                src.counts[1] = f->at("standard").as_int();
                src.gap = f->at("gap").as_number();
                src.sight = f->at("sightDistance").as_number();
                src.sight_dot = f->at("sightDot").as_number();
            }
            auto& groups = scene->groups;
            auto group =
                std::find_if(groups.begin(), groups.end(), [&](auto& g) { return g.front().actor.path == a.path; });
            if (group == groups.end())
                groups.push_back({src});
            else
                group->push_back(src);
        }
    }
    pitch_ = json.bool_or("pitch", false);
    scene_ = scene;
    roadside_.reset();
    calendar_.reset();
    responses_.reset();
    flow_.reset();
    free_.reset();
    actors_.clear();
    ++generation_;
}

void TrafficSystem::reset_race(int density, Vec3 spawn, double heading, const std::string& course,
                               const std::string& suffix, std::uint32_t nonce) {
    form_race(density, spawn, heading, Stream(course + ":" + suffix + ":" + std::to_string(nonce)).state,
              scene_ && scene_->extended ? 4 : 3);
}

void TrafficSystem::form_race(int density, Vec3 spawn, double heading, std::uint32_t key, int version) {
    reset("off", spawn, true);
    if (!scene_ || density < 1 || density > 3 || (scene_->groups.empty() && scene_->lines.empty())) return;
    if (version>=4 && !scene_->extended) return;
    if (scene_->district.authored && version!=3) return;
    density_ = density;
    flow_ = std::make_shared<RaceFlow>();
    flow_->spawn = spawn;
    flow_->heading = heading;
    flow_->seed = key;
    flow_->revision = version>=4 ? scene_->combined : scene_->revision;
    flow_->version = version;
    const int tier = density - 1;
    const std::string seed = "race:2:" + scene_->id + ":" + std::to_string(key);
    Stream rnd(seed);
    for (auto& group : scene_->groups) road_group(actors_,group,rnd,tier,true,spawn,3,heading);
    for (auto& line : scene_->lines) commute(actors_,line,rnd,tier,true,spawn,3,heading);
    // Choose a trip family once. Never consult the wall clock on a retry or seek.
    scene_->district.populate(actors_,tier,int(rnd()*7),seed,version);
    Stream habit(seed + ":habits");
    Fleet selected;
    selected.reserve(actors_.size());
    struct Footprint { Vec3 center; double radius; };
    std::vector<Footprint> occupied;
    occupied.reserve(actors_.size());
    for (auto& a : actors_) {
        a.motion = std::make_shared<TrafficMotion>();
        a.motion->cruise = 87 + int(habit()*23);
        a.motion->headway = .95 + habit()*.85;
        if (version>=3 && a.role==Actor::Depart) {
            // More cautious riders also leave a wider margin beside the
            // parked shuttle. Stay on the original side of the centreline.
            const double extra=std::max(0.,a.motion->headway-1.4)*1.7;
            a.shift+=std::copysign(std::min(extra,std::max(0.,std::abs(a.offset+a.shift)-.15)),a.shift);
        }
        if (version>=3 && (a.role==Actor::None || a.role==Actor::Through) &&
            a.kind=="shuttle" && !scene_->district.rules.is_null()) {
            // The centre of a scheduled shuttle's lane was only 35% of
            // the half-road. On wide links leave more space at the centre
            // for a turning rider, while retaining the outside cycle lane.
            if (a.role==Actor::None && a.schedule && a.path->width>=4 && a.offset!=0) {
                double room=.42*a.path->width-std::abs(a.offset);
                a.offset+=std::copysign(clamp(room,0.,.3),a.offset);
            }
            for (const auto& b:scene_->district.rules.at("bodies").as_array()) {
                if (b.at("model").as_int()!=a.model) continue;
                a.signal=b.at("signal").as_int();
                a.motion->turning_signal=a.signal>=0;
                break;
            }
        }
        if (!a.loop && (a.fade || a.reentry || a.schedule)) {
            a.fade = std::max(a.fade,18.);
            a.collision_opacity = std::max(.7,a.collision_opacity);
            a.grace = true;
        }
        if (!start_clear(a,spawn,3,heading,0,0)) continue;
        auto p = traffic_position(a,-3);
        if (p) {
            if (std::any_of(occupied.begin(),occupied.end(),[&](const auto& b) {
                double dx=p->point.x-b.center.x, dz=p->point.z-b.center.z;
                double clearance=a.half_l+b.radius+1.;
                return dx*dx+dz*dz < clearance*clearance;
            })) continue;
            occupied.push_back({p->point,a.half_l});
        }
        selected.push_back(std::move(a));
    }
    actors_ = std::move(selected);
    index_roadside();
    enable_contacts();
    flow_->nearby.reserve(actors_.size());
}

void TrafficSystem::reset(const std::string& mode, Vec3 spawn, bool racing, double heading,
                          const std::string& course_id, double countdown, std::optional<std::uint32_t> nonce,
                          int tide, const std::string& suffix, double free_clock,std::optional<double> day_minute,bool local_ride) {
    calendar_.reset();
    responses_.reset();
    flow_.reset();
    free_.reset();
    actors_.clear();
    ++generation_;
    density_=0;
    roadside_.reset();
    if (!scene_ || mode == "off") return;
    int tier = mode == "rush" ? 2 : mode == "standard" ? 1 : 0;
    if (tide < 0 || mode == "auto") {
        const double minute=day_minute && std::isfinite(*day_minute) ? wrap(*day_minute,1440) : 720.;
        if (tide < 0) tide=TrafficCalendar::band(minute);
        if (mode == "auto")
            tier = minute < 390 || minute >= 1320 ? 0
                   : (minute >= 450 && minute < 540) || (minute >= 690 && minute < 780) ||
                           (minute >= 1020 && minute < 1140)
                       ? 2
                       : 1;
    }
    if (!scene_->groups.empty() || !scene_->lines.empty()) density_=tier+1;
    std::string seed =
        racing ? "traffic:1:" + scene_->id + ":" + course_id + ":" + suffix
               : "dc1-" + std::to_string(tide) + "-" + std::to_string(nonce ? *nonce : std::random_device{}());
    Stream rnd(seed);
    for (auto& group : scene_->groups) road_group(actors_, group, rnd, tier, racing, spawn, countdown, heading);
    std::size_t index = 0;
    for (auto& line : scene_->lines) {
        Stream local(seed + ":line:" + std::to_string(index++));
        commute(actors_, line, racing ? rnd : local, tier, racing, spawn, countdown, heading);
    }
    if (racing) { index_roadside(); return; }
    for (auto& a : actors_) {
        a.grace = true;
        if (!a.loop && !a.fade) {
            auto first = a.path->rows.front().point, last = a.path->rows.back().point;
            if (std::hypot(first.x - last.x, first.z - last.z) > 3.5) {
                a.fade = 18;
                a.collision_opacity = .7;
            }
        }
    }
    const bool timed=day_minute && std::isfinite(*day_minute) && density_;
    if (timed || (local_ride && density_)) {
        calendar_=std::make_shared<TrafficCalendar>();
        calendar_->local=local_ride;
    }
    scene_->district.populate(actors_,tier,tide,seed,0,calendar_,timed);
    if (timed) sync_events(free_clock,*day_minute);
    if (timed && local_ride) {
        free_=std::make_shared<FreeTraffic>();
        auto& flow=*free_;
        flow.decisions.seed=Stream(seed).state;
        flow.decisions.revision=scene_->extended?scene_->combined:scene_->revision;
        flow.decisions.nearby.reserve(actors_.size());
        flow.obstacles.reserve(actors_.size()+8);
        for (auto& a:actors_) if (a.role!=TrafficActor::Cone) {
            a.motion=std::make_shared<TrafficMotion>();
            a.motion->headway=1.25;
        }
    }
    index_roadside();
    enable_contacts();
    for (auto& a : actors_) {
        auto p = traffic_position(a, free_clock);
        if (p && std::hypot(p->point.x - spawn.x, p->point.z - spawn.z) < 31) a.reveal = free_clock;
    }
}
} // namespace forzero

#include "world/traffic_share.inc"
