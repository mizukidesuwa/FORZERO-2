#pragma once

#include "race/skin.hpp"
#include "render/rider_limbs.hpp"
#include "sim/bike_style.hpp"

namespace forzero {
struct MeshPack;
struct GripFeedback {
    double phase=0, amplitude=0, vibration=0, compression=0;
    void update(const Rider& r,double dt);
};
Mat4 build_grip_mesh(RiderLimbsMesh& out, const RiderSkin* skin, const Rider& rider,
                     const CameraFrame& cam, const Vec3& grip, double brake_pitch,
                     const BikeStyle& style={}, const float* paint=nullptr,const GripFeedback& feedback={});
void build_arcade_cast(RiderLimbsMesh& out, const RiderLimbsMesh& torso, const RiderLimbsMesh& head,
                       const RiderSkin* skin, double t, bool replay);
struct SkinViewPoint { float x,y,z,r,g,b,a; };
std::vector<SkinViewPoint> project_skin(const RiderSkin& skin, bool trail, double angle,
                                        double clock, bool face, float width, float height,
                                        const MeshPack* vehicle=nullptr,Vec3 grip={.43,1.052,.238});
constexpr int skin_tile=512;
constexpr double skin_angles[]{0,-kPi/2,kPi/2,kPi,2.4,.38};
std::vector<std::uint8_t> render_skin_sheet(const RiderSkin& skin,bool trail,const MeshPack* vehicle=nullptr,
                                            Vec3 grip={.43,1.052,.238});
// Generates the complete replacement for stock torso and limb meshes, including cranks.
// Draw in bicycle root coordinates or motorcycle support coordinates.
void build_skin_mesh(RiderLimbsMesh& out, const RiderSkin& skin, const Rider& rider,
                     const Mat4& steer, bool trail, double support_pitch = 0., const Vec3& grip = {.43,1.052,.238});
} // namespace forzero
