#include "sim/wheel_contact.hpp"

#include "core/math.hpp"
#include "sim/rider.hpp"

#include <algorithm>
#include <cmath>

namespace forzero {

double wheel_contact(
    Rider& rider,
    WorldQuery& query,
    const TerrainContact* contact,
    bool exploring,
    bool wet,
    double dt,
    const SimParams& params) {
    (void)exploring;
    const double x = rider.position.x;
    const double z = rider.position.z;
    const double dx = std::cos(rider.heading);
    const double dz = std::sin(rider.heading);
    const bool deck = contact ? contact->over_deck : false;
    const auto& offsets = params.terrain_contact.bike_axles;

    std::vector<std::optional<std::string>> previous;
    if (rider.has_wheel_materials) previous = rider.wheel_materials;

    std::vector<std::optional<std::string>> samples;
    samples.reserve(2);

    double rolling = 0.0;
    double vibration = 0.0;
    double split = 0.0;
    double impulse = 0.0;
    int count = 0;
    double tilt = 0.0;

    for (int axle = 0; axle < 2; ++axle) {
        std::optional<std::string> center;
        if (contact) {
            center = axle ? contact->front_surface : contact->rear_surface;
        } else {
            center = rider.surface_kind;
        }
        double grip = 0.0;
        if (!center.has_value()) {
            samples.push_back(std::nullopt);
        } else {
            const double px = x + dx * offsets[static_cast<std::size_t>(axle)];
            const double pz = z + dz * offsets[static_cast<std::size_t>(axle)];
            const std::string& kind = *center;
            const auto fine = query.detail_at(px, pz, kind, deck);
            std::string name;
            if (fine.has_value() && (*fine == "tiles" || *fine == "curb" || *fine == "shoulder" || *fine == "mud")) {
                name = *fine;
            } else if (kind == "grass") {
                name = wet ? "mud" : "grass";
            } else if (kind == "gravel") {
                name = "gravel";
            } else {
                name = "road";
            }
            const auto& profile = params.material_for(name);
            const double scale = profile.grip * (wet ? profile.wet : 1.0);
            grip += scale;

            if (samples.size() < previous.size() && previous[samples.size()].has_value() &&
                *previous[samples.size()] != name) {
                const auto& old_profile = params.material_for(*previous[samples.size()]);
                const double hit = std::max(profile.bump, old_profile.bump);
                impulse = std::max(impulse, hit);
            }
            rolling += profile.rolling;
            vibration += (name == "tiles")
                ? profile.vibration * (1.0 + 0.7 * std::sin(rider.travel * 13.0))
                : profile.vibration;
            samples.push_back(name);
            ++count;
        }
        const double value = center.has_value() ? grip : 1.0;
        if (axle) rider.front_material_grip = value;
        else rider.rear_material_grip = value;
    }

    rider.edge_roll = clamp(rider.edge_roll * std::exp(-14.0 * dt) + tilt * 0.085, -0.09, 0.09);
    rider.wheel_materials = std::move(samples);
    rider.has_wheel_materials = true;
    rider.contact_rolling = count ? (rolling / static_cast<double>(count)) : 1.0;
    rider.split_grip = split;
    rider.roughness = count ? (vibration / static_cast<double>(count)) : 0.0;
    return impulse * clamp(std::abs(rider.speed) / 5.0, 0.0, 1.0);
}

} // namespace forzero
