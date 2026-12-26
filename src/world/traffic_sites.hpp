#pragma once

#include "core/json.hpp"
#include "world/traffic.hpp"

namespace forzero {

// Arc distances in the exported traffic paths. The return and crossing paths
// can be much longer (and have different widths) than the stop approach.
struct TrafficStation {
    int out, back, cross;
    double at, reverse, turn, through, phase;
};

struct TrafficSites {
    std::vector<int> slow;
    std::vector<TrafficStation> stations;

    // Immutable R2/R3 bindings for byte-identical pre-sidecar files. Never
    // resolve an old film through today's timetable or through path names.
    static TrafficSites historical(std::uint32_t base) {
        if (base==3766992327u)
            return {{},{{21,27,22,61.07899147824892,495.74465722533006,179.27454759177402,394.4098176302393,0}}};
        if (base==3487177946u) return {{26,32,33,38,39},{}};
        return {};
    }

    static TrafficSites read(const JsonValue& plan, std::uint32_t base, const JsonValue& rules,
                             const std::vector<std::shared_ptr<const TrafficPath>>& paths) {
        if (plan.at("schema").as_number()!=1 || plan.at("base").as_number()!=base || rules.is_null() ||
            plan.at("leftHand").as_bool()!=rules.bool_or("leftHand",false))
            throw std::runtime_error("Traffic sites do not match district");
        TrafficSites result;
        for (auto& value:plan.at("slow").as_array()) {
            if (std::size_t(value.as_int())>=paths.size()) throw std::runtime_error("Invalid slow path");
            result.slow.push_back(value.as_int());
        }
        auto half_width=[&](const char* kind) {
            for (const auto& model:rules.at("bodies").as_array())
                if (model.at("kind").as_string()==kind && model.at("halfL").as_number()>0 &&
                    model.at("halfL").as_number()<=3 && model.at("halfW").as_number()>0)
                    return model.at("halfW").as_number();
            throw std::runtime_error("Missing or unsuitable station vehicle");
        };
        auto dot=[](Vec3 a,Vec3 b){return a.x*b.x+a.z*b.z;};
        auto meets=[](Vec3 a,Vec3 b){return std::abs(a.y-b.y)<.5 && std::hypot(a.x-b.x,a.z-b.z)<2;};
        for (auto& row:plan.at("stations").as_array()) {
            TrafficStation s{row.at("out").as_int(),row.at("back").as_int(),row.at("cross").as_int(),
                             row.at("at").as_number(),row.at("reverse").as_number(),row.at("turn").as_number(),
                             row.at("through").as_number(),row.at("phase").as_number()};
            const auto& out=*paths.at(s.out);
            const auto& back=*paths.at(s.back);
            const auto& cross=*paths.at(s.cross);
            const auto shuttle=half_width("shuttle"), bike=half_width("ebike");
            if (!(out.width>=4.2 && back.width>=4 && shuttle+.3<=1.16 && bike+.3<=1.34 &&
                  back.width>2.2+shuttle+.3 && cross.width>2+bike+.3 && s.phase>=0 && s.phase<=60 &&
                  s.at>45 && s.turn>s.at+45 && s.turn<out.length-16 &&
                  s.reverse>90 && s.reverse<back.length-42 && s.through>16 && s.through<cross.length-16 &&
                  meets(out.along(s.at),back.along(s.reverse)) && meets(out.along(s.turn),cross.along(s.through)) &&
                  dot(out.forward(s.at),back.forward(s.reverse))<-.95 &&
                  std::abs(dot(out.forward(s.turn-12),cross.forward(s.through-12)))<.84))
                throw std::runtime_error("Unsafe traffic station geometry");
            for (double d=-42;d<=25;d+=1) {
                if (dot(out.forward(s.at),out.forward(s.at+d))<.99 ||
                    dot(back.forward(s.reverse),back.forward(s.reverse+d))<.99 ||
                    !meets(out.along(s.at+d),back.along(s.reverse-d)))
                    throw std::runtime_error("Station requires a clear two-way approach");
            }
            for (const auto& existing:result.stations)
                if (existing.out==s.out && std::abs(existing.at-s.at)<145)
                    throw std::runtime_error("Overlapping traffic stations");
            result.stations.push_back(s);
        }
        return result;
    }
};

} // namespace forzero
