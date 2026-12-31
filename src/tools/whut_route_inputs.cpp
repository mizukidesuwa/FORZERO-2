// Generate input only. The real client replays it and must match every pose
// before its trace can be paired with ActivitySession navigation below.
#include "race/activities.hpp"
#include "sim/ride_sky.hpp"
#include "tools/workshop_driver.hpp"
#include "world/map_world_query.hpp"
#include "world/traffic.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>

using namespace forzero;

int main(int argc, char** argv) try {
    if (argc != 3) throw std::runtime_error("usage: whut_route_inputs via folder");
    const auto params = load_sim_params("assets/physics/ride.json");
    MapWorldQuery world("assets/maps/whut/world.fzwq",params.flyover_clearance);
    WorkshopNetwork graph(parse_json_file("assets/maps/whut/workshop.json"));
    const auto route = graph.build({"circle","portal",argv[1],"main","eastGate"});
    if (route.status != WorkshopRoute::Status::Ready) throw std::runtime_error("Unusable route");
    for (const auto& edge : route.edges) std::cerr << edge << ' ';
    std::cerr << "samples=" << route.path.size() << '\n';

    WorkshopDriver driver(route);
    auto start = driver.along(0.), goal = driver.along(route.path.back().distance);
    for (auto p : {&start,&goal}) p->y = world.ride_elevation(p->x,p->z)+kRoadY;
    const double heading = driver.angle(0.);
    auto rider = make_vehicle_rider(VehicleId::Bike,build_vehicle_tuning(VehicleId::Bike,{}),world);
    relocate_rider(rider,start,heading,params);
    rider.speed = 0;
    rider.bike = build_tuned_vehicle(VehicleId::Bike,{}, {},params.cornering.landing_stability_cap);
    TrafficSystem traffic;
    traffic.load("assets/traffic","whut");
    traffic.reset("rush",start,false,heading,"",3,1234,-1,"forward:1:day:none",0,720,true);
    ActivitySession navigation;
    const auto weather = RideSky{}.sample().road(params);
    std::cout << std::setprecision(17) << start.x << ' ' << start.z << ' ' << heading
              << ' ' << goal.x << ' ' << goal.z << '\n';
    std::ofstream file(std::string(argv[2])+"/inputs.jsonl");
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file << std::setprecision(17) << std::boolalpha;
    const auto dt = params.clock.physics_step;
    for (int tick = 0; tick < 18000; ++tick) {
        const auto in = driver.controls(rider,10.5);
        const int axis = int(in.right) - int(in.left);
        file << "{\"tick\":" << tick << ",\"tMs\":" << tick*params.clock.step_ms
             << ",\"gas\":" << in.gas << ",\"gasPressure\":" << int(in.gas)
             << ",\"brake\":" << in.brake << ",\"brakePressure\":" << int(in.brake)
             << ",\"digitalBrake\":false,\"steering\":" << axis << ",\"left\":" << in.left
             << ",\"right\":" << in.right << ",\"sprint\":false}\n";
        move_cyclist(rider,in,dt,false,tick*dt,tick*params.clock.step_ms,weather,
                     RideMode::Standard,true,world,params,&traffic,tick*dt+dt);
        navigation.guide_to(rider,world,&graph,goal);
        if (tick%2 == 0) continue; // Two physics steps per captured frame.
        const auto& g = navigation.guide();
        const auto p = rider.position;
        std::cout << tick+1 << ' ' << p.x << ' ' << p.y << ' ' << p.z << ' ' << g.distance
                  << ' ' << g.turn << ' ' << g.turn_distance << ' ' << g.line.size() << '\n';
        if (std::hypot(p.x-goal.x,p.z-goal.z) < .4) {
            file.close();
            return 0;
        }
    }
    throw std::runtime_error("Ride did not reach the destination");
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
