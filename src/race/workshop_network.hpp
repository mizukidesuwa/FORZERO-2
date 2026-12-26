#pragma once

#include "core/math.hpp"
#include "core/json.hpp"

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace forzero {

struct CustomRoute;
class MapWorldQuery;

struct WorkshopSample {
    Vec3 p;
    double distance;
};

struct WorkshopGate {
    Vec3 p, forward;
    double distance, half_width;
    std::string name;
};

struct WorkshopStart {
    Vec3 spawn;
    double heading = 0;
};

struct WorkshopRamp { double x0, x1, z, half, ramp, clearance; };

struct WorkshopRoute {
    std::vector<WorkshopRamp> ramps;
    enum class Status { NeedPoints, Disconnected, TooManyEdges, OutOfRange, CodeTooLong, Ready };
    Status status = Status::NeedPoints;
    bool loop = false;
    bool flyover = false;
    double span = 0; // Total edge length before corner smoothing and gate insets.
    std::vector<Vec3> draft; // Coarse preview when the selected edges cannot form a timed course.
    std::vector<std::string> waypoints; // Selected junctions, not every node traversed.
    std::vector<std::string> edges; // Directed IDs in traversal order, each with R1 direction +1.
    std::vector<WorkshopSample> path;
    std::vector<WorkshopGate> gates, reverse_gates;
    WorkshopStart forward, reverse;
    std::string code;
    CustomRoute make_trial(MapWorldQuery& world, std::string id, std::string name, bool backward = false, int laps = 1) const;
};

// Owns the routing data independently of the offline snapshot's JSON lifetime.
class WorkshopNetwork {
public:
    explicit WorkshopNetwork(const JsonValue& snapshot);
    const auto& paths() const { return paths_; }
    WorkshopRoute build(const std::vector<std::string>& waypoints) const;

private:
    friend class ActivitySession;
    friend class Exploration;
    bool matches(const MapWorldQuery& world) const;
    using Index = std::size_t;
    using Path = std::vector<WorkshopSample>;
    struct Edge {
        std::string id;
        Index from, to, path, base;
        double start, end, span;
        Vec3 entry, exit;
        double half_width;
        std::string name;
        bool elevated, workshop_only;
    };
    std::unordered_map<std::string, Index> nodes_;
    std::vector<Vec3> points_;
    std::vector<std::vector<Index>> outgoing_;
    std::vector<Edge> edges_;
    std::vector<Path> paths_;
    std::vector<std::string> labels_;
    JsonValue gate_rules_;
    std::vector<WorkshopRamp> ramps_;
    std::string code_prefix_, campus_, map_revision_;
    Index max_edges_, max_code_;
    double minimum_, maximum_, gate_inset_, roll_in_, straight_, loop_search_, end_search_;

    std::vector<Index> shortest_leg(Index from, Index to, Index previous, Index closing,
                                    const std::vector<bool>& used, bool streets_only = false) const;
    Vec3 edge_point(Index edge, double distance) const;
    void layout(std::vector<Index> sections, WorkshopRoute& route) const;
};

// Retain only the two most recently compiled road graphs in a ride. A pending
// switch copies the references. Cancelling it cannot modify the live cache.
class WorkshopCache {
    struct Entry {
        std::string bytes;
        WorkshopNetwork graph;
        Entry(std::string_view source, const JsonValue& data) : bytes(source), graph(data) {}
    };
    std::array<std::shared_ptr<const Entry>, 2> recent_{};
public:
    // A different file with the same map revision still needs full validation.
    // An unsupported rule version returns null. Invalid input throws.
    std::shared_ptr<const WorkshopNetwork> load(std::string_view source);
};

} // namespace forzero
