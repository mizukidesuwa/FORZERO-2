#include "app/ride_models.hpp"
#include "app/garage.hpp"
#include "app/ride_frame.hpp"
#include "render/gpu_renderer.hpp"

#include <algorithm>
#include <filesystem>
#include <iostream>

namespace forzero {

RideModels::RideModels(const MeshPack& bike)
    : bike_(bike),styles_ready_(std::filesystem::exists("assets/garage/classic.fzms")) {
    garage_.assemble(VehicleId::Bike,bike);
    std::copy_n(bike.front,3,style_.model.front);
    std::copy_n(bike.rear,3,style_.model.rear);
    std::copy_n(bike.pivot,3,style_.model.pivot);
}

void RideModels::load_trail(GpuRenderer& renderer) {
    trail_=load_mesh_pack("assets/vehicles/trail.fzmesh",nullptr,false);
    renderer.load_vehicle_pack(VehicleId::Trail,trail_);
    garage_.assemble(VehicleId::Trail,trail_);
}

RideModels::Preview RideModels::skin_preview(bool trail,VehicleId ridden) const {
    if (trail) return {trail_styled_?&trail_style_.model:&trail_,kDefaultBikeGrip};
    if (styles_ready_ && !style_.key.empty() && ridden==VehicleId::Bike)
        return {&style_.model,style_.grip};
    return {&bike_,kDefaultBikeGrip};
}

RideModels::Appearance RideModels::display(GpuRenderer& renderer,const RideFrame& frame,const Equipped& equipped,
        const GarageState& garage,std::optional<int> slot,const GarageLoadout* section,
        bool first_person,bool interactive) {
    const auto* playback=frame.playback;
    const auto vehicle=frame.shown.vehicle;
    const auto* preview=slot?garage.preview_style(equipped.vehicle):section;
    const auto& paint=playback?playback->paint_id():garage.styling?garage.pending_paint:
                      preview?preview->paint_id:equipped.paint;
    const auto look=playback?playback->look():garage.styling?garage.pending_style:
                    preview?preview->look:equipped.look;
    Appearance result{vehicle_paint(vehicle,paint)};
    renderer.set_first_person(first_person && !playback,look);

    const bool trail=vehicle==VehicleId::Trail && renderer.has_vehicle_pack(VehicleId::Trail);
    if (!trail && !(vehicle==VehicleId::Bike && styles_ready_ && interactive)) return result;
    const auto apply=[&](const BikeParts& parts,const DrivingTuning& view) {
        if (trail) {
            const bool custom=view.assembly || look!=BikeStyle{} || result.paint.id!="classic" || parts!=BikeParts{};
            const bool changed=custom && trail_style_.select(trail_,look,result.paint,parts,view.assembly);
            if (changed || trail_styled_!=custom)
                garage_.assemble(vehicle,custom?trail_style_.model:trail_,true);
            if (custom && (trail_style_.dirty || !trail_styled_)) {
                renderer.set_trail_style(trail_style_.model);
                trail_style_.dirty=false;
            } else if (!custom && trail_styled_) renderer.set_trail_style({});
            trail_styled_=custom;
            return;
        }
        try {
            if (style_.select(look,parts,result.paint.id,view.rear_tyre,view.assembly?&*view.assembly:nullptr)) {
                renderer.set_bicycle_style(style_.model,style_.grip);
                garage_.assemble(vehicle,style_.model,true);
            }
        } catch (const std::exception& e) {
            std::cerr<<"Garage meshes: "<<e.what()<<'\n';
            styles_ready_=false;
            result.failed=true;
        }
    };

    // Only the garage constructs a new candidate. A live ride or playback
    // can borrow the assembly directly, including variable-length parts.
    if (playback) apply(playback->parts(),playback->tuning());
    else if (slot) apply(garage.preview(equipped.vehicle,equipped.parts,std::clamp(*slot-1,0,4)),
                         garage.candidate_tuning(equipped.vehicle,equipped.tuning));
    else if (section) apply(section->parts,section->tuning);
    else apply(equipped.parts,equipped.tuning);
    return result;
}

} // namespace forzero
