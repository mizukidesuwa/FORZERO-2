#include "core/json.hpp"
#include "world/map_world_query.hpp"
#include "sim/params.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace forzero;
int main() try {
    const auto params=load_sim_params("assets/physics/ride.json");
    const auto fixtures=parse_json_file("build/drive-grades.json");
    size_t samples=0;
    bool mismatch=false;
    for (auto& fixture:fixtures.as_array()) {
        const auto map=fixture.at("campus").as_string();
        MapWorldQuery world("assets/maps/"+map+"/world.fzwq",params.flyover_clearance);
        if (world.map_revision()!=fixture.at("mapRevision").as_string()) throw std::runtime_error(map+" revision");
        double peak=0,grade=0;
        Vec3 at{};
        for (auto& row:fixture.at("samples").as_array()) {
            const auto& r=row.as_array();
            Vec3 pos{r.at(0).as_number(),r.at(1).as_number(),r.at(2).as_number()};
            const auto y=std::abs(world.ride_elevation(pos.x,pos.z)-r.at(4).as_number());
            const auto slope=std::abs(world.rider_grade(pos,r.at(3).as_number())-r.at(5).as_number());
            if (!std::isfinite(y+slope)) throw std::runtime_error(map+" invalid sample");
            if (map=="shunde" || map=="shunde2") {
                // Separate field representation errors from the exact v8 sampling rule.
                const double dx=.5*std::cos(r.at(3).as_number()), dz=.5*std::sin(r.at(3).as_number());
                const double expected=world.ride_elevation(pos.x+dx,pos.z+dz)-world.ride_elevation(pos.x-dx,pos.z-dz);
                if (std::abs(expected-world.rider_grade(pos,r.at(3).as_number()))>1e-12)
                    throw std::runtime_error(map+" incorrect grade probe");
            }
            peak=std::max(peak,y);
            if (slope>grade) {grade=slope; at=pos;}
            ++samples;
        }
        std::cout<<map<<" max ground "<<peak<<" grade "<<grade<<" at "<<at.x<<","<<at.z<<"\n";
        // Regression bounds from the sampled 0.5 m park grids and the GDUT
        // discretized bridge. Other maps match the original continuous queries.
        const double max_y=map=="shunde"?.00031:map=="shunde2"?.00445:1e-9;
        const double max_grade=map=="shunde"?.00021:map=="shunde2"?.005:map=="gdut"?.00005:1e-9;
        mismatch|=peak>max_y || grade>max_grade;
    }
    if (mismatch) throw std::runtime_error("Terrain regression. Check the map exports.");
    if (samples!=2396) throw std::runtime_error("Incomplete gate samples");
    return 0;
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
