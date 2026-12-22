#pragma once
#include "app/route_editor.hpp"
#include "race/official_courses.hpp"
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

    std::vector<OfficialCourse> courses;
    bool reverse = false;
    int laps = 1;
    const OfficialCourse* official(const CustomRoute& route) const {
        if (route.official)
            for (const auto& c : courses) if (c.route.id == route.id) return &c;
        return nullptr;
    }
    void select(const CustomRoute& route) {
        selected_id=route.id;
        reverse=route.reversed;
        laps=route.laps;
    }
    bool can_reverse(const CustomRoute& r) const {
        if (auto c=official(r)) return c->supports_reverse;
        return available && !r.waypoints.empty() && !r.route_code.empty();
    }
    bool can_repeat(const CustomRoute& r) const {
        if (auto c=official(r)) return c->loop;
        if (!can_reverse(r) || r.gates.size()<2) return false;
        const auto& a=r.gates.front().pos;
        const auto& b=r.gates.back().pos;
        return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<=.6;
    }
    // Rebuild from canonical waypoints, never from the downsampled chart or a previous lap.
    CustomRoute variant(MapWorldQuery& world, const CustomRoute& route, bool backwards, int count) {
        if (auto c=official(route)) {
            auto chosen=find_official_course(courses,c->base_id,backwards,count);
            if (!chosen) throw std::runtime_error("Unsupported official variant");
            return chosen->route;
        }
        if (!can_reverse(route)) throw std::runtime_error("No network route");
        if (!editor) load_editor(world,route.start_pos);
        const auto layout=editor->network.build(route.waypoints);
        if (layout.status!=WorkshopRoute::Status::Ready || layout.code!=route.route_code)
            throw std::runtime_error("Saved route no longer matches the network");
        return layout.make_trial(world,route.id,route.name,backwards,count);
    }
    // Starters follow the opening stretch of a local course, but carry only
    // timing gates. Reuse its sampled bends for guidance without moving gates.
    void guide_starter(CustomRoute& starter) const {
        if (!starter.preview.empty() || starter.gates.size()<2) return;
        for (const auto& course:courses) {
            const auto& points=course.route.preview;
            if (course.reverse || course.laps!=1 || points.size()<2) continue;
            const auto distance=[](Vec3 a,Vec3 b){return std::hypot(a.x-b.x,a.z-b.z);};
            if (distance(points.front(),starter.gates.front().pos)>.05) continue;
            size_t index=0;
            bool match=true;
            for (size_t i=1;i<starter.gates.size();++i) {
                const auto& gate=starter.gates[i];
                while (index+1<points.size() && distance(points[index],gate.pos)>gate.half_width) ++index;
                if (distance(points[index],gate.pos)>gate.half_width) { match=false;break; }
                while (index+1<points.size() && distance(points[index+1],gate.pos)<distance(points[index],gate.pos)) ++index;
            }
            if (!match || index<1) continue;
            starter.preview.assign(points.begin(),points.begin()+index+1);
            starter.preview.back()=starter.gates.back().pos;
            return;
        }
    }
    void append_courses(std::vector<RouteLibraryEntry>& entries, MapWorldQuery& world,
                        const TimeTrialSession& trial, BudgetClass budget, const std::string& weather) {
        for(auto& e:entries)
            if (e.builtin && !e.route.official && e.route.preview.empty()) guide_starter(e.route);
        if (reverse || laps>1) {
            for (auto& e: entries) if (e.route.id==selected_id && can_reverse(e.route)) {
                try {
                    e.route=variant(world,e.route,reverse,laps);
                    trial.refresh_best(e,budget,weather);
                } catch (const std::exception&) {
                    select(e.route);
                }
            }
        }
        const auto chosen=std::find_if(courses.begin(),courses.end(),[&](const auto& c){return c.route.id==selected_id;});
        for (const auto& base:courses) {
            if (base.reverse || base.laps!=1) continue;
            auto& item=entries.emplace_back();
            item.builtin=true;
            item.route=chosen!=courses.end() && chosen->base_id==base.base_id ? chosen->route : base.route;
            trial.refresh_best(item,budget,weather);
        }
    }
    void set_map(MapWorldQuery &world) {
        *this = {};
        network_file = std::filesystem::path("assets/maps") / world.campus() / "workshop.json";
        available = std::filesystem::is_regular_file(network_file);
        const auto file=network_file.parent_path()/"official.json";
        if (std::filesystem::is_regular_file(file)) courses=load_official_courses(world,file.string());
        const auto designed=file.parent_path()/"designed.json";
        if (std::filesystem::is_regular_file(designed)) {
            auto extra=load_designed_courses(world,designed.string());
            courses.insert(courses.begin(),std::make_move_iterator(extra.begin()),std::make_move_iterator(extra.end()));
        }
    }
    void load_editor(const MapWorldQuery &world, Vec3 position) {
        if (!editor) {
            auto data = parse_json_file(network_file.string());
            if (data.at("campus").as_string() != world.campus() ||
                data.at("mapRevision").as_string() != world.map_revision())
                throw std::runtime_error("Workshop revision mismatch");
            editor.emplace(data, position);
        }
    }
    void open_editor(const MapWorldQuery &world, Vec3 position, const CustomRoute *source, int w, int h) {
        load_editor(world,position);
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
                select(entry.route);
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
        select(route);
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
        const auto path = trial.route_path_for(route);
        const auto temp = path + ".tmp";
        // A rename must not replace the saved forward layout with an active race variant.
        auto base = load_route_json(path);
        if (!base) return false;
        base->name=input;
        if (!save_route_json(*base, temp))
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
