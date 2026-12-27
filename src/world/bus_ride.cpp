#include "world/bus_ride.hpp"
#include "core/json.hpp"
#include "world/map_world_query.hpp"
#include "world/traffic.hpp"

#include <filesystem>

namespace forzero {
namespace {
BusPose read_pose(const JsonValue& value) {
    const auto& p = value.as_array();
    return {{p.at(0).as_number(), p.at(1).as_number(), p.at(2).as_number()}, p.at(3).as_number()};
}
struct Leg {
    int path, times, stop;
    double begin, arrival, offset;
    BusPose drop;
};
struct Trip {
    double duration, length, span;
    BusPose waiting;
    int approach = -1;
    double start = 0, side = 1;
    std::vector<Leg> legs;
};
} // namespace

struct BusRide::Network {
    struct Shelter { double x, z; int stop; };
    std::vector<Shelter> shelters;
    double radius, wait, cruise, lane;
    std::vector<TrafficPath> paths;
    std::vector<TrafficSchedule> schedules;
    std::vector<std::vector<Trip>> trips;

    Network(const JsonValue& data, int n) : trips(n, std::vector<Trip>(n)) {
        const auto& rules = data.at("rules");
        radius = rules.at("radius").as_number();
        wait = rules.at("wait").as_number();
        cruise = rules.number_or("cruise", 0);
        lane = rules.number_or("lane", 0);
        for (const auto& row : data.at("shelters").as_array()) {
            const auto& s = row.as_array();
            shelters.push_back({s.at(0).as_number(), s.at(1).as_number(), s.at(2).as_int()});
        }
        for (const auto& path : data.at("paths").as_array()) {
            const auto& v = path.as_array();
            if (v.size() < 8 || v.size() % 4) throw std::runtime_error("Invalid shuttle path");
            TrafficPath route{};
            route.rows.reserve(v.size()/4);
            for (size_t i = 0; i < v.size(); i += 4)
                route.rows.push_back({v[i].as_number(), {v[i+1].as_number(), v[i+2].as_number(), v[i+3].as_number()}});
            route.length = route.rows.back().distance;
            paths.push_back(std::move(route));
        }
        for (const auto& schedule : data.at("schedules").as_array()) {
            const auto& v = schedule.as_array();
            if (v.size() < 4 || v.size()%2) throw std::runtime_error("Invalid shuttle schedule");
            TrafficSchedule timetable{};
            timetable.rows.reserve(v.size()/2);
            for (size_t i = 0; i < v.size(); i += 2)
                timetable.rows.push_back({v[i].as_number(), v[i+1].as_number()});
            schedules.push_back(std::move(timetable));
        }
        for (const auto& row : data.at("trips").as_array()) {
            auto& t = trips.at(row.at("start").as_int()).at(row.at("end").as_int());
            t.duration = row.at("duration").as_number();
            t.length = row.at("length").as_number();
            t.span = row.at("span").as_number();
            t.waiting = read_pose(row.at("waiting"));
            if (wait) {
                const auto& a = row.at("approach").as_array();
                t.approach = a.at(0).as_int();
                t.start = a.at(1).as_number();
                t.side = a.at(2).as_number();
                if (size_t(t.approach) >= paths.size()) throw std::runtime_error("Invalid shuttle approach");
            }
            for (const auto& item : row.at("legs").as_array()) {
                auto& leg = t.legs.emplace_back(Leg{
                    item.at("path").as_int(), item.at("times").as_int(), item.at("stop").as_int(),
                    item.at("begin").as_number(), item.at("arrival").as_number(), item.at("offset").as_number(),
                    read_pose(item.at("drop"))});
                if (size_t(leg.path) >= paths.size() || size_t(leg.stop) >= trips.size())
                    throw std::runtime_error("Invalid shuttle link");
                schedules.at(leg.times).period = item.at("period").as_number();
            }
            if (t.legs.empty()) throw std::runtime_error("Missing shuttle leg");
        }
        for (int i=0; i<n; ++i) for (int j=0; j<n; ++j)
            if (i!=j && trips[i][j].legs.empty()) throw std::runtime_error("Missing shuttle trip");
    }
};

void BusRide::reset(MapWorldQuery& world) {
    *this = {};
    const auto& id = world.campus();
    if (!world.features().bus_routes()) return;
    const auto path = "assets/city-map/" + id + ".json";
    if (!std::filesystem::is_regular_file(path)) throw std::runtime_error("Missing shuttle network: " + path);
    const auto data = parse_json_file(path);
    if (data.at("id").as_string() != id || data.at("revision").as_string() != world.map_revision())
        throw std::runtime_error("Shuttle network revision mismatch: " + path);
    for (const auto& s : data.at("stops").as_array()) {
        const double x = s.at("x").as_number(), z = s.at("z").as_number();
        stops_.push_back({s.at("name").as_string(), {x, kRoadY + world.ride_elevation(x,z), z}});
    }
    if (data.at("rules").has("model")) {
        model=data.at("rules").at("model").as_int();
        half_length=data.at("rules").at("halfLength").as_number();
    }
    network_ = std::make_shared<Network>(data, int(stops_.size()));
    world_ = &world;
}

int BusRide::nearby(Vec3 p) const {
    if (!network_) return -1;
    auto near = [&](double x, double z) { return std::hypot(p.x-x, p.z-z) <= network_->radius; };
    for (int i=0; i<int(stops_.size()); ++i)
        if (near(stops_[i].position.x, stops_[i].position.z)) return i;
    for (auto shelter : network_->shelters)
        if (near(shelter.x, shelter.z)) return shelter.stop;
    return -1;
}

const char* BusRide::service() const {
    if (!network_) return "本站无线路";
    if (model) return "390 路双层巴士";
    return network_->wait ? "荔园小巴" : "武理校车";
}

double BusRide::seconds_left() const {
    if (!onboard()) return 0;
    return std::max(0., network_->trips[origin_][destination_].duration - elapsed_);
}

std::string BusRide::detail(int destination) const {
    if (!choosing() || destination < 0 || destination >= int(stops_.size()) || destination == origin_) return {};
    const auto& t = network_->trips[origin_][destination];
    return (network_->wait || model ? std::to_string(t.legs.size()) + " 站  " : "直达  ") +
           std::to_string(std::lround(t.span)) + " 米";
}

std::string BusRide::primary() const {
    if (waiting_) return elapsed_ < network_->wait ? "" : "上车";
    if (onboard()) return parked_ ? "下车" : "跳过行程";
    return network_ && network_->wait ? "候车" : "上车";
}

std::string BusRide::hint() const {
    if (!active()) return {};
    if (waiting_) {
        int seconds = int(std::ceil(network_->wait - elapsed_));
        return seconds > 0 ? std::to_string(seconds) + " 秒后进站" : "已停稳，请上车";
    }
    const auto& t = network_->trips[origin_][destination_];
    const auto& leg = t.legs[leg_];
    const auto distance = std::to_string(int(std::ceil(remaining_))) + " 米";
    if (network_->wait || model) {
        const auto& stop = stops_[leg.stop].name;
        return parked_ ? "到站  " + stop : "下一站  " + stop + "    距目的站 " + distance;
    }
    const double prev = network_->schedules[leg.times].distance(std::max(0., elapsed_ - .1 - leg.begin));
    int speed = int(std::round((t.length - prev - remaining_) * 36));
    return std::to_string(speed) + " km/h    " + distance + "    " +
        std::to_string(int(std::ceil(t.duration - elapsed_))) + " 秒后到站";
}

bool BusRide::command(int index, Vec3 position) {
    if (index == Cancel) {
        if (active()) finish(true);
        else if (choosing()) origin_ = cursor_ = -1;
        else return false;
        return true;
    }
    if (active()) {
        if (index != Action) return false;
        if (!waiting_) finish(false);
        else {
            if (elapsed_ < network_->wait) return false;
            waiting_ = false;
            elapsed_ = 0;
            tick(0);
        }
        return true;
    }
    int n = int(stops_.size());
    if (!choosing()) {
        if (index != Action || n < 2) return false;
        origin_ = nearby(position);
        if (origin_ < 0) return false;
        cursor_ = (origin_ + 1) % n;
        return true;
    }
    if (index == Next || index == Previous) {
        do cursor_ = (cursor_ + (index == Next ? 1 : n-1)) % n; while (cursor_ == origin_);
        return true;
    }
    int target = index == Action ? cursor_ : index - Select;
    if (target < 0 || target >= n || target == origin_ || nearby(position) != origin_) return false;
    destination_ = target;
    leg_ = 0;
    elapsed_ = 0;
    parked_ = false;
    waiting_ = network_->wait > 0;
    if (waiting_) {
        pose_ = network_->trips[origin_][destination_].waiting;
        pose_->heading += kPi + .35;
    }
    tick(0);
    return true;
}

void BusRide::finish(bool cancel) {
    const auto& t = network_->trips[origin_][destination_];
    pose_ = cancel ? t.waiting : parked_ ? t.legs[leg_].drop : t.legs.back().drop;
    vehicle_.reset();
    waiting_ = parked_ = false;
    origin_ = destination_ = cursor_ = -1;
}

void BusRide::tick(double dt) {
    if (!active()) return;
    const auto& net = *network_;
    const auto& t = net.trips[origin_][destination_];
    elapsed_ += std::max(0.,dt);
    auto place = [&](const TrafficPath& path, double d, double side, double offset) {
        auto p = path.along(d);
        auto f = path.forward(d);
        p.x -= f.z * side * offset;
        p.z += f.x * side * offset;
        p.y = kRoadY + world_->ride_elevation(p.x, p.z);
        vehicle_ = BusPose{p, std::atan2(side*f.z,side*f.x)};
    };
    if (waiting_) {
        const double u = std::max(0., 1 - elapsed_ / net.wait);
        place(net.paths[t.approach], t.start - t.side * net.cruise * net.wait * u * u / 2, t.side, net.lane);
        return;
    }
    if (elapsed_ >= t.duration) {
        leg_ = int(t.legs.size())-1;
        return finish(false);
    }
    while (leg_ + 1 < int(t.legs.size()) && elapsed_ >= t.legs[leg_+1].begin) ++leg_;
    const auto& leg = t.legs[leg_];
    const auto& path = net.paths[leg.path];
    parked_ = elapsed_ >= leg.arrival;
    const auto d = parked_ ? path.length : std::min(path.length,
        net.schedules[leg.times].distance(std::max(0.,elapsed_ - leg.begin)));
    remaining_ = t.length - leg.offset - d;
    place(path, d, 1, 0);
    pose_ = vehicle_;
}
} // namespace forzero
