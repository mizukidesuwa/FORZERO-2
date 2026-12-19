#include "platform/ride_audio_targets.hpp"

#include <iomanip>
#include <iostream>

using namespace forzero;

int main() {
    std::cout << std::setprecision(17);
    std::string line;
    while (std::getline(std::cin, line)) {
        const auto sample = parse_json(line);
        Rider rider;
        rider.vehicle = parse_vehicle_id(sample.at("vehicle").as_string());
        rider.speed = sample.at("speed").as_number();
        rider.surface_kind = sample.string_or("surfaceKind", "paved");
        rider.roughness = sample.number_or("roughness", 0);
        rider.throttle = sample.number_or("throttle", 0);
        rider.brake = sample.number_or("brake", 0);
        rider.slip = sample.number_or("slip", 0);
        rider.dynamic_load = sample.number_or("dynamicLoad", 0);
        rider.grip_load = sample.number_or("gripLoad", 0);
        rider.landing_impulse = sample.number_or("landingImpulse", 0);
        rider.contact_impulse = sample.number_or("contactImpulse", 0);
        rider.rpm = sample.at("rpm").as_number();
        rider.skill_force = sample.number_or("skillForce", 1);
        rider.regen_drag = sample.number_or("regenDrag", 0);
        if (const auto* c = sample.find("terrainContact")) {
            rider.has_terrain_contact = true;
            auto& contact = rider.terrain_contact;
            contact.front = c->at("front").as_bool();
            contact.rear = c->at("rear").as_bool();
            if (c->has("frontSurface")) contact.front_surface = c->at("frontSurface").as_string();
            if (c->has("rearSurface")) contact.rear_surface = c->at("rearSurface").as_string();
        }
        const auto t = ride_audio_targets(rider);
        std::cout << t.wind_gain << ' ' << t.wind_frequency << ' '
                  << t.surface_gain << ' ' << t.surface_frequency << ' '
                  << t.grain_rate << ' ' << t.grain_depth << ' '
                  << t.slip_gain << ' ' << t.slip_frequency << ' '
                  << t.thump << ' ' << t.thump_frequency << ' ' << t.landing_noise << ' '
                  << t.motor_gain << ' ' << t.motor_frequency << ' ' << t.freewheel_rate << '\n';
    }
}
