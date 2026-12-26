#include "race/workshop_network.hpp"
#include "race/time_trial.hpp"

#include "core/json.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <stdexcept>
#include <tuple>

namespace forzero {
namespace {
using Path = std::vector<WorkshopSample>;

void require(bool valid, const std::string& field) {
    if (!valid) throw std::runtime_error("Invalid workshop network: " + field);
}

std::size_t count_field(const JsonValue& obj, const char* key) {
    const double n = obj.at(key).as_number();
    require(n >= 0 && n <= std::numeric_limits<int>::max() && n == std::floor(n), key);
    return static_cast<std::size_t>(n);
}

Vec3 point(const JsonValue& value) {
    const auto& p = value.as_array();
    require(p.size() == 3, "vector");
    return {p[0].as_number(), p[1].as_number(), p[2].as_number()};
}

// R1 tokens use a restricted ASCII alphabet. A literal dot separates fields.
std::string token(const std::string& id, std::size_t limit) {
    require(!id.empty() && id.size() <= limit, "token length");
    std::string out;
    for (char c : id) {
        const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        require(alnum || (!out.empty() && (c == '.' || c == '_' || c == '-')), id);
        if (c == '.') out += "%2E";
        else out += c;
    }
    return out;
}

double dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 lerp(Vec3 a, Vec3 b, double t) {
    return {mix(a.x, b.x, t), mix(a.y, b.y, t), mix(a.z, b.z, t)};
}

// FORZERO-6 world/geometry.js travelTable, along and courseDirection.
void append(Path& path, Vec3 p) {
    double distance = 0;
    if (!path.empty()) {
        const auto& [prev, d] = path.back();
        distance = d + std::hypot(p.x - prev.x, p.y - prev.y, p.z - prev.z);
    }
    path.push_back({p, distance});
}

Vec3 along(const Path& path, double distance) {
    const double d = clamp(distance, 0, path.back().distance);
    const auto b = std::lower_bound(path.begin() + 1, path.end(), d,
        [](const WorkshopSample& row, double at) { return row.distance < at; });
    const auto& a = *(b - 1);
    return lerp(a.p, b->p, (d - a.distance) / std::max(b->distance - a.distance, .0001));
}

Path slice(const Path& track, double from, double to) {
    Path path;
    append(path, along(track, from));
    for (const auto& row : track)
        if (row.distance > from && row.distance < to) append(path, row.p);
    append(path, along(track, to));
    return path;
}

Vec3 direction(const Path& path, double d) {
    const auto a = along(path, d - .67), b = along(path, d + .67);
    const double x = b.x - a.x, y = b.y - a.y, z = b.z - a.z;
    const double inv = 1 / std::max(std::hypot(x, y, z), 1e-8);
    return {x * inv, y * inv, z * inv};
}

// world/workshop-course.js measures each side of an S-bend independently.
double angle(Vec3 a, Vec3 b) {
    return std::atan2(std::abs(a.x * b.z - a.z * b.x), a.x * b.x + a.z * b.z) * 180 / kPi;
}

double bend(const Path& path, double at, double radius) {
    const auto mid = direction(path, at);
    return angle(direction(path, at - radius), mid) + angle(mid, direction(path, at + radius));
}

struct LaunchLine { double at, score; };

LaunchLine launch_line(const Path& path, double at, int sign, double range) {
    LaunchLine best{at, std::numeric_limits<double>::infinity()};
    for (int i = 0; i <= range; ++i) {
        const double d = at + sign * i;
        const double value = bend(path, d, 7) + bend(path, d, 3) + i * .32;
        if (value < best.score) best = {d, value};
        if (value < 1) break;
    }
    return best;
}

WorkshopStart launch(const Path& path, double d, int sign) {
    const auto f = direction(path, d);
    return {along(path, d), std::atan2(sign * f.z, sign * f.x)};
}

// workshopStations: reward exits of merged bends, then optimise gate spacing
// over the whole course. In reverse, solve one stage per forward sector.
std::vector<double> stations(const Path& path, const JsonValue& rules, const std::vector<double>* opposite = nullptr) {
    auto rule = [&](const char* key) { return rules.at(key).as_number(); };
    const double step = rule("sample"), length = path.back().distance;
    require(step > 0 && length / step < std::numeric_limits<int>::max() - 1, "station sample");
    const int size = static_cast<int>(std::ceil(length / step));
    const int radius = static_cast<int>(std::ceil(rule("clearance") / step));
    const double straight = rule("straight"), merge = rule("merge"), threshold = rule("minDeflection");
    std::vector<Vec3> points(size + 1);
    std::vector<double> deltas(size + 1), costs(size + 1), rewards(size + 1);
    Vec3 prev{};
    for (int i = 0; i <= size; ++i) {
        const double d = std::min(length, i * step);
        const double at = opposite ? length - d : d;
        points[i] = along(path, at);
        const auto f = direction(path, at);
        if (i) deltas[i] = angle(prev, f);
        prev = f;
    }
    int last = 0;
    double turn = 0;
    auto exit_bend = [&]() {
        if (turn < rule("corner")) return;
        for (int i = last; i < last + merge / step && i < size; ++i) costs[i] += straight;
        for (const auto& band : rules.at("exitBands").as_array()) {
            const auto& below = band.at("below");
            if (below.is_number() && turn >= below.as_number()) continue;
            const double reward = std::min(rule("exitReward"), turn * rule("turnWeight"));
            const int first = static_cast<int>(std::ceil(band.at("min").as_number() / step));
            const double end = std::floor(band.at("max").as_number() / step);
            for (int i = last + first; i <= last + end && i < size; ++i) {
                const double offset = std::abs((i - last) * step - band.at("target").as_number());
                rewards[i] = std::max(rewards[i], reward - offset * rule("offsetCost"));
            }
            break;
        }
    };
    for (int i = 1; i < size; ++i) {
        if (deltas[i] > threshold) {
            if ((i - last) * step > merge) {
                exit_bend();
                turn = 0;
            }
            last = i;
            turn += deltas[i];
        }
        double sweep = 0;
        for (int j = std::max(1, i - radius + 1); j <= std::min(size, i + radius); ++j) sweep += deltas[j];
        costs[i] = sweep;
    }
    exit_bend();

    const double pitch = rule("pitch"), tolerance = pitch * rule("pitchTolerance");
    const double gap_limit = rule("longest"), spacing = rule("spacing"), end_gap = rule("endGap");
    const double ratio = rule("blockRatio"), saving = rule("blockSaving");
    const double detour_cost = rule("detourCost"), long_cost = rule("longGapCost");
    const double bend_cost = rule("bendCost"), weight = rule("bendWeight"), apex = rule("apexWeight");
    std::vector<double> best(size + 1, std::numeric_limits<double>::infinity());
    best[0] = 0;
    struct Link { int start; std::vector<int> previous; };
    std::vector<Link> links;
    const int stages = opposite ? int(opposite->size()) - 1 : 1;
    for (int k=1; k<=stages; ++k) {
        const double target = opposite ? length - opposite->at(stages-k) : 0.;
        const int start = !opposite ? 1 : k==stages ? size : std::max(1,int(std::floor((target-pitch)/step)));
        const int stop = opposite && k!=stages ? std::min(size-1,int(std::ceil((target+pitch)/step))) : size;
        links.push_back({start, std::vector<int>(stop-start+1)});
        std::vector<double> buffer;
        if (opposite) buffer.assign(size + 1, std::numeric_limits<double>::infinity());
        auto& next = opposite ? buffer : best;
        for (int i = start; i <= stop; ++i) {
        const bool end = i == size;
        const double d = end ? length : i * step;
        if (!end && (d < end_gap || length - d < end_gap)) continue;
        const double penalty = end ? 0 : std::min(bend_cost, costs[i] * weight
            + std::max(0., costs[i] - straight) * apex) - rewards[i];
        for (int j = i - 1; j >= 0; --j) {
            const double gap = d - j * step;
            if (gap > gap_limit + spacing + step) break;
            if (gap < (end || !j ? end_gap : spacing) || !std::isfinite(best[j])) continue;
            const double dx = points[i].x - points[j].x, dz = points[i].z - points[j].z;
            const double chord = std::sqrt(dx * dx + dz * dz);
            const bool detour = chord < gap * ratio && gap - chord > saving;
            const double deviation = (gap - pitch) / tolerance;
            const double cost = best[j] + 1 + deviation * deviation + penalty
                + (detour ? detour_cost : 0) + (gap > gap_limit ? long_cost : 0);
            if (cost < next[i]) {
                next[i] = cost;
                links.back().previous[i-start] = j;
            }
        }
        }
        if (opposite) best.swap(buffer);
    }
    std::vector<double> distances{length};
    int stage = stages-1;
    for (int i=size; i>0;) {
        const auto& link = links.at(stage);
        i = link.previous.at(i-link.start);
        if (i>0) distances.push_back(i * step);
        if (opposite) --stage;
    }
    distances.push_back(0);
    std::reverse(distances.begin(), distances.end());
    return distances;
}
} // namespace

std::shared_ptr<const WorkshopNetwork> WorkshopCache::load(std::string_view source) {
    auto& [current, previous] = recent_;
    if (!current || current->bytes != source) {
        if (previous && previous->bytes == source) {
            current.swap(previous);
        } else {
            const auto data = parse_json(source);
            if (data.at("routeRules").at("schemaVersion").as_number() != 1) return {};
            auto entry = std::make_shared<const Entry>(source, data);
            previous = std::move(current);
            current = std::move(entry);
        }
    }
    return {current, &current->graph};
}

WorkshopNetwork::WorkshopNetwork(const JsonValue& data) {
    const auto& rules = data.at("routeRules");
    const auto& gates = data.at("workshopGates");
    gate_rules_ = gates;
    if (const auto* ramps = data.find("ramps"))
        for (const auto& r : ramps->as_array())
            ramps_.push_back({r.at("x0").as_number(), r.at("x1").as_number(), r.at("z").as_number(),
                              r.at("half").as_number(), r.at("ramp").as_number(), r.at("clearance").as_number()});
    minimum_ = data.at("minimum").as_number();
    maximum_ = data.at("maximum").as_number();
    gate_inset_ = data.at("approach").at("gateInset").as_number();
    roll_in_ = data.at("approach").at("rollIn").as_number();
    straight_ = gates.at("straight").as_number();
    loop_search_ = count_field(gates, "loopSearch");
    end_search_ = count_field(gates, "endSearch");
    max_edges_ = count_field(rules, "maxEdges");
    max_code_ = count_field(rules, "maxCodeLength");
    require(minimum_ > 0 && maximum_ >= minimum_ && maximum_ <= rules.at("maxWorkshopLength").as_number()
            && gate_inset_ >= 0 && max_edges_ > 0 && max_code_ > 0, "limits");
    require(rules.at("schemaVersion").as_number() == 1 && rules.at("codePrefix").as_string() == "R", "R1");
    campus_ = data.at("campus").as_string();
    map_revision_ = data.string_or("mapRevision", "");
    code_prefix_ = "R1." + campus_ + ".n."
        + token(data.at("revision").as_string(), count_field(rules, "maxNetworkRevisionLength")) + ".forward.1.";
    for (const auto& [id, location] : data.at("points").as_object()) {
        require(!id.empty() && location.as_array().size() == 2 && nodes_.emplace(id, nodes_.size()).second, id);
        points_.push_back({location.as_array()[0].as_number(), kRoadY, location.as_array()[1].as_number()});
        labels_.push_back(id);
    }
    for (const auto* key : {"roadNames", "endpoints"}) {
        if (const auto* names = data.find(key)) {
            for (const auto& [id, label] : names->as_object()) labels_[nodes_.at(id)] = label.as_string();
        }
    }
    outgoing_.resize(nodes_.size());
    for (const auto& path : data.at("paths").as_array()) {
        auto& rows = paths_.emplace_back();
        for (const auto& row : path.at("rows").as_array()) {
            const double d = row.at("distance").as_number();
            require(rows.empty() ? d == 0 : d >= rows.back().distance, "path distance");
            rows.push_back({point(row.at("p")), d});
        }
        require(rows.size() >= 2 && rows.back().distance == path.at("length").as_number(), "path length");
    }
    const auto max_id = count_field(rules, "maxEdgeIdLength");
    std::unordered_map<std::string, Index> base_ids;
    std::unordered_map<std::string, Index> ids;
    for (const auto& item : data.at("edges").as_array()) {
        const auto& id = item.at("id").as_string();
        require(ids.emplace(id, edges_.size()).second, id);
        const auto base = id.ends_with('r') ? id.substr(0, id.size() - 1) : id;
        const auto base_index = base_ids.emplace(base, base_ids.size()).first->second;
        Edge edge{id, nodes_.at(item.at("from").as_string()), nodes_.at(item.at("to").as_string()),
                  count_field(item, "pathIndex"), base_index, item.at("start").as_number(),
                  item.at("end").as_number(), item.at("span").as_number(),
                  point(item.at("entry")), point(item.at("exit")), item.at("gateHalfWidth").as_number(),
                  item.at("name").as_string(), item.bool_or("elevated", false), item.bool_or("workshopOnly", false)};
        token(id, max_id);
        require(edge.path < paths_.size() && std::min(edge.start, edge.end) >= 0
                && std::max(edge.start, edge.end) <= paths_[edge.path].back().distance
                && edge.span > 0 && edge.span == std::abs(edge.end - edge.start), id);
        outgoing_[edge.from].push_back(edges_.size());
        edges_.push_back(std::move(edge));
    }
    require(!edges_.empty(), "empty graph");
}

Vec3 WorkshopNetwork::edge_point(Index edge, double distance) const {
    return along(paths_[edges_[edge].path], distance);
}

bool WorkshopNetwork::matches(const MapWorldQuery& world) const {
    return campus_ == world.campus() && map_revision_ == world.map_revision();
}

// world/route-builder.js shortestNetworkLeg. Each incoming directed edge identifies
// its end node too. The insertion counter reproduces the JS queue's stable ties.
std::vector<WorkshopNetwork::Index> WorkshopNetwork::shortest_leg(
    Index from, Index to, Index previous, Index closing, const std::vector<bool>& used, bool streets_only) const {
    const Index none = edges_.size();
    using State = std::tuple<double, Index, Index>;
    std::priority_queue<State, std::vector<State>, std::greater<>> queue;
    std::vector<double> dist(none + 1, std::numeric_limits<double>::infinity());
    std::vector<Index> parent(none + 1, none);
    Index order = 0;
    dist[previous] = 0;
    queue.emplace(0, order++, previous);
    while (!queue.empty()) {
        const auto [cost, serial, prev] = queue.top();
        queue.pop();
        if (cost > dist[prev]) continue;
        const Index node = prev == none ? from : edges_[prev].to;
        if (node == to) {
            std::vector<Index> leg;
            for (Index i = prev; i != previous; i = parent[i]) leg.push_back(i);
            std::reverse(leg.begin(), leg.end());
            return leg;
        }
        const auto& exits = outgoing_[node];
        const bool multiple = streets_only
            ? std::count_if(exits.begin(), exits.end(), [&](Index i) { return !edges_[i].workshop_only; }) > 1
            : exits.size() > 1;
        for (Index i : exits) {
            const auto& edge = edges_[i];
            if (streets_only && edge.workshop_only) continue;
            if (closing != none && edge.to == to && dot(edge.exit, edges_[closing].entry) <= -.92) continue;
            const bool backtrack = prev != none && edge.to == edges_[prev].from;
            if (backtrack && multiple) continue;
            const double turn = prev == none ? 1 : dot(edges_[prev].exit, edge.entry);
            if (!backtrack && turn <= -.92) continue;
            const double penalty = (used[edge.base] ? 1.35 : 1) + (turn < .2 ? .08 : 0);
            const double next = cost + edge.span * penalty;
            if (next >= dist[i]) continue;
            dist[i] = next;
            parent[i] = prev;
            queue.emplace(next, order++, i);
        }
    }
    return {};
}

void WorkshopNetwork::layout(std::vector<Index> sections, WorkshopRoute& route) const {
    route.ramps=ramps_;
    const bool loop = route.loop;
    // Duplicate the seam's neighbours so joinTrack smooths the closing corner too.
    if (loop) {
        const Index first = sections.front(), last = sections.back();
        sections.insert(sections.begin(), last);
        sections.push_back(first);
    }
    Path stitched;
    std::vector<Index> starts;
    auto at = [&](const Edge& edge, double t) {
        return along(paths_[edge.path], mix(edge.start, edge.end, t));
    };
    auto cut = [](const Edge& edge) { return std::min(.19, 4.2 / std::max(1., edge.span)); };
    for (Index i = 0; i < sections.size(); ++i) {
        const auto& edge = edges_[sections[i]];
        const bool last = i + 1 == sections.size();
        const double from = i ? cut(edge) : 0, end = last ? 1 : 1 - cut(edge);
        const double count = std::max(3., std::ceil(edge.span * (end - from) / .61));
        starts.push_back(stitched.size());
        for (double j = 0; j <= count; ++j) append(stitched, at(edge, mix(from, end, j / count)));
        if (last) continue;
        const auto& next = edges_[sections[i + 1]];
        const auto inlet = at(edge, end), outlet = at(next, cut(next));
        const auto joint = lerp(at(edge, 1), at(next, 0), .5);
        for (int j = 1; j <= 8; ++j) {
            const double f = j / 9.;
            append(stitched, lerp(lerp(inlet, joint, f), lerp(joint, outlet, f), f));
        }
    }

    const double from = loop ? stitched[starts[1] - 4].distance : 0;
    const double to = loop ? stitched[starts.back() - 4].distance : stitched.back().distance;
    const double length = to - from;
    if (length < minimum_ || length > maximum_) return;
    double start = 0;
    if (!loop) {
        const double range = std::min(end_search_, std::floor(length * .06));
        start = launch_line(stitched, gate_inset_, 1, range).at;
        const double finish = launch_line(stitched, length - gate_inset_, -1, range).at;
        route.path = slice(stitched, start, finish);
        route.forward = launch(stitched, start - roll_in_, 1);
        route.reverse = launch(stitched, finish + roll_in_, -1);
    } else {
        auto track = slice(stitched, from, to);
        const double range = std::min(loop_search_, std::floor(length / 4));
        const auto ahead = launch_line(track, 0, 1, range), behind = launch_line(track, length, -1, range);
        const double seam = bend(stitched, from, std::min({7., from, stitched.back().distance - to}));
        if (seam > straight_ || ahead.score > straight_ || behind.score > straight_) {
            const auto a = launch_line(track, 8, 1, range), b = launch_line(track, length - 8, -1, range);
            start = a.score <= b.score ? a.at : b.at;
            const auto origin = along(track, start);
            append(route.path, origin);
            for (const auto& row : track)
                if (row.distance > start && row.distance < length) append(route.path, row.p);
            for (const auto& row : track)
                if (row.distance < start) append(route.path, row.p);
            append(route.path, origin);
        } else {
            route.path = std::move(track);
        }
        route.forward = launch(route.path, route.path.back().distance - roll_in_, 1);
        route.reverse = launch(route.path, roll_in_, -1);
    }
    const Index first = loop ? 1 : 0, last = sections.size() - first - 1;
    const auto forward_stations = stations(route.path, gate_rules_);
    for (bool backward : {false, true}) {
      const auto distances = backward ? stations(route.path, gate_rules_, &forward_stations) : forward_stations;
      for (double d : distances) {
        const double at = backward ? route.path.back().distance - d : d;
        const double pos = loop ? std::fmod(start + at, length) : start + at;
        Index i = first;
        while (i < last && stitched[starts[i + 1]].distance - from <= pos) ++i;
        const auto& edge = edges_[sections[i]];
        auto f = direction(route.path, at);
        if (backward) f = {-f.x,-f.y,-f.z};
        (backward ? route.reverse_gates : route.gates).push_back({along(route.path, at), f, d, edge.half_width, edge.name});
      }
    }
    route.reverse_gates.front().name = "起点";
    route.reverse_gates.back().name = "终点";
    route.gates.front().name = labels_[edges_[sections[first]].from];
    route.gates.back().name = labels_[edges_[sections[last]].to];
}

WorkshopRoute WorkshopNetwork::build(const std::vector<std::string>& waypoints) const {
    WorkshopRoute result;
    using Status = WorkshopRoute::Status;
    std::vector<Index> stops;
    for (const auto& id : waypoints) {
        const auto it = nodes_.find(id);
        if (it == nodes_.end()) continue;
        stops.push_back(it->second);
        result.waypoints.push_back(id);
    }
    const Index none = edges_.size();
    std::vector<bool> used(edges_.size());
    std::vector<Index> sections;
    // route-builder.js sampleEdgePolyline keeps completed legs visible on a bad pick.
    auto reject = [&](Status reason) {
        result.status = reason;
        for (Index index : sections) {
            const auto& edge = edges_[index];
            const double steps = std::max(2., std::ceil(edge.span / 12));
            for (double i = 0; i <= steps; ++i) {
                const Vec3 p = along(paths_[edge.path], mix(edge.start, edge.end, i / steps));
                if (reason != Status::Disconnected && !result.draft.empty()) {
                    const Vec3 prev = result.draft.back();
                    if (std::hypot(p.x - prev.x, p.z - prev.z) <= .5) continue;
                }
                result.draft.push_back(p);
            }
        }
        return std::move(result);
    };
    for (Index i = 1; i < stops.size(); ++i) {
        if (stops[i - 1] == stops[i]) continue;
        const bool close = i + 1 == stops.size() && stops[i] == stops.front();
        const auto leg = shortest_leg(stops[i - 1], stops[i], sections.empty() ? none : sections.back(),
                                      close && !sections.empty() ? sections.front() : none, used);
        if (leg.empty()) return reject(Status::Disconnected);
        for (Index index : leg) {
            const auto& edge = edges_[index];
            if (!sections.empty() && edges_[sections.back()].to != edge.from) return reject(Status::Disconnected);
            used[edge.base] = true;
            result.flyover |= edge.elevated;
            sections.push_back(index);
            result.edges.push_back(edge.id);
            result.span += edge.span;
        }
    }
    if (sections.empty()) return result;
    if (sections.size() > max_edges_) return reject(Status::TooManyEdges);
    // validateRouteRef checks the raw chain before workshopLayout checks its smoothed length.
    result.loop = edges_[sections.front()].from == edges_[sections.back()].to;
    if (result.span >= minimum_ && result.span <= maximum_) layout(sections, result);
    if (result.path.empty() || result.path.back().distance > maximum_) return reject(Status::OutOfRange);
    std::string code = code_prefix_;
    for (Index i = 0; i < result.edges.size(); ++i) {
        if (i) code += ',';
        code += token(result.edges[i], result.edges[i].size()) + "~1";
    }
    if (code.size() > max_code_) return reject(Status::CodeTooLong);
    result.code = std::move(code);
    result.status = Status::Ready;
    return result;
}

CustomRoute WorkshopRoute::make_trial(MapWorldQuery& world, std::string id, std::string name, bool backward, int laps) const {
    require(status == Status::Ready && gates.size() >= 2, "incomplete route");
    CustomRoute trial;
    trial.id = std::move(id);
    trial.name = std::move(name);
    trial.campus = world.campus();
    trial.map_revision = world.map_revision();
    trial.waypoints = waypoints;
    trial.route_code = code;
    require(laps>=1 && laps<=3 && (laps==1 || loop), "lap count");
    trial.laps = laps;
    trial.reversed = backward;
    trial.length_m = path.back().distance * laps;
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (i % 5 == 0 || i + 1 == path.size()) trial.preview.push_back(path[i].p);
    }
    // Source network points are road-relative. Saved native routes use world space.
    CourseParams course;
    course.flyover = flyover;
    const auto& launch = backward ? reverse : forward;
    if (backward) std::reverse(trial.preview.begin(),trial.preview.end());
    trial.start_pos = world.course_ground(course, launch.spawn);
    trial.start_heading = launch.heading;
    trial.starts_before_gate = true;
    const auto& selected = backward ? reverse_gates : gates;
    // At a lap seam the tangent spans the previous finish and the new start.
    Path repeated;
    if (laps>1) {
        for (int lap=0; lap<laps; ++lap)
            for (size_t i=lap?1:0; i<path.size(); ++i)
                append(repeated, path[backward ? path.size()-1-i : i].p);
    }
    for (int lap=0; lap<laps; ++lap) {
      for (size_t i=lap?1:0; i<selected.size(); ++i) {
        auto g=selected[i];
        if (laps>1) {
            const auto distance = (g.distance + path.back().distance*lap) * (repeated.back().distance/trial.length_m);
            g.p = along(repeated, distance);
            g.forward = direction(repeated, distance);
            if (!i) g.name = "起点";
            if (i+1==selected.size()) g.name = lap+1==laps ? "终点" : "第 "+std::to_string(lap+1)+" 圈";
        }
        auto p = g.p;
        const double ground = world.ride_elevation(p.x, p.z);
        p.y += ground;
        double rise = 0;
        if (flyover) {
            if (auto deck = world.course_deck_at(p.x, p.z, g.forward)) {
                for (const auto& r : ramps) {
                    if (p.x<r.x0 || p.x>r.x1 || std::abs(p.z-r.z)>r.half) continue;
                    const double t=clamp(std::min(p.x-r.x0,r.x1-p.x)/r.ramp,0.,1.);
                    deck=kCityAsphalt+r.clearance*t*t*(3-2*t);
                    break;
                }
                rise = std::max(0., *deck - (ground + kCityAsphalt));
            }
        }
        trial.gates.push_back({p, g.forward, {-g.forward.z, 0, g.forward.x}, g.half_width, rise});
        trial.gate_names.push_back(g.name);
        trial.gates.back().sample_cross_slope(world);
      }
    }
    return trial;
}

} // namespace forzero
