#pragma once

#include "race/skin.hpp"
#include "render/rider_limbs.hpp"

namespace forzero {
// Generates the complete replacement for stock torso and limb meshes, including cranks.
// Draw in bicycle root coordinates or motorcycle support coordinates.
void build_skin_mesh(RiderLimbsMesh& out, const RiderSkin& skin, const Rider& rider,
                     const Mat4& steer, bool trail, double support_pitch = 0., const Vec3& grip = {.43,1.052,.238});
} // namespace forzero
