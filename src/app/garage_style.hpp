#pragma once
#include "render/mesh_pack.hpp"
#include "race/time_trial.hpp"
#include "sim/bike_style.hpp"
#include <filesystem>
#include <set>

namespace forzero {
struct PaintAwards {
    int gold=0, author=0;
    bool allowed(std::string_view id) const {
        if (id=="obsidian") return author>=1;
        return id!="amethyst" || author>=1 || gold>=6;
    }
    // Read each recorded event once regardless of vehicle, budget or traffic density.
    void refresh(const std::string& root) {
        gold=author=0;
        std::set<std::string> golds,authors;
        const auto dir=std::filesystem::path(root)/"records";
        std::error_code ec;
        if (!std::filesystem::is_directory(dir,ec)) return;
        std::string campus;
        JsonValue table;
        for (const auto& file:std::filesystem::directory_iterator(dir,ec)) {
            if (file.path().extension()!=".json" || file.path().filename().string().find("_official-")==std::string::npos) continue;
            try {
                const auto saved=load_record_json(file.path().string());
                if (!saved || saved->time_ms<=4000 || !std::isfinite(saved->time_ms) ||
                    saved->campus.empty() || saved->campus.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos ||
                    summarize_budget(saved->vehicle,saved->parts,parse_budget_class(saved->budget_class)).illegal) continue;
                const auto& r=*saved;
                if (r.campus!=campus) {
                    table=parse_json_file("assets/maps/"+r.campus+"/official.json");
                    campus=r.campus;
                }
                for (auto& base:table.at("courses").as_array()) {
                    if (r.route_id!="official-"+campus+"-"+base.at("id").as_string()+"-forward-1") continue;
                    for (auto& v:base.at("variants").as_array()) {
                        if (v.at("laps").as_int()!=1 || v.at("direction").as_string()!="forward") continue;
                        auto& t=v.at(vehicle_id_name(r.vehicle));
                        if (r.time_ms<=t.at("gold").as_number()) golds.insert(r.route_id);
                        if (r.time_ms<=t.at("author").as_number()) authors.insert(r.route_id);
                    }
                }
            } catch (const std::exception&) { continue; }
        }
        gold=int(golds.size()); author=int(authors.size());
    }
};

struct StylePack {
    MeshPack source, model;
    JsonValue index;
    Vec3 grip{};
    std::string finish, key;
    bool select(const BikeStyle& look,const BikeParts& parts,const std::string& paint) {
        auto value=[&](int i){
            if (look[i]<0 || look[i]>=styles[i].count) throw std::runtime_error("Invalid bicycle style");
            return std::string(styles[i].values[look[i]]);
        };
        auto category=value(0);
        auto frame=category+":"+value(3)+":"+value(4)+":"+
            (parts.frame=="agile" || parts.frame=="aero" ? parts.frame:"stock");
        auto wheels=category+":"+value(1)+":"+value(2)+":"+
            (parts.tyres=="race" || parts.tyres=="traction" ? parts.tyres:"stock");
        auto id=find_bike_paint(paint).id;
        const auto signature=id+":"+frame+":"+wheels;
        if (key==signature) return false;
        if (finish!=id) {
            auto path="assets/garage/"+id;
            auto pack=load_mesh_pack(path+".fzms");
            auto data=parse_json_file(path+".json");
            if (data.at("crc").as_number()!=pack.crc32 || pack.map_id!="garage" || pack.map_revision!=id)
                throw std::runtime_error("Mismatched bike package");
            source=std::move(pack);
            index=std::move(data);
            finish=id;
        }
        auto& entries=index.at("index");
        const auto& body=entries.at(frame).as_array();
        auto& p=index.at("grip").at(category).as_array();
        grip={p.at(0).as_number(),p.at(1).as_number(),p.at(2).as_number()};
        auto add=[&](const char* name,const JsonValue& v) {
            auto& mesh=model.submeshes.emplace_back(source.submeshes.at(v.as_int()));
            mesh.name=name;
        };
        model.submeshes.clear();
        add("bike_frame",body.at(0)); add("bike_steering",body.at(1));
        add("bike_fork_lower",body.at(2)); add("bike_wheel",entries.at(wheels));
        key=signature;
        return true;
    }
};
} // namespace forzero
