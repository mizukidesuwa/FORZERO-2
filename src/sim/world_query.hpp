#pragma once

#include "core/json.hpp"
#include "core/math.hpp"
#include "sim/params.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace forzero {

class WorldQuery {
public:
    virtual ~WorldQuery() = default;

    virtual const std::string& campus() const = 0;
    virtual const std::string& map_revision() const = 0;

    virtual Vec3 course_ground(const CourseParams& course, const Vec3& spawn) = 0;
    virtual std::string course_surface_kind(const CourseParams& course, const Vec3& pos) = 0;
    virtual std::optional<double> flyover_at(double x, double z) = 0;
    virtual double ride_elevation(double x, double z) = 0;
    virtual std::string surface_kind_at(double x, double z, bool exploring, bool on_deck) = 0;
    virtual std::optional<std::string> detail_at(double x, double z, const std::string& kind, bool deck) = 0;
    virtual double rider_grade(const Vec3& pos, double heading) = 0;
    // Positive when the ground rises to the rider's right.
    virtual double cross_grade(const Vec3& pos, double heading) {
        return rider_grade(pos, heading + kTau * 0.25);
    }
    virtual std::optional<double> terrain_mesh_height(double x, double z) = 0;
    virtual bool in_bounds(double x, double z) = 0;
    virtual bool water_hazard_at(double x, double z, std::optional<double> occupied_deck) = 0;
    virtual bool cliff_hazard_at(double x, double z, double from_y, std::optional<double> occupied_deck) = 0;
    virtual bool safe_to_ride(double x, double z, bool exploring, bool check_walls) = 0;
    virtual bool rain_puddle_at(double x, double z, bool rain) {
        (void)x; (void)z; (void)rain;
        return false;
    }
    virtual bool is_camera_blocked(double x, double z, double margin, double y) const {
        (void)x; (void)z; (void)margin; (void)y;
        return false;
    }
    virtual bool is_tree_blocked(double x, double z, double margin) const {
        (void)x; (void)z; (void)margin;
        return false;
    }
    // Height-sliced vehicle envelope for tilted/tapered tree trunk collision.
    struct TrunkEnvelope {
        double wheel_y = 0.35;
        double wheel_half_w = 0.0;
        double body_y = 1.05;
        double body_rear = 0.0;
        double body_front = 0.0;
        double body_half_w = 0.0;
        bool two_slice = false;
    };
    // Ground projection from the rear to the front edge of the tyres.
    virtual bool hits_trunk(const Vec3&, const Vec3&, double, double, double, double,
                            const TrunkEnvelope* = nullptr) const {
        return false;
    }
    // Exact outward unit normal (pointing from obstacle toward approaching rider `from`)
    // when the step from `from` to `to` collides with an indexed PolyLot, Footprint, or
    // TreeTrunk. Returns std::nullopt when no analytical obstacle normal applies.
    virtual std::optional<Vec2> obstacle_normal(
        const Vec3&, const Vec3&, double, double, double, double, bool, bool,
        const TrunkEnvelope* = nullptr) const {
        return std::nullopt;
    }
};

struct PuddleSite {
    double x = 0.0;
    double z = 0.0;
    double r2 = 0.0;
};

struct RecordedQueryCall {
    std::string fn;
    JsonValue::Array args;
    bool has_ret = false;
    JsonValue ret;
};

class RecordedQueryOracle : public WorldQuery {
public:
    RecordedQueryOracle(std::string campus, std::string map_revision, const std::string& queries_jsonl_path);

    void set_tick(int tick);
    void assert_done() const;
    void set_puddles(std::vector<PuddleSite> puddles) { puddles_ = std::move(puddles); }
    std::size_t total_calls_consumed() const { return total_consumed_; }

    const std::string& campus() const override { return campus_; }
    const std::string& map_revision() const override { return map_revision_; }

    Vec3 course_ground(const CourseParams& course, const Vec3& spawn) override;
    std::string course_surface_kind(const CourseParams& course, const Vec3& pos) override;
    std::optional<double> flyover_at(double x, double z) override;
    double ride_elevation(double x, double z) override;
    std::string surface_kind_at(double x, double z, bool exploring, bool on_deck) override;
    std::optional<std::string> detail_at(double x, double z, const std::string& kind, bool deck) override;
    double rider_grade(const Vec3& pos, double heading) override;
    // The original query stream contains only the longitudinal sample.
    double cross_grade(const Vec3&, double) override { return 0.0; }
    std::optional<double> terrain_mesh_height(double x, double z) override;
    bool in_bounds(double x, double z) override;
    bool water_hazard_at(double x, double z, std::optional<double> occupied_deck) override;
    bool cliff_hazard_at(double x, double z, double from_y, std::optional<double> occupied_deck) override;
    bool safe_to_ride(double x, double z, bool exploring, bool check_walls) override;
    bool rain_puddle_at(double x, double z, bool rain) override;

private:
    std::string campus_;
    std::string map_revision_;
    // Index is tick + 1 (tick -1 -> index 0)
    std::vector<std::vector<RecordedQueryCall>> by_tick_;
    std::vector<PuddleSite> puddles_;
    int current_tick_ = -2;
    std::size_t cursor_ = 0;
    std::size_t total_consumed_ = 0;

    const RecordedQueryCall& consume(const char* fn, const JsonValue::Array& actual_args);
    static bool json_values_match(const JsonValue& actual, const JsonValue& expected);
};

} // namespace forzero
