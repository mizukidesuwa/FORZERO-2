#pragma once

#include "render/camera.hpp"
#include "render/motion_parts.hpp"
#include "world/traffic.hpp"

namespace forzero {
class MapWorldQuery;
struct MeshPack;
std::size_t append_barrier_meshes(MeshPack&);
std::size_t append_car_meshes(MeshPack&);
struct TrafficDraw {
    std::size_t mesh;
    Mat4 model;
    float opacity;
    float brake=0;
    std::uint32_t paint=0;
    float spoke_cos=0,spoke_sin=0;
    gpu::MotionPart part{};
};
// Sample from the same traffic clock as the pose, including paused and
// restored frames. Does not advance the simulation or store frame history.
void sample_motor_visuals(TrafficDraw&,const TrafficActor&,double seconds,double distance,double radius);
// Optional observer of the same interpolated poses, including vehicles behind the camera.
struct TrafficObserver {
    virtual void observe(std::size_t index,const TrafficActor& actor,Vec3 point,Vec3 forward,
                         double speed,double opacity)=0;
protected:
    ~TrafficObserver()=default;
};
struct TrafficDrawWork {
    std::size_t poses=0, outside=0;
    // Diagnostic comparison against the same preparation without the shortlist.
    bool full_scan=false;
    // A crossing or oncoming marker was actually emitted in this batch.
    bool cue_visible=false;
};
std::vector<TrafficDraw> prepare_traffic(const TrafficSystem&, double time, MapWorldQuery&, const CameraFrame&,
                                         const Rider&, bool hints = true, const Vec3* shuttle = nullptr, double bus_half_length = 0,
                                         std::size_t barrier_base = std::size_t(-4), TrafficDrawWork* work=nullptr,
                                         std::size_t car_base=std::size_t(-1),TrafficObserver* nearby=nullptr);
} // namespace forzero
