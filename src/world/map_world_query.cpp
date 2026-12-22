#include "world/map_world_query.hpp"

#include "core/crc32.hpp"
#include "core/json.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace forzero {

namespace {

constexpr std::uint32_t kFlagDefaultPaved = 1u << 0;
constexpr std::uint8_t kDeckFlagIsStart = 1u << 0;
constexpr std::uint8_t kDeckFlagIsEnd = 1u << 1;
constexpr std::uint8_t kDeckFlagForkStart = 1u << 2;

bool is_cancelled(const std::atomic<bool>* flag) {
    return flag && flag->load(std::memory_order_relaxed);
}

std::string read_fixed_cstr(const char* src, std::size_t max_len) {
    std::size_t n = 0;
    while (n < max_len && src[n] != '\0') ++n;
    return std::string(src, n);
}

std::string surface_name_from_code(std::uint8_t code) {
    switch (code) {
        case 0: return "paved";
        case 1: return "dirt";
        case 2: return "gravel";
        case 3: return "grass";
        default: return "paved";
    }
}

class BinReader {
public:
    explicit BinReader(const std::vector<char>& bytes) : data_(bytes.data()), size_(bytes.size()) {}

    std::size_t pos() const { return pos_; }

    void skip(std::size_t n) {
        if (n > size_ - pos_) throw std::runtime_error("FZWQ unexpected end of file");
        pos_ += n;
    }

    template <typename T>
    T read() {
        if (sizeof(T) > size_ - pos_) throw std::runtime_error("FZWQ unexpected end of file");
        T v{};
        std::memcpy(&v, data_ + pos_, sizeof(T));
        pos_ += sizeof(T);
        return v;
    }

    std::string read_cstr(std::size_t fixed_len) {
        if (fixed_len > size_ - pos_) throw std::runtime_error("FZWQ unexpected end of file");
        std::string s = read_fixed_cstr(data_ + pos_, fixed_len);
        pos_ += fixed_len;
        return s;
    }

private:
    const char* data_;
    std::size_t size_;
    std::size_t pos_ = 0;
};

} // namespace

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

bool MapWorldQuery::in_outline(double x, double z, const std::vector<Point2D>& ring) {
    bool inside = false;
    const std::size_t n = ring.size();
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const double xi = ring[i].x, zi = ring[i].z;
        const double xj = ring[j].x, zj = ring[j].z;
        const bool intersect = ((zi > z) != (zj > z)) &&
                               (x < (xj - xi) * (z - zi) / (zj - zi + 1e-18) + xi);
        if (intersect) inside = !inside;
    }
    return inside;
}

bool MapWorldQuery::near_ring_edge(double x, double z, double margin, const std::vector<Point2D>& ring) {
    const double m2 = margin * margin;
    const std::size_t n = ring.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& a = ring[i];
        const auto& b = ring[(i + 1) % n];
        const double dx = b.x - a.x;
        const double dz = b.z - a.z;
        const double t = clamp(((x - a.x) * dx + (z - a.z) * dz) / std::max(1e-6, dx * dx + dz * dz), 0.0, 1.0);
        const double rx = x - (a.x + dx * t);
        const double rz = z - (a.z + dz * t);
        if (rx * rx + rz * rz <= m2) return true;
    }
    return false;
}

bool MapWorldQuery::point_in_tri(double x, double z, const PavedTri& tri) {
    bool inside = false;
    const double xs[3] = {tri.ax, tri.bx, tri.cx};
    const double zs[3] = {tri.az, tri.bz, tri.cz};
    for (int i = 0, j = 2; i < 3; j = i++) {
        const double xi = xs[i], zi = zs[i];
        const double xj = xs[j], zj = zs[j];
        const bool intersect = ((zi > z) != (zj > z)) &&
                               (x < (xj - xi) * (z - zi) / (zj - zi + 1e-18) + xi);
        if (intersect) inside = !inside;
    }
    return inside;
}

bool MapWorldQuery::close_to_block(
    double x, double z, double bx, double bz, double bw, double bd, double yaw, double c, double s, double padding) {
    const double dx = x - bx;
    const double dz = z - bz;
    if (yaw == 0.0) {
        return std::abs(dx) < bw * 0.5 + padding && std::abs(dz) < bd * 0.5 + padding;
    }
    return std::abs(c * dx - s * dz) < bw * 0.5 + padding &&
           std::abs(s * dx + c * dz) < bd * 0.5 + padding;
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

const MapSpawnPoint* MapWorldQuery::find_spawn(const std::string& id) const {
    for (const auto& sp : spawns_) {
        if (sp.id == id) return &sp;
    }
    return nullptr;
}

MapWorldQuery::MapWorldQuery(
    const std::string& world_path,
    FlyoverClearance clearance,
    const std::atomic<bool>* cancel_flag,
    double* out_read_ms,
    double* out_decode_ms)
    : clearance_(clearance) {
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    if (is_cancelled(cancel_flag)) throw std::runtime_error("World load cancelled");

    std::ifstream ifs(world_path, std::ios::binary | std::ios::ate);
    if (!ifs) throw std::runtime_error("Failed to open world file: " + world_path);
    const std::streamsize sz = ifs.tellg();
    if (sz < 4) throw std::runtime_error("World file truncated: " + world_path);
    file_bytes_ = static_cast<std::size_t>(sz);

    char magic[4] = {};
    ifs.seekg(0, std::ios::beg);
    if (!ifs.read(magic, 4)) throw std::runtime_error("Failed to read world header: " + world_path);

    if (std::memcmp(magic, "FZWQ", 4) == 0) {
        std::vector<char> bytes(file_bytes_);
        ifs.seekg(0, std::ios::beg);
        if (!ifs.read(bytes.data(), sz)) throw std::runtime_error("Failed to read FZWQ file: " + world_path);
        const auto t1 = Clock::now();
        if (out_read_ms) *out_read_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        if (is_cancelled(cancel_flag)) throw std::runtime_error("World load cancelled");

        const auto td0 = Clock::now();
        load_fzwq_binary(bytes, world_path, cancel_flag);
        const auto td1 = Clock::now();
        if (out_decode_ms) *out_decode_ms = std::chrono::duration<double, std::milli>(td1 - td0).count();
    } else {
        ifs.close();
        const auto t1 = Clock::now();
        if (out_read_ms) *out_read_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        const auto td0 = Clock::now();
        load_legacy_json(world_path);
        const auto td1 = Clock::now();
        if (out_decode_ms) *out_decode_ms = std::chrono::duration<double, std::milli>(td1 - td0).count();
    }
}

std::vector<MapWorldQuery::RoadLine> MapWorldQuery::nearby_roads(double x, double z, double radius) const {
    std::vector<std::size_t> ids;
    const auto cell = [](double pos) { return static_cast<int>(std::floor(pos / kRoadCell)); };
    for (int i = cell(x-radius); i <= cell(x+radius); ++i) {
        for (int j = cell(z-radius); j <= cell(z+radius); ++j) {
            if (const auto it = road_grid_.find(pack_cell(i, j)); it != road_grid_.end())
                ids.insert(ids.end(), it->second.begin(), it->second.end());
        }
    }
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    std::vector<RoadLine> out;
    out.reserve(ids.size());
    for (auto id : ids) {
        const auto& s = road_segments_[id];
        out.push_back({s.x, s.z, s.x+s.dx, s.z+s.dz});
    }
    return out;
}

void MapWorldQuery::index_road_segment(std::size_t idx, double edge) {
    const auto& seg = road_segments_[idx];
    const double ax = seg.x;
    const double az = seg.z;
    const double bx = ax + seg.dx;
    const double bz = az + seg.dz;
    const int left = static_cast<int>(std::floor((std::min(ax, bx) - edge) / kRoadCell));
    const int right = static_cast<int>(std::floor((std::max(ax, bx) + edge) / kRoadCell));
    const int top = static_cast<int>(std::floor((std::min(az, bz) - edge) / kRoadCell));
    const int bottom = static_cast<int>(std::floor((std::max(az, bz) + edge) / kRoadCell));
    for (int col = left; col <= right; ++col) {
        for (int line = top; line <= bottom; ++line) {
            road_grid_[pack_cell(col, line)].push_back(idx);
        }
    }
}

void MapWorldQuery::index_footprint(std::size_t idx) {
    const Footprint& lot = footprints_[idx];
    const double pad = std::max(map_collider_margin_, 3.0);
    const double hw = lot.w * 0.5 + (terrain_interp_ == 0 ? map_collider_margin_ : pad);
    const double hd = lot.depth * 0.5 + (terrain_interp_ == 0 ? map_collider_margin_ : pad);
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

void MapWorldQuery::index_poly_lot(std::size_t idx) {
    const PolyLot& lot = poly_lots_[idx];
    const double hw = lot.w * 0.5 + 3.0;
    const double hd = lot.depth * 0.5 + 3.0;
    const int left = static_cast<int>(std::floor((lot.x - hw) / kRoadCell));
    const int right = static_cast<int>(std::floor((lot.x + hw) / kRoadCell));
    const int top = static_cast<int>(std::floor((lot.z - hd) / kRoadCell));
    const int bottom = static_cast<int>(std::floor((lot.z + hd) / kRoadCell));
    for (int col = left; col <= right; ++col) {
        for (int line = top; line <= bottom; ++line) {
            poly_lot_grid_[pack_cell(col, line)].push_back(idx);
        }
    }
}

void MapWorldQuery::index_paved_tri(std::size_t idx) {
    const PavedTri& tri = paved_tris_[idx];
    const double lo_x = std::min({tri.ax, tri.bx, tri.cx});
    const double hi_x = std::max({tri.ax, tri.bx, tri.cx});
    const double lo_z = std::min({tri.az, tri.bz, tri.cz});
    const double hi_z = std::max({tri.az, tri.bz, tri.cz});
    const int left = static_cast<int>(std::floor(lo_x / kRoadCell));
    const int right = static_cast<int>(std::floor(hi_x / kRoadCell));
    const int top = static_cast<int>(std::floor(lo_z / kRoadCell));
    const int bottom = static_cast<int>(std::floor(hi_z / kRoadCell));
    for (int col = left; col <= right; ++col) {
        for (int line = top; line <= bottom; ++line) {
            paved_tri_grid_[pack_cell(col, line)].push_back(idx);
        }
    }
}

void MapWorldQuery::index_deck_seg(std::size_t idx) {
    const auto& seg = deck_segs_[idx];
    const double pad = seg.half_width + 7.5;
    const int left = static_cast<int>(std::floor((std::min(seg.ax, seg.bx) - pad) / kRoadCell));
    const int right = static_cast<int>(std::floor((std::max(seg.ax, seg.bx) + pad) / kRoadCell));
    const int top = static_cast<int>(std::floor((std::min(seg.az, seg.bz) - pad) / kRoadCell));
    const int bottom = static_cast<int>(std::floor((std::max(seg.az, seg.bz) + pad) / kRoadCell));
    for (int col = left; col <= right; ++col) {
        for (int line = top; line <= bottom; ++line) {
            deck_grid_[pack_cell(col, line)].push_back(idx);
        }
    }
}

void MapWorldQuery::index_tree(std::size_t idx) {
    const auto& t = trees_[idx];
    const int left = static_cast<int>(std::floor((t.x - t.r) / kRoadCell));
    const int right = static_cast<int>(std::floor((t.x + t.r) / kRoadCell));
    const int top = static_cast<int>(std::floor((t.z - t.r) / kRoadCell));
    const int bottom = static_cast<int>(std::floor((t.z + t.r) / kRoadCell));
    for (int col = left; col <= right; ++col) {
        for (int line = top; line <= bottom; ++line) {
            tree_grid_[pack_cell(col, line)].push_back(idx);
        }
    }
}

void MapWorldQuery::load_legacy_json(const std::string& world_json_path) {
    JsonValue root = parse_json_file(world_json_path);
    id_ = root.at("id").as_string();
    map_revision_ = root.at("mapRevision").as_string();
    map_collider_margin_ = root.number_or("mapColliderMargin", 0.24);
    terrain_interp_ = 0;
    flags_ = 0;

    const auto& b = root.at("bounds");
    min_x_ = b.at("minX").as_number();
    max_x_ = b.at("maxX").as_number();
    min_z_ = b.at("minZ").as_number();
    max_z_ = b.at("maxZ").as_number();
    terrain_west_ = min_x_;
    terrain_north_ = min_z_;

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
            road_segments_.push_back({ax, az, sdx, sdz, ratio, half_width, half_width_sq, surface});
            index_road_segment(seg_idx, edge);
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
        lot.low = -std::numeric_limits<double>::infinity();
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

void MapWorldQuery::load_fzwq_binary(
    const std::vector<char>& bytes,
    const std::string& path,
    const std::atomic<bool>* cancel_flag) {
    if (bytes.size() < 164u) throw std::runtime_error("FZWQ header truncated: " + path);
    BinReader r(bytes);
    r.skip(4); // "FZWQ"
    const std::uint32_t version = r.read<std::uint32_t>();
    if (version != 1u && version != 2u) {
        throw std::runtime_error("Unsupported FZWQ version: " + std::to_string(version));
    }
    crc32_ = r.read<std::uint32_t>();
    const std::uint32_t actual_crc = crc32_bytes(bytes.data() + 12u, bytes.size() - 12u);
    if (actual_crc != crc32_) {
        throw std::runtime_error("FZWQ CRC32 mismatch: " + path);
    }
    if (is_cancelled(cancel_flag)) throw std::runtime_error("World load cancelled");

    id_ = r.read_cstr(32);
    map_revision_ = r.read_cstr(32);
    map_collider_margin_ = r.read<double>();
    min_x_ = r.read<double>();
    max_x_ = r.read<double>();
    min_z_ = r.read<double>();
    max_z_ = r.read<double>();
    terrain_interp_ = r.read<std::uint32_t>();
    terrain_west_ = r.read<double>();
    terrain_north_ = r.read<double>();
    dx_ = r.read<double>();
    dz_ = r.read<double>();
    columns_ = static_cast<int>(r.read<std::uint32_t>());
    rows_ = static_cast<int>(r.read<std::uint32_t>());
    flags_ = r.read<std::uint32_t>();
    if (terrain_interp_ > 1u || columns_ <= 0 || rows_ <= 0) {
        throw std::runtime_error("FZWQ invalid terrain descriptor: " + path);
    }

    // 1. Spawns
    const std::uint32_t spawn_count = r.read<std::uint32_t>();
    spawns_.reserve(spawn_count);
    for (std::uint32_t i = 0; i < spawn_count; ++i) {
        MapSpawnPoint sp;
        sp.id = r.read_cstr(32);
        sp.name = r.read_cstr(64);
        sp.x = r.read<double>();
        sp.z = r.read<double>();
        sp.heading = r.read<double>();
        spawns_.push_back(std::move(sp));
    }

    // 2. Terrain heights
    const std::uint32_t h_count = r.read<std::uint32_t>();
    const std::size_t expected_h = (terrain_interp_ == 0u)
        ? static_cast<std::size_t>(columns_) * static_cast<std::size_t>(rows_)
        : static_cast<std::size_t>(columns_ + 1) * static_cast<std::size_t>(rows_ + 1);
    if (h_count != expected_h) {
        throw std::runtime_error("FZWQ terrain height count mismatch: " + path);
    }
    heights_.resize(h_count);
    double min_h = std::numeric_limits<double>::infinity();
    for (std::uint32_t i = 0; i < h_count; ++i) {
        const double h = r.read<double>();
        heights_[i] = h;
        if (h < min_h) min_h = h;
    }
    below_boundary_ = min_h - kRoadY;
    if (is_cancelled(cancel_flag)) throw std::runtime_error("World load cancelled");

    // 3. Roads
    const std::uint32_t road_count = r.read<std::uint32_t>();
    for (std::uint32_t i = 0; i < road_count; ++i) {
        const std::uint8_t mode = r.read<std::uint8_t>();
        const std::uint8_t surface_code = r.read<std::uint8_t>();
        const auto cliff_margin = r.read<std::uint16_t>() * .01;
        const double half_width = r.read<double>();
        const std::uint32_t pt_count = r.read<std::uint32_t>();
        std::vector<std::pair<double, double>> nodes;
        nodes.reserve(pt_count);
        for (std::uint32_t p = 0; p < pt_count; ++p) {
            const double px = r.read<double>();
            const double pz = r.read<double>();
            nodes.emplace_back(px, pz);
        }
        if (nodes.size() < 2) continue;

        const std::string surface = surface_name_from_code(surface_code);
        const double edge = half_width + 7.5;
        const double half_width_sq = half_width * half_width;
        if (mode == 0u) {
            auto node_at = [&](int idx) -> const std::pair<double, double>& {
                const int clamped = std::min(static_cast<int>(nodes.size()) - 1, std::max(0, idx));
                return nodes[static_cast<std::size_t>(clamped)];
            };
            const int count = static_cast<int>(nodes.size() - 1) * 24;
            std::vector<std::pair<double, double>> poly;
            poly.reserve(static_cast<std::size_t>(count + 1));
            for (int n = 0; n <= count; ++n) {
                const double tt = static_cast<double>(n) / 24.0;
                const int si = static_cast<int>(std::floor(tt));
                const double f = tt - static_cast<double>(si);
                const auto& a = node_at(si - 1);
                const auto& b0 = node_at(si);
                const auto& c = node_at(si + 1);
                const auto& d = node_at(si + 2);
                auto eval = [&](double pa, double pb, double pc, double pd) {
                    return 0.5 * (2.0 * pb + (pc - pa) * f +
                                  (2.0 * pa - 5.0 * pb + 4.0 * pc - pd) * f * f +
                                  (3.0 * pb - pa - 3.0 * pc + pd) * f * f * f);
                };
                poly.emplace_back(eval(a.first, b0.first, c.first, d.first),
                                  eval(a.second, b0.second, c.second, d.second));
            }
            for (std::size_t row = 1; row < poly.size(); ++row) {
                const double ax = poly[row - 1].first, az = poly[row - 1].second;
                const double bx = poly[row].first, bz = poly[row].second;
                const double sdx = bx - ax, sdz = bz - az;
                const double ratio = 1.0 / std::max(1e-6, sdx * sdx + sdz * sdz);
                const std::size_t seg_idx = road_segments_.size();
                road_segments_.push_back({ax, az, sdx, sdz, ratio, half_width, half_width_sq, surface, cliff_margin});
                index_road_segment(seg_idx, edge);
            }
        } else {
            for (std::size_t row = 1; row < nodes.size(); ++row) {
                const double ax = nodes[row - 1].first, az = nodes[row - 1].second;
                const double bx = nodes[row].first, bz = nodes[row].second;
                const double sdx = bx - ax, sdz = bz - az;
                const double ratio = 1.0 / std::max(1e-6, sdx * sdx + sdz * sdz);
                const std::size_t seg_idx = road_segments_.size();
                road_segments_.push_back({ax, az, sdx, sdz, ratio, half_width, half_width_sq, surface, cliff_margin});
                index_road_segment(seg_idx, edge);
            }
        }
    }

    auto read_rings = [&](std::vector<PolyRing>& out) {
        const std::uint32_t cnt = r.read<std::uint32_t>();
        out.reserve(cnt);
        for (std::uint32_t i = 0; i < cnt; ++i) {
            PolyRing pr;
            pr.x0 = r.read<double>();
            pr.x1 = r.read<double>();
            pr.z0 = r.read<double>();
            pr.z1 = r.read<double>();
            const std::uint32_t pc = r.read<std::uint32_t>();
            pr.pts.reserve(pc);
            for (std::uint32_t p = 0; p < pc; ++p) {
                const double px = r.read<double>();
                const double pz = r.read<double>();
                pr.pts.push_back({px, pz});
            }
            out.push_back(std::move(pr));
        }
    };

    // 4. Water boxes (HK)
    const std::uint32_t wb_count = r.read<std::uint32_t>();
    water_.reserve(wb_count);
    for (std::uint32_t i = 0; i < wb_count; ++i) {
        const double x0 = r.read<double>(), x1 = r.read<double>();
        const double z0 = r.read<double>(), z1 = r.read<double>();
        const double lv = r.read<double>();
        water_.push_back({x0, x1, z0, z1, lv});
    }

    // 5. Water polygons & islands (Yuehai)
    read_rings(water_polys_);
    read_rings(water_islands_);

    // 6. Grass polygons (Bloomsbury)
    read_rings(grass_polys_);

    // 7. Paved triangles (Yuehai plazas)
    const std::uint32_t pt_tri_count = r.read<std::uint32_t>();
    paved_tris_.reserve(pt_tri_count);
    for (std::uint32_t i = 0; i < pt_tri_count; ++i) {
        PavedTri tri;
        tri.ax = r.read<double>(); tri.az = r.read<double>();
        tri.bx = r.read<double>(); tri.bz = r.read<double>();
        tri.cx = r.read<double>(); tri.cz = r.read<double>();
        const std::size_t idx = paved_tris_.size();
        paved_tris_.push_back(tri);
        index_paved_tri(idx);
    }

    // 8. Cliff boxes (HK)
    const std::uint32_t cl_count = r.read<std::uint32_t>();
    cliffs_.reserve(cl_count);
    for (std::uint32_t i = 0; i < cl_count; ++i) {
        const double x0 = r.read<double>(), x1 = r.read<double>();
        const double z0 = r.read<double>(), z1 = r.read<double>();
        r.read<double>();
        cliffs_.push_back({x0, x1, z0, z1, 0.0});
    }

    // 9. HK Bridges
    const std::uint32_t br_count = r.read<std::uint32_t>();
    bridges_.reserve(br_count);
    for (std::uint32_t i = 0; i < br_count; ++i) {
        Bridge br;
        br.x = r.read<double>();
        br.z = r.read<double>();
        br.yaw = r.read<double>();
        br.c = std::cos(br.yaw);
        br.s = std::sin(br.yaw);
        br.half = r.read<double>();
        br.w = r.read<double>();
        br.run = r.read<double>();
        br.top = r.read<double>();
        br.feet[0] = r.read<double>();
        br.feet[1] = r.read<double>();
        bridges_.push_back(br);
    }

    // 10. Flyover deck segments (Yuehai)
    const std::uint32_t dk_count = r.read<std::uint32_t>();
    deck_segs_.reserve(dk_count);
    for (std::uint32_t i = 0; i < dk_count; ++i) {
        FlyoverDeckSeg seg;
        seg.ax = r.read<double>(); seg.az = r.read<double>();
        seg.bx = r.read<double>(); seg.bz = r.read<double>();
        seg.dx = seg.bx - seg.ax;
        seg.dz = seg.bz - seg.az;
        seg.ratio = r.read<double>();
        seg.half_width = r.read<double>();
        seg.y0 = r.read<double>(); seg.y1 = r.read<double>();
        seg.left_slope0 = r.read<double>(); seg.left_slope1 = r.read<double>();
        seg.right_slope0 = r.read<double>(); seg.right_slope1 = r.read<double>();
        seg.fx0 = r.read<double>(); seg.fz0 = r.read<double>();
        seg.fx1 = r.read<double>(); seg.fz1 = r.read<double>();
        seg.flags = r.read<std::uint8_t>();
        r.skip(7);
        const std::size_t idx = deck_segs_.size();
        deck_segs_.push_back(seg);
        index_deck_seg(idx);
    }
    if (is_cancelled(cancel_flag)) throw std::runtime_error("World load cancelled");

    // 11. Rectangular footprints
    const std::uint32_t fp_count = r.read<std::uint32_t>();
    footprints_.reserve(fp_count);
    for (std::uint32_t i = 0; i < fp_count; ++i) {
        Footprint fp;
        fp.x = r.read<double>();
        fp.z = r.read<double>();
        fp.w = r.read<double>();
        fp.depth = r.read<double>();
        fp.yaw = r.read<double>();
        fp.low = r.read<double>();
        fp.height = r.read<double>();
        fp.c = r.read<double>();
        fp.s = r.read<double>();
        fp.bridge_index = r.read<std::int32_t>();
        fp.round = (r.read<std::uint32_t>() & 1u) != 0;
        const std::size_t idx = footprints_.size();
        footprints_.push_back(fp);
        index_footprint(idx);
    }
    static_footprint_count_ = footprints_.size();

    // 12. Polygon building lots (Bloomsbury/Yuehai)
    const std::uint32_t lot_count = r.read<std::uint32_t>();
    poly_lots_.reserve(lot_count);
    for (std::uint32_t i = 0; i < lot_count; ++i) {
        if ((i & 511u) == 0u && is_cancelled(cancel_flag)) {
            throw std::runtime_error("World load cancelled");
        }
        PolyLot lot;
        lot.x = r.read<double>();
        lot.z = r.read<double>();
        lot.w = r.read<double>();
        lot.depth = r.read<double>();
        lot.low = r.read<double>();
        lot.roof = r.read<double>();
        const std::uint32_t rc = r.read<std::uint32_t>();
        lot.rings.reserve(rc);
        for (std::uint32_t k = 0; k < rc; ++k) {
            const std::uint32_t pc = r.read<std::uint32_t>();
            std::vector<Point2D> ring;
            ring.reserve(pc);
            for (std::uint32_t p = 0; p < pc; ++p) {
                const double px = r.read<double>();
                const double pz = r.read<double>();
                ring.push_back({px, pz});
            }
            lot.rings.push_back(std::move(ring));
        }
        const std::size_t idx = poly_lots_.size();
        poly_lots_.push_back(std::move(lot));
        index_poly_lot(idx);
    }

    // 13. Tree trunks
    const std::uint32_t tr_count = r.read<std::uint32_t>();
    trees_.reserve(tr_count);
    for (std::uint32_t i = 0; i < tr_count; ++i) {
        TreeTrunk tr;
        tr.x = r.read<double>();
        tr.z = r.read<double>();
        tr.r = r.read<double>();
        if (!std::isfinite(tr.x) || !std::isfinite(tr.z) || !std::isfinite(tr.r) ||
            std::abs(tr.x)>1e7 || std::abs(tr.z)>1e7 || tr.r<=0 || tr.r>10)
            throw std::runtime_error("Invalid tree position or extent in " + id_);
        const std::size_t idx = trees_.size();
        trees_.push_back(tr);
        index_tree(idx);
    }

    // 14. Puddles
    const std::uint32_t pd_count = r.read<std::uint32_t>();
    puddles_.reserve(pd_count);
    for (std::uint32_t i = 0; i < pd_count; ++i) {
        const double px = r.read<double>();
        const double pz = r.read<double>();
        const double r2 = r.read<double>();
        puddles_.push_back({px, pz, r2});
    }

    // 15. Optional underpass tunnels (FZWQ v2)
    if (version >= 2u) {
        const std::uint32_t tn_count = r.read<std::uint32_t>();
        tunnels_.reserve(tn_count);
        for (std::uint32_t i = 0; i < tn_count; ++i) {
            UnderpassTunnel t;
            t.ax = r.read<double>(); t.az = r.read<double>();
            t.bx = r.read<double>(); t.bz = r.read<double>();
            t.half = r.read<double>();
            t.apron = r.read<double>();
            t.ramp = r.read<double>();
            t.drop = r.read<double>();
            t.shoulder = r.read<double>();
            t.wall = r.read<double>();
            t.length = std::hypot(t.bx - t.ax, t.bz - t.az);
            if (!(t.length > 1e-6) || !(t.ramp > 1e-6)) {
                throw std::runtime_error("FZWQ invalid underpass tunnel: " + path);
            }
            t.dx = (t.bx - t.ax) / t.length;
            t.dz = (t.bz - t.az) / t.length;
            t.width = t.half + t.shoulder;
            t.from = t.apron + t.ramp;
            t.to = t.length - t.from;
            if (t.to <= t.from) {
                throw std::runtime_error("FZWQ underpass tunnel too short: " + path);
            }
            min_h = std::min(min_h, -t.drop);
            tunnels_.push_back(t);
        }
        below_boundary_ = min_h - kRoadY;
    }
}

std::size_t MapWorldQuery::add_obstacle_footprint(double x, double z, double width, double depth, double yaw, double top_y) {
    Footprint lot;
    lot.x = x;
    lot.z = z;
    lot.w = width;
    lot.depth = depth;
    lot.yaw = yaw;
    lot.low = -std::numeric_limits<double>::infinity();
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
    for (const auto& tn : tunnels_) {
        if (tn.contains(x, z)) return tn.grade(tn.station(x, z));
    }
    if (terrain_interp_ == 1u) {
        const double u = clamp((x - terrain_west_) / dx_, 0.0, static_cast<double>(columns_));
        const double v = clamp((z - terrain_north_) / dz_, 0.0, static_cast<double>(rows_));
        const int i = std::min(columns_ - 1, static_cast<int>(std::floor(u)));
        const int j = std::min(rows_ - 1, static_cast<int>(std::floor(v)));
        const double s = u - static_cast<double>(i);
        const double t = v - static_cast<double>(j);
        const int stride = columns_ + 1;
        const double a = heights_[static_cast<std::size_t>(j * stride + i)];
        const double c = heights_[static_cast<std::size_t>((j + 1) * stride + (i + 1))];
        return s < t
            ? a * (1.0 - t) + heights_[static_cast<std::size_t>((j + 1) * stride + i)] * (t - s) + c * s
            : a * (1.0 - s) + heights_[static_cast<std::size_t>(j * stride + (i + 1))] * (s - t) + c * t;
    }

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

std::optional<double> MapWorldQuery::sample_flyover_deck(double x, double z, const Vec3* forward) const {
    const auto it = deck_grid_.find(street_cell(x, z));
    if (it == deck_grid_.end()) return std::nullopt;
    double best = std::numeric_limits<double>::infinity();
    std::optional<double> height = std::nullopt;
    for (std::size_t idx : it->second) {
        const auto& seg = deck_segs_[idx];
        const double u = x - seg.ax;
        const double v = z - seg.az;
        const double raw = (u * seg.dx + v * seg.dz) * seg.ratio;
        const double t = clamp(raw, 0.0, 1.0);
        const double rx = u - t * seg.dx;
        const double rz = v - t * seg.dz;
        const double dist2 = rx * rx + rz * rz;
        if (dist2 >= best || dist2 > seg.half_width * seg.half_width) continue;
        const bool is_start = (seg.flags & kDeckFlagIsStart) != 0;
        const bool is_end = (seg.flags & kDeckFlagIsEnd) != 0;
        const bool fork_start = (seg.flags & kDeckFlagForkStart) != 0;
        const bool beyond = (is_start && u * seg.fx0 + v * seg.fz0 < -1e-8) ||
                            (is_end && (u - seg.dx) * seg.fx1 + (v - seg.dz) * seg.fz1 > 1e-8);
        if (beyond && is_start && fork_start) continue;
        best = dist2;
        const double projection = forward ? forward->x * seg.dx + forward->z * seg.dz : 0;
        if (beyond || (forward && projection * projection * seg.ratio < .5)) {
            height = std::nullopt;
        } else {
            const double lateral = (v * seg.dx - u * seg.dz) * std::sqrt(seg.ratio);
            const double slope = (lateral < 0.0)
                ? mix(seg.left_slope0, seg.left_slope1, t)
                : mix(seg.right_slope0, seg.right_slope1, t);
            height = mix(seg.y0, seg.y1, t) + lateral * slope;
        }
    }
    return height;
}

// FORZERO-6 campuses/layout.js and yuehai-bridge.js deckAligned.
// A route can cross a deck and also pass underneath it elsewhere.
std::optional<double> MapWorldQuery::course_deck_at(double x, double z, Vec3 forward) const {
    for (const auto& tn : tunnels_) {
        if (auto deck = tn.deck(x, z)) {
            const double along = forward.x * tn.dx + forward.z * tn.dz;
            const double across = forward.z * tn.dx - forward.x * tn.dz;
            return std::abs(along) < std::abs(across) ? deck : std::nullopt;
        }
    }
    if (std::abs(forward.x) > std::abs(forward.z)) {
        for (const auto& br : bridges_) {
            if (auto deck = br.deck_at(x, z)) return deck;
        }
    }
    return sample_flyover_deck(x, z, &forward);
}

std::optional<double> MapWorldQuery::flyover_at(double x, double z) {
    for (const auto& tn : tunnels_) {
        auto y = tn.deck(x, z);
        if (y.has_value()) return y;
    }
    for (const auto& br : bridges_) {
        auto y = br.deck_at(x, z);
        if (y.has_value()) return y;
    }
    if (!deck_grid_.empty()) {
        return sample_flyover_deck(x, z);
    }
    return std::nullopt;
}

bool MapWorldQuery::is_paved(double x, double z, double extra) const {
    const auto it = road_grid_.find(street_cell(x, z));
    if (it == road_grid_.end()) return false;
    for (std::size_t idx : it->second) {
        const auto& seg = road_segments_[idx];
        if (seg.surface != "paved") continue;
        const double dx = x - seg.x;
        const double dz = z - seg.z;
        const double t = clamp((dx * seg.dx + dz * seg.dz) * seg.ratio, 0.0, 1.0);
        const double rx = dx - seg.dx * t;
        const double rz = dz - seg.dz * t;
        const double w = seg.half_width + extra;
        if (rx * rx + rz * rz <= w * w) return true;
    }
    return false;
}

bool MapWorldQuery::on_plaza(double x, double z) const {
    const auto it = paved_tri_grid_.find(street_cell(x, z));
    if (it == paved_tri_grid_.end()) return false;
    for (std::size_t idx : it->second) {
        if (point_in_tri(x, z, paved_tris_[idx])) return true;
    }
    return false;
}

bool MapWorldQuery::submerged(double x, double z) const {
    bool in_lake = false;
    for (const auto& b : water_polys_) {
        if (x >= b.x0 && x <= b.x1 && z >= b.z0 && z <= b.z1 && in_outline(x, z, b.pts)) {
            in_lake = true;
            break;
        }
    }
    if (!in_lake) return false;
    for (const auto& isl : water_islands_) {
        if (x >= isl.x0 && x <= isl.x1 && z >= isl.z0 && z <= isl.z1 && in_outline(x, z, isl.pts)) {
            return false;
        }
    }
    return true;
}

bool MapWorldQuery::tree_blocks(double x, double z) const {
    const auto it = tree_grid_.find(street_cell(x, z));
    if (it == tree_grid_.end()) return false;
    for (std::size_t idx : it->second) {
        const auto& t = trees_[idx];
        const double dx = x - t.x;
        const double dz = z - t.z;
        if (dx*dx+dz*dz<t.r*t.r) return true;
    }
    return false;
}

bool MapWorldQuery::hits_trunk(const Vec3& from, const Vec3& to, double fx, double fz,
                               double rear, double front) const {
    if (trees_.empty()) return false;
    // Use a narrow longitudinal segment, not a wheelbase-sized circle that
    // would close gaps next to the rider. Allow steering out of an overlap.
    auto hits=[&](double x,double z,double radius) {
        auto distance2=[&](const Vec3& p) {
            const double dx=x-p.x, dz=z-p.z;
            const double t=std::clamp(dx*fx+dz*fz,rear,front);
            const double u=dx-t*fx, v=dz-t*fz;
            return u*u+v*v;
        };
        const double d=distance2(to);
        return d<radius*radius && d<distance2(from);
    };
    auto cell=[](double x){return int(std::floor(x/kRoadCell));};
    const int ax=cell(to.x+fx*rear), bx=cell(to.x+fx*front);
    const int az=cell(to.z+fz*rear), bz=cell(to.z+fz*front);
    for (int i=std::min(ax,bx); i<=std::max(ax,bx); ++i) {
        for (int j=std::min(az,bz); j<=std::max(az,bz); ++j) {
            const auto key=pack_cell(i,j);
            if (id_=="shunde2") {
                const auto it=footprint_grid_.find(key);
                if (it==footprint_grid_.end()) continue;
                for (auto idx:it->second) {
                    const auto& f=footprints_[idx];
                    if (f.round && to.y>=f.low && to.y<=f.height+.2 && hits(f.x,f.z,f.w*.5)) return true;
                }
            } else {
                const auto it=tree_grid_.find(key);
                if (it==tree_grid_.end()) continue;
                for (auto idx:it->second) {
                    const auto& t=trees_[idx];
                    if (hits(t.x,t.z,t.r)) return true;
                }
            }
        }
    }
    return false;
}

bool MapWorldQuery::is_camera_blocked(double x, double z, double margin, double y) const {
    return building_at(x, z, margin, y);
}

bool MapWorldQuery::is_tree_blocked(double x, double z, double margin) const {
    const auto it = tree_grid_.find(street_cell(x, z));
    if (it == tree_grid_.end()) return false;
    const double r_sq = margin * margin;
    for (std::size_t idx : it->second) {
        const auto& t = trees_[idx];
        const double dx = x - t.x;
        const double dz = z - t.z;
        if (dx * dx + dz * dz <= std::max(r_sq, t.r * t.r)) return true;
    }
    return false;
}

std::string MapWorldQuery::surface_kind_at(double x, double z, bool exploring, bool on_deck) {
    (void)exploring;
    if (on_deck) return "paved";
    if ((flags_ & kFlagDefaultPaved) != 0u) {
        if (!is_paved(x, z, 0.15)) {
            for (const auto& p : grass_polys_) {
                if (x >= p.x0 && x <= p.x1 && z >= p.z0 && z <= p.z1 && in_outline(x, z, p.pts)) {
                    return "grass";
                }
            }
        }
        return "paved";
    }
    if (terrain_interp_ == 1u) {
        if (is_paved(x, z, 0.15) || on_plaza(x, z)) return "paved";
        double closest = std::numeric_limits<double>::infinity();
        std::string surface = "grass";
        const auto it = road_grid_.find(street_cell(x, z));
        if (it != road_grid_.end()) {
            for (std::size_t idx : it->second) {
                const auto& seg = road_segments_[idx];
                if (seg.surface == "paved") continue;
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
        return surface;
    }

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
    (void)deck;
    if (id_ == "bloomsbury" && kind == "paved" && !is_paved(x, z, 0.0)) {
        return std::string("tiles");
    }
    return std::nullopt;
}

double MapWorldQuery::rider_grade(const Vec3& pos, double heading) {
    const double a = std::cos(heading) * 0.5;
    const double b = std::sin(heading) * 0.5;
    // FORZERO-6 providers choose the sampling span, independently of how
    // heights are stored. Both parks and Yuehai use a one-metre span.
    const auto deck = flyover_at(pos.x, pos.z);
    if (id_=="bloomsbury" || id_=="gdut" || id_=="whut" || id_=="zzu") {
        const double dx=a*2, dz=b*2;
        // campusGeometry.tolerance in src/data/campus-survey.js
        if (deck && pos.y>=*deck-.35)
            return (flyover_at(pos.x+dx,pos.z+dz).value_or(*deck) -
                    flyover_at(pos.x-dx,pos.z-dz).value_or(*deck))*.5;
        return (ride_elevation_inside(pos.x+dx,pos.z+dz) - ride_elevation_inside(pos.x-dx,pos.z-dz))*.5;
    }
    if (deck.has_value() && std::abs(*deck - pos.y) <= clearance_.deck_tolerance) {
        const double edge=id_=="yuehai"?pos.y:*deck;
        return flyover_at(pos.x + a, pos.z + b).value_or(edge) -
               flyover_at(pos.x - a, pos.z - b).value_or(edge);
    }
    return ride_elevation_inside(pos.x + a, pos.z + b) - ride_elevation_inside(pos.x - a, pos.z - b);
}

bool MapWorldQuery::water_hazard_at(double x, double z, std::optional<double> occupied_deck) {
    if (!water_polys_.empty()) {
        if (!submerged(x, z) || is_paved(x, z, 0.05) || on_plaza(x, z)) return false;
        if (occupied_deck.has_value() && *occupied_deck > ride_elevation_inside(x, z) + clearance_.access_height) {
            return false;
        }
        return true;
    }
    for (const auto& pond : water_) {
        if (contains(pond, x, z) && ride_elevation_inside(x, z) < pond.level &&
            (!occupied_deck.has_value() || *occupied_deck <= pond.level)) {
            return true;
        }
    }
    return false;
}

bool MapWorldQuery::cliff_hazard_at(double x, double z, double from_y, std::optional<double> occupied_deck) {
    if (!in_bounds(x, z)) return true;
    if (occupied_deck.has_value() && *occupied_deck > ride_elevation_inside(x, z) + clearance_.access_height) {
        return false;
    }
    // park2DropOff and parkMountainDropOff use the approach elevation.
    if (id_=="shunde2")
        return from_y-ride_elevation_inside(x,z)>=1.6 && surface_kind_at(x,z,true,false)=="grass";
    if (id_=="shunde") {
        if (std::max(from_y,ride_elevation_inside(x,z))<=2.4 || on_plaza(x,z) || is_paved(x,z,-.5)) return false;
        if (auto it=road_grid_.find(street_cell(x,z)); it!=road_grid_.end()) {
            for (auto index:it->second) {
                const auto& seg=road_segments_[index];
                if (!seg.cliff_margin) continue;
                const double dx=x-seg.x, dz=z-seg.z;
                const double u=clamp((dx*seg.dx+dz*seg.dz)*seg.ratio,0.,1.);
                if (std::hypot(dx-u*seg.dx,dz-u*seg.dz)<=seg.half_width+seg.cliff_margin) return false;
            }
        }
        return true;
    }
    for (const auto& region : cliffs_) {
        if (contains(region, x, z)) return true;
    }
    return false;
}

bool MapWorldQuery::building_at(double x, double z, double margin, double y) const {
    auto test_fp = [&](const Footprint& lot) -> bool {
        if (lot.round) {
            const double dx=x-lot.x, dz=z-lot.z, radius=lot.w*.5+margin;
            return y>=lot.low && y<=lot.height+.2 && dx*dx+dz*dz<radius*radius;
        }
        if (y < lot.low || lot.height + 0.2 < y ||
            !close_to_block(x, z, lot.x, lot.z, lot.w, lot.depth, lot.yaw, lot.c, lot.s, margin)) {
            return false;
        }
        if (lot.bridge_index >= 0) {
            const auto deck = bridges_[static_cast<std::size_t>(lot.bridge_index)].deck_at(x, z);
            if (deck.has_value() && y >= *deck - clearance_.deck_tolerance) return false;
        }
        return true;
    };

    auto test_poly_lot = [&](const PolyLot& lot) -> bool {
        if (y < lot.low || lot.roof + 0.2 < y ||
            !close_to_block(x, z, lot.x, lot.z, lot.w, lot.depth, 0.0, 1.0, 0.0, margin)) {
            return false;
        }
        for (const auto& ring : lot.rings) {
            if (near_ring_edge(x, z, margin, ring)) return true;
        }
        if (!lot.rings.empty() && in_outline(x, z, lot.rings[0])) {
            bool in_hole = false;
            for (std::size_t k = 1; k < lot.rings.size(); ++k) {
                if (in_outline(x, z, lot.rings[k])) {
                    in_hole = true;
                    break;
                }
            }
            if (!in_hole) return true;
        }
        return false;
    };

    const bool use_grid = (terrain_interp_ == 0u) ? (margin <= map_collider_margin_) : (margin <= 3.0);
    if (use_grid) {
        const auto cell = street_cell(x, z);
        if (const auto it = footprint_grid_.find(cell); it != footprint_grid_.end()) {
            for (std::size_t idx : it->second) {
                if (test_fp(footprints_[idx])) return true;
            }
        }
        if (const auto it = poly_lot_grid_.find(cell); it != poly_lot_grid_.end()) {
            for (std::size_t idx : it->second) {
                if (test_poly_lot(poly_lots_[idx])) return true;
            }
        }
        return false;
    }

    for (const auto& lot : footprints_) {
        if (test_fp(lot)) return true;
    }
    for (const auto& lot : poly_lots_) {
        if (test_poly_lot(lot)) return true;
    }
    return false;
}

bool MapWorldQuery::safe_to_ride(double x, double z, bool exploring, bool skip_hazard) {
    (void)exploring;
    if (!in_bounds(x, z)) return false;
    for (const auto& tn : tunnels_) {
        if (!tn.deck(x, z).has_value() && tn.contains(x, z, 0.5) && std::abs(tn.offset(x, z)) > tn.width - 0.36) {
            return false;
        }
    }
    if (building_at(x, z, map_collider_margin_, ride_elevation_inside(x, z))) return false;
    // Qiai Lake already carries individual trunk footprints with height.
    if (id_!="shunde2" && !trees_.empty() && tree_blocks(x, z)) return false;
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
