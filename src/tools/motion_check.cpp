#include "sim/rider_motion.hpp"
#include "sim/wheel_contact.hpp"

#include <cstdlib>
#include <iostream>
#include <new>
#include <stdexcept>

using namespace forzero;

// This executable is single-threaded. Count ordinary heap allocations only
// inside the warmed-up material loop, excluding setup and result reporting.
static std::size_t allocations;
void* operator new(std::size_t bytes) {
    ++allocations;
    if (auto* p = std::malloc(bytes ? bytes : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace {
struct Road : RoadQuery {
    int queries = 0;
    bool alternate = false;

    std::optional<double> flyover_at(double, double) override { return {}; }
    double ride_elevation(double, double) override { return 0; }
    std::string surface_kind_at(double, double, bool, bool) override { return "paved"; }
    std::optional<std::string> detail_at(double x, double, const std::string&, bool) override {
        if (alternate && ((queries % 2 == 0) != (x < 0)))
            throw std::runtime_error("wheel query order");
        ++queries;
        if (x < 0) return "tiles";
        return {};
    }
    double rider_grade(const Vec3&, double) override { return 0; }
    std::optional<double> terrain_mesh_height(double, double) override { return 0; }
    bool in_bounds(double, double) override { return true; }
    bool water_hazard_at(double, double, std::optional<double>) override { return false; }
    bool cliff_hazard_at(double, double, double, std::optional<double>) override { return false; }
    bool safe_to_ride(double, double, bool, bool) override { return true; }
};
// Two flat levels with one short rail across the upper level. No map,
// renderer, vehicle tuning, or material database is required here.
struct Crossing final : Road {
    std::optional<double> flyover_at(double, double) override { return kCityAsphalt; }
    double ride_elevation(double, double) override { return -4; }
    std::optional<double> terrain_mesh_height(double, double) override { return -4; }
    bool deck_blocked(double x, double, double surface_y) const override {
        return surface_y == 0 && x >= 1 && x <= 1.3;
    }
};
} // namespace

int main() try {
    SimParams params{};
    params.terrain_contact.bike_axles = {-.5, .5};
    params.contact_materials["road"] = {1, .9, 1, .1, 0};
    params.contact_materials["tiles"] = {.8, .75, 2, .4, .1};
    Road road;
    RiderMotion rider;
    rider.speed = 8;
    DriveInput input;
    input.gas = true;
    constexpr double dt = 1. / 120;
    update_bicycle_posture(rider, input, 0, dt, params);
    if (!(rider.cadence > 0) || road.road_elevation(0, 0, {}) || !road.nearby_roads(0, 0, 10).empty())
        throw std::runtime_error("standalone rider or road fallback");

    // Coast on an unbounded plane with no game, asset, or contact adapter.
    params.terrain_step = {.2, .1, .01, .4};
    params.terrain_contact.gravity = 9.81;
    params.terrain_contact.landing_speed = 4;
    params.terrain_contact.contact_travel = .1;
    params.terrain_contact.max_pitch = .6;
    params.surface_physics.shoulder_grace_seconds = 1;
    params.surface_physics.shoulder_grace_distance = 3;
    params.surface_physics.puddle_entry_time = params.surface_physics.puddle_exit_time = 1;
    params.surface_physics.gravel_grass_slowdown_range = 1;
    params.bike_chassis = {85, .45, .5, .5, 1, 1, 1, 1};
    params.bike_suspension = {.1, 12, .8, .5};
    params.bike_handling.speed_norm = 10;
    params.bike_handling.yaw_gain = 2;
    params.bike_handling.lean_gravity = 9.81;
    params.traction.walk_speed = 1;
    params.cornering.trail_lean_fade = .5;
    params.cornering.saturation_span = .5;
    params.cornering.trail_brake_peak = .5;
    params.cornering.trail_brake_max = 1;
    RiderMotion coast;
    coast.bike.road_speed = 12;
    coast.bike.road_grip = 9;
    coast.speed = 4;
    for (int i = 0; i < 60; ++i)
        integrate_rider(coast, {}, dt, false, i * dt, i * dt * 1000, {}, RideMode::Standard, true, road, params);
    if (!coast.has_terrain_contact || !coast.terrain_contact.grounded_support ||
        !(coast.position.x > 1.9 && coast.position.x < 2.1) || coast.position.z != 0 ||
        !std::isfinite(coast.grip_load)) throw std::runtime_error("coast integration");

    struct Resistance final : MotionContacts {
        double load=0;
        int steps=0;
        DraftEffect draft(bool) override { return {}; }
        double rolling_resistance(double) override { ++steps; return load; }
        bool consume_drive_block() override { return false; }
        Vec2 displacement(Vec2 d,bool) override { return d; }
        void blocked() override {}
        bool enabled() const override { return false; }
        Correction resolve(Vec2 p,const PathTest&) override { return {p}; }
        bool consume_landing() override { return false; }
    } resistance;
    auto roll=[&](double load) {
        auto test=coast;
        resistance.load=load;
        resistance.steps=0;
        for (int i=0;i<60;++i)
            integrate_rider(test,{},dt,false,i*dt,i*dt*1000,{},RideMode::Standard,true,road,params,&resistance);
        if (resistance.steps!=60) throw std::runtime_error("ground load sampling");
        return test.speed;
    };
    const double free_roll=roll(0);
    if (roll(-1)!=free_roll || std::abs(free_roll-roll(2)-1)>1e-8 || roll(12)!=0)
        throw std::runtime_error("ground load: expected deceleration without reversal");

    struct Rail : Road {
        std::optional<Vec2> section_normal(const Vec3&,const Vec3& to,double,double radius,bool) const override {
            if (radius>0 && to.x+radius>.35 && to.z+radius>.58 && to.y>1.1) return Vec2{-1,0};
            return {};
        }
    } rail;
    for (double lean:{-.4,0.,.4}) {
        RiderMotion test;
        test.bike=coast.bike;
        test.speed=4;
        test.lean=lean;
        integrate_rider(test,{},dt,false,0,0,{},RideMode::Standard,true,rail,params);
        if ((test.speed==0)!=(lean>0)) throw std::runtime_error("banked upper body only");
    }

    Crossing crossing;
    for (bool upper : {true, false}) {
        RiderMotion test;
        test.bike = coast.bike;
        test.speed = 4;
        test.position.y = (upper ? 0.0 : -4.0) + kCityAsphalt;
        for (int i = 0; i < 60; ++i)
            integrate_rider(test, {}, dt, false, i * dt, i * dt * 1000, {}, RideMode::Standard, true, crossing, params);
        if (upper ? !(test.position.x > .95 && test.position.x < 1 && test.speed == 0)
                  : !(test.position.x > 1.9 && test.position.y < -3.5))
            throw std::runtime_error("height-limited rail on crossing");
    }

    rider.wheel_materials = {"road"};
    rider.has_wheel_materials = true;
    const auto edge = wheel_contact(rider, road, nullptr, false, false, dt, params);
    if (edge != .4 || rider.wheel_materials.size() != 2 || rider.wheel_materials[0] != "tiles" ||
        rider.wheel_materials[1] != "road") throw std::runtime_error("transition from partial sample");
    TerrainContact contact;
    contact.front_surface = "paved";
    wheel_contact(rider, road, &contact, false, true, dt, params);
    if (rider.wheel_materials[0] || rider.rear_material_grip != 1 || rider.front_material_grip != .9)
        throw std::runtime_error("unloaded axle");
    contact.rear_surface = "paved";
    road.queries = 0;
    road.alternate = true;
    const auto before = allocations;
    constexpr int steps = 12000;
    for (int i = 0; i < steps; ++i) {
        const auto bump = wheel_contact(rider, road, &contact, false, (i & 1) != 0, dt, params);
        if (bump || rider.contact_rolling != 1.5) throw std::runtime_error("repeated sample");
    }
    const auto count = allocations - before;
    if (road.queries != steps * 2 || rider.wheel_materials.size() != 2)
        throw std::runtime_error("sample count");
    std::cout << steps << " two-axle steps, " << road.queries << " ordered queries, "
              << count << " allocations, capacity " << rider.wheel_materials.capacity() << '\n';
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
