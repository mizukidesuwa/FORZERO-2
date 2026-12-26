#pragma once

#include "race/skin.hpp"
#include "render/rider_pose_builder.hpp"
#include "sim/bike_style.hpp"

namespace forzero {
struct MeshPack;
Mat4 build_grip_mesh(RiderLimbsMesh& out, const RiderSkin* skin, const Rider& rider,
                     const CameraFrame& cam, const Vec3& grip, double brake_pitch,
                     const BikeStyle& style = {}, const float* paint = nullptr, const GripFeedback& feedback = {});
void build_arcade_cast(RiderLimbsMesh& out, const RiderLimbsMesh& torso, const RiderLimbsMesh& head,
                       const RiderSkin* skin, double t, bool replay);
struct SkinViewPoint { float x, y, z, r, g, b, a; };
std::vector<SkinViewPoint> project_skin(const RiderSkin& skin, bool trail, double angle,
                                        double clock, bool face, float width, float height,
                                        const MeshPack* vehicle = nullptr, Vec3 grip = kDefaultBikeGrip);
constexpr int skin_tile = 512;
constexpr double skin_angles[]{0, -kPi / 2, kPi / 2, kPi, 2.4, 0.38};
std::vector<std::uint8_t> render_skin_sheet(const RiderSkin& skin, bool trail, const MeshPack* vehicle = nullptr,
                                            Vec3 grip = kDefaultBikeGrip);
// Generates the complete replacement for stock torso and limb meshes, including cranks.
// Draw in bicycle root coordinates or motorcycle support coordinates.
void build_skin_mesh(RiderLimbsMesh& out, const RiderSkin& skin, const Rider& rider,
                     const Mat4& steer, bool trail, double support_pitch = 0.0,
                     const Vec3& grip = kDefaultBikeGrip, const RiderKinematics* solved = nullptr);
} // namespace forzero
