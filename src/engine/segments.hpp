#pragma once

#include "core/math.hpp"

#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace forzero::segments {

enum class Status { Missing, Unsupported, Invalid, Ready };
struct Edge {
    std::size_t from{}, to{};
    std::vector<Vec3> path; // directed, metres, Y up
};
struct Features {
    double length{}, grade{}, curvature{}; // horizontal metres, rise/run, absolute radians/metre
    bool reachable{};
};
struct Network {
    Status status = Status::Missing;
    std::vector<Features> edges;
    std::vector<std::size_t> candidates;
};

inline bool finite(Vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

// Starts are indices of directed edges accessible from the supplied entrances.
// Topology alone cannot join two decks. Endpoints must coincide in 3-D too.
inline Network analyse(unsigned version, std::span<const Edge> roads, std::span<const std::size_t> starts,
                       double min_length, double junction_radius, double level_tolerance) {
    if (version != 1) return {Status::Unsupported, {}, {}};
    if (roads.empty()) return {};
    const Network invalid{Status::Invalid, {}, {}};
    if (!(min_length >= 0 && junction_radius >= 0 && level_tolerance >= 0 &&
          std::isfinite(min_length + junction_radius + level_tolerance))) return invalid;
    Network out;
    out.edges.resize(roads.size());
    std::unordered_map<std::size_t, std::vector<std::size_t>> outgoing;
    for (std::size_t i = 0; i < roads.size(); ++i) {
        const auto& path = roads[i].path;
        if (path.size() < 2 || !finite(path.front())) return invalid;
        auto& f = out.edges[i];
        Vec2 last{};
        for (std::size_t j = 1; j < path.size(); ++j) {
            if (!finite(path[j])) return invalid;
            const Vec2 v{path[j].x - path[j-1].x, path[j].z - path[j-1].z};
            const double d = std::hypot(v.x, v.z);
            if (d < 1e-6) {
                if (std::abs(path[j].y - path[j-1].y) > 1e-6) return invalid;
                continue;
            }
            if (f.length > 0)
                f.curvature += std::atan2(std::abs(v.x * last.z - v.z * last.x), v.x * last.x + v.z * last.z);
            f.length += d;
            last = v;
        }
        if (!(f.length > 0)) return invalid;
        f.grade = (path.back().y - path.front().y) / f.length;
        f.curvature /= f.length;
        if (!std::isfinite(f.length + std::abs(f.grade) + f.curvature)) return invalid;
        outgoing[roads[i].from].push_back(i);
    }
    std::vector<std::size_t> queue;
    const auto visit = [&](std::size_t i) {
        if (out.edges[i].reachable) return;
        out.edges[i].reachable = true;
        queue.push_back(i);
    };
    for (const auto i : starts) {
        if (i >= roads.size()) return invalid;
        visit(i);
    }
    for (std::size_t j = 0; j < queue.size(); ++j) {
        const auto& road = roads[queue[j]];
        const auto next = outgoing.find(road.to);
        if (next == outgoing.end()) continue;
        const Vec3 p = road.path.back();
        for (const auto i : next->second) {
            const Vec3 q = roads[i].path.front();
            if (std::abs(p.y-q.y) <= level_tolerance && std::hypot(p.x-q.x,p.z-q.z) <= junction_radius) visit(i);
        }
    }
    for (std::size_t i = 0; i < roads.size(); ++i)
        if (out.edges[i].reachable && out.edges[i].length >= min_length) out.candidates.push_back(i);
    out.status = Status::Ready;
    return out;
}

struct Hit {
    int index;
    double fraction; // position inside the current fixed step
};
struct Metrics {
    double elapsed_ms{}, distance{}, min_speed = std::numeric_limits<double>::infinity(), max_speed{};
    int gates{};
};
enum class Phase { Waiting, Running, Interrupted, Complete };
// Caller owns the state. A retry must initialise a fresh interval. A repeated
// tick (rewind), a gap or a skipped gate invalidates the current interval.
struct Interval {
    int gate_count{};
    Phase phase = Phase::Waiting;
    Metrics metrics;
    std::uint64_t next_tick{};
    Vec3 previous{};

    void interrupt() { if (phase != Phase::Complete) phase = Phase::Interrupted; }
    void sample(std::uint64_t tick, double step_ms, Vec3 from, Vec3 to, double speed,
                std::optional<Hit> hit = {}) {
        if (phase == Phase::Complete || phase == Phase::Interrupted) return;
        if (gate_count < 2 || !(step_ms > 0) || !std::isfinite(step_ms + std::abs(speed)) ||
            !finite(from) || !finite(to) ||
            (phase == Phase::Running && (tick != next_tick ||
             std::hypot(previous.x-from.x,previous.y-from.y,previous.z-from.z)>.001)) ||
            (hit && (hit->index != metrics.gates || !(hit->fraction >= 0 && hit->fraction <= 1)))) {
            interrupt();
            return;
        }
        double begin = 0, end = 1;
        if (phase == Phase::Waiting) {
            if (!hit) return;
            begin = hit->fraction;
            phase = Phase::Running;
        }
        next_tick = tick + 1;
        previous = to;
        if (hit && ++metrics.gates == gate_count) {
            end = hit->fraction;
            phase = Phase::Complete;
        }
        metrics.elapsed_ms += step_ms * (end - begin);
        metrics.distance += std::hypot(to.x-from.x, to.y-from.y, to.z-from.z) * (end - begin);
        metrics.min_speed = std::min(metrics.min_speed, speed);
        metrics.max_speed = std::max(metrics.max_speed, speed);
        if (!std::isfinite(metrics.elapsed_ms + metrics.distance) ||
            (phase == Phase::Complete && metrics.elapsed_ms <= 0)) phase = Phase::Interrupted;
    }
};
} // namespace forzero::segments
