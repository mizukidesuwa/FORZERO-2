#include "world/map_world_query.hpp"

#include "core/json.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace forzero {

std::int64_t MapWorldQuery::pack_cell(int col, int row) {
    return (static_cast<std::int64_t>(col) << 32) | static_cast<std::uint32_t>(row);
}

std::int64_t MapWorldQuery::street_cell(double x, double z) {
    return pack_cell(static_cast<int>(std::floor(x / kRoadCell)),
                     static_cast<int>(std::floor(z / kRoadCell)));
}

bool MapWorldQuery::contains(const Box2D& box, double x, double z) {
    return x >= box.min_x && x <= box.max_x && z >= box.min_z && z <= box.max_z;
}

bool MapWorldQuery::close_to_block(double x, double z, const Footprint& block, double padding) {
    const double dx = x - block.x;
    const double dz = z - block.z;
    if (block.yaw == 0.0) {
        return std::abs(dx) < block.w * 0.5 + padding && std::abs(dz) < block.depth * 0.5 + padding;
    }
    return std::abs(block.c * dx - block.s * dz) < block.w * 0.5 + padding &&
           std::abs(block.s * dx + block.c * dz) < block.depth * 0.5 + padding;
}

double MapWorldQuery::Bridge::height_at(double side, double v) const {
    const double t = clamp((v - w) / (run - w), 0.0, 1.0);
    return top + (feet[side < 0.0 ? 0 : 1] - top) * t;
}

std::optional<double> MapWorldQuery::Bridge::deck_at(double px, double pz, double margin) const {
    const double dx = px - x;
    const double dz = pz - z;
    const double v = dx * s + dz * c;
    const double u = dx * c - dz * s;
    if (v < -w - margin || v > run + margin || std::abs(u) > half + w + margin) return std::nullopt;
    if (v <= w + margin || std::abs(std::abs(u) - half) <= w + margin) return height_at(signum(u), v);
    return std::nullopt;
}

bool MapWorldQuery::Bridge::landing_at(double px, double pz) const {
    const double dx = px - x;
    const double dz = pz - z;
    const double v = dx * s + dz * c;
    if (v < run || v > run + 4.0) return false;
    return std::abs(std::abs(dx * c - dz * s) - (half - 0.9 * (v - run) / 4.0)) <= w;
}

MapWorldQuery::MapWorldQuery(const std::string& world_json_path, FlyoverClearance clearance)
    : clearance_(clearance) {
    JsonValue root = parse_json_file(world_json_path);
    id_ = root.at("id").as_string();
    map_revision_ = root.at("mapRevision").as_string();
    map_collider_margin_ = root.number_or("mapColliderMargin", 0.24);

    const auto& b = root.at("bounds");
    min_x_ = b.at("minX").as_number();
    max_x_ = b.at("maxX").as_number();
    min_z_ = b.at("minZ").as_number();
    max_z_ = b.at("maxZ").as_number();

    const auto& t = root.at("terrain");
    columns_ = t.at("columns").as_int();
    rows_ = t.at("rows").as_int();
    dx_ = (max_x_ - min_x_) / static_cast<double>(columns_ - 1);
    dz_ = (max_z_ - min_z_) / static_cast<double>(rows_ - 1);

    const auto& h_arr = t.at("heights").as_array();
    heights_.reserve(h_arr.size());
    double min_h = std::numeric_limits<double>::infinity();
    for (const auto& hv : h_arr) {
        const double h = hv.as_number();
        heights_.push_back(h);
        if (h < min_h) min_h = h;
    }
    below_boundary_ = min_h - kRoadY;

    // Build Catmull-Rom 24-subdivision road segments & 12m spatial grid
    for (const auto& r : root.at("roads").as_array()) {
        const std::string surface = r.at("surface").as_string();
        const double half_width = r.at("halfWidth").as_number();
        const auto& pts_json = r.at("points").as_array();
        std::vector<std::pair<double, double>> nodes;
        nodes.reserve(pts_json.size());
        for (const auto& pt : pts_json) {
            const auto& arr = pt.as_array();
            nodes.emplace_back(arr[0].as_number(), arr[1].as_number());
        }
        if (nodes.size() < 2) continue;
        auto node_at = [&](int idx) -> const std::pair<double, double>& {
            const int clamped = std::min(static_cast<int>(nodes.size()) - 1, std::max(0, idx));
            return nodes[static_cast<std::size_t>(clamped)];
        };

        const int count = static_cast<int>(nodes.size() - 1) * 24;
        std::vector<std::pair<double, double>> poly;
        poly.reserve(static_cast<std::size_t>(count + 1));
        for (int n = 0; n <= count; ++n) {
            const double tt = static_cast<double>(n) / 24.0;
            const int i = static_cast<int>(std::floor(tt));
            const double f = tt - static_cast<double>(i);
            const auto& a = node_at(i - 1);
            const auto& b0 = node_at(i);
            const auto& c = node_at(i + 1);
            const auto& d = node_at(i + 2);
            auto eval = [&](double pa, double pb, double pc, double pd) {
                return 0.5 * (2.0 * pb + (pc - pa) * f +
                              (2.0 * pa - 5.0 * pb + 4.0 * pc - pd) * f * f +
                              (3.0 * pb - pa - 3.0 * pc + pd) * f * f * f);
            };
            poly.emplace_back(eval(a.first, b0.first, c.first, d.first),
                              eval(a.second, b0.second, c.second, d.second));
        }

        const double edge = half_width + 7.5;
        const double half_width_sq = half_width * half_width;
        for (std::size_t row = 1; row < poly.size(); ++row) {
            const double ax = poly[row - 1].first;
            const double az = poly[row - 1].second;
            const double bx = poly[row].first;
            const double bz = poly[row].second;
            const double sdx = bx - ax;
            const double sdz = bz - az;
            const double ratio = 1.0 / std::max(1e-6, sdx * sdx + sdz * sdz);
            const std::size_t seg_idx = road_segments_.size();
            road_segments_.push_back({ax, az, sdx, sdz, ratio, half_width_sq, surface});

            const int left = static_cast<int>(std::floor((std::min(ax, bx) - edge) / kRoadCell));
            const int right = static_cast<int>(std::floor((std::max(ax, bx) + edge) / kRoadCell));
            const int top = static_cast<int>(std::floor((std::min(az, bz) - edge) / kRoadCell));
            const int bottom = static_cast<int>(std::floor((std::max(az, bz) + edge) / kRoadCell));
            for (int col = left; col <= right; ++col) {
                for (int line = top; line <= bottom; ++line) {
                    road_grid_[pack_cell(col, line)].push_back(seg_idx);
                }
            }
        }
    }

    for (const auto& w : root.at("water").as_array()) {
        water_.push_back({
            w.at("minX").as_number(),
            w.at("maxX").as_number(),
            w.at("minZ").as_number(),
            w.at("maxZ").as_number(),
            w.at("level").as_number(),
        });
    }

    for (const auto& cl : root.at("cliffs").as_array()) {
        cliffs_.push_back({
            cl.at("minX").as_number(),
            cl.at("maxX").as_number(),
            cl.at("minZ").as_number(),
            cl.at("maxZ").as_number(),
            0.0,
        });
    }

    for (const auto& br : root.at("bridges").as_array()) {
        Bridge bridge;
        bridge.x = br.at("x").as_number();
        bridge.z = br.at("z").as_number();
        bridge.yaw = br.at("yaw").as_number();
        bridge.c = std::cos(bridge.yaw);
        bridge.s = std::sin(bridge.yaw);
        bridge.half = br.at("half").as_number();
        bridge.w = br.at("w").as_number();
        bridge.run = br.at("run").as_number();
        bridge.top = br.at("top").as_number();
        const auto& feet = br.at("feet").as_array();
        bridge.feet[0] = feet[0].as_number();
        bridge.feet[1] = feet[1].as_number();
        bridges_.push_back(bridge);
    }

    for (const auto& fp : root.at("footprints").as_array()) {
        Footprint lot;
        lot.x = fp.at("x").as_number();
        lot.z = fp.at("z").as_number();
        lot.w = fp.at("w").as_number();
        lot.depth = fp.at("depth").as_number();
        lot.yaw = fp.number_or("yaw", 0.0);
        lot.height = fp.number_or("height", std::numeric_limits<double>::infinity());
        lot.c = fp.number_or("c", 1.0);
        lot.s = fp.number_or("s", 0.0);
        lot.bridge_index = fp.has("bridgeIndex") ? fp.at("bridgeIndex").as_int() : -1;
        const std::size_t idx = footprints_.size();
        footprints_.push_back(lot);
        index_footprint(idx);
    }
    static_footprint_count_ = footprints_.size();

    for (const auto& pd : root.at("puddles").as_array()) {
        puddles_.push_back({
            pd.at("x").as_number(),
            pd.at("z").as_number(),
            pd.at("r2").as_number(),
        });
    }
}

void MapWorldQuery::index_footprint(std::size_t idx) {
    const Footprint& lot = footprints_[idx];
    const double hw = lot.w * 0.5 + map_collider_margin_;
    const double hd = lot.depth * 0.5 + map_collider_margin_;
    const double ac = std::abs(lot.c);
    const double as = std::abs(lot.s);
    const double rx = ac * hw + as * hd;
    const double rz = as * hw + ac * hd;
    const int left = static_cast<int>(std::floor((lot.x - rx) / kRoadCell));
    const int right = static_cast<int>(std::floor((lot.x + rx) / kRoadCell));
    const int top = static_cast<int>(std::floor((lot.z - rz) / kRoadCell));
    const int bottom = static_cast<int>(std::floor((lot.z + rz) / kRoadCell));
    for (int col = left; col <= right; ++col) {
        for (int line = top; line <= bottom; ++line) {
            footprint_grid_[pack_cell(col, line)].push_back(idx);
        }
    }
}

std::size_t MapWorldQuery::add_obstacle_footprint(double x, double z, double width, double depth, double yaw, double top_y) {
    Footprint lot;
    lot.x = x;
    lot.z = z;
    lot.w = width;
    lot.depth = depth;
    lot.yaw = yaw;
    lot.height = top_y;
    lot.c = std::cos(yaw);
    lot.s = std::sin(yaw);
    lot.bridge_index = -1;
    const std::size_t idx = footprints_.size();
    footprints_.push_back(lot);
    index_footprint(idx);
    return idx;
}

void MapWorldQuery::clear_dynamic_obstacles() {
    if (footprints_.size() == static_footprint_count_) return;
    footprints_.resize(static_footprint_count_);
    footprint_grid_.clear();
    for (std::size_t i = 0; i < static_footprint_count_; ++i) {
        index_footprint(i);
    }
}

double MapWorldQuery::height_at_grid(int col, int row) const {
    return heights_[static_cast<std::size_t>(row * columns_ + col)];
}

double MapWorldQuery::ride_elevation_inside(double x, double z) const {
    const double gx = clamp((x - min_x_) / dx_, 0.0, static_cast<double>(columns_ - 1));
    const double gz = clamp((z - min_z_) / dz_, 0.0, static_cast<double>(rows_ - 1));
    const int col = std::min(columns_ - 2, static_cast<int>(std::floor(gx)));
    const int row = std::min(rows_ - 2, static_cast<int>(std::floor(gz)));
    const double u = gx - static_cast<double>(col);
    const double v = gz - static_cast<double>(row);
    const double a = height_at_grid(col, row);
    const double b = height_at_grid(col + 1, row);
    const double c = height_at_grid(col + 1, row + 1);
    const double d = height_at_grid(col, row + 1);
    return (u >= v) ? (a + u * (b - a) + v * (c - b)) : (a + v * (d - a) + u * (c - d));
}

bool MapWorldQuery::in_bounds(double x, double z) {
    return x >= min_x_ && x <= max_x_ && z >= min_z_ && z <= max_z_;
}

double MapWorldQuery::ride_elevation(double x, double z) {
    return in_bounds(x, z) ? ride_elevation_inside(x, z) : below_boundary_;
}

std::optional<double> MapWorldQuery::terrain_mesh_height(double x, double z) {
    if (!in_bounds(x, z)) return std::nullopt;
    return ride_elevation_inside(x, z);
}

std::optional<double> MapWorldQuery::flyover_at(double x, double z) {
    for (const auto& br : bridges_) {
        auto y = br.deck_at(x, z);
        if (y.has_value()) return y;
    }
    return std::nullopt;
}

std::string MapWorldQuery::surface_kind_at(double x, double z, bool exploring, bool on_deck) {
    (void)exploring;
    if (on_deck) return "paved";
    double closest = std::numeric_limits<double>::infinity();
    std::string surface = "grass";
    const auto it = road_grid_.find(street_cell(x, z));
    if (it != road_grid_.end()) {
        for (std::size_t idx : it->second) {
            const auto& seg = road_segments_[idx];
            const double dx = x - seg.x;
            const double dz = z - seg.z;
            const double t = clamp((dx * seg.dx + dz * seg.dz) * seg.ratio, 0.0, 1.0);
            const double rx = dx - seg.dx * t;
            const double rz = dz - seg.dz * t;
            const double dist2 = rx * rx + rz * rz;
            if (dist2 > seg.half_width_sq || dist2 >= closest) continue;
            closest = dist2;
            surface = seg.surface;
        }
    }
    if (surface == "grass") {
        for (const auto& br : bridges_) {
            if (br.landing_at(x, z)) return "paved";
        }
    }
    return surface;
}

std::optional<std::string> MapWorldQuery::detail_at(double x, double z, const std::string& kind, bool deck) {
    (void)x; (void)z; (void)kind; (void)deck;
    return std::nullopt;
}

double MapWorldQuery::rider_grade(const Vec3& pos, double heading) {
    const double a = std::cos(heading) * 0.5;
    const double b = std::sin(heading) * 0.5;
    const auto deck = flyover_at(pos.x, pos.z);
    if (deck.has_value() && std::abs(*deck - pos.y) <= clearance_.deck_tolerance) {
        return flyover_at(pos.x + a, pos.z + b).value_or(*deck) -
               flyover_at(pos.x - a, pos.z - b).value_or(*deck);
    }
    return ride_elevation_inside(pos.x + a, pos.z + b) - ride_elevation_inside(pos.x - a, pos.z - b);
}

bool MapWorldQuery::water_hazard_at(double x, double z, std::optional<double> occupied_deck) {
    for (const auto& pond : water_) {
        if (contains(pond, x, z) && ride_elevation_inside(x, z) < pond.level &&
            (!occupied_deck.has_value() || *occupied_deck <= pond.level)) {
            return true;
        }
    }
    return false;
}

bool MapWorldQuery::cliff_hazard_at(double x, double z, double from_y, std::optional<double> occupied_deck) {
    (void)from_y;
    if (!in_bounds(x, z)) return true;
    if (occupied_deck.has_value() && *occupied_deck > ride_elevation_inside(x, z) + clearance_.access_height) {
        return false;
    }
    for (const auto& region : cliffs_) {
        if (contains(region, x, z)) return true;
    }
    return false;
}

bool MapWorldQuery::building_at(double x, double z, double margin, double y) const {
    auto test_lot = [&](const Footprint& lot) -> bool {
        if (lot.height + 0.2 < y || !close_to_block(x, z, lot, margin)) return false;
        if (lot.bridge_index >= 0) {
            const auto deck = bridges_[static_cast<std::size_t>(lot.bridge_index)].deck_at(x, z);
            if (deck.has_value() && y >= *deck - clearance_.deck_tolerance) return false;
        }
        return true;
    };

    if (margin <= map_collider_margin_) {
        const auto it = footprint_grid_.find(street_cell(x, z));
        if (it == footprint_grid_.end()) return false;
        for (std::size_t idx : it->second) {
            if (test_lot(footprints_[idx])) return true;
        }
        return false;
    }
    for (const auto& lot : footprints_) {
        if (test_lot(lot)) return true;
    }
    return false;
}

bool MapWorldQuery::safe_to_ride(double x, double z, bool exploring, bool skip_hazard) {
    (void)exploring;
    if (!in_bounds(x, z)) return false;
    if (building_at(x, z, map_collider_margin_, ride_elevation_inside(x, z))) return false;
    if (skip_hazard) return true;
    return !water_hazard_at(x, z, std::nullopt) && !cliff_hazard_at(x, z, 0.0, std::nullopt);
}

Vec3 MapWorldQuery::course_ground(const CourseParams& course, const Vec3& spawn) {
    const double ground = ride_elevation(spawn.x, spawn.z);
    double deck_rise = 0.0;
    if (course.flyover) {
        const auto deck = flyover_at(spawn.x, spawn.z);
        if (deck.has_value()) {
            deck_rise = std::max(0.0, *deck - (ground + kCityAsphalt));
        }
    }
    return {spawn.x, spawn.y + ground + deck_rise, spawn.z};
}

std::string MapWorldQuery::course_surface_kind(const CourseParams& course, const Vec3& pos) {
    bool on_deck = false;
    if (course.flyover) {
        const auto deck = flyover_at(pos.x, pos.z);
        on_deck = deck.has_value() && (*deck - kCityAsphalt >= ride_elevation(pos.x, pos.z));
    }
    return surface_kind_at(pos.x, pos.z, id_ == "szu", on_deck);
}

bool MapWorldQuery::rain_puddle_at(double x, double z, bool rain) {
    if (!rain) return false;
    for (const auto& p : puddles_) {
        const double dx = x - p.x;
        const double dz = z - p.z;
        if (dx * dx + dz * dz <= p.r2) return true;
    }
    return false;
}

} // namespace forzero
