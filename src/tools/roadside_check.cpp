#include "render/map_extras.hpp"
#include "world/roadside.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace forzero;

struct ExpectedMap {
    const char* id;
    const char* revision;
    std::size_t sites, faces, layers;
};

constexpr ExpectedMap maps[] = {
    {"shunde", "2.6.6", 10, 18, 9},
    {"shunde2", "2.6.6fork-b7", 10, 11, 8},
    {"gdut", "gdut-1", 12, 13, 12},
    {"zzu", "zzu-1", 14, 13, 12},
    {"whut", "whut-1", 12, 97, 76},
    {"yuehai", "yuehai-p6", 23, 148, 131},
    {"bloomsbury", "bloomsbury-p6", 12, 1006, 42},
    {"tai-tam-tuk", "5", 8, 0, 0},
};

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void check_group(const SignGroupData& group) {
    const std::size_t stride = group.is_mask ? 1 : 4;
    const std::size_t bytes = stride * group.width * group.height;
    require(bytes && group.pixels.size() == bytes * group.layer_count, "invalid texture dimensions");
    require(group.vertices.size() % 60 == 0 && group.indices.size() == group.vertices.size() / 10,
            "incomplete sign quads");
    require(std::all_of(group.vertices.begin(), group.vertices.end(), [](float f){ return std::isfinite(f); }),
            "non-finite vertex attributes");
    std::vector<bool> used(group.layer_count);
    constexpr unsigned winding[] = {0, 1, 2, 0, 2, 3};
    for (std::size_t face = 0; face < group.indices.size() / 6; ++face) {
        for (unsigned i = 0; i < 6; ++i) {
            require(group.indices[face * 6 + i] == 4 * face + winding[i], "wrong triangle indices");
        }
        const auto* quad = group.vertices.data() + face * 60;
        const float layer = quad[14];
        require(layer >= 0 && layer < group.layer_count && layer == std::floor(layer), "invalid layer");
        used[static_cast<std::size_t>(layer)] = true;
        for (unsigned i = 0; i < 4; ++i) {
            const auto* v = quad + i * 15;
            require(v[14] == layer && (v[11] >= 0) == group.is_mask, "mismatched layer or palette");
            require(v[9] == (i == 1 || i == 2) && v[10] == (i < 2), "incorrect UV orientation");
        }
    }
    for (std::size_t layer = 0; layer < used.size(); ++layer) {
        require(used[layer], "unreferenced texture layer");
        const auto* start = group.pixels.data() + bytes * layer;
        require(!std::equal(start, start + bytes - stride, start + stride), "blank texture layer");
    }
}

void check_map(const ExpectedMap& map, const std::filesystem::path& root) {
    const auto sites = roadside_landmarks(map.id, map.revision);
    require(sites.size() == map.sites && roadside_landmarks(map.id).data() == sites.data(), "missing sites");
    require(roadside_landmarks(map.id, "unknown").empty(), "wrong map revision accepted");
    for (const auto& site : sites) {
        require(!site.id.empty() && !site.name.empty() && !site.district.empty() && std::isfinite(site.y),
                "incomplete site");
        require(nearest_roadside_landmark(sites, site.x, site.z) == &site, "wrong site at entrance");
    }

    const auto path = root / map.id / "signs.fzsg";
    require(std::filesystem::file_size(path) >= 16, "missing sign data");
    const auto pack = load_sign_pack(path.string());
    std::size_t faces = 0, layers = 0;
    for (const auto& group : pack.groups) {
        check_group(group);
        faces += group.indices.size() / 6;
        layers += group.layer_count;
    }
    require(faces == map.faces && layers == map.layers, "wrong face or layer count");

    if (std::string_view(map.id) == "shunde2") {
        // Maple Landing Quarter, first junction. Check registration and ink / paper order.
        const auto& g = pack.groups.front();
        const float* v = g.vertices.data();
        require(g.width == 1050 && g.height == 205 && g.is_mask && v[14] == 0, "wrong junction texture");
        require(std::abs(v[0] + 93.2088) < .0001 && std::abs(v[1] - 2.815) < .0001 &&
                std::abs(v[2] - 86.746) < .0001 && v[5] < -.99, "junction sign moved");
        require(v[6] == 1 && std::abs(v[11] - 23.0 / 255) < 1e-6, "junction sign palette changed");
    }
    std::cout << map.id << " sites=" << sites.size() << " faces=" << faces << " layers=" << layers << '\n';
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = argc == 2 ? argv[1] : "assets/maps";
    try {
        for (const auto& map : maps) check_map(map, root);
        const auto plaza = forzero::roadside_landmarks("shunde").first(1);
        require(plaza.front().id == "gate-plaza" && plaza.front().x == 0 && plaza.front().z == 0,
                "missing arch plaza");
        require(!forzero::nearest_roadside_landmark(plaza, 42, 0) &&
                forzero::nearest_roadside_landmark(plaza, 41.99, 0), "incorrect proximity boundary");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Roadside check failed: " << e.what() << '\n';
        return 1;
    }
}
