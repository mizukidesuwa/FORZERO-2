#include "render/camera.hpp"
#include "render/map_extras.hpp"
#include "render/mesh_pack.hpp"
#include "render/tire_effects.hpp"
#include "world/map_world_query.hpp"
#include "world/roadside.hpp"
#include "sim/bike_build.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace forzero;

struct ExpectedMap {
    const char* id;
    const char* revision;
    std::size_t sites, faces, layers, instances, avenue_trees;
    std::size_t crowns = 0;
};

constexpr ExpectedMap maps[] = {
    {"shunde", "2.6.6", 10, 18, 9, 58, 0},
    {"shunde2", "2.6.6fork-b7", 10, 11, 8, 1660, 0},
    {"gdut", "gdut-1", 12, 54, 35, 9202, 0, 2055},
    {"zzu", "zzu-1", 14, 46, 27, 12082, 0, 2843},
    {"whut", "whut-1", 12, 107, 84, 16797, 4213},
    {"yuehai", "yuehai-p6", 23, 148, 131, 15660, 0},
    {"bloomsbury", "bloomsbury-p8", 12, 1147, 146, 736, 0},
    {"tai-tam-tuk", "5", 8, 0, 0, 336, 0},
};

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void check_group(const SignGroupData& group) {
    const std::size_t stride = group.is_mask ? 1 : 4;
    const std::size_t bytes = stride * group.width * group.height;
    require(bytes && group.pixels.size() == bytes * group.layer_count, "invalid texture dimensions");
    require(group.vertices.size() % 60 == 0 && group.indices.size() == group.vertices.size() / 10,
            "incomplete sign quads");
    require(std::all_of(group.vertices.begin(), group.vertices.end(), [](float f){ return std::isfinite(f); }),
            "non-finite vertex attributes");
    std::vector<bool> used(group.layer_count);
    constexpr unsigned winding[] = {0, 1, 2, 0, 2, 3};
    for (std::size_t face = 0; face < group.indices.size() / 6; ++face) {
        for (unsigned i = 0; i < 6; ++i) {
            require(group.indices[face * 6 + i] == 4 * face + winding[i], "wrong triangle indices");
        }
        const auto* quad = group.vertices.data() + face * 60;
        const float layer = quad[14];
        require(layer >= 0 && layer < group.layer_count && layer == std::floor(layer), "invalid layer");
        used[static_cast<std::size_t>(layer)] = true;
        for (unsigned i = 0; i < 4; ++i) {
            const auto* v = quad + i * 15;
            require(v[14] == layer && (v[11] >= 0) == group.is_mask, "mismatched layer or palette");
            require(v[9] == (i == 1 || i == 2) && v[10] == (i < 2), "incorrect UV orientation");
        }
    }
    for (std::size_t layer = 0; layer < used.size(); ++layer) {
        require(used[layer], "unreferenced texture layer");
        const auto* start = group.pixels.data() + bytes * layer;
        require(!std::equal(start, start + bytes - stride, start + stride), "blank texture layer");
    }
}

void check_props(const PropPack& pack, const ExpectedMap& map, MapWorldQuery& world) {
    std::size_t instances = 0, trees = 0, crowns = 0;
    auto geometry = [](const auto& vertices, const auto& indices) {
        require(!vertices.empty() && !indices.empty() && indices.size() % 3 == 0, "incomplete prop mesh");
        require(std::all_of(vertices.begin(), vertices.end(), [](float f){ return std::isfinite(f); }),
                "non-finite prop vertex");
        require(*std::max_element(indices.begin(), indices.end()) < vertices.size() / 11, "invalid prop index");
    };
    for (const auto& p : pack.prototypes) {
        geometry(p.vertices, p.indices);
        const bool avenue = (p.flags & PropPrototypeData::kFlagIsAvenue) != 0;
        const bool crown = avenue && (p.flags & PropPrototypeData::kFlagIsFoliage);
        double stem=0, lowest=1e9;
        if (avenue) {
            geometry(p.far_vertices, p.far_indices);
            require(p.far_indices.size() < p.indices.size(), "missing simplified canopy");
        }
        if (crown) {
            crowns += p.instances.size();
            for (const auto* vertices : {&p.vertices,&p.far_vertices})
                for (size_t v=0;v<vertices->size();v+=11)
                    lowest=std::min(lowest,double((*vertices)[v+1]));
            require(lowest>3,"duplicate trunk below instanced crown");
        } else if (avenue) {
            trees += p.instances.size();
            // Measure the actual lower rings, excluding the crown and forks.
            for (size_t v=0;v<p.vertices.size();v+=11)
                if (p.vertices[v+1]<.5f)
                    stem=std::max(stem,std::hypot(double(p.vertices[v]),double(p.vertices[v+2])));
            require(stem>0,"missing avenue trunk geometry");
        }
        for (const auto& inst : p.instances) {
            require(std::isfinite(inst.x) && std::isfinite(inst.y) && std::isfinite(inst.z) &&
                    std::isfinite(inst.yaw) && inst.scale > 0 && inst.tint > 0, "invalid prop transform");
            require(!avenue || inst.flag == 5, "incorrect avenue culling");
            if (crown) {
                require(world.is_tree_blocked(inst.x,inst.z,0),"crown fork beyond its static stem");
                require(inst.scale*lowest+inst.y>2.5,"low crown obstructs a rider");
            } else if (avenue) {
                const double r=stem*inst.scale;
                require(world.is_tree_blocked(inst.x+r-.005,inst.z,0),"avenue collider smaller than rendered trunk");
                require(!world.safe_to_ride(inst.x,inst.z+r-.005,false,true),"avenue trunk is rideable");
                require(!world.is_tree_blocked(inst.x+r+.005,inst.z,0),"avenue collider too wide");
            }
            if (std::string_view(map.id)=="bloomsbury")
                require(std::hypot(inst.x-206.944,inst.z-179.55)>.02,"plant on London pavement");
        }
        instances += p.instances.size();
    }
    require(instances == map.instances && trees == map.avenue_trees && crowns == map.crowns,
            "wrong roadside instance counts");
}

void check_spray(MapWorldQuery& world) {
    const auto& start = world.spawns().at(0);
    Rider rider{};
    rider.position = {start.x, world.ride_elevation(start.x, start.z), start.z};
    rider.has_terrain_contact = true;
    rider.terrain_contact.pitch = .4;
    rider.speed = 12.;
    TireEffectsState effects;
    effects.step(.05, rider, world, true);
    const auto& particles = effects.active_particles();
    require(particles.size() == 6, "expected three particles per wheel");
    for (std::size_t i = 0; i < particles.size(); ++i) {
        const double x = start.x + (i < 3 ? -.62 : .65) * std::cos(.4);
        require(std::abs(particles[i].pos[0] - x) < .0001, "spray detached from pitched wheel");
        require(particles[i].style[0] == 2 || particles[i].style[0] == 4, "dry particle on wet road");
    }
    effects.step(.01, rider, world, true, true);
    rider.terrain_contact.front = rider.terrain_contact.rear = false;
    effects.step(.01, rider, world, true);
    require(particles.empty(), "stale spray after reduced motion or airborne emission");
}

void check_tree_ride(MapWorldQuery& world, double x, double z, double radius, bool check_frustum = false) {
    const auto params = load_sim_params("assets/physics/ride.json");
    for (auto vehicle : {VehicleId::Bike, VehicleId::Trail}) {
        auto rider = make_vehicle_rider(vehicle, build_vehicle_tuning(vehicle, {}), world);
        const auto& axles = params.axles_for(vehicle);
        const bool is_trail = (vehicle == VehicleId::Trail);
        const double tyre = is_trail ? params.trail_tyre_radius : params.tyre_radius;
        const double front = axles[1] + tyre, rear = axles[0] - tyre;
        const WorldQuery::TrunkEnvelope env{
            is_trail ? 0.32 : 0.35,
            is_trail ? 0.04 : 0.025,
            1.05,
            -0.38,
            0.52,
            is_trail ? 0.10 : 0.08,
            true,
        };
        const auto wc = world.tree_circle_at(x, z, env.wheel_y).value_or(MapWorldQuery::TreeCircle{x, z, radius});
        const auto bc = world.tree_circle_at(x, z, env.body_y).value_or(MapWorldQuery::TreeCircle{x, z, radius});
        const double ground = world.ride_elevation(x - 4, z);
        relocate_rider(rider, {x - 4, ground + kRoadY, z}, 0, params);
        rider.speed = 0;
        const auto& weather = params.weather_for("day");
        auto step = [&](int tick, bool right) {
            DriveInput in{};
            in.tick = tick;
            in.t_ms = tick * params.clock.step_ms;
            in.gas = in.has_steering = true;
            in.gas_pressure = 1;
            in.steering = right ? 1 : 0;
            move_cyclist(rider, in, params.clock.physics_step, false, tick * params.clock.physics_step,
                         in.t_ms, weather, RideMode::Standard, true, world, params);
        };
        for (int tick = 0; tick < 260; ++tick) step(tick, false);
        const double wheel_stop_x = wc.x - wc.r - env.wheel_half_w - front;
        const double body_stop_x = bc.x - bc.r - env.body_half_w - env.body_front;
        const double expected_stop_x = std::min(wheel_stop_x, body_stop_x);
        const double gap = expected_stop_x - rider.position.x;
        require(gap >= -0.02 && gap < 0.04 && rider.speed == 0, "front contact did not stop at height-sliced trunk");
        const double side_clear_z = std::max(wc.z + wc.r + env.wheel_half_w, bc.z + bc.r + env.body_half_w) + 0.03;
        require(!world.hits_trunk({x - front - .5, ground, side_clear_z}, {x, ground, side_clear_z},
                                  1, 0, rear, front, &env), "clear side pass blocked by trunk");
        require(world.hits_trunk({wc.x - rear + wc.r + .1, ground, wc.z},
                                 {wc.x - rear + wc.r - .01, ground, wc.z},
                                 1, 0, rear, front, &env), "missing rear tyre contact");
        if (check_frustum) {
            // Confirm leaning frustum differs between wheel (0.35m) and body (1.05m).
            const double lean_shift = std::hypot(bc.x - wc.x, bc.z - wc.z);
            require(lean_shift > 0.04 && bc.r < wc.r, "expected tapered leaning trunk slice");
        }
        const auto stop = rider.position;
        for (int tick = 260; tick < 1180 && std::hypot(stop.x - rider.position.x, stop.z - rider.position.z) < 2; ++tick)
            step(tick, true);
        require(std::hypot(stop.x - rider.position.x, stop.z - rider.position.z) >= 2, "unable to steer off trunk");
    }
}

// The upper and lower runs approach the SAME XZ coordinates. On the
// skewed west crossing the bore direction differs from the rail normal.
void check_level_rails(MapWorldQuery& world) {
    const auto params = load_sim_params("assets/physics/ride.json");
    const auto& weather = params.weather_for("day");
    // Reproduce the transverse crossing, the oblique rail contact and the
    // lower lane. A correct eye height alone does not guarantee framing.
    for (const auto& [x,z,heading,below] : std::initializer_list<std::array<double,4>>{
             {-54.60271184,-87.32521022,kPi/4,0}, {-52.481349,-88.032317,0,0},
             {-46.824537,-82.375463,-kPi/4,1}}) {
        auto rider = make_vehicle_rider(VehicleId::Bike, build_vehicle_tuning(VehicleId::Bike, {}), world);
        relocate_rider(rider,{x,world.ride_elevation(x,z)+kRoadY,z},heading,params);
        std::array<RideCamera,2> cameras{};
        bool crossed = false;
        for (int tick=1; tick<=300; ++tick) {
            DriveInput input{};
            input.tick=tick;
            input.t_ms=tick*params.clock.step_ms;
            input.gas=input.has_steering=true;
            input.gas_pressure=1;
            move_cyclist(rider,input,params.clock.physics_step,false,tick*params.clock.physics_step,
                         input.t_ms,weather,RideMode::Standard,true,world,params);
            crossed = crossed || rider.terrain_contact.over_deck;
            if (tick%2) continue;
            for (int i=0; i<2; ++i) {
                const auto& frame = cameras[i].update_third_person(rider,world,i ? .5625 : 16./9.,2*params.clock.physics_step);
                for (const double h : {0.,1.75}) {
                    const auto dot = [&](Vec3 axis) {
                        return (rider.position.x-frame.eye.x)*axis.x + (rider.position.y+h-frame.eye.y)*axis.y
                             + (rider.position.z-frame.eye.z)*axis.z;
                    };
                    const double depth = -dot(frame.back);
                    require(depth>frame.near_z && std::abs(dot(frame.up))<.9*depth*frame.tan_half_fov_y
                            && std::abs(dot(frame.right))<.9*depth*frame.tan_half_fov_x, "rider left view at crossing");
                }
            }
        }
        require(crossed == (below == 0) && rider.travel > 10, "camera test missed crossing layer");
    }
    const double c = std::sqrt(.5);
    for (const auto& [x,z,nx,nz,tx,tz] : std::initializer_list<std::array<double,6>>{
             {-41.167683,-88.032317,c,-c,c,-c}, {-56.752317,-72.447683,-c,c,-c,c},
             {552.1,-480.715,-1,0,-.8,.6}, {568.54,-493.045,1,0,.8,-.6}}) {
        const double y = world.ride_elevation(x,z);
        require(y < -5 && world.flyover_at(x,z) && world.deck_blocked(x,z,0), "missing rail over bore");
        require(!world.deck_blocked(x,z,y) && world.safe_to_ride(x,z,true,true), "bore obstructed by rail");
        require(!world.deck_blocked(x-nx,z-nz,0), "rail projects into upper lane");
        const auto normal = world.obstacle_normal({x-nx,0,z-nz},{x,0,z},nx,nz,0,0,true,false);
        require(normal && normal->x*nx + normal->z*nz < -.99, "deck contact normal");
        for (const auto vehicle : {VehicleId::Bike,VehicleId::Trail}) {
            for (const bool upper : {false,true}) {
                const double dx = upper ? nx : tx, dz = upper ? nz : tz;
                auto rider = make_vehicle_rider(vehicle, build_vehicle_tuning(vehicle, {}), world);
                relocate_rider(rider, {x-3*dx,(upper ? 0.0 : y)+kRoadY,z-3*dz},
                               std::atan2(dz,dx), params);
                rider.speed = 6;
                for (int tick=0; tick<128; ++tick) {
                    DriveInput input{};
                    input.tick=tick;
                    input.t_ms=tick*params.clock.step_ms;
                    input.gas=input.has_steering=true;
                    input.gas_pressure=1;
                    move_cyclist(rider,input,params.clock.physics_step,false,tick*params.clock.physics_step,
                                 input.t_ms,weather,RideMode::Standard,true,world,params);
                }
                const double along=(rider.position.x-x)*dx+(rider.position.z-z)*dz;
                if (upper) require(along > -.75 && along < -.35 && rider.speed == 0 && rider.position.y > -.3,
                                   "rider failed to stop at upper rail");
                else require(along > 2 && rider.position.y < -4.5, "rider blocked below upper rail");
            }
        }
    }
}

void check_oblique_tree_slide(MapWorldQuery& world, double tx, double tz) {
    const auto params = load_sim_params("assets/physics/ride.json");
    const auto& weather = params.weather_for("day");
    const auto& axles = params.axles_for(VehicleId::Bike);
    const double front = axles[1] + params.tyre_radius;
    const auto wc = world.tree_circle_at(tx, tz, 0.35);
    require(wc.has_value(), "missing oblique test tree");
    // Approach at 30 deg incidence (offset = 50% of effective radius, impact ~ 0.866 < 0.88)
    // across 0, 30, 45, 60 deg world headings — analytical normal must slide on ALL headings.
    for (double deg : {0.0, 30.0, 45.0, 60.0}) {
        const double hdg = deg * 3.141592653589793 / 180.0;
        const double fx = std::cos(hdg), fz = std::sin(hdg);
        const double lx = -fz, lz = fx;
        const double eff_r = wc->r + 0.025;
        const double start_dist = eff_r + front + 0.35;
        const double sx = wc->x - fx * start_dist + lx * (eff_r * 0.52);
        const double sz = wc->z - fz * start_dist + lz * (eff_r * 0.52);
        auto rider = make_vehicle_rider(VehicleId::Bike, build_vehicle_tuning(VehicleId::Bike, {}), world);
        relocate_rider(rider, {sx, world.ride_elevation(sx, sz) + kRoadY, sz}, hdg, params);
        rider.speed = 6.0;
        double min_speed = 6.0;
        for (int tick = 0; tick < 20; ++tick) {
            DriveInput in{};
            in.tick = tick;
            in.t_ms = tick * params.clock.step_ms;
            in.gas = in.has_steering = true;
            in.gas_pressure = 1;
            move_cyclist(rider, in, params.clock.physics_step, false, tick * params.clock.physics_step,
                         in.t_ms, weather, RideMode::Standard, true, world, params);
            min_speed = std::min(min_speed, rider.speed);
        }
        require(min_speed > 0.5, "heading-dependent dead-stop on oblique tree graze");
    }
}

void check_pass(MapWorldQuery& world, double x, double z, double distance, double heading=0,
                double speed=2, double bike_offset=0, double trail_offset=0) {
    const double dx=std::cos(heading), dz=std::sin(heading);
    const auto params=load_sim_params("assets/physics/ride.json");
    for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
        auto r=make_vehicle_rider(vehicle,build_vehicle_tuning(vehicle,{}), world);
        relocate_rider(r,{x,world.ride_elevation(x,z)+kRoadY,z},heading,params);
        auto progress=[&] { return (r.position.x-x)*dx+(r.position.z-z)*dz; };
        r.speed=speed;
        for (int i=0;i<240 && progress()<distance;++i) {
            DriveInput in{};
            in.tick=i;
            in.t_ms=i*params.clock.step_ms;
            in.gas=true;
            in.gas_pressure=1;
            move_cyclist(r,in,params.clock.physics_step,false,i*params.clock.physics_step,in.t_ms,
                         params.weather_for("day"),RideMode::Standard,true,world,params);
        }
        const double expected=vehicle==VehicleId::Bike ? bike_offset : trail_offset;
        require(progress()>=distance && std::abs((r.position.z-z)*dx-(r.position.x-x)*dz-expected)<.01 && r.speed>0 && !r.hazard,
                "clear passage blocked or rider diverted");
    }
}

void check_tree_gap(MapWorldQuery& world, double x, double z, double heading) {
    // Start 2.5 m before the gap and clear it by 2 m with both vehicles.
    check_pass(world,x-2.5*std::cos(heading),z-2.5*std::sin(heading),4.5,heading);
}

void check_tai_tam_tuk_rocks_and_dam(MapWorldQuery& world) {
    // 5A: formerly-empty OBB corners on cliff-outcrops must be rideable, solid cores blocked.
    struct OutcropCheck { double core_x, core_z, free_x, free_z; };
    for (const auto& oc : std::initializer_list<OutcropCheck>{
            {-176.0, -80.0, -170.18, -78.12}, // #6 worst gap (2.50 m free from PolyLot)
            {14.28, -173.33, 15.43, -171.00}, // #14 near road (1.18 m free)
            {41.73, 8.23, 40.64, 6.51},       // #15 near road (0.93 m free)
            {-11.43, -169.20, -10.05, -172.34}, // #20 near road (1.50 m free)
        }) {
        require(!world.safe_to_ride(oc.core_x, oc.core_z, true, true), "cliff-outcrop solid core rideable");
        require(world.safe_to_ride(oc.free_x, oc.free_z, true, true), "cliff-outcrop empty corner still blocked");
    }
    // Check analytical normal returned on rock collision.
    const auto rn = world.obstacle_normal(
        {-176.0, world.ride_elevation(-176.0, -72.0), -72.0},
        {-176.0, world.ride_elevation(-176.0, -80.0), -80.0},
        0.0, -1.0, -0.9, 0.9, false, false, nullptr);
    require(rn.has_value() && std::abs(std::hypot(rn->x, rn->z) - 1.0) < 1e-6,
            "missing unit analytical normal on rock PolyLot");
    // The quarry passage crosses a 124.6% bank. Check its entire original
    // centreline independently of the downhill drift at low speed.
    for (int i=0; i<=115; ++i) {
        const double x=-63+i*.01;
        require(world.safe_to_ride(x,126.8,false,true) && world.safe_to_ride(x,126.8,true,true),
                "quarry passage centreline blocked");
    }
    check_pass(world,-63,126.8,1.15,0,15);
    check_pass(world,-63,126.8,1.15,0,2,.30435,.17291);
    require(world.safe_to_ride(-61.85,126.8,true,false),"blocked below quarry overhang");
    require(!world.safe_to_ride(-61.5,126.8,true,true),"adjacent solid block missing");
    // Batch 6 Definite Bug 1: buried quarry-block#130 at (-35.0, 131.75) (terrain_y > top).
    require(world.safe_to_ride(-35.0, 131.75, true, true), "buried quarry-block#130 still blocks slope");
    // Batch 6 T2a upper terrace #109 top surface stays blocked (not converted to deck).
    require(!world.safe_to_ride(-70.5, 124.8, true, true), "upper terrace quarry-block#109 unexpectedly opened");
}

void check_shunde_ellipses(MapWorldQuery& world) {
    check_pass(world,71,67,5);
    check_pass(world,282,298,5);
    require(world.safe_to_ride(72,67,true,false) && world.safe_to_ride(75,55,true,false) &&
            !world.safe_to_ride(73,55,true,true) && !world.safe_to_ride(59,55,true,true),
            "parkTower ellipse corner or solid edge");
    require(world.safe_to_ride(287,263,true,false) && !world.safe_to_ride(284,263,true,true),
            "parkHill ellipse edge");
    // Former rectangle corner of parkHills (252, 263, rx=48*0.7, rz=52*0.7) is now clear.
    require(world.safe_to_ride(252.0 + 48.0 * 0.7 - 1.0, 263.0 + 52.0 * 0.7 - 1.0, true, true),
            "shunde parkHill ellipse corner still blocked");
    require(!world.safe_to_ride(252.0, 263.0, true, true), "shunde parkHill center unexpectedly rideable");
}

void check_map(const ExpectedMap& map, const std::filesystem::path& root) {
    MapWorldQuery world((root / map.id / "world.fzwq").string());
    const auto params=load_sim_params("assets/physics/ride.json");
    for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
        auto start=world.default_start().spawn;
        start.y=world.ride_elevation(start.x,start.z)+kRoadY;
        for (double sign:{-1.,1.}) for (bool tall:{false,true}) {
            world.add_obstacle_footprint(start.x+.39,start.z+sign*.59,.04,.10,0,start.y+(tall?2:.34));
            for (double lean:{0.,-.4*sign,.4*sign}) {
                auto rider=make_vehicle_rider(vehicle,build_vehicle_tuning(vehicle,{}),world);
                relocate_rider(rider,start,0,params);
                rider.speed=8;
                rider.lean=lean;
                move_cyclist(rider,{},params.clock.physics_step,false,0,0,params.weather_for("day"),
                             RideMode::Standard,true,world,params);
                if ((rider.speed==0)!=(tall && lean*sign>0)) {
                    std::cerr<<map.id<<" vehicle="<<int(vehicle)<<" lean="<<lean<<" sign="<<sign
                             <<" tall="<<tall<<" speed="<<rider.speed<<" y="<<start.y<<'\n';
                    throw std::runtime_error("banked shoulder clearance");
                }
            }
            world.clear_dynamic_obstacles();
        }
    }
    check_props(load_prop_pack((root / map.id / "props.fzpr").string()), map, world);
    struct TreeSample { const char* map; double x,z; };
    for (const auto& site:std::initializer_list<TreeSample>{
            {"gdut",-98.563864,-73.200379},{"zzu",-80.028127,-595.220278},
            {"whut",-380.657868,180.963316},{"shunde",151,94},
            {"shunde2",65.720391,513.008822},{"yuehai",-34.469479,40.688453}}) {
        if (world.campus()!=site.map) continue;
        require(world.is_tree_blocked(site.x,site.z,0),"tree missing from spatial index");
        if(world.campus()!="shunde2") require(!world.safe_to_ride(site.x,site.z,true,true),"trunk is rideable");
    }
    if (world.campus() == "whut") {
        check_level_rails(world);
        check_spray(world);
        require(!world.is_tree_blocked(879.2565,-285.631,0),"tree on athletics track");
        check_tree_gap(world,726.663152,-725.599076,1.464566);
        check_tree_ride(world,1267.5030916114144,-856.2987380436042,.5852037930575101,true);
        check_oblique_tree_slide(world,1267.5030916114144,-856.2987380436042);
    } else if (world.campus()=="tai-tam-tuk") {
        check_tai_tam_tuk_rocks_and_dam(world);
    } else if (world.campus()=="yuehai") {
        // A pair of rail centres and both carriageways at the same station.
        require(!world.safe_to_ride(738.7281,-48.0371,true,true) &&
                !world.safe_to_ride(537.5591,50.3212,true,true),"Baishi rail missing");
        require(world.safe_to_ride(737.2773,-53.8591,true,true) &&
                world.safe_to_ride(740.1789,-42.2151,true,true),"Baishi lane obstructed");
        // Every sample spans an actual rail, two carriageways and an open crossing.
        for (const auto& [x,z,ax,az,bx,bz,cx,cz] : std::initializer_list<std::array<double,8>>{
                {1003.87191,-1.06229,994.99769,-.94667,1012.74512,-1.25414,1002.86777,-59.99634},
                {1010.71283,417.32314,1001.37456,417.47137,1020.05106,417.17330,1008.67720,292.34892},
                {1015.67626,712.4312,1005.3794,712.57322,1025.97249,712.24274,1013.29975,567.71288},
                {-96.52283,825.96482,-104.59466,822.6783,-88.6086,829.53211,-75.06072,778.38164}}) {
            require(!world.safe_to_ride(x,z,true,true),"missing avenue rail");
            require(world.safe_to_ride(ax,az,true,true) && world.safe_to_ride(bx,bz,true,true) &&
                    world.safe_to_ride(cx,cz,true,true),"lane or pedestrian crossing obstructed");
        }
        // Ground-level samples across the median fall under two flyovers.
        // The same XZ positions must be open on the raised deck.
        for (const auto& [x,z,ground,deck] : std::initializer_list<std::array<double,4>>{
                {269.243285,281.873716,2.245,10.257},{496.031690,81.948034,1.906,13.799}}) {
            require(world.is_camera_blocked(x,z,.38,ground),"missing median under flyover");
            require(!world.is_camera_blocked(x,z,.38,deck),"median obstructs flyover");
        }
        // The clump beside the lake has a clear centre and offset stalks.
        require(!world.is_tree_blocked(-36,128,0),"solid centre in a bamboo clump");
        require(world.is_tree_blocked(-35.65,128,0) && !world.is_tree_blocked(-35.6,128,0),
                "bamboo stem does not match the mesh");
        // A flared stem on the north side of the campus, not a canopy radius.
        constexpr double x=-549.3767884569569, z=-395.49310881426857;
        require(!world.safe_to_ride(x+.64,z,false,true),"banyan root missed");
        require(!world.is_tree_blocked(x+.48,z+.48,0),"square corners around circular trunk");
        check_tree_ride(world,x,z,.651);
    } else if (world.campus()=="shunde") {
        require(!world.safe_to_ride(142.848577,67.366119,false,true),"missing mountain trunk");
        check_shunde_ellipses(world);
    } else if (world.campus()=="shunde2") {
        // Qiai uses height-limited round footprints, not the generic tree sites.
        check_tree_gap(world,395.7914,562.686382,2.717624);
        check_tree_ride(world,-162.78419317373496,607.3762551720321,.15);
        require(world.safe_to_ride(-162.418693,607.741755,false,true),"false corner hit on lakeside tree");
    } else if (world.campus()=="gdut") {
        for (const double z : {-444.8,-453.2}) {
            for (double x=-562.8; x<=-548.5; x+=.25) {
                require(world.safe_to_ride(x,z,true,false) && world.surface_kind_at(x,z,true,false)=="paved",
                        "dining approach must stay paved and open");
            }
        }
        require(!world.safe_to_ride(-556.03,-457.15,true,true), "dining stone marker missing");
        require(!world.safe_to_ride(-561.56,-449.31,true,true), "dining tree missing");
        for (double x=320; x<=373; x+=.25) {
            for (const double z : {172.2,173.2,174.2})
                require(world.safe_to_ride(x,z,true,false) && world.surface_kind_at(x,z,true,false)=="paved",
                        "lakeside walk disconnected");
        }
    } else if (world.campus()=="zzu") {
        constexpr double x=129.6, z=9.45;
        for (int a : {-1,1}) {
            for (int b : {-1,1}) {
                const double u=x+11.8*a, v=z+11.8*b;
                require(!world.safe_to_ride(u,v,true,true) && !world.water_hazard_at(u,v,{}),
                        "ornamental pool must have a rim without a deep-water hazard");
            }
            for (double d=6.25; d<=21; d+=.25)
                require(world.safe_to_ride(x+a*d,z,true,false) && world.safe_to_ride(x,z+a*d,true,false),
                        "tower approach blocked");
        }
        for (int i=0; i<=128; ++i) {
            const double u=-176.85+67.5*i/128, v=90.45+10.8*i/128;
            for (double offset : {-3.6,0.,3.6})
                require(world.safe_to_ride(u-.15799*offset,v+.98744*offset,true,false),
                        "Lingbo bridge carriageway narrowed");
        }
        require(!world.safe_to_ride(131.50,489.65,true,true) && world.safe_to_ride(118.8,477.9,true,false),
                "engineering sign or intersection misplaced");
    } else if (world.campus()=="bloomsbury") {
        require(!world.safe_to_ride(-229.72,-146.82,true,true),"missing UCLH ambulance");
        for(const auto [x,z] : {std::pair{111.3,-21.1}, {220.9,66.5}, {213.7,188.6},
                                {109.4,-48.9}, {206.7,41.1}, {250.8,81.2}})
            require(!world.safe_to_ride(x,z,true,true),"missing garden furniture");
        require(world.safe_to_ride(119.2,-9.6,true,true) && world.safe_to_ride(215.4,186.2,true,true) &&
                world.safe_to_ride(484.5,259.2,true,true),"garden entrance or flush fountain blocked");
        // From the west walkway up the IOE concourse, with the two
        // street entrances separated by a closed building.
        const auto west=world.ride_elevation(330.8,119.2);
        const auto east=world.ride_elevation(359.6,99.3);
        require(west-east>2.7 && west-east<3.4,"IOE levels 3 and 4");
        require(!world.safe_to_ride(344,103,true,true),"IOE interior opened");
        for(int i=0;i<=40;i++){
            const double t=i/40.;
            const double x=309.1+21.7*t,z=141.4-22.2*t;
            require(world.safe_to_ride(x,z,true,true),"IOE concourse blocked");
        }
        // Offset from the midpoint to miss the third trunk just beyond the pair.
        check_tree_gap(world,292.4877816,91.88778161,2.35619449);
        check_tree_ride(world,176.2252251553975,835.7992729817884,.31);
    }
    const auto scene = load_mesh_pack((root / map.id / "scene.fzmesh").string());
    const auto* puddles = scene.find("rain_puddles");
    // environment.js emits 12 sectors, each with one wet triangle and two rim triangles.
    require(puddles && puddles->material_id == 12 && puddles->index_count == world.puddles().size() * 108,
            "missing rain puddle surfaces");
    for (std::size_t i = 0; i < world.puddles().size(); ++i) {
        const auto& site = world.puddles()[i];
        const auto* center = &puddles->vertices[puddles->indices[i * 108] * 11];
        require(center[0] == float(site.x) && center[2] == float(site.z), "puddle detached from wet contact area");
    }
    const auto sites = roadside_landmarks(map.id, map.revision);
    require(sites.size() == map.sites && roadside_landmarks(map.id).data() == sites.data(), "missing sites");
    require(roadside_landmarks(map.id, "unknown").empty(), "wrong map revision accepted");
    for (const auto& site : sites) {
        require(!site.id.empty() && !site.name.empty() && !site.district.empty() && std::isfinite(site.y),
                "incomplete site");
        require(nearest_roadside_landmark(sites, site.x, site.z) == &site, "wrong site at entrance");
    }

    const auto path = root / map.id / "signs.fzsg";
    require(std::filesystem::file_size(path) >= 16, "missing sign data");
    const auto pack = load_sign_pack(path.string());
    std::size_t faces = 0, layers = 0;
    for (const auto& group : pack.groups) {
        check_group(group);
        faces += group.indices.size() / 6;
        layers += group.layer_count;
    }
    require(faces == map.faces && layers == map.layers, "wrong face or layer count");

    if (world.campus()=="bloomsbury") {
        // Both faces of the projecting teacup must be readable along the
        // lane. They share artwork and sit above the riding surface.
        const auto tea=std::find_if(sites.begin(),sites.end(),[](const auto& s){return s.id=="queens";});
        require(tea!=sites.end(),"missing Cosmo Place stop");
        const auto sign=std::find_if(pack.groups.begin(),pack.groups.end(),
            [](const auto& g){return g.width==224 && g.height==256;});
        require(sign!=pack.groups.end() && sign->indices.size()==12 && sign->layer_count==1,
                "expected both sides of the teacup on one layer");
        const auto *a=sign->vertices.data(), *b=a+60;
        require(a[3]*b[3]+a[5]*b[5]<-.999 && std::abs(.87*a[3]-.5*a[5])>.99,
                "teacup must face both ends of the lane");
        for (auto v:{a,a+15,b,b+15})
            require(std::hypot(v[0]-tea->x,v[2]-tea->z)<5 && v[1]-world.ride_elevation(v[0],v[2])>2.35,
                    "teacup detached from the stop or too low");
    }
    if (std::string_view(map.id) == "shunde2") {
        // Maple Landing Quarter, first junction. Check registration and ink / paper order.
        const auto& g = pack.groups.front();
        const float* v = g.vertices.data();
        require(g.width == 1050 && g.height == 205 && g.is_mask && v[14] == 0, "wrong junction texture");
        require(std::abs(v[0] + 93.2088) < .0001 && std::abs(v[1] - 2.815) < .0001 &&
                std::abs(v[2] - 86.746) < .0001 && v[5] < -.99, "junction sign moved");
        require(v[6] == 1 && std::abs(v[11] - 23.0 / 255) < 1e-6, "junction sign palette changed");
    }
    std::cout << map.id << " sites=" << sites.size() << " faces=" << faces << " layers=" << layers
              << " props=" << map.instances << " avenue=" << map.avenue_trees
              << " puddles=" << world.puddles().size() << '\n';
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = argc == 2 ? argv[1] : "assets/maps";
    try {
        for (const auto& map : maps) check_map(map, root);
        const auto plaza = forzero::roadside_landmarks("shunde").first(1);
        require(plaza.front().id == "gate-plaza" && plaza.front().x == 0 && plaza.front().z == 0,
                "missing arch plaza");
        require(!forzero::nearest_roadside_landmark(plaza, 42, 0) &&
                forzero::nearest_roadside_landmark(plaza, 41.99, 0), "incorrect proximity boundary");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Roadside check failed: " << e.what() << '\n';
        return 1;
    }
}
