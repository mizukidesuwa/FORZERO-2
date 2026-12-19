#include "world/traffic.hpp"
#include "core/json.hpp"

#include <array>
#include <ctime>
#include <random>
#include <stdexcept>

namespace forzero {

struct TrafficPath {
    struct Row {
        double distance;
        Vec3 point;
    };
    std::vector<Row> rows;
    double length, width;

    Vec3 along(double d) const {
        d = clamp(d, 0, length);
        const auto b = std::lower_bound(rows.begin() + 1, rows.end() - 1, d,
                                        [](const Row& r, double value) { return r.distance < value; });
        const auto& a = *(b - 1);
        double t = (d - a.distance) / std::max(.0001, b->distance - a.distance);
        return {mix(a.point.x, b->point.x, t), mix(a.point.y, b->point.y, t), mix(a.point.z, b->point.z, t)};
    }
    Vec3 forward(double d, bool loop = false) const {
        auto a = along(d - .67 + (loop && d < .67 ? length : 0));
        auto b = along(d + .67 - (loop && d + .67 > length ? length : 0));
        double x = b.x - a.x, y = b.y - a.y, z = b.z - a.z;
        double k = 1 / std::max(1e-8, std::hypot(x, y, z));
        return {x * k, y * k, z * k};
    }
};

static double wrap(double d, double period) { return std::fmod(std::fmod(d, period) + period, period); }

struct TrafficSchedule {
    struct Row {
        double time, distance;
    };
    std::vector<Row> rows;
    double period;
    double duration() const { return rows.back().time; }
    double distance(double time) const {
        double t = wrap(time, period);
        if (t > duration()) return INFINITY;
        auto b = std::lower_bound(rows.begin() + 1, rows.end() - 1, t, [](Row r, double v) { return r.time < v; });
        auto a = *(b - 1);
        return mix(a.distance, b->distance, (t - a.time) / (b->time - a.time));
    }
};

double traffic_distance(const TrafficActor& a, double time) {
    return a.schedule ? a.schedule->distance(a.start + a.direction * time)
                      : wrap(a.start + a.direction * a.speed * time, a.path->length + a.reentry);
}

static double ease(double t) {
    t = clamp(t, 0, 1);
    return t * t * (3 - 2 * t);
}

// Mirrors world/traffic.js locateTraffic and campus-events.js eventMotion.
std::optional<TrafficPose> traffic_position(const TrafficActor& a, double time) {
    const auto& path = *a.path;
    double d = traffic_distance(a, time);
    if (d >= path.length) return {};
    Vec3 p = path.along(d), f = path.forward(d, a.loop);
    double offset = a.offset, slope = 0, opacity = 1;
    bool signal = false, entering = false;
    if (a.role == TrafficActor::Cone) {
        double age = wrap(time + a.start, a.schedule->period);
        opacity = ease(std::min(age, a.schedule->duration() - age) / 1.2);
        entering = age + 1e-9 < a.advance;
    } else if (a.role != TrafficActor::None) {
        double gap = a.at - d;
        auto lateral = [&](double g) {
            return mix(a.offset, a.offset + a.shift, ease((42 - g) / 22) * ease((g + 25) / 22));
        };
        offset = lateral(gap);
        if (a.role == TrafficActor::Pilot || a.role == TrafficActor::Pass)
            slope = lateral(gap - .5) - lateral(gap + .5);
        signal = a.role != TrafficActor::Through && gap < a.speed * a.advance && gap > -25 &&
                 std::sin(time * kTau * 1.35) > 0;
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
            age = std::min(age, in / a.speed);
            opacity = std::min(opacity, out / a.fade);
        } else
            opacity = std::min(opacity, std::min(in, out) / a.fade);
    }
    int mesh = signal ? a.signal : a.pedal >= 0 && int(d / 2) % 2 ? a.pedal : a.model;
    return TrafficPose{p, f, clamp(std::min(opacity, age / 1.65), 0, 1), entering || age < 5.5, signal, mesh};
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
    bool one_way = false, formation = false, park = false;
    double lane = 0, gap = 0, sight = 0, sight_dot = 0;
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
        a.speed = direction == 1 ? plus : minus;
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

bool safe_site(const TrafficPath& path, double at, bool works, std::vector<Vec3>& reserved) {
    if (path.width < 4.5 || path.width - 1.12 < (works ? 3.6 : 3.2) ||
        std::min(at, path.length - at) < 38 + (works ? 21 : 12))
        return false;
    auto p = path.along(at), f = path.forward(at);
    for (auto q : reserved)
        if (std::hypot(p.x - q.x, p.z - q.z) < 145) return false;
    for (double d = at - 42; d <= at + 25; d += 3.5) {
        auto g = path.forward(d);
        if (g.x * f.x + g.z * f.z < .99) return false;
    }
    reserved.push_back(p);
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

    void populate(Fleet& major, int tier, int tide, const std::string& seed) const {
        if (rules.is_null()) return;
        Fleet events;
        std::vector<Vec3> reserved;
        double cycle = tier == 0 ? 130 : tier == 1 ? 86 : 63;
        auto driver = [&](const char* kind, const JsonValue& road, Actor::Role role, double speed, double start,
                          double lane, double at, double shift, double advance) -> Actor& {
            const auto& models = rules.at("bodies").as_array();
            auto it = std::find_if(models.begin(), models.end(),
                                   [&](const auto& b) { return b.at("kind").as_string() == kind; });
            if (it == models.end()) throw std::runtime_error("Missing traffic event vehicle");
            Actor& a = events.emplace_back(body(*it));
            a.path = paths.at(road.at("path").as_int());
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
            double fraction = site.at("fraction").as_number() + (rnd() - .5) * .08;
            double at = path.length * fraction;
            if (!safe_site(path, at, works, reserved)) continue;
            bool service = works || (path.width < 5.5 && rnd() < .6);
            double lane = path.width - 1.12, advance = works ? 7 : 6, dwell = works ? 19 : 9,
                   cooldown = works ? 60 : 40;
            auto pilot = timetable(path, 6, fraction, dwell);
            auto index = dwell_index(*pilot);
            if (index == pilot->rows.size()) continue;
            auto stop = pilot->rows[index - 1];
            double period = std::max(cycle, pilot->duration() + cooldown), phase = rnd() * period;
            driver(service ? "service" : "shuttle", site, Actor::Pilot, 6, stop.time - phase,
                   std::max(2.55, lane - 3.2), stop.distance, std::min(3.2, lane - 2.55), advance)
                .schedule = pilot;
            if (works) {
                for (int i = 0; i < 4; i++) {
                    double d = stop.distance - (i + 1) * 3.8;
                    auto& cone = driver("service", site, Actor::Cone, 0, -phase, lane - (3 - i) * .28, d, 0, advance);
                    cone.kind = "cone";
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
                driver("shared", site, Actor::Pass, 4.75, at / 4.75 - phase - 3, lane, stop.distance,
                       std::max(-3.2, 2.55 - lane), advance)
                    .schedule = slow;
                driver("ebike", site, Actor::Through, 8.4, at / 8.4 - phase - 1.5, 1.18, stop.distance, 0, advance)
                    .schedule = fast;
            }
            pilot->period = period;
        }
        auto wave = [&](const JsonValue& group, bool trip) {
            auto& choices = group.as_array();
            Stream rnd(seed + choices.at(0).at("via").as_string());
            auto& road = choices.at(std::size_t(rnd() * choices.size()));
            auto& path = *paths.at(road.at("path").as_int());
            double turn = road.at("turn").as_number(), lane = std::min(2.55, path.width - 1.12);
            double speed = road.at("via").as_string().find("lingE") != std::string::npos ? 3.1 : 5.6;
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
                        driver(i % 2 ? "ebike" : "shared", road, Actor::Yield, speed, start, lane, turn - 9, 0, 5.5);
                    a.schedule = table;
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
        wave(rules.at("trips").as_array().at(tide), true);
        for (auto& gate : rules.at("gates").as_array()) wave(gate, false);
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
    District district;
    std::vector<Source> lines;
    std::vector<std::vector<Source>> groups;
};

void TrafficSystem::load(const std::string& directory, const std::string& map_id) {
    auto json = parse_json_file(directory + '/' + map_id + ".json");
    if (json.at("id").as_string() != map_id) throw std::runtime_error("Traffic map mismatch");
    auto scene = std::make_shared<Scene>();
    scene->id = map_id;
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
        district.paths.push_back(path);
    }
    if (auto events = json.find("events")) district.rules = *events;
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
            src.counts[0] = src.park ? 3 : 4;
            src.counts[1] = src.park ? 5 : 7;
            src.counts[2] = int(json.at("templates").as_array().size());
            src.gap = src.park ? 27 : 20;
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
    actors_.clear();
    ++generation_;
}

void TrafficSystem::reset(const std::string& mode, Vec3 spawn, bool racing, double heading,
                          const std::string& course_id, double countdown, std::optional<std::uint32_t> nonce,
                          int tide, const std::string& suffix, double free_clock) {
    actors_.clear();
    ++generation_;
    density_=0;
    if (!scene_ || mode == "off") return;
    int tier = mode == "rush" ? 2 : mode == "standard" ? 1 : 0;
    if (tide < 0 || mode == "auto") {
        std::time_t now = std::time(nullptr);
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        const int minute = 60 * local.tm_hour + local.tm_min;
        constexpr std::array starts{390, 540, 690, 810, 1020, 1200};
        if (tide < 0) tide = int(std::upper_bound(starts.begin(), starts.end(), minute) - starts.begin());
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
    if (racing) return;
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
    scene_->district.populate(actors_, tier, tide, seed);
    for (auto& a : actors_) {
        auto p = traffic_position(a, free_clock);
        if (p && std::hypot(p->point.x - spawn.x, p->point.z - spawn.z) < 31) a.reveal = free_clock;
    }
}
} // namespace forzero
