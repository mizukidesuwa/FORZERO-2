#include "race/activities.hpp"
#include "core/atomic_file.hpp"
#include "world/map_library.hpp"
#include "race/rivals.hpp"

#include <bit>
#include <filesystem>
#include <fstream>
#include <numeric>

namespace forzero {
namespace {
using Index = std::size_t;
using Site = const RoadsideLandmark*;
using Phase = ActivityPhase;
using Json = JsonValue;

double distance_xz(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
Vec3 position(Site stop) { return {stop->x, stop->y, stop->z}; }
double distance_sq(Vec3 a, Vec3 b) {
    const double x = a.x - b.x, z = a.z - b.z;
    return x * x + z * z;
}
int counter(const Json& root, const char* key) {
    const double n = root.at(key).as_number();
    if (!(n >= 0 && n <= std::numeric_limits<int>::max() && std::floor(n) == n))
        throw std::runtime_error("Invalid activity count");
    return int(n);
}
void increment(int& n) { if (n < std::numeric_limits<int>::max()) ++n; }
// The existing activity schema preserves arbitrary map and record IDs.
// Reserve a non-map namespace so older profiles work without migration.
bool valid_exploration_key(const std::string& key,bool record) {
    if (!key.starts_with("@explore:")) return true;
    if (record) return key.starts_with("@explore:1:speed:") && key.size()>17;
    return (key.starts_with("@explore:1:roads:") && key.size()>17) ||
           key=="@explore:1:solo" || key=="@explore:1:friends";
}
} // namespace

bool ActivityProgress::load(const std::string& path) {
    try {
        const auto root = parse_json_file(path);
        if (root.string_or("schema", "") != "forzero-activities-v1") return false;
        ActivityProgress result;
        result.wins = counter(root, "wins");
        result.attempts = counter(root, "attempts");
        result.best_streak = counter(root, "bestStreak");
        result.total_deliveries = counter(root, "totalDeliveries");
        if (result.wins > result.attempts || result.best_streak > result.total_deliveries) return false;
        for (const auto& [key, val] : root.at("bestByKey").as_object()) {
            const double time = val.as_number();
            if (!std::isfinite(time) || time <= 0 || key.empty() || !valid_exploration_key(key,true)) return false;
            result.best_ms[key] = time;
        }
        for (const auto& [map, list] : root.at("discovered").as_object()) {
            if (!valid_exploration_key(map,false)) return false;
            auto& found = result.discovered[map];
            for (const auto& id : list.as_array()) {
                auto value = id.as_string();
                if (value.empty()) return false;
                for (const auto& site : roadside_landmarks(map))
                    if (site.name == value) value = site.id;
                found.insert(value);
            }
        }
        *this = std::move(result);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool ActivityProgress::save(const std::string& path) const {
    // Never replace a damaged or newer profile with a freshly initialized one.
    std::error_code ec;
    if (std::filesystem::exists(path,ec) && !ActivityProgress{}.load(path)) return false;
    if (ec) return false;
    Json best = Json::make_object(), seen = Json::make_object();
    for (const auto& [key, time] : best_ms) best.set(key, Json::make_number(time));
    for (const auto& [map, sites] : discovered) {
        Json::Array ids;
        for (const auto& id : sites) ids.push_back(Json::make_string(id));
        seen.set(map, Json::make_array(std::move(ids)));
    }
    const auto root = Json::make_object({
        {"schema", Json::make_string("forzero-activities-v1")},
        {"wins", Json::make_number(wins)}, {"attempts", Json::make_number(attempts)},
        {"bestByKey", std::move(best)}, {"discovered", std::move(seen)},
        {"bestStreak", Json::make_number(best_streak)}, {"totalDeliveries", Json::make_number(total_deliveries)}
    });
    const auto dir = std::filesystem::path(path).parent_path();
    if (!dir.empty()) std::filesystem::create_directories(dir, ec);
    if (ec) return false;
    AtomicFile file(path, std::ios::out);
    file.stream() << to_json_string(root) << '\n';
    return file.commit(&ec);
}

bool ActivitySaveSession::open(const std::string& path, ActivityProgress& progress) {
    path_ = path;
    dirty_ = protected_ = false;
    if (path_.empty()) return true;
    std::error_code ec;
    const bool exists = std::filesystem::exists(path_, ec);
    protected_ = !!ec || (exists && !progress.load(path_));
    return !protected_;
}

bool ActivitySaveSession::flush(const ActivityProgress& progress) {
    if (protected_) return false;
    if (!dirty_) return true;
    if (!progress.save(path_)) return false;
    dirty_ = false;
    return true;
}

double ActivitySession::random() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return rng_ / 4294967296.;
}

// Keep deterministic traversal order for ties between equally close roads.
void ActivitySession::bind_network(const WorkshopNetwork* graph, MapFeatures features) {
    features_ = features;
    network_ = graph != nullptr;
    if (!graph) return;
    if (!features_.largest_network()) {
        navigation_edges_.resize(graph->edges_.size());
        std::iota(navigation_edges_.begin(), navigation_edges_.end(), Index{0});
        return;
    }
    std::vector<bool> seen(graph->points_.size());
    for (Index node = 0; node < seen.size(); ++node) {
        if (seen[node]) continue;
        std::vector<Index> queue{node}, links;
        seen[node] = true;
        for (Index j = 0; j < queue.size(); ++j) {
            for (Index i : graph->outgoing_[queue[j]]) {
                const auto& edge = graph->edges_[i];
                if (edge.workshop_only && features_.street_navigation()) continue;
                links.push_back(i);
                if (!seen[edge.to]) queue.push_back(edge.to);
                seen[edge.to] = true;
            }
        }
        if (links.size() > navigation_edges_.size()) navigation_edges_ = std::move(links);
    }
}

// race/chase-evade.js. Only the start node is subject to navigation restrictions.
bool ActivitySession::pick_edge(const WorkshopNetwork& g, Index node, Vec3 hunter) {
    const auto& outgoing = g.outgoing_[node];
    if (outgoing.empty()) return false;
    const auto* previous = recent_.empty() ? nullptr : &g.edges_[edge_];
    const bool skip_reverse = previous && std::any_of(outgoing.begin(), outgoing.end(),
        [&](Index i) { return g.edges_[i].to != previous->from; });
    const Vec3 origin = g.points_[node];
    const double d = distance_xz(hunter, origin);
    double best = -INFINITY;
    for (Index i : outgoing) {
        const auto& edge = g.edges_[i];
        if (skip_reverse && edge.to == previous->from) continue;
        double away = 0, turn = 0;
        if (d > 1) {
            const Vec3 next = g.points_[edge.to];
            const double len = distance_xz(next, origin);
            if (len > 0)
                away = -((next.x-origin.x)/len*((hunter.x-origin.x)/d)
                       + (next.z-origin.z)/len*((hunter.z-origin.z)/d));
        }
        if (previous) {
            const Vec3 a = previous->exit, b = edge.entry;
            turn = 1 - std::max(-1., a.x*b.x + a.y*b.y + a.z*b.z);
        }
        const bool repeat = std::find(recent_.begin(), recent_.end(), edge.base) != recent_.end();
        const double score = away * (d < 50 ? 2.1 : 1.3) + turn * (d < 50 ? 1.15 : .55)
                           - (repeat ? 1.6 : 0) + (random() - .5) * .22;
        if (score > best) {
            best = score;
            edge_ = i;
        }
    }
    edge_dist_ = 0;
    recent_.push_back(g.edges_[edge_].base);
    if (recent_.size() > 3) recent_.erase(recent_.begin());
    return true;
}

void ActivitySession::advance(double ms, Vec3 hunter, MapWorldQuery& world, const WorkshopNetwork* g) {
    if (!network_) {
        runner_ms_ += ms * pace_;
        const double lap = std::max(1000., reference_->time_ms);
        const double at = loop_ && runner_ms_ < limit_ms_ ? std::fmod(runner_ms_, lap) : std::min(lap, runner_ms_);
        runner_ = sample_ghost_at(*reference_, at, world);
        return;
    }
    if (phase_ == Phase::Chasing) runner_ms_ += ms;
    double remaining = speed_ * (ms / 1000);
    travel_ += remaining;
    while (remaining > 0) {
        const auto& edge = g->edges_[edge_];
        const double left = edge.span - edge_dist_;
        if (remaining < left) {
            edge_dist_ += remaining;
            break;
        }
        remaining -= left;
        if (!pick_edge(*g, edge.to, hunter)) {
            edge_dist_ = edge.span;
            break;
        }
    }
    const auto& edge = g->edges_[edge_];
    const double u = clamp(edge_dist_ / std::max(1., edge.span), 0, 1);
    const auto at = [&](double t) { return g->edge_point(edge_, mix(edge.start, edge.end, clamp(t, 0, 1))); };
    Vec3 pos = at(u);
    const Vec3 prev = at(u-.02), next = at(u+.02), ahead = at(u+.06);
    const double heading = std::atan2(next.z - prev.z, next.x - prev.x);
    const double diff = wrap_angle(std::atan2(ahead.z - pos.z, ahead.x - pos.x) - heading);
    pos = world.course_ground(edge.elevated, {pos.x, kRoadY, pos.z});
    runner_ = GhostPose{pos, heading, speed_, travel_, clamp(diff * 2.2, -.85, .85), vehicle_};
}

// R1 routes use the same course benchmark as the team race. Keep the
// canonical forward code as identity across renames and reimports.
bool ActivitySession::start_chase(MapWorldQuery& world, const CustomRoute& workshop, VehicleId vehicle,
                                  bool strong, std::uint32_t seed, const std::string& environment,
                                  const ActivityProgress& progress, const WorkshopNetwork* network,
                                  const RunRecord* pb, bool unranked) {
    if (running() || !network || workshop.official || workshop.waypoints.size() < 2 ||
        workshop.gates.size() < 2 || workshop.campus != world.campus() ||
        workshop.map_revision != world.map_revision()) return false;
    const auto gold = workshop_gold_ms(workshop,world,vehicle);
    if (!gold) return false;
    const Vec3 a = workshop.gates.front().pos, b = workshop.gates.back().pos;
    OfficialCourse course{workshop,workshop.route_code,workshop.reversed,
                          std::hypot(a.x-b.x,a.y-b.y,a.z-b.z) <= .6,true,workshop.laps,{},{}};
    auto& times = vehicle == VehicleId::Bike ? course.bike : course.trail;
    times.gold_ms = *gold;
    times.author_ms = std::round(*gold * .90 / 10) * 10;
    return start_chase(world,course,vehicle,strong,seed,environment,progress,network,pb,unranked);
}

// race/chase-activity.js and race/chase.js. Countdown advances the runner but
// holds the hunter. Rejoining adds time to the result, never to the evader.
bool ActivitySession::start_chase(MapWorldQuery& world, const OfficialCourse& course, VehicleId vehicle,
                                  bool strong, std::uint32_t seed, const std::string& environment,
                                  const ActivityProgress& progress, const WorkshopNetwork* network,
                                  const RunRecord* pb, bool unranked) {
    const auto& route = course.route;
    if (running() || world.campus() != route.campus || world.map_revision() != route.map_revision ||
        (network && !network->matches(world))) return false;
    const auto& times = course.targets(vehicle);
    const bool own = strong && pb && pb->samples.size() >= 2 && pb->time_ms > 0 &&
        pb->route_id == route.id && pb->campus == route.campus && pb->vehicle == vehicle;
    double target = strong ? times.author_ms : times.gold_ms;
    if (own) target = std::min(target, pb->time_ms);
    if (!(target > 0) || !std::isfinite(target)) return false;
    stop();
    campus_ = route.campus;
    revision_ = route.map_revision;
    strong_ = strong;
    unranked_ = unranked;
    vehicle_ = vehicle;
    loop_ = course.loop;
    rng_ = seed ? seed : 1;
    countdown_ms_ = 3000;
    key_ = destination(campus_,revision_) + ":" + course.base_id + (vehicle == VehicleId::Bike ? ":bike" : ":trail");
    if (course.reverse) key_ += ":rev";
    if (course.laps > 1) key_ += ":" + std::to_string(course.laps) + "lap";
    key_ += strong ? ":v3:strong" : ":v3:standard";
    if (!environment.empty()) key_ += ":" + environment;
    if (auto it = progress.best_ms.find(key_); it != progress.best_ms.end()) best_ms_ = it->second;

    const double seconds = target / 1000;
    const double lead_ms = 1000 * (strong ? clamp(seconds * .11, 2, 7) : clamp(seconds * .09, 1.5, 5));
    const Vec3 spawn = route.start_pos;
    bind_network(network,world.features());
    if (network_) {
        std::vector<bool> usable(network->points_.size());
        for (auto i : navigation_edges_) usable[network->edges_[i].from] = true;
        double best = INFINITY;
        Index start = 0;
        for (Index i = 0; i < usable.size(); ++i) {
            if (!usable[i]) continue;
            const double d = distance_sq(network->points_[i], spawn);
            if (d < best) { best = d; start = i; }
        }
        network_ = std::isfinite(best) && pick_edge(*network, start, spawn);
    }
    if (network_) {
        speed_ = std::max(6., route.length_m / std::max(10., seconds));
        limit_ms_ = std::max(15000., target * (loop_ ? 2 : 1));
        advance(lead_ms, spawn, world, network);
    } else {
        // An older time can still set the pace, but not the runner's position on this map.
        if (own && pb->can_replay(route,vehicle)) reference_ = *pb;
        else if(!route.package_distances.empty()) reference_=package_benchmark(route,world,vehicle);
        else reference_ = rival_benchmark(route, vehicle);
        if (!reference_ || reference_->samples.size() < 2 || !(reference_->time_ms > 0)) {
            stop();
            return false;
        }
        pace_ = reference_->time_ms / target;
        limit_ms_ = std::max(1000., reference_->time_ms) * (loop_ ? 2 : 1);
        runner_ms_ = std::min(reference_->time_ms * .28, lead_ms * pace_);
        advance(0, spawn, world, nullptr);
    }
    phase_ = Phase::HeadStart;
    return true;
}

void ActivitySession::break_lock(ChaseReview::Reason reason) {
    if (lock_ms_>0) review_.last_break=ChaseReview::Break{elapsed_ms_,lock_ms_,reason};
    lock_ms_=0;
}

ActivityEvent ActivitySession::step_chase(double ms, Vec3 hunter, MapWorldQuery& world, ActivityProgress& progress,
                                           const WorkshopNetwork* network) {
    ActivityEvent event;
    advance(ms, hunter, world, network);
    if (countdown()) {
        const double before = std::ceil(countdown_ms_ / 1000);
        countdown_ms_ = std::max(0., countdown_ms_ - ms);
        if (countdown_ms_ == 0) {
            phase_ = Phase::Chasing;
            event.go = true;
        } else if (std::ceil(countdown_ms_ / 1000) < before) event.countdown_tick = true;
        return event;
    }
    elapsed_ms_ += ms;
    if (ping_) ping_->age_ms += ms;
    visible_ = false;
    if (runner_) {
        const auto p = runner_->position;
        distance_ = distance_xz(hunter, p);
        visible_ = distance_ <= (strong_ ? 23 : 28) && std::abs(p.y - hunter.y) <= 1.6;
        const double n = std::max(2., std::ceil(distance_ / .7));
        for (int i = 1; visible_ && i < n; ++i) {
            const double u = i / n;
            visible_ = !world.is_camera_blocked(mix(hunter.x,p.x,u), mix(hunter.z,p.z,u), 0, mix(hunter.y,p.y,u)+1.1);
        }
        if (visible_) {
            const auto* mark = nearest_roadside_landmark(roadside_landmarks(campus_, revision_), p.x, p.z);
            ping_ = ChasePing{p, runner_->heading, 0, mark ? mark->name : std::string_view{}};
            review_.sight_ms=elapsed_ms_;
            review_.landmark=ping_->landmark;
        }
    }
    const bool close = visible_ && distance_ <= (strong_ ? 3 : 3.5);
    if (close) lock_ms_+=ms;
    else if (lock_ms_>0) {
        using Why=ChaseReview::Reason;
        if (!runner_ || visible_ || distance_>(strong_?23:28)) break_lock(Why::Distance);
        else if (std::abs(runner_->position.y-hunter.y)>1.6) break_lock(Why::Height);
        else break_lock(Why::Obstructed);
    }
    const bool caught = close && (distance_ <= .85 || lock_ms_ >= 650);
    if (!caught && runner_ && runner_ms_ < limit_ms_) return event;
    phase_ = caught ? Phase::Caught : Phase::Escaped;
    visible_ = caught;
    event.finished = true;
    if (!unranked_) {
        event.save = true;
        increment(progress.attempts);
        if (caught) {
            increment(progress.wins);
            auto& best = progress.best_ms[key_];
            new_best_ = best <= 0 || elapsed_ms_ < best;
            if (new_best_) best = elapsed_ms_;
            best_ms_ = best;
        }
    }
    return event;
}

std::optional<GhostPose> ActivitySession::visible_runner() const {
    return phase_ == Phase::Chasing && visible_ ? runner_ : std::nullopt;
}

std::optional<ChasePing> ActivitySession::ping() const {
    return phase_ == Phase::Chasing && !visible_ && ping_ && ping_->age_ms < 4200 ? ping_ : std::nullopt;
}


namespace {
struct SafePose { Vec3 p; double heading; };

// tools/activities/export.mjs stores independent rows with a heading on five
// maps. The three campus surveys instead store distance along each lane,
// resetting to zero at every new lane so segments never join across streets.
std::optional<SafePose> safe_road(MapWorldQuery& world, Vec3 from) {
    if (world.features().road_recovery()) {
        auto pose=world.road_recovery(from);
        if (!pose) return {};
        return SafePose{{pose->x,world.ride_elevation(pose->x,pose->z)+kRoadY,pose->z},pose->heading};
    }
    static_assert(std::endian::native == std::endian::little);
    const auto& map = world.campus();
    if (map.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos) return {};
    std::ifstream file("assets/maps/" + map + "/rejoin.fzsp", std::ios::binary);
    const std::string expected = "FZSP1:" + map + ":" + world.map_revision() + "\n";
    std::string header(expected.size(),'\0');
    if (!file.read(header.data(),std::streamsize(header.size())) || header != expected) return {};
    double drop;
    std::uint32_t count, recovery;
    if (!file.read(reinterpret_cast<char*>(&drop),sizeof(drop)) ||
        !file.read(reinterpret_cast<char*>(&count),sizeof(count)) ||
        !file.read(reinterpret_cast<char*>(&recovery),sizeof(recovery)) ||
        !std::isfinite(drop) || drop < 0 || count < 2 || count > 1000000 || recovery > 1024) return {};
    struct Row { Vec3 p; double value; };
    static_assert(sizeof(Row)==sizeof(double)*4);
    std::vector<Row> rows(count+recovery);
    if (!file.read(reinterpret_cast<char*>(rows.data()), std::streamsize(rows.size()*sizeof(Row)))) return {};
    for (auto [p,v] : rows)
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || !std::isfinite(v)) return {};
    double best = INFINITY;
    if (!drop) {
        // geometry.js nearestPathSpot, including the map-package-scene.js
        // recovery list for unsafe Hong Kong centreline positions.
        auto nearest = [&](Index begin, Index end) {
            Row choice = rows[begin];
            double minimum = INFINITY;
            for (Index i=begin; i<end; ++i) {
                const auto d = distance_sq(from, rows[i].p);
                if (d < minimum) { choice = rows[i]; minimum = d; }
            }
            return choice;
        };
        auto row = nearest(0,count);
        if (std::abs(row.value) > kPi && recovery) row = nearest(count,rows.size());
        if (std::abs(row.value) > kPi) return {};
        return SafePose{row.p,row.value};
    }

    // maps/campuses/layout.js nearest. Restrict candidates to the occupied
    // level only within the covered part of a tunnel.
    const bool covered = world.flyover_at(from.x,from.z) == kCityAsphalt;
    Index segment = 0;
    double station = 0;
    for (Index i=1; i<count; ++i) {
        const auto& a = rows[i-1];
        const auto& b = rows[i];
        const double span = b.value - a.value;
        if (span <= 0) continue;
        const double dx = b.p.x-a.p.x, dz = b.p.z-a.p.z;
        if (covered && world.course_deck_at(from.x,from.z,{dx,0,dz}).has_value() != (from.y > -drop/2)) continue;
        const double u = from.x-a.p.x, v = from.z-a.p.z;
        const double t = clamp((u*dx + v*dz)/(span*span),0,1);
        const double gap = (u-t*dx)*(u-t*dx) + (v-t*dz)*(v-t*dz);
        if (gap < best) {
            best = gap;
            station = a.value + t*span;
            segment = i;
        }
    }
    if (!segment) return {};
    Index first = segment-1, last = segment;
    while (first && rows[first].value > 0) --first;
    while (last+1 < count && rows[last+1].value > 0) ++last;
    const auto along = [&](double d) {
        d = clamp(d,0,rows[last].value);
        Index i = first+1;
        while (i < last && rows[i].value < d) ++i;
        const auto a = rows[i-1], b = rows[i];
        const auto t = (d-a.value)/std::max(b.value-a.value,.0001);
        return Vec3{mix(a.p.x,b.p.x,t),mix(a.p.y,b.p.y,t),mix(a.p.z,b.p.z,t)};
    };
    Vec3 p = along(station);
    const auto a = along(station-.67), b = along(station+.67);
    const Vec3 f{b.x-a.x,0,b.z-a.z};
    if (world.course_deck_at(p.x,p.z,f) != kCityAsphalt) p.y += world.ride_elevation(p.x,p.z);
    return SafePose{p,std::atan2(f.z,f.x)};
}
} // namespace

bool TimeTrialSession::return_to_road(Rider& rider,MapWorldQuery& world,const SimParams& params) {
    if(phase_!=TrialPhase::FreeRide) return false;
    const auto pose=safe_road(world,rider.position);
    if(!pose) return false;
    const auto held=rider.skill_held,locked=rider.boost_locked;
    const auto cooldown=rider.rocket_time;
    relocate_rider(rider,pose->p,pose->heading,params);
    rider.skill_held=held;
    rider.boost_locked=locked;
    rider.rocket_time=cooldown;
    return true;
}

bool TimeTrialSession::recover_hazard(Rider& rider, MapWorldQuery& world, const SimParams& params, bool timed) {
    if (!rider.hazard) return false;
    const bool falling=*rider.hazard=="cliff" && rider.drop_origin;
    rider.hazard.reset();
    if (falling) return false;
    return recover_pose(rider,world,params,timed && phase_==TrialPhase::Racing);
}

bool TimeTrialSession::return_to_track(Rider& rider,MapWorldQuery& world,const SimParams& params) {
    if (phase_!=TrialPhase::Racing) return false;
    return recover_pose(rider,world,params,true);
}

bool TimeTrialSession::recover_pose(Rider& rider,MapWorldQuery& world,const SimParams& params,bool racing) {
    const auto origin=rider.recovery_origin.value_or(rider.position);
    std::optional<SafePose> pose;
    if (racing) {
        record_sample(elapsed_ms_,rider,world);
        // Reuse actual road positions since the last split. Never jump onto
        // another branch at a crossing or sweep a timing gate on teleport.
        const double split=splits_ms_.empty()?0:splits_ms_.back();
        for (auto it=samples_.rbegin(); it!=samples_.rend() && it->t_ms>=split; ++it) {
            if (rider.travel-it->travel<3.1 || !world.safe_to_ride(it->x,it->z,true,false) ||
                world.surface_kind_at(it->x,it->z,true,false)=="grass") continue;
            if (next_gate_<int(route_.gates.size())) {
                const auto& next=route_.gates[next_gate_].pos;
                if (std::hypot(next.x-it->x,next.z-it->z)<6.1) continue;
            }
            pose=SafePose{{it->x,world.ride_elevation(it->x,it->z)+kRoadY,it->z},it->heading};
            break;
        }
        if (!pose && next_gate_>0 && next_gate_<=int(route_.gates.size())) {
            const auto& gate=route_.gates[next_gate_-1];
            pose=SafePose{gate.pos,std::atan2(gate.forward.z,gate.forward.x)};
            pose->p.y+=gate.rise;
        }
        if (!pose) pose=SafePose{route_.start_pos,route_.start_heading};
    } else pose=safe_road(world,origin);
    if (!pose && !world.spawns().empty()) {
        const auto& spawn=world.spawns().front();
        pose=SafePose{{spawn.x,world.ride_elevation(spawn.x,spawn.z)+kRoadY,spawn.z},spawn.heading};
    }
    if (!pose) return false;
    const auto held=rider.skill_held, locked=rider.boost_locked;
    const auto cooldown=rider.rocket_time;
    relocate_rider(rider,pose->p,pose->heading,params);
    rider.skill_held=held;
    rider.boost_locked=locked;
    rider.rocket_time=cooldown;
    rider.speed=rider.lateral_speed=rider.yaw_rate=rider.steering=rider.throttle=rider.brake=0;
    rider.airtime=rider.landing_impulse=rider.contact_impulse=rider.previous_rise=0;
    rider.terrain_contact={};
    rider.has_suspension=false;
    rider.in_puddle=false;
    const auto& p=rider.position;
    rider.last_road_surface=rider.surface_kind=world.surface_kind_at(p.x,p.z,true,p.y-world.ride_elevation(p.x,p.z)>.4);
    rider.paved=rider.surface_kind=="paved";
    if (racing) {
        missed_=GateMiss::None;
        if (speed_) speed_->interrupt();
        elapsed_ms_+=2000;
        record_sample(elapsed_ms_,rider,world);
        next_sample_ms_=elapsed_ms_+sample_interval_ms_;
    }
    return true;
}

bool ActivitySession::rejoin(Rider& rider, MapWorldQuery& world) {
    if (phase_ != Phase::Chasing || world.campus() != campus_ || world.map_revision() != revision_) return false;
    const auto pose = safe_road(world,rider.position);
    if (!pose) return false;
    const auto [safe,heading] = *pose;
    rider.position = safe;
    rider.heading = heading;
    rider.speed = rider.yaw_rate = rider.throttle = rider.brake = 0;
    break_lock(ChaseReview::Reason::Rejoin);
    elapsed_ms_ += 2000;
    if (ping_) ping_->age_ms += 2000;
    return true;
}

bool at_courier_stop(Vec3 pos, const RoadsideLandmark& site) {
    return std::abs(pos.y-site.y) < 3 && distance_xz(pos, position(&site)) <= 7.8;
}

// race/courier.js. Pick a fresh order from the remaining sites after each
// delivery. Avoid short hops when possible and bias toward unvisited stops.
void ActivitySession::replenish(Vec3 pos, const ActivityProgress& progress) {
    const auto sites = roadside_landmarks(campus_, revision_);
    const auto discovered = progress.discovered.find(destination(campus_,revision_));
    while (orders_.size() < 3) {
        std::vector<Site> pool, distant, unseen;
        for (const auto& site : sites) {
            if (at_courier_stop(pos, site) || std::find(orders_.begin(), orders_.end(), &site) != orders_.end()) continue;
            pool.push_back(&site);
            if (distance_xz(pos, position(&site)) >= 90) distant.push_back(&site);
        }
        if (pool.empty()) break;
        if (!distant.empty()) pool.swap(distant);
        for (Site site : pool) {
            if (features_.ephemeral_stops() || discovered == progress.discovered.end() ||
                !discovered->second.contains(std::string(site->id))) unseen.push_back(site);
        }
        if (!unseen.empty() && random() < .72) pool.swap(unseen);
        orders_.push_back(pool[Index(random() * double(pool.size()))]);
    }
}

double ActivitySession::allowance(const Rider& rider) const {
    const double cruise = std::max(3.6, rider.bike.road_speed * .65);
    const double detour = features_.long_detours() ? 2.1 : 1.75;
    // Choosing a distant order must never grant extra time, even if the
    // rider happens to deliver a different order first.
    const auto* automatic = priority_ ? nearest_order(rider.position) : target_;
    const double climb = std::max(0., automatic->y - rider.position.y);
    const double distance = std::sqrt(distance_sq(rider.position, position(automatic)));
    return std::ceil(std::max(18., distance / cruise * (detour - std::min(.15, deliveries_ * .015)) + climb * .55 + 12));
}

bool ActivitySession::start_courier(MapWorldQuery& world, const Rider& rider, const ActivityProgress& progress,
                                    const WorkshopNetwork* network, std::string_view target_id, std::string_view event_seed) {
    return begin_courier(world, rider, progress, network, target_id, event_seed, false);
}

bool ActivitySession::start_story_courier(MapWorldQuery& world, const Rider& rider, const ActivityProgress& progress,
                                          const WorkshopNetwork* network, std::string_view target_id) {
    return !target_id.empty() && begin_courier(world, rider, progress, network, target_id, {}, true);
}

bool ActivitySession::begin_courier(MapWorldQuery& world, const Rider& rider, const ActivityProgress& progress,
                                    const WorkshopNetwork* network, std::string_view target_id,
                                    std::string_view event_seed, bool story) {
    if (running() || (network && !network->matches(world))) return false;
    const auto sites = roadside_landmarks(world.campus(), world.map_revision());
    if (sites.empty()) return false;
    Site requested = nullptr;
    if (!target_id.empty()) {
        for (const auto& site : sites) if (target_id == site.id) requested = &site;
        if (!requested || (!story && at_courier_stop(rider.position, *requested))) return false;
    } else if (std::all_of(sites.begin(), sites.end(), [&](const auto& site) {
        return at_courier_stop(rider.position, site);
    })) return false;
    stop();
    campus_ = world.campus();
    revision_ = world.map_revision();
    bind_network(network,world.features());
    const auto pos = rider.position;
    const auto snap = [](double x) { return std::to_string(int(std::floor(x * 10 + .5))); };
    const auto seed = campus_ + ":" + (event_seed.empty() ? campus_ : std::string(event_seed)) +
                      ":" + snap(pos.x) + ":" + snap(pos.z);
    rng_ = 2166136261u;
    for (unsigned char c : seed) rng_ = (rng_ ^ c) * 16777619u;
    fixed_ = requested != nullptr;
    if (fixed_) orders_.push_back(requested);
    else replenish(pos, progress);
    must_leave_stop_ = story && at_courier_stop(pos, *requested);
    phase_ = Phase::Delivering;
    collisions_ = rider.traffic.impacts + rider.rival_impacts;
    navigate(rider, world, network);
    remaining_ = allowance(rider);
    return true;
}

ActivityEvent ActivitySession::step_courier(double dt, const Rider& rider, MapWorldQuery& world,
                                             ActivityProgress& progress, const WorkshopNetwork* network) {
    ActivityEvent event;
    elapsed_ms_ += dt * 1000;
    remaining_ = std::max(0., remaining_ - dt);
    if (!fixed_) {
        const int count = rider.traffic.impacts + rider.rival_impacts;
        const bool hit = count > collisions_;
        collisions_ = count;
        if ((hit || rider.contact_impulse >= .78) && elapsed_ms_ >= cooldown_) {
            event.penalty_sec = hit ? 3. : 1.5;
            remaining_ = std::max(0., remaining_ - event.penalty_sec);
            cooldown_ = elapsed_ms_ + 1800;
        }
    }
    const auto pos = rider.position;
    const auto here = [&](Site site) { return at_courier_stop(pos, *site); };
    if (must_leave_stop_ && !here(target_)) must_leave_stop_ = false;
    const auto arrived = must_leave_stop_ ? orders_.end() : std::find_if(orders_.begin(), orders_.end(), here);
    // The source awards an arrival even on the last step of the timer.
    if (arrived != orders_.end()) {
        const auto delivered = *arrived;
        event.stop = delivered;
        event.delivered = event.save = true;
        increment(deliveries_);
        increment(progress.total_deliveries);
        progress.best_streak = std::max(progress.best_streak, deliveries_);
        if (!features_.ephemeral_stops()) progress.discovered[destination(campus_,revision_)].insert(std::string(delivered->id));
        // Overlapping delivery areas on player maps still count as one arrival.
        if (priority_ && here(priority_)) priority_=nullptr;
        std::erase_if(orders_, here);
        if (!fixed_) replenish(pos, progress);
        if (!orders_.empty()) {
            navigate(rider, world, network);
            remaining_ = std::max(remaining_ + 6., allowance(rider));
            return event;
        }
        phase_ = Phase::Delivered;
    } else if (remaining_ <= 0) {
        phase_ = Phase::Timeout;
    } else {
        navigate(rider, world, network);
        return event;
    }
    event.finished = true;
    must_leave_stop_ = false;
    orders_.clear();
    target_ = priority_ = nullptr;
    guide_ = {};
    remaining_ = 0;
    return event;
}

ActivityEvent ActivitySession::step(double dt_sec, const Rider& rider, MapWorldQuery& world,
                                     ActivityProgress& progress, const WorkshopNetwork* network) {
    if (!running()) return {};
    if (world.campus() != campus_ || world.map_revision() != revision_ ||
        (network_ && (!network || !network->matches(world)))) {
        stop();
        return {};
    }
    if (!(dt_sec > 0) || !std::isfinite(dt_sec)) return {};
    return chase() ? step_chase(dt_sec * 1000, rider.position, world, progress, network)
                   : step_courier(dt_sec, rider, world, progress, network);
}


const RoadsideLandmark* ActivitySession::nearest_order(Vec3 pos) const {
    return *std::min_element(orders_.begin(), orders_.end(), [&](Site a, Site b) {
        return distance_sq(pos, position(a)) < distance_sq(pos, position(b));
    });
}

bool ActivitySession::prioritize(std::size_t index, const Rider& rider, MapWorldQuery& world,
                                 const WorkshopNetwork* graph) {
    if (!can_prioritize() || index>=orders_.size() || campus_!=world.campus() ||
        revision_!=world.map_revision() || (network_ && (!graph || !graph->matches(world)))) return false;
    priority_=priority_==orders_[index] ? nullptr : orders_[index];
    navigate(rider,world,graph);
    return true;
}

void ActivitySession::navigate(const Rider& rider, MapWorldQuery& world, const WorkshopNetwork* g) {
    target_=priority_ ? priority_ : nearest_order(rider.position);
    update_guide(rider,world,g,position(target_));
}

// Near a roadside stop the remaining centreline can already be behind the
// rider. Only shorten it over a clear, continuous ground-level approach.
static constexpr double approach_limit=20;

static bool clear_approach(MapWorldQuery& world,Vec3 from,Vec3 goal,double distance,double stop_radius=0) {
    if (distance>approach_limit || std::abs(goal.y-from.y)>=1.05) return false;
    // A surveyed stop can be just off the pavement. Only the tail inside
    // its arrival circle may cross grass, never a shortcut between roads.
    const bool verge=stop_radius>0 && world.surface_kind_at(goal.x,goal.z,false,false)=="grass";
    if (verge && distance>stop_radius) {
        // Do not let the sample interval straddle the edge of the circle.
        const auto t=stop_radius/distance;
        if (world.surface_kind_at(std::lerp(goal.x,from.x,t),std::lerp(goal.z,from.z,t),false,false)!="paved")
            return false;
    }
    const int n=std::max(1,int(std::ceil(distance/(verge ? .25 : .45))));
    bool on_grass=false;
    for (int i=0;i<=n;++i) {
        const double t=double(i)/n;
        const double x=std::lerp(from.x,goal.x,t),z=std::lerp(from.z,goal.z,t);
        const double y=std::lerp(from.y,goal.y,t);
        if (std::abs(world.ride_elevation(x,z)+kRoadY-y)>.3 || !world.safe_to_ride(x,z,false,false) ||
            world.is_tree_blocked(x,z,verge ? .8 : .42) || world.is_camera_blocked(x,z,.42,y+.45)) return false;
        if (auto deck=world.flyover_at(x,z); deck && std::abs(*deck-y)>=1.05) return false;
        const auto surface=world.surface_kind_at(x,z,false,false);
        if (surface=="paved" && !on_grass) continue;
        if (!verge || surface!="grass" || (1-t)*distance>stop_radius) return false;
        on_grass=true;
    }
    return true;
}

// Forecast the same final turn as the live guide. Keep a full waypoint
// advance between turns, and never shorten a leg through a wall or deck.
static void finish_stop_approach(MapWorldQuery& world,std::vector<Vec3>& line,Vec3 goal,
                                 double radius,double advance) {
    if (line.size()<3) return;
    auto foot=line.back();
    const auto offset=distance_xz(foot,goal);
    if (offset<=advance || offset>approach_limit) return;
    auto entry=line[line.size()-2];
    const Vec3 forward{foot.x-entry.x,0,foot.z-entry.z};
    if (offset<=radius) {
        // The last road point is itself a usable stop on the shoulder.
        foot.y=world.ride_elevation(foot.x,foot.z)+kRoadY;
        entry.y=world.road_elevation(entry.x,entry.z,forward)+kRoadY;
        if (clear_approach(world,goal,foot,offset) &&
            clear_approach(world,entry,goal,distance_xz(entry,goal))) line.pop_back();
        return;
    }
    // On a longer exit from the street, try earlier turn points along the
    // last segment in units of one advance. Only the final approach changes.
    const double span=distance_xz(entry,foot);
    for (double back=advance; back+advance<=span; back+=advance) {
        entry.x=foot.x-forward.x*back/span;
        entry.z=foot.z-forward.z*back/span;
        entry.y=world.road_elevation(entry.x,entry.z,forward)+kRoadY;
        if (!clear_approach(world,entry,goal,distance_xz(entry,goal),radius)) break;
        line.back()=entry;
    }
}

void ActivitySession::guide_to(const Rider& rider, MapWorldQuery& world, const WorkshopNetwork* g, Vec3 goal,
                               std::optional<Vec3> approach, double stop_radius) {
    if (active()) return;
    if (g && !g->matches(world)) g = nullptr;
    if (campus_ != world.campus() || revision_ != world.map_revision() || network_ != (g != nullptr)) {
        stop();
        campus_ = world.campus();
        revision_ = world.map_revision();
        bind_network(g,world.features());
    }
    if (stop_radius!=stop_radius_ || approach.has_value()!=approach_.has_value() ||
        (approach && (distance_sq(*approach,*approach_)>0 || approach->y!=approach_->y))) {
        approach_=approach;
        stop_radius_=stop_radius;
        goal_.reset();
    }
    const auto pos=rider.position;
    if (stop_radius_>0 && network_ &&
        clear_approach(world,pos,goal,distance_xz(pos,goal),approach_ ? 0 : stop_radius_)) {
        // Rejoin the normal planner immediately after missing the stop.
        last_plan_.reset();
        if (!goal_ || goal.x!=goal_->x || goal.z!=goal_->z || goal.y!=goal_->y) destination_.reset();
        goal_=goal;
        guide_.line.assign({pos,goal});
        guide_.distance=distance_xz(pos,goal);
        guide_.heading=std::atan2(goal.z-pos.z,goal.x-pos.x);
        guide_.turn=guide_.turn_distance=0;
        guide_.turn_now=false;
        return;
    }
    update_guide(rider,world,g,goal);
}

// Project onto the road in 3D, then try all four combinations of endpoint legs.
void ActivitySession::update_guide(const Rider& rider, MapWorldQuery& world, const WorkshopNetwork* g, Vec3 goal) {
    constexpr double advance_m = 3, turn_now_m = 12;
    const Vec3 pos = rider.position;
    if (!goal_ || goal.x != goal_->x || goal.z != goal_->z || goal.y != goal_->y) {
        last_plan_.reset();
        destination_.reset();
        guide_ = {};
        goal_ = goal;
    }
    const double direct = distance_xz(pos, goal);
    auto& line = guide_.line;
    // On a long final leg, projecting onto the street graph again would
    // send a rider who already left the road back to the same junction.
    if (approach_ && (line.size()!=2 || !last_plan_ || distance_xz(pos,*last_plan_)>28)) {
        const auto a=*approach_;
        const double dx=goal.x-a.x, dz=goal.z-a.z, length2=dx*dx+dz*dz;
        const double t=length2>0 ? ((pos.x-a.x)*dx+(pos.z-a.z)*dz)/length2 : 0;
        if (t>=0 && t<=1 && std::hypot(pos.x-a.x-t*dx,pos.z-a.z-t*dz)<advance_m &&
            std::abs(pos.y-world.ride_elevation(pos.x,pos.z)-kRoadY)<1.05) {
            line.assign({pos,goal});
            last_plan_=pos;
        }
    }
    if (network_ && (!last_plan_ || distance_xz(pos, *last_plan_) > 28)) {
        last_plan_ = pos;
        // When two roads border the same outdoor stop a small change in
        // parking position can snap to the far end of a long loop. Compare
        // at most two distinct roads on the initial plan. A verified building
        // exit and an ordinary pin each keep their single projection.
        const bool compare_roads=stop_radius_>0 && !approach_ && !destination_;
        using Choices = std::array<std::optional<Snap>,2>;
        auto point_at = [&](Snap s) { return g->edge_point(s.edge,s.at); };
        auto accessible = [&](Vec3 at,Vec3 road) {
            const double gap = distance_xz(at,road);
            if (gap>stop_radius_) return false;
            road.y = world.ride_elevation(road.x,road.z)+kRoadY;
            return clear_approach(world,at,road,gap);
        };
        auto snap = [&](Vec3 at) {
            double best = INFINITY;
            double second = compare_roads ? stop_radius_*stop_radius_ : 0;
            Choices result{};
            for (Index i : navigation_edges_) {
                const auto& e = g->edges_[i];
                if (e.id.ends_with('r')) continue;
                const int steps = int(std::ceil(e.span / turn_now_m));
                Vec3 a = g->edge_point(i, e.start);
                for (int j = 1; j <= steps; ++j) {
                    const auto b = g->edge_point(i, e.start + (e.end-e.start)*j/steps);
                    const double dx = b.x-a.x, dz = b.z-a.z, len = dx*dx + dz*dz;
                    const double t = len ? clamp(((at.x-a.x)*dx + (at.z-a.z)*dz)/len,0,1) : 0;
                    const Vec3 point{a.x+t*dx, 0, a.z+t*dz};
                    const double flat = distance_sq(at, point);
                    if (flat < best || flat < second) {
                        const double dy = traffic_elevation(world, {point, {dx,0,dz}}) - at.y;
                        const double d = flat + 4*dy*dy;
                        const Snap candidate{i,e.start + (e.end-e.start)*(j-1+t)/steps};
                        if (d < best) {
                            if (result[0] && best < second && result[0]->edge != i) {
                                second = best;
                                result[1] = result[0];
                            }
                            best = d;
                            result[0] = candidate;
                        } else if (result[0] && d < second && result[0]->edge != i) {
                            second = d;
                            result[1] = candidate;
                        }
                    }
                    a = b;
                }
            }
            if (result[1] && !accessible(at,point_at(*result[1]))) result[1].reset();
            if (result[1] && !accessible(at,point_at(*result[0]))) {
                result[0] = result[1];
                result[1].reset();
            }
            return result;
        };
        // Project the road exit, not the building. The nearest road to a
        // facade may be on the other side of a wall.
        const auto ends = destination_ ? Choices{destination_,{}} : snap(approach_.value_or(goal));
        const auto starts = snap(pos);
        const bool multiple=starts[1].has_value() || ends[1].has_value();
        struct Leg { Index edge; double a,b; };
        std::vector<Leg> legs;
        const Index none = g->edges_.size();
        std::vector<bool> used;
        double best = INFINITY;
        for (const auto& start : starts) for (const auto& end : ends) {
            if (!start || !end) continue;
            const double gaps = multiple ? distance_xz(pos,point_at(*start))+distance_xz(goal,point_at(*end)) : 0;
            if (start->edge == end->edge) {
                const double distance = gaps + std::abs(start->at-end->at);
                if (distance < best) {
                    best = distance;
                    destination_ = end;
                    legs = {{start->edge,start->at,end->at}};
                }
                continue;
            }
            const auto& first = g->edges_[start->edge];
            const auto& last = g->edges_[end->edge];
            if (used.empty()) used.resize(none);
            for (bool a : {false,true}) for (bool b : {false,true}) {
                const Index from = a ? first.to : first.from, to = b ? last.to : last.from;
                const double entry = a ? first.end : first.start, exit = b ? last.end : last.start;
                if (multiple && gaps+std::abs(entry-start->at)+std::abs(exit-end->at)>=best) continue;
                auto middle = g->shortest_leg(from, to, none, none, used, features_.street_navigation());
                if (middle.empty() && from != to) continue;
                double distance = 0;
                for (Index i : middle) distance += g->edges_[i].span;
                distance = std::abs(entry-start->at) + distance + std::abs(exit-end->at) + gaps;
                if (distance >= best) continue;
                best = distance;
                destination_ = end;
                legs = {{start->edge,start->at,entry}};
                for (Index i : middle) legs.push_back({i,g->edges_[i].start,g->edges_[i].end});
                legs.push_back({end->edge,exit,end->at});
            }
        }
        line.clear();
        if (!legs.empty()) {
            line.push_back(pos);
            if (multiple) {
                const auto first = g->edge_point(legs.front().edge,legs.front().a);
                if (distance_xz(first,pos)>advance_m && accessible(pos,first)) line.push_back(first);
            }
            for (auto leg : legs) {
                const int count = int(std::ceil(std::abs(leg.b-leg.a)/turn_now_m));
                for (int i = 1; i <= count; ++i) {
                    const auto p = g->edge_point(leg.edge,leg.a+(leg.b-leg.a)*i/count);
                    if (distance_xz(p,line.back()) > advance_m) line.push_back(p);
                }
            }
            if (approach_ && distance_xz(*approach_,goal)>.01) {
                if (line.size()>1 && distance_xz(line.back(),*approach_)<advance_m) line.pop_back();
                line.push_back(*approach_);
            } else if (!approach_ && stop_radius_>0) {
                finish_stop_approach(world,line,goal,stop_radius_,advance_m);
            }
            line.push_back(goal);
        }
    }

    guide_.turn = guide_.turn_distance = 0;
    guide_.turn_now = false;
    if (line.empty()) {
        guide_.heading = std::atan2(goal.z-pos.z,goal.x-pos.x);
        guide_.distance = direct;
        return;
    }
    line.front() = pos;
    while (line.size() > 2) {
        const auto a = line[1], b = line[2];
        const double dx = b.x-a.x, dz = b.z-a.z, x = pos.x-a.x, z = pos.z-a.z;
        const bool passed = x*dx + z*dz > 0 && std::abs(x*dz - z*dx) < advance_m * std::hypot(dx,dz);
        if (!passed && distance_xz(pos,a) > advance_m) break;
        // The last turn already includes the waypoint advance. Let guide_to
        // confirm the shortcut from the actual rider before dropping it.
        if (!passed && line.size()==3 && stop_radius_>0 && !approach_ &&
            direct<=approach_limit && distance_xz(pos,a)>.25) break;
        line.erase(line.begin()+1);
    }
    const double limit = clamp(std::abs(rider.speed)*6,52,135);
    guide_.distance = 0;
    for (Index i = 1; i < line.size(); ++i) {
        const auto prev = line[i-1], p = line[i];
        guide_.distance += distance_xz(prev,p);
        if (direct <= 17 || guide_.turn != 0 || guide_.distance > limit || i+1 == line.size()) continue;
        const auto next = line[i+1];
        // An on-road pin may differ from its projection by roundoff alone.
        // Such a final leg has no meaningful bearing for a turn prompt.
        if (i+2 == line.size() && distance_sq(next,p) < 1e-12) continue;
        const double turn = wrap_angle(std::atan2(next.z-p.z,next.x-p.x) - std::atan2(p.z-prev.z,p.x-prev.x));
        if (std::abs(turn) >= .38) {
            guide_.turn = turn;
            guide_.turn_distance = guide_.distance;
            guide_.turn_now = guide_.distance <= turn_now_m;
        }
    }
    const auto next = line[guide_.turn_now && line.size() > 2 ? 2 : 1];
    guide_.heading = std::atan2(next.z-pos.z,next.x-pos.x);
}

} // namespace forzero
