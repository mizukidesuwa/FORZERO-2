#pragma once
#include "world/map_library.hpp"
#include "app/bike_mesh.hpp"
#include "render/mesh_pack.hpp"
#include "render/garage_parts.hpp"
#include "race/time_trial.hpp"
#include "race/tuning_io.hpp"
#include "sim/bike_style.hpp"
#include <filesystem>
#include <map>
#include <set>
#include <utility>

namespace forzero {
struct PaintAwards {
    int gold=0, author=0;
    bool allowed(std::string_view id) const {
        if (id=="obsidian") return author>=1;
        return id!="amethyst" || author>=1 || gold>=6;
    }
    // Rebuild the tally from current files so deletion or a save switch can
    // revoke a medal. Keep only the verdict, never the ghost sample arrays.
    void refresh(const std::string& root) {
        namespace fs=std::filesystem;
        gold=author=0;
        std::set<std::string> golds,authors;
        auto previous=std::exchange(cache,{});
        const auto dir=fs::path(root)/"records";
        std::error_code ec;
        std::map<std::string,Table> tables;
        auto table_for=[&](const Medal& medal)->Table& {
            const auto key=medal.campus+(medal.designed() ? "/designed.json" : "/official.json");
            auto it=tables.find(key);
            if (it!=tables.end()) return it->second;
            fs::directory_entry entry("assets/maps/"+key);
            return tables.emplace(key,Table{stamp(entry),entry.path(),{}}).first->second;
        };
        for (fs::directory_iterator it(dir,ec),end; !ec && it!=end; it.increment(ec)) {
            try {
                const auto& path=it->path();
                if (path.extension()!=".json") continue;
                const auto name=path.filename().string();
                if (name.find("_official-")==std::string::npos && name.find("_designed-")==std::string::npos) continue;
                const auto current=stamp(*it);
                const auto old=previous.find(path);
                Medal medal{};
                if (old!=previous.end() && old->second.file==current &&
                    (old->second.campus.empty() || old->second.targets==table_for(old->second).stamp)) {
                    medal=std::move(old->second);
                } else {
                    const auto saved=load_record_json(path.string());
                    if (!saved) continue; // Retry unreadable or incomplete files next time.
                    medal.file=current;
                    if(auto map=installed_map(saved->campus,saved->map_revision)) {
                        for(auto& c:map->courses) if(c.route.id==saved->route_id && c.awards_medals() &&
                           eligible(*saved) && saved->can_replay(c.route,saved->vehicle)) {
                            const auto& t=c.targets(saved->vehicle);
                            auto id=map->desc.id+":"+c.base_id;
                            if(t.eligible && saved->time_ms<=t.gold_ms) golds.insert(id);
                            if(t.eligible && saved->time_ms<=t.author_ms) authors.insert(id);
                        }
                        continue;
                    }
                    if (eligible(*saved)) {
                        medal.campus=saved->campus;
                        medal.route=saved->route_id;
                        tally(*saved,table_for(medal),medal);
                    }
                }
                if (medal.gold) golds.insert(medal.route);
                if (medal.author) authors.insert(medal.route);
                cache.emplace(path,std::move(medal));
            } catch (const std::exception&) { continue; }
        }
        gold=int(golds.size()); author=int(authors.size());
    }
private:
    struct Stamp {
        std::uintmax_t size;
        std::filesystem::file_time_type modified;
        bool operator==(const Stamp&) const = default;
    };
    static Stamp stamp(const std::filesystem::directory_entry& file) {
        return {file.file_size(),file.last_write_time()};
    }
    struct Table {
        Stamp stamp;
        std::filesystem::path path;
        JsonValue data;
    };
    struct Medal {
        Stamp file, targets;
        std::string campus,route;
        bool gold=false,author=false;
        bool designed() const { return route.starts_with("designed-"); }
    };
    static bool eligible(const RunRecord& r) {
        return r.time_ms>4000 && std::isfinite(r.time_ms) && !r.campus.empty() &&
               r.campus.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")==std::string::npos &&
               !build_cost(r.vehicle,r.parts,parse_budget_class(r.budget_class),r.tuning).illegal;
    }
    static void tally(const RunRecord& r,Table& table,Medal& medal) {
        if (table.data.is_null()) table.data=parse_json_file(table.path.string());
        medal.targets=table.stamp;
        // Legacy bests can omit the revision. Keep existing official awards intact.
        if (medal.designed() && (table.data.at("version").as_number()!=1 ||
            table.data.at("campus").as_string()!=r.campus ||
            (!r.map_revision.empty() && table.data.at("mapRevision").as_string()!=r.map_revision))) return;
        const auto prefix=(medal.designed() ? "designed-" : "official-")+r.campus+"-";
        for (const auto& base:table.data.at("courses").as_array()) {
            if (r.route_id!=prefix+base.at("id").as_string()+"-forward-1") continue;
            for (const auto& v:base.at("variants").as_array()) {
                if (v.at("laps").as_int()!=1 || v.at("direction").as_string()!="forward") continue;
                const auto& t=v.at(vehicle_id_name(r.vehicle));
                if (r.time_ms<=t.at("gold").as_number()) medal.gold=true;
                if (r.time_ms<=t.at("author").as_number()) medal.author=true;
            }
        }
    }
    std::map<std::filesystem::path,Medal> cache;
};

struct StylePack {
    MeshPack model;
    GarageParts source;
    JsonValue index;
    Vec3 grip{};
    std::string finish, key;
    std::optional<BikeAssembly> assembly;
    BikeStyle assembled_look{};
    bool select(const BikeStyle& look,const BikeParts& base,const std::string& paint,
                const std::string& rear_tyre={},const BikeAssembly* kit=nullptr) {
        const auto id=find_bike_paint(paint).id;
        if (kit && assembly && finish==id && look==assembled_look && *kit==*assembly) return false;
        const auto m=kit?resolve_assembly(*kit):AssemblyResult{};
        const auto& parts=kit?m.parts:base;
        const auto& rear=kit?m.rear_tyre:rear_tyre;
        auto value=[&](int i){
            if (look[i]<0 || look[i]>=styles[i].count) throw std::runtime_error("Invalid bicycle style");
            return std::string(styles[i].values[look[i]]);
        };
        auto category=value(0);
        auto frame=category+":"+value(3)+":"+value(4)+":"+
            (parts.frame=="agile" || parts.frame=="aero" ? parts.frame:"stock");
        auto wheels=category+":"+value(1)+":"+value(2)+":"+
            (parts.tyres=="race" || parts.tyres=="traction" ? parts.tyres:"stock");
        auto rear_wheels=rear.empty()?wheels:category+":"+value(1)+":"+value(2)+":"+
            (rear=="race" || rear=="traction"?rear:"stock");
        const auto signature=id+":"+frame+":"+wheels+":"+rear_wheels;
        if (!kit && !assembly && key==signature) return false;
        if (finish!=id) {
            auto path="assets/garage/"+id;
            auto data=parse_json_file(path+".json");
            source.select(id,data.at("crc").as_number());
            index=std::move(data);
            finish=id;
        }
        auto& entries=index.at("index");
        const auto& body=entries.at(frame).as_array();
        auto& p=index.at("grip").at(category).as_array();
        grip={p.at(0).as_number(),p.at(1).as_number(),p.at(2).as_number()};
        auto add=[&](const char* name,const JsonValue& v)->SubmeshData& {
            auto& mesh=model.submeshes.emplace_back(source.part(v.as_int()));
            mesh.name=name;
            return mesh;
        };
        model.submeshes.clear();
        if (!kit || m.frame) {
            add("bike_frame",body.at(0)); add("bike_steering",body.at(1));
            add("bike_fork_lower",body.at(2));
            if (kit) bike_mesh::strip_frame(model.submeshes.front(),model.submeshes.back(),m);
        }
        if (kit) {
            if (m.front_wheel || !m.front_brake.empty())
                bike_mesh::wheel(add(m.front_wheel?"bike_front_wheel":"bike_front_rotor",entries.at(wheels)),
                                 m.front_wheel,m.front_brake,false);
            if (m.rear_wheel || !m.rear_brake.empty())
                bike_mesh::wheel(add(m.rear_wheel?"bike_rear_wheel":"bike_rear_rotor",entries.at(rear_wheels)),
                                 m.rear_wheel,m.rear_brake,!m.cogs.empty());
            bike_mesh::drive(model,m);
            assembly=*kit;
            assembled_look=look;
        } else {
            add("bike_wheel",entries.at(wheels));
            if (rear_wheels!=wheels) add("bike_rear_wheel",entries.at(rear_wheels));
            assembly.reset();
        }
        key=signature;
        return true;
    }
};
} // namespace forzero
