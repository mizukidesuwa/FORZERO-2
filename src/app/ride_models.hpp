#pragma once

#include "app/garage_models.hpp"
#include "app/garage_style.hpp"
#include "app/trail_mesh.hpp"

namespace forzero {

class GpuRenderer;
struct GarageState;
struct RideFrame;
struct GarageLoadout;

// The ride, garage and skin-sheet export share the current player model.
// The original packs remain available for stock riders and ghosts.
class RideModels {
public:
    struct Equipped {
        VehicleId vehicle;
        const BikeParts& parts;
        const DrivingTuning& tuning;
        const std::string& paint;
        const BikeStyle& look;
    };
    struct Appearance { BikePaint paint; bool failed=false; };
    struct Preview { const MeshPack* mesh; Vec3 grip; };

    explicit RideModels(const MeshPack& bike);
    void load_trail(GpuRenderer&);
    GarageModels& garage() { return garage_; }
    bool styles_ready() const { return styles_ready_; }
    Preview skin_preview(bool trail,VehicleId ridden) const;
    Appearance display(GpuRenderer&,const RideFrame&,const Equipped&,const GarageState&,
                       std::optional<int> garage_slot,const GarageLoadout* section,
                       bool first_person,bool interactive);

private:
    const MeshPack& bike_;
    MeshPack trail_;
    StylePack style_;
    TrailStylePack trail_style_;
    GarageModels garage_;
    bool trail_styled_=false;
    bool styles_ready_;
};

} // namespace forzero
