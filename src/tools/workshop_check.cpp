#include "core/json.hpp"
#include "race/workshop_network.hpp"
#include "race/route_store.hpp"
#include "race/time_trial.hpp"
#include "render/gate_mesh.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

using namespace forzero;

namespace {
double vector_error(Vec3 p, const JsonValue& value) {
    const auto& v = value.as_array();
    return std::hypot(p.x - v.at(0).as_number(), p.y - v.at(1).as_number(), p.z - v.at(2).as_number());
}

WorkshopRoute verify(const WorkshopNetwork& network, const JsonValue& example, bool london) {
    std::vector<std::string> stops;
    for (const auto& stop : example.at("waypoints").as_array()) stops.push_back(stop.as_string());
    const auto route = network.build(stops);
    if (route.waypoints != stops) throw std::runtime_error("Selected junctions changed");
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
    if (london && route.loop) {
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

// The route itself is road-relative. Separately report differences between the
// native terrain grid and the source's continuous ground query (notably shunde2).
void compare_terrain(const CustomRoute& trial, const JsonValue& ground) {
    const double spawn = std::abs(trial.start_pos.y - ground.at("spawn").as_number());
    double worst = 0;
    const auto& expected = ground.at("gates").as_array();
    if (expected.size() != trial.gates.size()) throw std::runtime_error("Ground reference size mismatch");
    for (size_t i = 0; i < trial.gates.size(); ++i) {
        const auto& gate = trial.gates[i];
        const double delta = std::abs(gate.pos.y + gate.rise - expected[i].as_number());
        if (worst <= 1e-9 && delta > 1e-9) std::cout << "First terrain difference at gate[" << i << "] " << delta << " m\n";
        worst = std::max(worst, delta);
    }
    std::cout << "Grounded spawn error " << spawn << " m, max gate elevation error " << worst << " m\n";
}

// Output goes to an isolated profile beside the snapshot, never to the live save root.
void check_trial(const WorkshopRoute& route, MapWorldQuery& world, const JsonValue& example, int number,
                 const std::filesystem::path& save_dir) {
    const std::string campus = world.campus()=="shunde2" ? "栖霭湖" : world.campus()=="whut" ? "武理" :
        world.campus()=="gdut" ? "广工" : world.campus()=="zzu" ? "郑大" : world.campus()=="yuehai" ? "深大粤海" : "伦敦";
    const std::string name = campus + (number==3 ? "工大路下穿" : route.loop ? "环线" : "街区短程");
    auto trial = route.make_trial(world, "example-" + std::to_string(number), name);
    auto check_variant = [&](bool backward, int laps, const JsonValue& data) {
        const auto candidate = route.make_trial(world, trial.id, name, backward, laps);
        const auto& expected = data.as_array();
        if (candidate.gates.size()!=expected.size() || candidate.laps != laps || candidate.reversed != backward)
            throw std::runtime_error("Wrong gate count in workshop variant");
        for (size_t i=0; i<expected.size(); ++i) {
            const auto& ref=expected[i];
            const auto& g=candidate.gates[i];
            Vec3 p=g.pos;
            p.y-=world.ride_elevation(p.x,p.z);
            if (vector_error(p,ref.at("p"))>1e-8 || vector_error(g.forward,ref.at("f"))>1e-8 ||
                g.half_width!=ref.at("half").as_number() || candidate.gate_names[i]!=ref.at("name").as_string() ||
                std::abs(g.rise-ref.at("rise").as_number())>1e-9) {
                std::cerr<<"variant reverse="<<backward<<" laps="<<laps<<" gate "<<i<<" p "<<vector_error(p,ref.at("p"))
                         <<" direction "<<vector_error(g.forward,ref.at("f"))<<" name "<<candidate.gate_names[i]
                         <<" expected "<<ref.at("name").as_string()<<" rise "<<g.rise<<" vs "<<ref.at("rise").as_number()<<"\n";
                throw std::runtime_error("Workshop variant mismatch");
            }
        }
    };
    check_variant(true,1,example.at("reverseGates"));
    for (const auto& v : example.at("laps").as_array())
        check_variant(v.at("direction").as_string()=="reverse", int(v.at("laps").as_number()), v.at("gates"));
    RouteStore separate;
    const auto previous=separate.record_path(trial,BudgetClass::Open,"day",VehicleId::Bike,0);
    const auto sparse=separate.record_path(trial,BudgetClass::Open,"day",VehicleId::Bike,1);
    if (previous==sparse || sparse==separate.record_path(trial,BudgetClass::Open,"day",VehicleId::Bike,3))
        throw std::runtime_error("Traffic record groups overlap");
    if (const auto* ground = example.find("ground")) compare_terrain(trial, *ground);
    double lowest = 1e9;
    for (size_t i = 0; i < trial.gates.size(); ++i) {
        const auto& gate = trial.gates[i];
        const auto p = gate.pos;
        if (std::abs(p.y - world.ride_elevation(p.x, p.z) - kRoadY) > 1e-9)
            throw std::runtime_error("Gate does not follow the road surface");
        const double rise = example.at("gates").as_array().at(i).at("rise").as_number();
        if (!(std::abs(gate.rise - rise) <= 1e-9)) {
            std::cerr << "Gate " << i << " expected deck rise " << rise << ", got " << gate.rise << "\n";
            throw std::runtime_error("Deck rise mismatch");
        }
        const double height = beam_clearance(gate);
        const double expected = 5.09 - .082 - kRoadY +
            .5 * (gate.left_dy + gate.right_dy) * (gate.half_width + .08) * 4.15 / (4.13 * gate.half_width);
        if (!(std::abs(height - expected) < 1e-4)) {
            std::cerr << "Gate " << i << " expected clearance " << expected << ", got " << height
                      << ", left/right height differences " << gate.left_dy << ", " << gate.right_dy << "\n";
            throw std::runtime_error("Wrong beam height at " + std::to_string(p.x) + ", " + std::to_string(p.z));
        }
        lowest = std::min(lowest, height);
    }
    std::cout << "First gate clearance " << beam_clearance(trial.gates.front()) << " m, lowest " << lowest << " m\n";
    if (trial.route_code != route.code || trial.waypoints != route.waypoints
        || trial.length_m != route.path.back().distance || trial.preview.size() != example.at("polyline").as_array().size())
        throw std::runtime_error("Missing workshop metadata");
    if (save_dir.empty()) return;
    RouteStore store(save_dir.string());
    // A second player receives only the R1 code, in reverse and on three
    // laps for loops. The saved course stays forward, editable and PB-free.
    RouteStore other((save_dir/"exchange").string());
    RouteLibraryEntry outgoing;
    outgoing.route=route.make_trial(world,trial.id,name,true,route.loop?3:1);
    const auto code=RouteStore::share_route(outgoing);
    auto received=other.collect_route(code,world,{},{});
    if(received.selected.empty() || !received.reverse || received.laps!=outgoing.route.laps)
        throw std::runtime_error("Importing "+code+": "+received.message);
    const auto imported=other.load_route(world.campus(),received.selected);
    if(!imported || imported->route_code!=route.code || imported->gates.size()!=trial.gates.size() ||
       imported->reversed || imported->laps!=1 || imported->waypoints.empty())
        throw std::runtime_error("Forward route could not be rebuilt from shared code");
    RouteLibraryEntry row;
    row.route=*imported;
    if(other.collect_route(code,world,{},{row}).selected!=row.route.id ||
       !other.collect_route(code+",unknown~1",world,{},{}).selected.empty())
        throw std::runtime_error("Duplicate or unknown road accepted");
    if(!other.delete_route(world.campus(),received.selected))
        throw std::runtime_error("Could not delete imported network route");
    if(world.campus()=="bloomsbury" && number==1) {
        RouteLibraryEntry hand;
        hand.route=make_starter_route(world,SimParams{});
        hand.route.name="手放门";
        auto received_manual=other.collect_route(RouteStore::share_route(hand),world,{},{});
        if(received_manual.selected.empty()) throw std::runtime_error("Manual gate import: "+received_manual.message);
        const auto manual=other.load_route(world.campus(),received_manual.selected);
        if(!manual || manual->gates.size()!=hand.route.gates.size() || manual->name!=hand.route.name ||
           manual->official || manual->starts_before_gate) throw std::runtime_error("Wrong manual course");
        if(!other.delete_route(world.campus(),received_manual.selected))
            throw std::runtime_error("Could not delete imported manual route");
        hand.route.gates.front().pos.y+=9999;
        if(!other.collect_route(RouteStore::share_route(hand),world,{},{}).selected.empty())
            throw std::runtime_error("Unsupported starting height");
    }
    const auto file = store.route_path(trial);
    if (!store.save_route(trial)) throw std::runtime_error("Cannot write " + file);
    const auto loaded = store.load_route(trial.campus, trial.id);
    if (!loaded || !loaded->starts_before_gate || loaded->gates.size() != trial.gates.size()
        || loaded->waypoints != trial.waypoints || loaded->route_code != trial.route_code
        || loaded->gate_names != trial.gate_names || loaded->gate_names.size()!=trial.gates.size()
        || loaded->preview.size() != trial.preview.size() || std::abs(loaded->length_m - trial.length_m) > 1e-6
        || std::abs(loaded->start_pos.y - trial.start_pos.y) > 1e-6)
        throw std::runtime_error("Route reload failed");
    const auto& preview = example.at("polyline").as_array();
    for (size_t i = 0; i < preview.size(); ++i) {
        const auto& xy = preview[i].as_array();
        const auto p = loaded->preview[i];
        if (std::hypot(xy[0].as_number() - p.x, xy[1].as_number() - p.z) > 1e-6)
            throw std::runtime_error("Saved preview mismatch at " + std::to_string(i));
    }
    // Exercise the actual timing detector on either side of each serialized gate.
    for (size_t i = 0; i < loaded->gates.size(); ++i) {
        auto gate = loaded->gates[i];
        gate.sample_cross_slope(world);
        if (std::abs(gate.rise - trial.gates[i].rise) > 1e-6
            || std::abs(beam_clearance(gate) - beam_clearance(trial.gates[i])) > 1e-4)
            throw std::runtime_error("Wrong deck or clearance after reload at gate " + std::to_string(i));
        const auto p = gate.pos, f = gate.forward;
        const Vec3 a{p.x - f.x, p.y + gate.rise, p.z - f.z}, b{p.x + f.x, p.y + gate.rise, p.z + f.z};
        if (!crosses_gate(gate, a, b) || crosses_gate(gate, b, a))
            throw std::runtime_error("Invalid direction after save");
        if (gate.rise > .85 && crosses_gate(gate, {a.x, p.y, a.z}, {b.x, p.y, b.z}))
            throw std::runtime_error("Passing under a bridge counted as a crossing");
    }
    std::cout << "Saved and reloaded " << file << "\n";
}

void check_network(const std::filesystem::path& file, bool demo, const std::string& expected = {}) {
    const auto data = parse_json_file(file.string());
    const auto& campus = data.at("campus").as_string();
    const bool london = campus == "bloomsbury";
    std::cout << "Checking " << campus << " " << data.at("mapRevision").as_string() << '\n';
    if ((!expected.empty() && campus != expected) || (london && data.at("mapRevision").as_string() != "bloomsbury-p6")
        || data.at("revision").as_string() != campus + "-network-v1")
        throw std::runtime_error("Unexpected workshop revision");
    const auto dir = "assets/maps/" + campus + "/";
    MapWorldQuery world(dir + "world.fzwq");
    if (world.campus() != campus || world.map_revision() != data.at("mapRevision").as_string())
        throw std::runtime_error("Network and map must have the same revision");
    // --all routes on the exact asset loaded by the game, against the offline examples.
    const auto asset = expected.empty() ? JsonValue{} : parse_json_file(dir + "workshop.json");
    if (!expected.empty() && (asset.at("campus").as_string() != campus
        || asset.at("mapRevision").as_string() != world.map_revision()
        || asset.at("revision").as_string() != data.at("revision").as_string()))
        throw std::runtime_error("Asset and fixture revisions differ");
    const WorkshopNetwork network(expected.empty() ? data : asset);
    std::filesystem::path save_dir;
    if (demo) save_dir = file.parent_path() / "play";
    else if (!expected.empty()) save_dir = file.parent_path() / "check";
    bool open = false, loop = false;
    int number = 0;
    for (const auto& example : data.at("examples").as_array()) {
        const auto route = verify(network, example, london);
        check_trial(route, world, example, ++number, save_dir);
        if (route.loop) loop = true;
        else open = true;
    }
    if (!open || !loop) throw std::runtime_error("Both open and loop cases are required");
    if (london) {
        const auto short_route = network.build({"-133.8,-67.3", "-196,-28"});
        const auto partial = network.build({"-262,236.5", "295,437.8", "786.2,599.1"});
        if (short_route.status != WorkshopRoute::Status::OutOfRange || std::round(short_route.span) != 74
            || short_route.draft.size() != 8 || partial.status != WorkshopRoute::Status::Disconnected
            || std::round(partial.span) != 817 || partial.draft.size() != 137
            || network.build({"-262,236.5", "786.2,599.1"}).status != WorkshopRoute::Status::Disconnected)
            throw std::runtime_error("Short or disconnected London route accepted");
        std::cout << "Repeated, short, disconnected, overlength and over-edge-limit checks passed\n";
    }
}
void check_route_store_crud() {
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("forzero-route-store-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    try {
        RouteStore store(dir.string());
        constexpr std::array<std::pair<std::string_view, std::string_view>, 8> kAllMapStarters{{
            {"tai-tam-tuk", "dam-sprint"},
            {"bloomsbury", "ucl-quad-dash"},
            {"shunde", "qingyun-sprint"},
            {"shunde2", "qiai-sprint"},
            {"gdut", "gdut-sprint"},
            {"zzu", "zzu-sprint"},
            {"whut", "whut-sprint"},
            {"yuehai", "wenshan-sprint"},
        }};
        for (const auto& [campus, id] : kAllMapStarters) {
            if (!RouteStore::is_builtin_route_id(id))
                throw std::runtime_error("Missing builtin protection for " + std::string(id));
            CustomRoute planted;
            planted.id = std::string(id);
            planted.name = "Builtin";
            planted.campus = std::string(campus);
            planted.map_revision = "rev";
            planted.gates = {make_gate_from_pose({0, 0, 0}, 0), make_gate_from_pose({20, 0, 0}, 0)};
            if (!store.save_route(planted))
                throw std::runtime_error("Could not stage builtin protection fixture");
            if (store.delete_route(planted.campus, planted.id) || !fs::exists(store.route_path(planted)))
                throw std::runtime_error("Builtin starter route deleted on " + planted.campus);
            if (store.rename_route(planted, "Renamed"))
                throw std::runtime_error("Builtin starter route renamed on " + planted.campus);
        }
        if (!RouteStore::is_builtin_route_id("official-test") || !RouteStore::is_builtin_route_id("designed-test"))
            throw std::runtime_error("Catalog route IDs must be protected");

        const std::vector<RouteGate> gates{make_gate_from_pose({0, 0, 0}, 0), make_gate_from_pose({25, 0, 0}, 0)};
        auto r1 = store.create_manual_route("whut", "whut-rev", {0, 0, 0}, 0, gates);
        auto r2 = store.create_manual_route("whut", "whut-rev", {0, 0, 0}, 0, gates);
        if (!r1 || !r2 || r1->id != "custom-1" || r2->id != "custom-2")
            throw std::runtime_error("Manual route sequential IDs failed");
        if (!store.rename_route(*r1, "新路线名   ") || r1->name != "新路线名")
            throw std::runtime_error("RouteStore rename failed");
        const auto reloaded = store.load_route("whut", "custom-1");
        if (!reloaded || reloaded->name != "新路线名")
            throw std::runtime_error("Renamed route not persisted atomically");
        if (!store.delete_route("whut", "custom-2") || store.delete_route("whut", "custom-2"))
            throw std::runtime_error("RouteStore delete failed");

        // Record left behind by deleted custom-2 must prevent ID reuse.
        RunRecord orphan;
        orphan.route_id = "custom-2";
        orphan.campus = "whut";
        orphan.map_revision = "whut-rev";
        orphan.budget_class = budget_class_name(BudgetClass::Open);
        orphan.weather = "day";
        orphan.time_ms = 5000.0;
        orphan.splits_ms = {0.0, 5000.0};
        orphan.samples = {{0.0, 0, 0, 0, 0, 0, 0, 0}, {5000.0, 25, 0, 0, 0, 5, 25, 0}};
        if (!store.save_best(*r2, orphan, BudgetClass::Open, "day", VehicleId::Bike))
            throw std::runtime_error("Could not save orphan PB");
        auto r3 = store.create_manual_route("whut", "whut-rev", {0, 0, 0}, 0, gates);
        if (!r3 || r3->id != "custom-3")
            throw std::runtime_error("Deleted manual route ID was reused despite existing PB");
    } catch (...) {
        std::error_code ec;
        fs::remove_all(dir, ec);
        throw;
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    std::cout << "[PASS] RouteStore CRUD, atomic rename, PB collision guard, and 8-map builtin delete protection\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        check_route_store_crud();
        const GateDraw original{{},true,false,false};
        const auto edit=[&](auto change){
            auto current=original;
            if (current!=original) throw std::runtime_error("Stationary gate not reusable");
            change(current);
            if (current==original) throw std::runtime_error("Stale timing gate mesh");
        };
        edit([](auto& g){g.terminal=false;});
        edit([](auto& g){g.active=true;});
        edit([](auto& g){g.workshop=true;});
        edit([](auto& g){g.gate.pos.x+=.001;});
        edit([](auto& g){g.gate.forward.z+=.01;});
        edit([](auto& g){g.gate.side.y+=.01;});
        edit([](auto& g){g.gate.half_width+=1;});
        edit([](auto& g){g.gate.rise+=1;});
        edit([](auto& g){g.gate.left_dy+=.1;});
        edit([](auto& g){g.gate.right_dy+=.1;});
        const bool demo = argc == 3 && std::string(argv[2]) == "--demo";
        if (argc != 2 && !demo) throw std::runtime_error("Usage: forzero_workshop_check <snapshot.json|--all> [--demo]");
        if (std::string(argv[1]) == "--all") {
            for (const std::string campus : {"shunde2", "gdut", "zzu", "whut", "yuehai", "bloomsbury"})
                check_network("build/route-workshop/" + campus + ".json", demo, campus);
        } else {
            check_network(argv[1], demo);
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Workshop check failed: " << e.what() << '\n';
        return 1;
    }
}
