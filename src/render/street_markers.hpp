#pragma once
#include "core/json.hpp"
#include "render/egret_flight.hpp"
#include "render/traffic.hpp"
#include "world/map_world_query.hpp"

namespace forzero {
struct StreetMarkers {
    struct Venue {
        std::size_t model;
        double x,z;
    };
    std::unordered_map<std::string,std::vector<Venue>> venues;
    std::optional<std::size_t> shuttle, beacon;
    EgretFlight egrets;
    double half_length=0, range=0;

    void load(const std::string& file, std::size_t mesh_count) {
        const auto data=parse_json_file(file);
        auto index=[&](const JsonValue& v) {
            const auto idx=std::size_t(v.as_int());
            if (idx>=mesh_count) throw std::runtime_error("Marker asset does not match the traffic pack");
            return idx;
        };
        shuttle=index(data.at("shuttle"));
        half_length=data.at("halfLength").as_number();
        beacon=index(data.at("beacon"));
        range=data.at("range").as_number();
        if(const auto* birds=data.find("egrets")) egrets.load(*birds,mesh_count);
        for (const auto& [campus,sites]:data.at("venues").as_object())
            for (const auto& s:sites.as_array())
                venues[campus].push_back({index(s.at("mesh")),s.at("x").as_number(),s.at("z").as_number()});
    }
    void append(std::vector<TrafficDraw>& draws, MapWorldQuery& world, Vec3 player,
                std::optional<Vec3> goal, bool exploring, double time,bool through_road=false) const {
        if (goal && beacon) {
            auto pose=mat4_placement(*goal,0,time*1.5);
            if (through_road) {
                // Riders pass through this point at speed. Keep the road
                // and the next arrow visible, especially in a tall viewport.
                const auto t=clamp((std::hypot(goal->x-player.x,goal->z-player.z)-4.)/32.,0.,1.);
                const auto k=t*t*(3-2*t),width=mix(.58,1.,k);
                pose=mat4_multiply(pose,mat4_scale({width,mix(.07,1.,k),width}));
                pose.m[13]+=float(.042*(1-k));
            }
            draws.push_back({*beacon,pose,1});
        }
        auto it=venues.find(world.campus());
        if (!exploring || it==venues.end()) return;
        for (const auto& place:it->second) {
            if (std::hypot(place.x-player.x,place.z-player.z)>range ||
                (goal && std::hypot(place.x-goal->x,place.z-goal->z)<4)) continue;
            Vec3 p{place.x,world.ride_elevation(place.x,place.z),place.z};
            draws.push_back({place.model,mat4_placement(p,0,time*1.15),1});
        }
    }
};
} // namespace forzero
