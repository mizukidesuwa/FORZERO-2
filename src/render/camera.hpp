#pragma once

#include "core/math.hpp"
#include "sim/rider.hpp"
#include "sim/world_query.hpp"

#include <array>

namespace forzero {

struct Mat4 {
    std::array<float, 16> m = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    };
};

Mat4 mat4_identity();
Mat4 mat4_multiply(const Mat4& a, const Mat4& b);
Mat4 mat4_placement(const Vec3& p, double rx = 0.0, double ry = 0.0, double rz = 0.0);
Mat4 mat4_scale(const Vec3& s);
Mat4 mat4_from_trs(const Vec3& t, const std::array<double, 4>& q_xyzw, const Vec3& s);
Vec3 mat4_transform_point(const Mat4& m, const Vec3& p);
Mat4 mat4_perspective_zo(double fov_rad, double aspect, double near_z, double far_z);
Mat4 mat4_look_at(const Vec3& eye, const Vec3& target, const Vec3& up = {0.0, 1.0, 0.0});
Mat4 mat4_ortho_zo(double left, double right, double bottom, double top, double near_z, double far_z);

enum class CameraView { Third, First, Second, Side };
const char* camera_view_name(CameraView view);

struct CameraFrame {
    Vec3 eye;
    Vec3 target;
    Vec3 right;
    Vec3 up;
    Vec3 back;
    double tan_half_fov_x = 1.0;
    double tan_half_fov_y = 1.0;
    double near_z = 0.56;
    double far_z = 4200.0;
    Mat4 view;
    Mat4 vp; // Scene ZO reversed depth: near = 1, far = 0.
    void set_projection(double fov, double aspect);
    bool initialized = false;
    bool postcard = false;
    double gaze = 0.0;
    double lead = 0.0;
    double lift = 0.0;
    double travel = 0.0;
};

class RideCamera {
public:
    void reset() { state_.initialized = false; }
    const CameraFrame& update(
        const Rider& rider,
        WorldQuery& query,
        double aspect,
        double dt,
        CameraView view = CameraView::Third,
        bool postcard = false, bool passenger = false);
    const CameraFrame& update_third_person(const Rider& rider, WorldQuery& query, double aspect, double dt);
    const CameraFrame& roadside(const Rider& anchor, const Rider& rider, int side, WorldQuery& query, double aspect);
    const CameraFrame& current() const { return state_; }

private:
    CameraFrame state_;
};

} // namespace forzero
