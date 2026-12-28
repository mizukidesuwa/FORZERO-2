#pragma once

#include "core/math.hpp"
#include "race/skin.hpp"
#include "race/time_trial.hpp"
#include "render/camera.hpp"
#include "render/motion_parts.hpp"
#include "render/skin_geometry.hpp"
#include "render/support_motion.hpp"
#include "sim/bike_style.hpp"
#include "sim/params.hpp"
#include "sim/rider.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace forzero {

// ---------------------------------------------------------------------------
// Shared Rider & Vehicle Constants (FORZERO-6 models.js / ride-presentation.js)
// ---------------------------------------------------------------------------

inline constexpr Vec3 bike_crank{-0.062, 0.374, 0.0};
inline constexpr double kCrankRadius = 0.158;
inline constexpr Vec3 kPedalSize{0.108, 0.028, 0.106};
inline constexpr double kBikeTyreRadius = 0.347;
inline constexpr double kTrailTyreRadius = 0.317;
inline constexpr double kLegacyVisualRatio = 2.6;
inline constexpr double kBikeSteerScale = -0.253;
inline constexpr double kTrailSteerScale = -0.25;
inline constexpr Vec3 kDefaultBikeGrip{0.43, 1.052, 0.238};
inline constexpr Vec3 kTrailGripBase{0.429, 1.052, 0.277};
inline constexpr Vec3 kTrailMount{
    static_cast<double>(static_cast<float>(-0.270 + 0.222)),
    static_cast<double>(static_cast<float>(0.843 - 0.990)),
    0.0,
};
inline constexpr Vec3 kTrailFootrest{-0.183, 0.412, 0.158};
inline constexpr Vec3 kTrailSwingPivot{-0.07, 0.453, 0.0};
inline constexpr double kTrailSuspensionLimit = 0.165 * 0.625;
inline constexpr Vec3 kBikeHipPivot{-0.222, 0.990, 0.0};
inline constexpr double kTuckReach = 0.105;
inline constexpr double kTuckPitch = -0.36;
inline constexpr double kStandReach = 0.070;
inline constexpr double kStandRise = 0.165;
inline constexpr double kStandPitch = 0.055;
inline constexpr double kLegUpper = 0.402;
inline constexpr double kLegLower = 0.405;
inline constexpr double kLegMinDist = 0.12;
inline constexpr double kLegMaxDist = kLegUpper + kLegLower - 0.004;
inline constexpr double kArmUpper = 0.30;
inline constexpr double kArmLower = 0.32;
inline constexpr double kArmMaxReach = kArmUpper + kArmLower;

// trailKit sRGB palette from FORZERO-6/src/data/rider-skin-trail.js
inline constexpr Vec3 kColJersey{0x27 / 255.0, 0x6e / 255.0, 0xac / 255.0};
inline constexpr Vec3 kColShorts{0x45 / 255.0, 0x4e / 255.0, 0x54 / 255.0};
inline constexpr Vec3 kColGlove{0x29 / 255.0, 0x3b / 255.0, 0x41 / 255.0};
inline constexpr Vec3 kColSkin{0xe0 / 255.0, 0xa6 / 255.0, 0x7e / 255.0};
inline constexpr Vec3 kColSock{0x3e / 255.0, 0x53 / 255.0, 0x5a / 255.0};
inline constexpr Vec3 kColShoe{0xcf / 255.0, 0x9e / 255.0, 0x43 / 255.0};
inline constexpr Vec3 kColSole{0x3a / 255.0, 0x45 / 255.0, 0x46 / 255.0};
inline constexpr Vec3 kColCrankArm{0xb4 / 255.0, 0xba / 255.0, 0xab / 255.0};
inline constexpr Vec3 kColSpindle{0x6b / 255.0, 0x7c / 255.0, 0x70 / 255.0};
inline constexpr Vec3 kColPedal{0x35 / 255.0, 0x47 / 255.0, 0x42 / 255.0};
inline constexpr Vec3 kColReflector{0xd1 / 255.0, 0xa0 / 255.0, 0x5a / 255.0};

// ---------------------------------------------------------------------------
// Absorbed Vehicle Mount & Pose Helpers
// (from bike_motion.hpp, ride_transform.hpp, trail_pose.hpp, ride_pose.hpp)
// ---------------------------------------------------------------------------

inline Vec3 bike_mount(const float* p) { return {p[0], p[1], p[2]}; }

template <class Find, class Draw>
void visit_bike_hardware(Find find, Draw draw, Vec3 rear, Vec3 front,
                         double turn = 0.0, double spin = 0.0, double pedal_phase = 0.0) {
    auto back = find("bike_rear_wheel");
    auto ahead = find("bike_front_wheel");
    if (!back) back = find("bike_wheel");
    if (!ahead) ahead = find("bike_wheel");
    if (!back) back = find("bike_rear_rotor");
    if (!ahead) ahead = find("bike_front_rotor");
    // Two wheels can share the same mesh. Their role follows the mount,
    // independent of which optional parts are visible or their draw order.
    auto emit = [&](const auto& mesh, Vec3 at, double yaw, double phase, RiderPart part) {
        if constexpr (requires { draw(mesh,at,yaw,phase,part); }) draw(mesh,at,yaw,phase,part);
        else draw(mesh,at,yaw,phase);
    };
    if (back) emit(*back, rear, 0.0, spin, RiderPart::RearWheel);
    if (ahead) emit(*ahead, front, turn, spin, RiderPart::FrontWheel);
    if (auto ring = find("bike_ring")) emit(*ring, bike_crank, 0.0, pedal_phase ? pedal_phase : spin / kLegacyVisualRatio, RiderPart::Ring);
    if (auto cassette = find("bike_cassette")) emit(*cassette, rear, 0.0, spin, RiderPart::Cassette);
    if (auto chain = find("bike_chain")) emit(*chain, Vec3{}, 0.0, 0.0, RiderPart::Chain);
}

// FORZERO-6 rider-view.js rideTransform. Body, tyre spray and skid marks
// use the same pose, including deliberate pitch and roll while airborne.
Mat4 ride_transform(const Rider& rider, bool is_trail);

// FORZERO-6 riderContacts.trail.sole. Rotate about the line through the two footrests.
Mat4 trail_support_pitch(double pitch);

// ride-feedback.js loadResponse. Visual feedback only, never a force on the vehicle.
double trail_load_response(const Rider& rider, const SimParams& params);
double trail_brake_pitch(const Rider& rider, const SimParams& params, double prior, double dt);

// Owned by the live view. Recorded riders never consume another rider's filters.
struct RiderFeedback {
    SupportMotion motion;
    VehicleId vehicle = VehicleId::Bike;
    double brake_pitch = 0;
    void step(const Rider& r, const SimParams& params);
};

// Match FORZERO-6 time-trial.js interpolatedRiderPose. Keep the simulation,
// timer and recordings at the latest complete step, even on sub-step frames.
class RidePose {
    struct Sample {
        Vec3 p;
        double heading, lean, travel;
        std::optional<double> pitch;
        VehicleId vehicle;
    };
    std::optional<Sample> previous_;
    Rider shown_;

public:
    void reset() { previous_.reset(); }
    void before_step(const Rider& r);
    const Rider& sample(const Rider& r, double fraction);
};

// ---------------------------------------------------------------------------
// Rider Mesh & First-Person Feedback
// ---------------------------------------------------------------------------

struct RiderLimbsMesh {
    Mat4 body_pose;
    std::vector<float> vertices; // 11-float interleaved: pos3, norm3, col3 (sRGB), uv2
    std::vector<std::uint32_t> indices;
};

struct GripFeedback {
    double phase = 0.0, amplitude = 0.0, vibration = 0.0, compression = 0.0;
    void update(const Rider& r, double dt);
};

// ---------------------------------------------------------------------------
// Unified Geometry Emitter (shared by stock limbs, custom skins, grips, arcade)
// ---------------------------------------------------------------------------

using ArmRing = std::array<Vec3, 7>;

struct RiderMeshEmitter {
    RiderLimbsMesh& mesh;
    float u = 0.0f;
    float v = 0.0f;

    explicit RiderMeshEmitter(RiderLimbsMesh& target, float finish = 0.0f, float intensity = 0.0f)
        : mesh(target), u(finish), v(intensity) {}
    RiderMeshEmitter(RiderLimbsMesh& target, const skin::Part& part)
        : mesh(target), u(static_cast<float>(part.finish)), v(static_cast<float>(part.intensity)) {}

    std::uint32_t index() const { return static_cast<std::uint32_t>(mesh.vertices.size() / 11); }

    void vertex_uv(const Vec3& p, const Vec3& n, const Vec3& c, float tu, float tv) {
        auto& data = mesh.vertices;
        data.insert(data.end(), {
            static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z),
            static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z),
            static_cast<float>(c.x), static_cast<float>(c.y), static_cast<float>(c.z),
            tu, tv,
        });
    }

    void vertex(const Vec3& p, const Vec3& n, const Vec3& c) { vertex_uv(p, n, c, u, v); }

    void tri(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        mesh.indices.insert(mesh.indices.end(), {a, b, c});
    }

    void face(const std::array<Vec3, 4>& points, int count, const Vec3& normal, const Vec3& color, bool quad_uv = false);

    template <class Transform>
    void surface(const skin::Part& part, const Transform& transform) {
        using namespace skin;
        for (const auto& f : part.faces) {
            const V a = transform(part.points[f.a]);
            const V b = transform(part.points[f.b]);
            const V c = transform(part.points[f.c]);
            const V n = unit(cross(b - a, c - a));
            const auto i = index();
            vertex(a, n, part.tint.empty() ? f.color : part.tint[f.a]);
            vertex(b, n, part.tint.empty() ? f.color : part.tint[f.b]);
            vertex(c, n, part.tint.empty() ? f.color : part.tint[f.c]);
            tri(i, i + 1, i + 2);
        }
    }

    void tube(const Vec3& a, const Vec3& b, double r1, double r2, const Vec3& color, int sides = 9, bool capped = true);
    void box(const Vec3& center, const Vec3& size, const Vec3& color, bool beveled = false,
             double yaw = 0.0, double roll = 0.0, bool quad_uv = false);
    void ellipsoid(const Vec3& center, const Vec3& radii, const Vec3& color, int lon = 10, int lat = 6,
                   double yaw = 0.0, double roll = 0.0);

    // 7-sided bisector-joined ring helpers (shared by stock trail arms and arcade cast)
    static ArmRing make_ring(const Vec3& center, const Vec3& axis, double radius);
    void join_rings(const ArmRing& a, const ArmRing& b, const Vec3& color, bool quad_uv = false);
    void cap_ring_indexed(const ArmRing& ring, const Vec3& normal, const Vec3& color);
    void cap_ring_separate(const ArmRing& ring, const Vec3& color);
};

void transform_mesh_vertices(RiderLimbsMesh& mesh, std::size_t first_float, const Mat4& matrix);
void emit_bicycle_crank(RiderMeshEmitter& emit, double side, const Vec3& pedal,
                        int arm_sides = 8, int spindle_sides = 9);

// ---------------------------------------------------------------------------
// Unified Rider Kinematics & 2-Bone IK Solver
// ---------------------------------------------------------------------------

struct RiderKinematics {
    double spin = 0.0;
    double stride = 0.0;
    double foot = 0.0;
    double bob = 0.0;
    double body_roll = 0.0;
    bool reversing = false;
    int trail_foot_index = 0;
    Mat4 body_pose;
    Mat4 head_pose;
};

struct TrailArmPose {
    Vec3 shoulder, cuff, elbow, wrist;
    double yaw = 0.0;
};

Mat4 bicycle_body_transform(double tuck, double stand, double bob, double body_roll);
RiderKinematics solve_rider_kinematics(const Rider& rider, bool is_trail, const SupportMotion* motion = nullptr);
Vec3 bicycle_pedal(double side, double angle);
Vec3 bicycle_sole_target(const Vec3& pedal, double side, double foot, bool reversing, double stride);
double bicycle_sole_pitch(double angle, double foot, double rest_pitch = 0.);
Vec3 solve_leg_ik(const Vec3& hip, const Vec3& ankle);
Vec3 solve_arm_ik(const Vec3& shoulder, const Vec3& wrist, double side);
TrailArmPose solve_trail_arm(double side, const Mat4& grip_pose, const Mat4& body = {});

// Default stock rider limb builders (pure in-process, testable without GPU/SDL3)
void build_default_bike_limbs(RiderLimbsMesh& out, const Rider& rider, const Mat4& steer_transform,
                              const Vec3& grip = kDefaultBikeGrip, const RiderKinematics* pose = nullptr);
void build_default_trail_arms(RiderLimbsMesh& out, const Mat4& steer_transform, double support_pitch,
                              const Mat4& body = {});

class RiderLimbsBuilder {
public:
    RiderLimbsBuilder();

    const RiderLimbsMesh& build(
        const Rider& rider,
        const Mat4& steer_transform,
        const Vec3& grip = kDefaultBikeGrip);

    // Arms in motorcycle coordinates. Draw with the same support pitch and chassis as the torso.
    const RiderLimbsMesh& build_trail(const Mat4& steer_transform, double support_pitch);

private:
    RiderLimbsMesh out_;
};

// ---------------------------------------------------------------------------
// Unified Rider / Vehicle Render Pose & Draw-List Builder
// ---------------------------------------------------------------------------

struct RoadRider : GhostPose {
    SkinPtr skin;
    float paint[3]{1.f, 0.35f, 0.09f};
    gpu::MotionKey identity{};
};

struct StreetActors {
    std::vector<RoadRider> riders;
    bool hide_player = false;
};

struct VehicleMetrics {
    Vec3 rear{-0.62, 0.347, 0.0};
    Vec3 front{0.65, 0.347, 0.0};
    Vec3 pivot{0.483, 0.756, 0.0};
    Vec3 swing_pivot = kTrailSwingPivot;
    double tyre_radius = kBikeTyreRadius;
};

struct BikePartFlags {
    bool frame = true;
    bool steering = true;
    bool fork_lower = true;
    bool wheel = true;
    bool rear_wheel = false;
    bool front_wheel = false;
    bool rear_rotor = false;
    bool front_rotor = false;
    bool ring = false;
    bool cassette = false;
    bool chain = false;

    bool has(std::string_view name) const;
};

struct RiderPackLayout {
    // Rest meshes retained once at upload. Dynamic buffers are reused per frame.
    RiderLimbsMesh bike_body;
    std::array<RiderLimbsMesh, 6> trail_bodies;
    VehicleMetrics bike;
    VehicleMetrics trail{
        {-0.68, 0.317, 0.0},
        {0.751, 0.317, 0.0},
        {0.48, 0.67, 0.0},
        kTrailSwingPivot,
        kTrailTyreRadius,
    };
    Vec3 bike_grip = kDefaultBikeGrip;
    bool has_trail_pack = false;
    bool has_player_bike_style = false;
    bool player_bike_empty = true;
    bool has_player_trail_style = false;
    BikePartFlags stock_bike_parts{};
    BikePartFlags player_bike_parts{};
    std::uint32_t style_revision = 0;
};

void compute_trail_suspension(const Mat4& base_root, double front_travel, double rear_travel,
                              const VehicleMetrics& trail, Mat4& out_chassis, Mat4& out_swing);
Rider recorded_rider(const GhostPose& pose);
double recorded_support(const GhostMotion& motion);
float compute_close_range_ghost_opacity(const Vec3& player_pos, const Vec3& ghost_pos,
                                        bool ghost_is_trail, const RiderPackLayout& layout);
const char* trail_rider_mesh_name(int foot_index);

enum class RiderMeshBank : std::uint8_t {
    StockBike,
    PlayerBike,
    StockTrail,
    PlayerTrail,
};

enum class RiderDynamicSlot : std::uint8_t {
    None,
    PlayerLimbs,
    PlayerGrips,
    GhostLimbs,
    StreetPeer0,
    StreetPeer1,
    StreetPeer2,
};

struct RiderDrawItem {
    RiderMeshBank bank = RiderMeshBank::StockBike;
    const char* part_name = nullptr; // nullptr when dynamic_slot != None
    RiderDynamicSlot dynamic_slot = RiderDynamicSlot::None;
    Mat4 model;
    std::array<float, 4> tyre{}; // local up.xy, radius, compression in metres
    float roughness = 0.55f;
    bool use_mesh_cull = true;
    bool has_paint = false;
    float paint_rgb[3]{0.0f, 0.0f, 0.0f};
    bool shadow_pass = true;
    bool main_pass = true;
    gpu::MotionPart part{};
};

struct RiderSceneInput {
    const Rider* rider = nullptr;
    const SupportMotion* motion = nullptr;
    const CameraFrame* cam = nullptr;
    const RiderSkin* player_skin = nullptr;
    const float* bike_paint_rgb = nullptr;
    double brake_pitch = 0.0;
    bool first_person = false;
    BikeStyle grip_style{};
    const GripFeedback* grip_feedback = nullptr;
    const GhostPose* ghost = nullptr;
    const StreetActors* street = nullptr;
    std::uint64_t rider_generation = 0, ghost_generation = 0;
};

struct RiderDrawList {
    static constexpr std::size_t kMaxStreetRiders = 3;

    std::vector<RiderDrawItem> opaque_draws; // street riders + player rider
    std::vector<RiderDrawItem> ghost_draws;  // timed ghost translucent parts

    RiderLimbsMesh player_limbs;
    RiderLimbsMesh player_grips;
    RiderLimbsMesh ghost_limbs;
    std::array<RiderLimbsMesh, kMaxStreetRiders> street_limbs;
    std::size_t street_count = 0;

    bool draw_grips = false;
    Mat4 grip_model;
    gpu::MotionPart grip_part{};

    bool ghost_visible = false;
    float ghost_opacity = 1.0f;

    bool player_is_trail = false;
    bool player_hidden = false;
    Mat4 player_root;
    Mat4 player_chassis;
    Mat4 player_fork;
    Vec3 front_lamp_world{};
    Vec3 rear_lamp_world{};
};

class RiderPoseBuilder {
public:
    void build(const RiderSceneInput& input, const RiderPackLayout& layout, RiderDrawList& out) const;
};

} // namespace forzero
