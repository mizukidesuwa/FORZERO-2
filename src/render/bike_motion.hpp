#pragma once

#include "core/math.hpp"

namespace forzero {

// FORZERO-6 ride/models.js. Shared by both GPU passes, the workshop and skin export.
// The old wheel is shared between axles. Assembly wheels exist independently.
inline constexpr Vec3 bike_crank{-.062,.374,0};
inline Vec3 bike_mount(const float* p) { return {p[0],p[1],p[2]}; }

template<class Find,class Draw>
void visit_bike_hardware(Find find,Draw draw,Vec3 rear,Vec3 front,
                         double turn=0,double spin=0,double pedal_phase=0) {
    auto back=find("bike_rear_wheel");
    auto ahead=find("bike_front_wheel");
    if (!back) back=find("bike_wheel");
    if (!ahead) ahead=find("bike_wheel");
    if (!back) back=find("bike_rear_rotor");
    if (!ahead) ahead=find("bike_front_rotor");
    if (back) draw(*back,rear,0.,spin);
    if (ahead) draw(*ahead,front,turn,spin);
    if (auto ring=find("bike_ring")) draw(*ring,bike_crank,0.,pedal_phase?pedal_phase:spin/2.6);
    if (auto cassette=find("bike_cassette")) draw(*cassette,rear,0.,spin);
    if (auto chain=find("bike_chain")) draw(*chain,Vec3{},0.,0.);
}
} // namespace forzero
