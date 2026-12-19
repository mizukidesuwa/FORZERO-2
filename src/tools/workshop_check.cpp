#include "core/json.hpp"
#include "race/workshop_network.hpp"
#include "race/time_trial.hpp"
#include "render/gate_mesh.hpp"

#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>

using namespace forzero;

namespace {
double vector_error(Vec3 p, const JsonValue& value) {
    const auto& v = value.as_array();
    return std::hypot(p.x - v.at(0).as_number(), p.y - v.at(1).as_number(), p.z - v.at(2).as_number());
}

WorkshopRoute verify(const WorkshopNetwork& network, const JsonValue& example) {
    std::vector<std::string> stops;
    for (const auto& stop : example.at("waypoints").as_array()) stops.push_back(stop.as_string());
    const auto route = network.build(stops);
    const auto& refs = example.at("edges").as_array();
    for (std::size_t i = 0; i < std::min(route.edges.size(), refs.size()); ++i) {
        const auto& id = refs[i].at("id").as_string();
        if (id != route.edges[i] || refs[i].at("direction").as_number() != 1)
            throw std::runtime_error("Edge " + std::to_string(i) + " expected " + id + "~"
                + std::to_string(refs[i].at("direction").as_int()) + ", got " + route.edges[i] + "~1");
    }
    if (route.edges.size() != refs.size()) throw std::runtime_error("Expected " + std::to_string(refs.size())
        + " edges, got " + std::to_string(route.edges.size()));
    if (route.status != WorkshopRoute::Status::Ready || route.path.empty())
        throw std::runtime_error("Could not build workshop route");
    if (route.loop != example.at("loop").as_bool()) throw std::runtime_error("Closure mismatch");
    if (route.code != example.at("code").as_string()) throw std::runtime_error("R1 mismatch");

    // Check the same every-fifth-row preview as route-builder.js, including the final row.
    const auto& preview = example.at("polyline").as_array();
    std::size_t index = 0;
    double worst = 0;
    constexpr double tolerance_m = 1e-9;
    for (std::size_t i = 0; i < route.path.size(); ++i) {
        if (i % 5 && i + 1 != route.path.size()) continue;
        const auto& p = route.path[i].p;
        const auto& xy = preview.at(index).as_array();
        const double error = std::hypot(p.x - xy.at(0).as_number(), p.z - xy.at(1).as_number());
        if (!(error <= tolerance_m)) {
            std::cerr << "Preview point " << index << " differs by " << error << " m\n";
            throw std::runtime_error("Preview mismatch");
        }
        worst = std::max(worst, error);
        ++index;
    }
    if (index != preview.size()) throw std::runtime_error("Preview size mismatch");
    const double length = route.path.back().distance;
    const double delta = std::abs(length - example.at("length").as_number());
    const auto& gates = example.at("gates").as_array();
    if (gates.size() != route.gates.size()) throw std::runtime_error("Gate count mismatch");
    double gate_error = 0, spawn_error = 0, heading_error = 0;
    for (std::size_t i = 0; i < gates.size(); ++i) {
        const auto& gate = route.gates[i];
        const auto& ref = gates[i];
        const double error = vector_error(gate.p, ref.at("p"));
        if (!(error <= tolerance_m && vector_error(gate.forward, ref.at("f")) <= 1e-12 &&
              std::abs(gate.distance - ref.at("distance").as_number()) <= tolerance_m &&
              gate.half_width == ref.at("half").as_number() && gate.name == ref.at("name").as_string())) {
            std::cerr << "Gate " << i << " at " << gate.distance << " m, position error " << error << " m\n";
            throw std::runtime_error("Gate mismatch");
        }
        gate_error = std::max(gate_error, error);
    }
    for (bool reverse : {false, true}) {
        const auto& start = reverse ? route.reverse : route.forward;
        const auto& ref = example.at("approach").at(reverse ? "reverse" : "forward");
        const double error = vector_error(start.spawn, ref.at("spawn"));
        const double angle = std::abs(wrap_angle(start.heading - ref.at("heading").as_number()));
        if (!(error <= tolerance_m && angle <= 1e-12))
            throw std::runtime_error(reverse ? "Reverse start mismatch" : "Forward start mismatch");
        spawn_error = std::max(spawn_error, error);
        heading_error = std::max(heading_error, angle);
    }
    std::cout << (route.loop ? "Loop " : "Open ") << route.edges.size() << " edges, R1 matched, "
              << std::setprecision(17) << length << " m, length error " << delta << " m, "
              << index << " preview points, max error " << worst << " m, " << gates.size()
              << " gates, max error " << gate_error << " m, forward/reverse start errors "
              << spawn_error << " m and " << heading_error << " rad\n";
    if (!(delta <= tolerance_m)) throw std::runtime_error("Length mismatch");

    if (network.build({stops.front(), stops.front()}).status != WorkshopRoute::Status::NeedPoints)
        throw std::runtime_error("Repeated point produced a route");
    if (route.loop) {
        // FORZERO-6 buildCustomNetworkRoute on the same London loop repeated 3 and 5 times.
        std::vector<std::string> long_route = stops;
        for (int laps = 2; laps <= 5; ++laps) {
            long_route.insert(long_route.end(), stops.begin() + 1, stops.end());
            if (laps != 3 && laps != 5) continue;
            const auto invalid = network.build(long_route);
            const auto expected = laps == 3 ? WorkshopRoute::Status::OutOfRange : WorkshopRoute::Status::TooManyEdges;
            if (invalid.status != expected || invalid.edges.size() != (laps == 3 ? 755u : 1245u))
                throw std::runtime_error("Long route did not match London length or edge limit");
        }
    }
    stops.insert(stops.begin(), stops.front());
    if (network.build(stops).code != route.code) throw std::runtime_error("Repeated waypoint changed the route");
    return route;
}

// Intersect the submitted triangles with the centre of the lane. Ignore road paint.
double beam_clearance(const RouteGate& gate) {
    std::vector<float> vertices;
    std::vector<std::uint32_t> indices;
    append_gate_mesh(gate, false, true, false, vertices, indices);
    auto offset = [&](size_t i) {
        return (vertices.at(i) - gate.pos.x) * gate.side.x + (vertices.at(i + 2) - gate.pos.z) * gate.side.z;
    };
    double lowest = 1e9;
    for (size_t j = 0; j < indices.size(); ++j) {
        const auto a = indices[j] * 11, b = indices[j % 3 == 2 ? j-2 : j+1] * 11;
        const double x = offset(a), z = offset(b);
        if (x * z > 0 || x == z) continue;
        const double height = mix(vertices.at(a+1), vertices.at(b+1), x / (x-z)) - gate.pos.y - gate.rise;
        if (height > .1) lowest = std::min(lowest, height);
    }
    return lowest;
}

// Output goes to an isolated demo profile beside the snapshot, never to the live save root.
void check_trial(const WorkshopRoute& route, MapWorldQuery& world, const std::filesystem::path& dir, bool demo) {
    auto trial = route.make_trial(world, route.loop ? "example-2" : "example-1",
                                  route.loop ? "伦敦环线" : "伦敦街区短程");
    double lowest = 1e9;
    for (const auto& gate : trial.gates) {
        const auto p = gate.pos;
        if (std::abs(p.y - world.ride_elevation(p.x, p.z) - kRoadY) > 1e-9)
            throw std::runtime_error("Gate does not follow the road surface");
        const double height = beam_clearance(gate);
        const double expected = 5.09 - .082 - kRoadY +
            .5 * (gate.left_dy + gate.right_dy) * (gate.half_width + .08) * 4.15 / (4.13 * gate.half_width);
        if (!(std::abs(height - expected) < 1e-4))
            throw std::runtime_error("Wrong beam height at " + std::to_string(p.x) + ", " + std::to_string(p.z));
        lowest = std::min(lowest, height);
    }
    std::cout << "First gate clearance " << beam_clearance(trial.gates.front()) << " m, lowest " << lowest << " m\n";
    if (!demo) return;
    TimeTrialSession session;
    session.set_save_root((dir / "play").string());
    const auto file = session.route_path_for(trial);
    if (!save_route_json(trial, file)) throw std::runtime_error("Cannot write " + file);
    const auto loaded = load_route_json(file);
    if (!loaded || !loaded->starts_before_gate || loaded->gates.size() != trial.gates.size())
        throw std::runtime_error("Route reload failed");
    // Exercise the actual timing detector on either side of each serialized gate.
    for (const auto& gate : loaded->gates) {
        const auto p = gate.pos, f = gate.forward;
        const Vec3 a{p.x - f.x, p.y, p.z - f.z}, b{p.x + f.x, p.y, p.z + f.z};
        if (!crosses_gate(gate, a, b) || crosses_gate(gate, b, a))
            throw std::runtime_error("Invalid direction after save");
    }
    std::cout << "Saved and reloaded " << file << "\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        const bool demo = argc == 3 && std::string(argv[2]) == "--demo";
        if (argc != 2 && !demo) throw std::runtime_error("Usage: forzero_workshop_check <bloomsbury.json> [--demo]");
        const auto data = parse_json_file(argv[1]);
        if (data.at("campus").as_string() != "bloomsbury" || data.at("mapRevision").as_string() != "bloomsbury-p6"
            || data.at("revision").as_string() != "bloomsbury-network-v1")
            throw std::runtime_error("Expected the Bloomsbury p6 workshop network v1");
        const WorkshopNetwork network(data);
        MapWorldQuery world("assets/maps/bloomsbury/world.fzwq");
        if (world.campus() != data.at("campus").as_string() || world.map_revision() != data.at("mapRevision").as_string())
            throw std::runtime_error("Network and map must have the same revision");
        bool open = false, loop = false;
        for (const auto& example : data.at("examples").as_array()) {
            const auto route = verify(network, example);
            check_trial(route, world, std::filesystem::path(argv[1]).parent_path(), demo);
            if (example.at("loop").as_bool()) loop = true;
            else open = true;
        }
        if (!open || !loop) throw std::runtime_error("Both open and loop cases are required");
        if (network.build({"-133.8,-67.3", "-196,-28"}).status != WorkshopRoute::Status::OutOfRange
            || network.build({"-262,236.5", "786.2,599.1"}).status != WorkshopRoute::Status::Disconnected)
            throw std::runtime_error("Short or disconnected London route accepted");
        std::cout << "Repeated, short, disconnected, overlength and over-edge-limit checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Workshop check failed: " << e.what() << '\n';
        return 1;
    }
}
