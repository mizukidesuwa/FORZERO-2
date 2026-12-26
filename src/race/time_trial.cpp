#include "race/time_trial.hpp"
#include "race/route_store.hpp"
#include "sim/bike_build.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <random>

namespace forzero {

namespace {

constexpr double kSampleIntervalMs = 112.0; // FORZERO-6 core/clock.js

bool pose_jump(const GhostSample& a, const GhostSample& b) {
    const double dt = b.t_ms - a.t_ms;
    const double dist = std::hypot(b.x-a.x, b.z-a.z);
    return dist > std::max(18., dt*.05) || (dist>1 && dt>=2000.-.01 && a.travel==b.travel);
}

// replay/replay-core.js compactWorkshopReplay. Keep turns and both ends of
// discontinuities. Never remove neighbours of a discarded interpolation point.
void compact_replay(std::vector<GhostSample>& frames, bool workshop) {
    if (!workshop) {
        size_t keep=0;
        for (size_t i=0; i<frames.size(); ++i)
            if (i%2==0 || i+1==frames.size()) frames[keep++]=frames[i];
        frames.resize(keep);
        return;
    }
    std::vector<std::pair<double,size_t>> candidates;
    for (size_t i=1; i+1<frames.size(); ++i) {
        const auto& a=frames[i-1];
        const auto& b=frames[i];
        const auto& c=frames[i+1];
        const double span=c.t_ms-a.t_ms, t=(b.t_ms-a.t_ms)/span;
        const double x=b.x-mix(a.x,c.x,t), z=b.z-mix(a.z,c.z,t), speed=b.speed-mix(a.speed,c.speed,t);
        const double error=x*x+z*z+.01*speed*speed+(span/4000)*(span/4000)
            + (pose_jump(a,b) || pose_jump(b,c) ? 1e6 : 0.);
        candidates.emplace_back(error,i);
    }
    std::sort(candidates.begin(), candidates.end());
    std::vector<bool> remove(frames.size());
    size_t remaining=frames.size()/3;
    for (const auto& item : candidates) {
        const auto i=item.second;
        if (!remove[i-1] && !remove[i+1]) {
            remove[i]=true;
            if (--remaining==0) break;
        }
    }
    size_t keep=0;
    for (size_t i=0; i<frames.size(); ++i)
        if (!remove[i]) frames[keep++]=frames[i];
    frames.resize(keep);
}

double dot3(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 sub3(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Vec3 lerp3(const Vec3& a, const Vec3& b, double t) {
    return {mix(a.x, b.x, t), mix(a.y, b.y, t), mix(a.z, b.z, t)};
}

// Keep the player's cassette. Try an existing climbing gear before quoting a
// different chainring, using the same rounding as splitting a standard bike.
bool suggest_climb(BikeAssembly& kit) {
    const auto fitted=resolve_assembly(kit);
    if (!fitted.chain) return false;
    const auto ratio=fitted_drive_ratio({.gears="short"});
    auto low_enough=[&](int cog) { return fitted.ring<=std::lround(cog*ratio); };
    if (low_enough(fitted.cog)) return false;
    const auto gear=std::find_if(fitted.cogs.begin(),fitted.cogs.end(),low_enough);
    if (gear!=fitted.cogs.end()) {
        kit.engaged=*gear;
        return true;
    }
    kit.engaged=fitted.cogs.back();
    const auto teeth=ring_for_ratio(ratio,kit.engaged);
    if (teeth==fitted.ring && kit.engaged==fitted.cog) return false;
    for (auto& item:kit.items) if (item.mount=="ring") item.teeth=teeth;
    return true;
}

} // namespace

std::optional<BuildAdvice> RideFeedback::advice(VehicleId vehicle,const BikeParts& parts,double ms,
                                                const DrivingTuning& tuning) const {
    if (!(ms>0)) return {};
    const bool bike=vehicle==VehicleId::Bike;
    for (int i=0;i<2;++i) {
        const int slot=climb>gravel?1-i:i;
        const double share=(slot?climb:gravel)/ms;
        if (share<(slot?.18:.20)) continue;
        const std::string part=slot?(bike?"short":"climb"):(bike?"traction":"mud");
        BuildAdvice tip{slot,part,int(std::round(std::min(1.,share)*100)),parts,tuning};
        if (tip.tuning.assembly) {
            auto& kit=*tip.tuning.assembly;
            if (slot==1) {
                if (bike) {
                    if (!suggest_climb(kit)) continue;
                } else {
                    auto gearbox=std::find_if(kit.items.begin(),kit.items.end(),[](const auto& item){return item.mount=="gearbox";});
                    if(gearbox==kit.items.end() || gearbox->key==part || !resolve_trail(kit).chain) continue;
                    gearbox->key=part;
                }
            } else {
                for (auto& item:kit.items)
                    if (item.mount=="frontTyre" || item.mount=="rearTyre") item.key=part;
                if (kit==*tuning.assembly) continue;
            }
            tip.parts=project_assembly(tip.tuning);
        } else {
            if (parts.slot(slot)==part) continue;
            tip.parts.slot(slot)=part;
        }
        return tip;
    }
    return {};
}

std::optional<double> crosses_gate(
    const RouteGate& gate,
    const Vec3& prev_pos,
    const Vec3& next_pos,
    double margin) {
    const double a = dot3(sub3(prev_pos, gate.pos), gate.forward);
    const double b = dot3(sub3(next_pos, gate.pos), gate.forward);
    if (a > 0.0 || b <= 0.0) return std::nullopt;
    const double denom = b - a;
    if (std::abs(denom) < 1e-12) return std::nullopt;
    const double at = -a / denom;
    const Vec3 hit = lerp3(prev_pos, next_pos, at);
    if (gate.rise > 0.4 && std::abs(hit.y - gate.pos.y - gate.rise) > 0.85) return std::nullopt;
    const double offset = dot3(sub3(hit, gate.pos), gate.side);
    if (std::abs(offset) <= gate.half_width + margin) {
        return at;
    }
    return std::nullopt;
}

GhostSample make_ghost_sample(double t_ms, const GhostPose& pose, MapWorldQuery& world) {
    const auto& pos = pose.position;
    const double y_rel = pos.y - world.ride_elevation(pos.x, pos.z);
    auto quantize = [](double value) { return std::round(value * 1000.0) / 1000.0; };
    return {quantize(t_ms), quantize(pos.x), quantize(y_rel), quantize(pos.z),
            std::round(pose.heading * 10000.0) / 10000.0, quantize(pose.speed),
            quantize(pose.travel), quantize(pose.steering), pose.motion};
}

GhostMotion ghost_motion(const Rider& rider) {
    return {rider.lean,(rider.has_terrain_contact?rider.terrain_contact.pitch:0.)+rider.air_pitch,
         rider.stand,rider.tuck,rider.pedal_phase,
         rider.has_suspension?rider.suspension.front.travel:0.,
         rider.has_suspension?rider.suspension.rear.travel:0.,rider.foot_step};
}

GhostMotion mix_motion(const GhostMotion& l,const GhostMotion& r,double f) {
    const double turn=std::atan2(std::sin(r.pedal-l.pedal),std::cos(r.pedal-l.pedal));
    return {mix(l.lean,r.lean,f),mix(l.pitch,r.pitch,f),mix(l.stand,r.stand,f),mix(l.tuck,r.tuck,f),
                l.pedal+turn*f,mix(l.front,r.front,f),mix(l.rear,r.rear,f),mix(l.foot,r.foot,f)};
}

bool valid_split_times(const std::vector<double>& splits, double duration) {
    return !splits.empty() && std::is_sorted(splits.begin(),splits.end()) &&
           splits.front()>=0 && std::abs(splits.back()-duration)<.001;
}

bool RunRecord::can_replay(const CustomRoute& route, VehicleId active) const {
    return RouteStore::can_replay_record(*this, route, active);
}

std::optional<GhostPose> sample_ghost_at(
    const RunRecord& record,
    double t_ms,
    MapWorldQuery& world) {
    if (record.samples.size() < 2 || t_ms < 0.0 || t_ms > record.time_ms + 1400.0) {
        return std::nullopt;
    }
    const auto& pts = record.samples;
    const double clamped_t = clamp(t_ms, 0.0, record.time_ms);
    std::size_t lo = 0;
    std::size_t hi = pts.size() - 1;
    while (hi - lo > 1) {
        const std::size_t mid = (lo + hi) >> 1;
        if (pts[mid].t_ms <= clamped_t) lo = mid;
        else hi = mid;
    }
    const auto& a = pts[lo];
    const auto& b = pts[hi];
    const double fraction = clamp((clamped_t - a.t_ms) / std::max(1e-5, b.t_ms - a.t_ms), 0.0, 1.0);
    const double f = pose_jump(a,b) ? (fraction < 1 ? 0. : 1.) : fraction;
    const double d_hdg = std::atan2(std::sin(b.heading - a.heading), std::cos(b.heading - a.heading));
    const double gx = mix(a.x, b.x, f);
    const double gz = mix(a.z, b.z, f);
    const double gy = world.ride_elevation(gx, gz) + mix(a.y_rel, b.y_rel, f);
    GhostPose out;
    out.position = {gx, gy, gz};
    out.heading = a.heading + d_hdg * f;
    out.speed = mix(a.speed, b.speed, f);
    out.travel = mix(a.travel, b.travel, f);
    out.steering = mix(a.steering, b.steering, f);
    out.motion=mix_motion(a.motion,b.motion,f);
    out.vehicle = record.vehicle;
    return out;
}

void RouteGate::sample_cross_slope(MapWorldQuery& world) {
    const double center = world.ride_elevation(pos.x, pos.z) + rise;
    auto delta = [&](double offset) {
        const double x = pos.x + offset * side.x, z = pos.z + offset * side.z;
        const double ground = world.ride_elevation(x, z);
        // The arch already includes rise. At a bridge edge the terrain may be
        // the underpass floor, so measure slope on the same deck as the centre.
        if (rise > 0) {
            const auto deck = world.course_deck_at(x, z, forward);
            return deck ? std::max(ground, *deck - kCityAsphalt) - center : 0.;
        }
        return ground - center;
    };
    left_dy = delta(-half_width);
    right_dy = delta(half_width);
}

RouteGate make_gate_from_pose(const Vec3& pos, double heading, double half_width) {
    const double ch = std::cos(heading);
    const double sh = std::sin(heading);
    RouteGate g;
    g.pos = pos;
    g.forward = {ch, 0.0, sh};
    g.side = {-sh, 0.0, ch};
    g.half_width = half_width;
    g.rise = 0.0;
    return g;
}

CustomRoute make_starter_route(MapWorldQuery& world, const SimParams& params) {
    struct GateSpec { double x, z, hdg; };
    auto build_from_specs = [&](const char* id, const char* name, double half_w, std::initializer_list<GateSpec> specs) {
        CustomRoute r;
        r.id = id;
        r.name = name;
        r.campus = world.campus();
        r.map_revision = world.map_revision();
        bool first = true;
        for (const auto& gs : specs) {
            const double gy = world.ride_elevation(gs.x, gs.z) + params.course.spawn.y;
            if (first) {
                r.start_pos = {gs.x, gy, gs.z};
                r.start_heading = gs.hdg;
                first = false;
            }
            r.gates.push_back(make_gate_from_pose({gs.x, gy, gs.z}, gs.hdg, half_w));
            r.gates.back().sample_cross_slope(world);
        }
        return r;
    };

    if (world.campus() == "tai-tam-tuk") {
        return build_from_specs("dam-sprint", "HK DAM SPRINT", 5.2, {
            {-65.03, 117.13, 0.0904},
            {-20.94, 125.09, 0.3434},
            { 24.92, 146.46, 0.4636},
            { 62.30, 183.11, 0.9000},
        });
    }
    if (world.campus() == "bloomsbury") {
        return build_from_specs("ucl-quad-dash", "UCL QUAD DASH", 5.5, {
            { -40.00, -194.00, 2.6224},
            { -79.39, -171.49, 2.6224},
            {-123.45, -147.55, 2.6571},
            {-168.16, -118.59, 1.1278},
        });
    }
    if (world.campus() == "shunde") {
        return build_from_specs("qingyun-sprint", "QINGYUN SPRINT", 5.5, {
            {   0.00,   0.00, -3.1324},
            { -41.96,   9.99,  2.3839},
            { -75.11,  45.98,  2.6552},
            {-110.02,  80.60,  2.0998},
        });
    }
    if (world.campus() == "shunde2") {
        return build_from_specs("qiai-sprint", "QIAI LAKE SPRINT", 5.5, {
            {  0.03, -14.30, -3.1388},
            {-42.00,  -5.91,  1.9575},
            {-76.85,  27.61,  2.5797},
            {-90.82,  74.11,  1.5846},
        });
    }
    if (world.campus() == "gdut") {
        return build_from_specs("gdut-sprint", "GDUT CAMPUS RUN", 5.8, {
            {381.60, 577.60, -1.5708},
            {381.60, 532.60, -1.5708},
            {381.60, 482.60, -1.5708},
            {381.60, 432.60, -1.5708},
        });
    }
    if (world.campus() == "zzu") {
        return build_from_specs("zzu-sprint", "ZZU CAMPUS RUN", 5.8, {
            {46.37, 987.06, -1.5416},
            {47.68, 942.08, -1.5416},
            {49.14, 892.10, -1.5416},
            {50.61, 842.12, -1.5416},
        });
    }
    if (world.campus() == "whut") {
        return build_from_specs("whut-sprint", "WHUT CAMPUS RUN", 5.8, {
            {-852.00,  79.37, 0.2018},
            {-807.91,  88.34, 0.1821},
            {-758.57,  96.42, 0.1614},
            {-709.22, 104.46, 0.1614},
        });
    }
    return build_from_specs("wenshan-sprint", "WENSHAN SPRINT", 5.8, {
        {104.40, -0.20, 2.8548},
        { 60.72, 10.69, 2.9474},
        { 11.13, 20.44, 2.9474},
        {-42.77, 30.34, 2.9678},
    });
}

bool save_route_json(const CustomRoute& route, const std::string& path) {
    return RouteStore::save_route_file(route, path);
}

std::optional<CustomRoute> load_route_json(const std::string& path) {
    return RouteStore::load_route_file(path);
}

bool save_record_json(const RunRecord& rec, const std::string& path) {
    return RouteStore::save_record_file(rec, path);
}

std::optional<RunRecord> load_record_json(const std::string& path) {
    return RouteStore::load_record_file(path);
}

std::string TimeTrialSession::route_path_for(const CustomRoute& route) const {
    return RouteStore(save_root_).route_path(route);
}

std::string TimeTrialSession::record_path_for(
    const CustomRoute& route, BudgetClass budget_cls, const std::string& weather) const {
    return record_path_for(route, budget_cls, weather, active_vehicle_);
}

std::string TimeTrialSession::record_path_for(
    const CustomRoute& route, BudgetClass budget_cls, const std::string& weather, VehicleId vehicle) const {
    return RouteStore(save_root_).record_path(route, budget_cls, weather, vehicle, traffic_density_);
}

void TimeTrialSession::enter_free_ride() {
    speed_.reset();
    team_ = isolated_ = false;
    phase_ = TrialPhase::FreeRide;
    workshop_gates_.clear();
    countdown_ticks_ = 0;
    last_countdown_sec_ = -1;
}

void TimeTrialSession::enter_workshop(const std::string& campus, const std::string& map_revision) {
    speed_.reset();
    phase_ = TrialPhase::Workshop;
    ws_campus_ = campus;
    ws_revision_ = map_revision;
    workshop_gates_.clear();
}

bool TimeTrialSession::drop_gate(const Vec3& pos, double heading, MapWorldQuery& world, double min_spacing_m) {
    if (phase_ != TrialPhase::Workshop) {
        enter_workshop(world.campus(), world.map_revision());
    }
    if (!workshop_gates_.empty()) {
        const Vec3& prev = workshop_gates_.back().pos;
        if (std::hypot(pos.x - prev.x, pos.z - prev.z) < min_spacing_m) {
            return false;
        }
    } else {
        ws_start_pos_ = pos;
        ws_start_heading_ = heading;
    }
    workshop_gates_.push_back(make_gate_from_pose(pos, heading, 5.5));
    workshop_gates_.back().sample_cross_slope(world);
    return true;
}

bool TimeTrialSession::undo_gate() {
    if (phase_ != TrialPhase::Workshop || workshop_gates_.empty()) return false;
    workshop_gates_.pop_back();
    return true;
}

std::optional<CustomRoute> TimeTrialSession::save_workshop(MapWorldQuery& world) {
    if (phase_ != TrialPhase::Workshop || workshop_gates_.size() < 2) return std::nullopt;
    const std::string campus = ws_campus_.empty() ? world.campus() : ws_campus_;
    const std::string revision = ws_revision_.empty() ? world.map_revision() : ws_revision_;
    auto created = RouteStore(save_root_).create_manual_route(
        campus, revision, ws_start_pos_, ws_start_heading_, workshop_gates_);
    if (created) enter_free_ride();
    return created;
}

bool TimeTrialSession::finish_workshop_and_race(
    MapWorldQuery& world,
    BudgetClass budget_cls,
    const std::string& weather,
    const BikeParts& parts,
    int countdown_ticks) {
    auto created = save_workshop(world);
    if (!created) return false;
    start_route(*created, budget_cls, weather, parts, countdown_ticks);
    return true;
}

void TimeTrialSession::start_route(
    const CustomRoute& route,
    BudgetClass budget_cls,
    const std::string& weather,
    const BikeParts& parts,
    int countdown_ticks, bool team, bool isolated) {
    speed_.reset();
    isolated_ = isolated;
    if (!isolated && traffic_density_) {
        // A fresh draw belongs to course selection, not begin_attempt (retry).
        static thread_local std::mt19937 draws(std::random_device{}());
        auto previous = traffic_nonce_;
        do { traffic_nonce_ = draws(); } while (traffic_nonce_ == previous);
    }
    team_ = team;
    route_ = route;
    active_budget_ = budget_cls;
    active_weather_ = weather;
    active_parts_ = parts;
    set_best((team_ || isolated_)
                 ? std::nullopt
                 : RouteStore(save_root_).load_best(route_, active_budget_, active_weather_, active_vehicle_,
                                                    traffic_density_));
    last_pb_save_failed_ = false;
    begin_attempt(countdown_ticks);
}

void TimeTrialSession::retry(
    BudgetClass budget_cls,
    const std::string& weather,
    const BikeParts& parts,
    int countdown_ticks) {
    if (route_.gates.size() < 2) return;
    active_parts_ = parts;
    if (budget_cls != active_budget_ || weather != active_weather_) {
        active_budget_ = budget_cls;
        active_weather_ = weather;
        set_best((team_ || isolated_)
                     ? std::nullopt
                     : RouteStore(save_root_).load_best(route_, active_budget_, active_weather_, active_vehicle_,
                                                        traffic_density_));
        last_pb_save_failed_ = false;
    }
    begin_attempt(countdown_ticks);
}

void TimeTrialSession::begin_attempt(int countdown_ticks) {
    ++attempt_serial_;
    if (speed_) start_speed_challenge();
    feedback_={};
    elapsed_ms_ = 0.0;
    next_sample_ms_ = 0.0;
    sample_interval_ms_ = kSampleIntervalMs;
    next_gate_ = route_.first_timed_gate();
    splits_ms_.clear();
    if (next_gate_ == 1) splits_ms_.push_back(0.0);
    samples_.clear();
    last_new_pb_ = false;
    last_split_delta_ms_.reset();
    last_finish_delta_ms_.reset();
    countdown_ticks_ = std::max(0, countdown_ticks);
    last_countdown_sec_ = -1;
    phase_ = (countdown_ticks_ > 0) ? TrialPhase::Countdown : TrialPhase::Racing;
}

void TimeTrialSession::record_sample(double t_ms, const Rider& rider, MapWorldQuery& world) {
    const auto sample = make_ghost_sample(t_ms, {
        rider.position, rider.heading, rider.speed, rider.travel, rider.steering,
        rider.vehicle, ghost_motion(rider)}, world);
    if (!samples_.empty() && samples_.back().t_ms == sample.t_ms) samples_.pop_back();
    if (samples_.size() >= RunRecord::max_samples) {
        compact_replay(samples_,route_.starts_before_gate);
        sample_interval_ms_ = route_.starts_before_gate ? std::min(250., sample_interval_ms_*1.5) : sample_interval_ms_*2;
    }
    samples_.push_back(sample);
}

void TimeTrialSession::start_speed_challenge(std::uint64_t round) {
    if (route_.starts_before_gate && route_.gates.size() >= 2 && !team_)
        speed_.emplace().begin(route_,active_vehicle_,round ? round : attempt_serial_);
}

TrialStepEvent TimeTrialSession::step(
    const Vec3& prev_pos,
    const Rider& rider,
    MapWorldQuery& world,
    double step_ms, bool chase) {
    TrialStepEvent ev;
    if (phase_ == TrialPhase::Countdown) {
        const int sec_left = (countdown_ticks_ + 119) / 120;
        if (sec_left != last_countdown_sec_ && sec_left > 0) {
            last_countdown_sec_ = sec_left;
            ev.countdown_tick = true;
        }
        --countdown_ticks_;
        if (countdown_ticks_ <= 0) {
            phase_ = TrialPhase::Racing;
            ev.go_signal = true;
            record_sample(0.0, rider, world);
            next_sample_ms_ = kSampleIntervalMs;
        }
        return ev;
    }

    if (phase_ != TrialPhase::Racing) return ev;

    if (chase) { elapsed_ms_ += step_ms; return ev; }
    if (samples_.empty()) {
        record_sample(0.0, rider, world);
        next_sample_ms_ = kSampleIntervalMs;
    }

    feedback_.step(prev_pos,rider,step_ms);
    const double prev_ms = elapsed_ms_;
    elapsed_ms_ += step_ms;

    std::optional<segments::Hit> speed_hit;
    if (next_gate_ >= 0 && static_cast<std::size_t>(next_gate_) < route_.gates.size()) {
        const auto& gate = route_.gates[static_cast<std::size_t>(next_gate_)];
        const bool deck = gate.rise > .4;
        const double margin = route_.starts_before_gate ? (deck ? .6 : 1.6) : .35;
        auto cross = crosses_gate(gate, prev_pos, rider.position, margin);
        if (cross && route_.starts_before_gate) {
            const auto hit = lerp3(prev_pos,rider.position,*cross);
            const double gate_y = world.ride_elevation(hit.x,hit.z) + kRoadY + gate.rise;
            if (std::hypot(rider.position.x-gate.pos.x,rider.position.z-gate.pos.z) > gate.half_width+margin+.35 ||
                (deck && !world.flyover_at(hit.x,hit.z)) || std::abs(hit.y-gate_y) > .95) cross.reset();
        }
        if (cross.has_value()) {
            const double hit_ms = prev_ms + step_ms * (*cross);
            ev.gate_crossed = true;
            ev.gate_index = next_gate_;
            speed_hit = segments::Hit{next_gate_,*cross};
            splits_ms_.push_back(hit_ms);

            // Old totals stay useful, but only a matching track can compare gates.
            if (const auto* best = best_ghost(world)) {
                last_split_delta_ms_ = hit_ms - best->splits_ms[static_cast<std::size_t>(next_gate_)];
                ev.split_delta_ms = last_split_delta_ms_;
            }

            ++next_gate_;
            if (static_cast<std::size_t>(next_gate_) >= route_.gates.size()) {
                record_sample(hit_ms, rider, world);
                elapsed_ms_ = hit_ms;
                last_finish_ms_ = hit_ms;

                RunRecord run;
                run.route_id = route_.id;
                run.campus = route_.campus;
                run.map_revision = world.map_revision();
                run.budget_class = budget_class_name(active_budget_);
                run.weather = active_weather_;
                run.vehicle = active_vehicle_;
                run.parts = active_parts_;
                run.tuning = active_tuning_;
                run.time_ms = hit_ms;
                run.splits_ms = splits_ms_;
                run.samples = samples_;
                last_record_ = run;

                if (pb_record_.has_value()) {
                    last_finish_delta_ms_ = hit_ms - pb_record_->time_ms;
                }
                if (!team_ && !isolated_ && (!pb_record_.has_value() || hit_ms < pb_record_->time_ms)) {
                    last_new_pb_ = true;
                    try {
                        last_pb_save_failed_ = !RouteStore(save_root_).save_best(
                            route_, run, active_budget_, active_weather_, active_vehicle_, traffic_density_);
                    } catch (const std::filesystem::filesystem_error&) {
                        last_pb_save_failed_ = true;
                    }
                    set_best(std::move(run));
                }
                ev.finished = true;
                ev.new_pb = last_new_pb_;
                ev.pb_save_failed = last_pb_save_failed_;
                phase_ = TrialPhase::Finished;
            }
        }
    }
    if (speed_) speed_->step(route_,active_vehicle_,prev_pos,rider.position,rider.speed,step_ms,speed_hit);
    // A finish can fall between ticks. Do not append a later pose before it.
    if (!ev.finished && elapsed_ms_ >= next_sample_ms_) {
        record_sample(elapsed_ms_, rider, world);
        next_sample_ms_ = elapsed_ms_ + sample_interval_ms_;
    }
    return ev;
}

void TimeTrialSession::set_best(std::optional<RunRecord> record) {
    // Validate the whole track once, never inside the per-frame sampling loop.
    pb_replayable_ = record && record->can_replay(route_, active_vehicle_);
    pb_record_ = std::move(record);
}

const RunRecord* TimeTrialSession::best_ghost(const MapWorldQuery& world) const {
    if (!pb_replayable_ || !pb_record_ || pb_record_->vehicle!=active_vehicle_ ||
        pb_record_->campus!=world.campus() || pb_record_->map_revision!=world.map_revision()) return nullptr;
    return &*pb_record_;
}

std::optional<GhostPose> TimeTrialSession::current_ghost(MapWorldQuery& world) const {
    if (phase_ != TrialPhase::Racing) return std::nullopt;
    const auto* record = best_ghost(world);
    return record ? sample_ghost_at(*record, elapsed_ms_, world) : std::nullopt;
}

std::optional<double> TimeTrialSession::ghost_gap_meters(const Rider& rider, MapWorldQuery& world) const {
    const auto ghost = current_ghost(world);
    if (!ghost.has_value()) return std::nullopt;
    return rider.travel - ghost->travel;
}

void TimeTrialSession::refresh_best(RouteLibraryEntry& entry, BudgetClass budget, const std::string& weather) const {
    RouteStore(save_root_).refresh_best(entry, budget, weather, active_vehicle_, traffic_density_);
}

std::vector<RouteLibraryEntry> TimeTrialSession::list_routes_for_map(
    MapWorldQuery& world,
    const SimParams& params,
    BudgetClass budget_cls,
    const std::string& weather) const {
    return RouteStore(save_root_).list_routes(world, params, budget_cls, weather, active_vehicle_, traffic_density_);
}

bool TimeTrialSession::delete_custom_route(const std::string& campus, const std::string& route_id) {
    return RouteStore(save_root_).delete_route(campus, route_id);
}

} // namespace forzero
