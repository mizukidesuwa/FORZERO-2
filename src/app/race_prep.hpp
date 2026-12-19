#pragma once
#include "app/route_editor.hpp"
#include "race/time_trial.hpp"
#include "race/player_profile.hpp"
#include <chrono>
#include <filesystem>
#include <optional>

namespace forzero {

struct RacePrep {
    std::optional<RouteEditor> editor;
    bool editing = false, from_routes = false, deleting = false, renaming = false;
    int split_page = 0;
    std::string input, selected_id;
    std::filesystem::path network_file;
    bool available = false;
    std::string diagram_id;
    std::vector<MapWorldQuery::RoadLine> roads;
    const auto &preview_roads(const MapWorldQuery &world, const CustomRoute &route) {
        if (diagram_id != route.id) {
            diagram_id = route.id;
            auto lo = route.start_pos, hi = lo;
            const auto include = [&](Vec3 p) {
                lo.x = std::min(lo.x, p.x);
                lo.z = std::min(lo.z, p.z);
                hi.x = std::max(hi.x, p.x);
                hi.z = std::max(hi.z, p.z);
            };
            for (const auto &gate : route.gates)
                include(gate.pos);
            for (auto p : route.preview)
                include(p);
            const double radius = std::min(3000., std::max(hi.x - lo.x, hi.z - lo.z) * 1.5 + 60);
            roads = world.nearby_roads((lo.x + hi.x) / 2, (lo.z + hi.z) / 2, radius);
        }
        return roads;
    }

    void set_map(const MapWorldQuery &world) {
        *this = {};
        network_file = std::filesystem::path("assets/maps") / world.campus() / "workshop.json";
        available = std::filesystem::is_regular_file(network_file);
    }
    void open_editor(const MapWorldQuery &world, Vec3 position, const CustomRoute *source, int w, int h) {
        if (!editor) {
            auto data = parse_json_file(network_file.string());
            if (data.at("campus").as_string() != world.campus() ||
                data.at("mapRevision").as_string() != world.map_revision())
                throw std::runtime_error("Workshop revision mismatch");
            editor.emplace(data, position);
        }
        editor->resume(position);
        if (source) {
            if (source->waypoints.empty() || !editor->restore(source->waypoints))
                throw std::runtime_error("Missing junction on saved route");
            editor->command(RouteEditor::Fit, w, h);
        }
        editing = true;
    }
    // A modified route gets a fresh record key. No old personal best is overwritten.
    void save_draft(TimeTrialSession &trial, MapWorldQuery &world, const std::vector<RouteLibraryEntry> &library) {
        const auto &draft = editor->route;
        for (const auto &entry : library) {
            if (!draft.code.empty() && entry.route.route_code == draft.code) {
                selected_id = entry.route.id;
                editing = false;
                return;
            }
        }
        auto stamp =
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch())
                .count();
        const auto id = "network-" + std::to_string(stamp);
        const auto base = std::string(draft.loop ? "自绘环线 " : "自绘路线 ");
        int number = 1;
        while (std::any_of(library.begin(), library.end(),
                           [&](const auto &row) { return row.route.name == base + std::to_string(number); }))
            ++number;
        const auto title = base + std::to_string(number);
        auto route = draft.make_trial(world, id, title);
        const auto path = trial.route_path_for(route);
        if (std::filesystem::exists(path) || !save_route_json(route, path))
            throw std::runtime_error("Cannot create route");
        selected_id = route.id;
        editing = false;
    }
    void erase() {
        if (input.empty())
            return;
        auto i = input.size() - 1;
        while (i && (input[i] & 192) == 128)
            --i;
        input.resize(i);
    }
    bool rename(const TimeTrialSession &trial, CustomRoute &route) {
        while (!input.empty() && input.back() == ' ')
            input.pop_back();
        if (input.empty())
            return false;
        auto updated = route;
        updated.name = input;
        const auto path = trial.route_path_for(route);
        const auto temp = path + ".tmp";
        if (!save_route_json(updated, temp))
            return false;
        std::error_code error;
        std::filesystem::rename(temp, path, error);
        if (error)
            return false;
        route.name = input;
        renaming = false;
        return true;
    }
};

} // namespace forzero
