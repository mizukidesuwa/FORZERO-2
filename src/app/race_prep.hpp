#pragma once
#include "core/read_only_file.hpp"
#include "world/map_library.hpp"
#include "app/route_editor.hpp"
#include "race/official_courses.hpp"
#include "race/exploration.hpp"
#include "race/player_profile.hpp"
#include "race/route_store.hpp"
#include <filesystem>
#include <map>
#include <memory>
#include <optional>

namespace forzero {

struct RacePrep {
    WorkshopCache workshops;
    // Alias the validated graph already held by workshops. Browsing nearby
    // roads must not instantiate the editor or load another copy of the map.
    std::shared_ptr<const WorkshopNetwork> exploration_network;
    Exploration exploration;
    std::optional<RouteEditor> editor;
    // Only keep junction ids between map visits, never a second road
    // network. The same campus with a new revision has a different graph.
    using DraftKey=std::pair<std::string,std::string>;
    DraftKey draft_key;
    std::map<DraftKey,std::vector<std::string>> parked_drafts;
    std::vector<std::string> opened_copy;
    bool has_draft() const {
        return (editor && !editor->waypoints.empty()) || parked_drafts.contains(draft_key);
    }
    bool dirty_draft() const {
        return editor && !editor->waypoints.empty() && editor->waypoints!=opened_copy;
    }
    bool would_replace(const CustomRoute& route) const {
        if(dirty_draft()) return editor->waypoints!=route.waypoints;
        const auto i=parked_drafts.find(draft_key);
        return i!=parked_drafts.end() && i->second!=route.waypoints;
    }
    void take_drafts(RacePrep& old) {
        parked_drafts=std::move(old.parked_drafts);
        if(old.dirty_draft()) parked_drafts[old.draft_key]=std::move(old.editor->waypoints);
    }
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
                        const RouteStore& store, BudgetClass budget, const std::string& weather,
                        VehicleId vehicle, int traffic_density = 0) {
        for(auto& e:entries)
            if (e.builtin && !e.route.official && e.route.preview.empty()) guide_starter(e.route);
        if (reverse || laps>1) {
            for (auto& e: entries) if (e.route.id==selected_id && can_reverse(e.route)) {
                try {
                    e.route=variant(world,e.route,reverse,laps);
                    store.refresh_best(e,budget,weather,vehicle,traffic_density);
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
            store.refresh_best(item,budget,weather,vehicle,traffic_density);
        }
    }
    void append_courses(std::vector<RouteLibraryEntry>& entries, MapWorldQuery& world,
                        const TimeTrialSession& trial, BudgetClass budget, const std::string& weather) {
        append_courses(entries, world, RouteStore(trial.save_root()), budget, weather,
                       trial.active_vehicle(), trial.traffic_density());
    }
    void set_map(MapWorldQuery &world, WorkshopCache previous = {}) {
        *this = {};
        draft_key={world.campus(),world.map_revision()};
        workshops=std::move(previous);
        if(auto map=installed_map(world.campus(),world.map_revision())) {
            courses=map->courses;
            exploration.prepare(world,nullptr,courses);
            return;
        }
        network_file = std::filesystem::path("assets/maps") / world.campus() / "workshop.json";
        available = std::filesystem::is_regular_file(network_file);
        const auto file=network_file.parent_path()/"official.json";
        if (std::filesystem::is_regular_file(file)) courses=load_official_courses(world,file.string());
        const auto designed=file.parent_path()/"designed.json";
        if (std::filesystem::is_regular_file(designed)) {
            auto extra=load_designed_courses(world,designed.string());
            courses.insert(courses.begin(),std::make_move_iterator(extra.begin()),std::make_move_iterator(extra.end()));
        }
        if (!available) exploration.prepare(world,nullptr,courses);
        else try {
            ReadOnlyFile input;
            if (!input.open(network_file)) throw std::runtime_error("Missing workshop data");
            const std::string_view source(reinterpret_cast<const char*>(input.data()),input.size());
            exploration_network=workshops.load(source);
            if (exploration_network)
                exploration.prepare(world,exploration_network.get(),courses);
            else exploration.disable(segments::Status::Unsupported);
        } catch (const std::exception&) {
            exploration.disable(segments::Status::Invalid);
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
            opened_copy=source->waypoints;
            parked_drafts.erase(draft_key);
            editor->command(RouteEditor::Fit, w, h);
        } else if(auto i=parked_drafts.find(draft_key); i!=parked_drafts.end()) {
            if(!editor->restore(i->second)) throw std::runtime_error("Draft junction not found");
            parked_drafts.erase(i);
            editor->command(RouteEditor::Fit, w, h);
        }
        editing = true;
    }
    // A modified route gets a fresh record key. No old personal best is overwritten.
    void save_draft(const RouteStore &store, MapWorldQuery &world, const std::vector<RouteLibraryEntry> &library) {
        const auto saved = store.save_workshop_draft(editor->route, world, library);
        if (!saved)
            throw std::runtime_error("Cannot create route");
        select(*saved);
        opened_copy.clear();
        editing = false;
    }
    void save_draft(TimeTrialSession &trial, MapWorldQuery &world, const std::vector<RouteLibraryEntry> &library) {
        save_draft(RouteStore(trial.save_root()), world, library);
    }
    void erase() {
        if (input.empty())
            return;
        auto i = input.size() - 1;
        while (i && (input[i] & 192) == 128)
            --i;
        input.resize(i);
    }
    bool rename(const RouteStore &store, CustomRoute &route) {
        while (!input.empty() && input.back() == ' ')
            input.pop_back();
        if (!store.rename_route(route, input))
            return false;
        renaming = false;
        return true;
    }
    bool rename(const TimeTrialSession &trial, CustomRoute &route) {
        return rename(RouteStore(trial.save_root()), route);
    }
};

} // namespace forzero
