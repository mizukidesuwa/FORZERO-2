#pragma once

#include "core/json.hpp"
#include "render/traffic.hpp"
#include "sim/ride_sky.hpp"

#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace forzero {

// Decorative only. A scene time and the authored circuit determine the whole
// pose, including the wrist, so pausing or seeking never integrates a new path.
struct EgretFlight {
    struct Circuit {
        std::string campus, revision;
        Vec3 centre;
        double rx,rz,phase,rate;
    };
    struct Model {
        std::size_t body=0;
        std::array<std::size_t,2> arm{},hand{};
        std::size_t glide=0;
        double wrist=0,shoulder=0,tip=0;
    } model;
    std::vector<Circuit> circuits;

    void load(const JsonValue& source,std::size_t count) {
        auto mesh=[count](const JsonValue& value) {
            const auto id=std::size_t(value.as_int());
            if(id>=count) throw std::runtime_error("Bird asset does not match the scene pack");
            return id;
        };
        auto pair=[&](const JsonValue& value) -> std::array<std::size_t,2> {
            const auto& sides=value.as_array();
            if(sides.size()!=2) throw std::runtime_error("Expected both wing segments");
            return {mesh(sides[0]),mesh(sides[1])};
        };
        Model parts{mesh(source.at("body")),pair(source.at("arms")),pair(source.at("hands")),
                    mesh(source.at("glide")),source.at("wrist").as_number(),
                    source.at("shoulder").as_number(),source.at("tip").as_number()};
        if(!(parts.wrist>0 && parts.wrist<1)) throw std::runtime_error("Invalid wing span");
        std::vector<Circuit> routes;
        for(const auto& flight:source.at("flights").as_array()) {
            const auto& map=flight.at("map").as_string();
            const auto& revision=flight.at("revision").as_string();
            for(const auto& route:flight.at("circuits").as_array()) {
                auto n=[&](const char* key){return route.at(key).as_number();};
                Circuit c{map,revision,{n("x"),n("y"),n("z")},n("rx"),n("rz"),n("phase"),n("rate")};
                if(map.empty() || revision.empty() || !(c.rx>4 && c.rz>4 && std::abs(c.rate)>0))
                    throw std::runtime_error("Invalid bird flight circuit");
                routes.push_back(std::move(c));
            }
        }
        model=parts;
        circuits=std::move(routes);
    }

    void append(std::vector<TrafficDraw>& draws,std::string_view campus,std::string_view revision,
                const CameraFrame& camera,const SkySample& sky,double seconds) const {
        if(circuits.empty()) return;
        // Let the flock disappear into the sky at dusk or in heavy showers.
        const double light=clamp(std::min(sky.minute-330.,1140.-sky.minute)/45.,0.,1.);
        const double clear=light*clamp(1.-2.5*sky.rain,0.,1.);
        if(clear<=0) return;
        for(const auto& c:circuits) {
            if(c.campus!=campus || c.revision!=revision) continue;
            if(std::abs(camera.eye.x-c.centre.x)>c.rx+130 ||
               std::abs(camera.eye.z-c.centre.z)>c.rz+130) continue;
            for(int i=0;i<3;++i) {
                const double t=seconds-.64*i;
                const double a=c.phase+t*c.rate, cs=std::cos(a),sn=std::sin(a);
                const double lane=i==1 ? 2.1 : i==2 ? -1.65 : 0.;
                const double x=c.rx+lane,z=c.rz+lane;
                const double beat=t*(11.1-.21*i)+i*1.93;
                const double flap=clamp(.47+1.6*std::sin(t*1.23+i*2.41),0.,1.);
                const double lift=1.33*std::sin(a+.52)+.47*std::sin(3*a+i);
                Vec3 p{c.centre.x+x*cs,c.centre.y+lift+i*.33-.048*std::sin(beat)*flap,c.centre.z+z*sn};
                const double dx=p.x-camera.eye.x,dy=p.y-camera.eye.y,dz=p.z-camera.eye.z;
                if(camera.initialized && dx*camera.back.x+dy*camera.back.y+dz*camera.back.z>1.) continue;
                const double d=std::sqrt(dx*dx+dy*dy+dz*dz);
                if(d>=124 || d<3) continue;
                const auto opacity=float(clear*clamp((124-d)/36.,0.,1.)*clamp((d-3.)/4.,0.,1.));

                // Align the breast to the tangent. The change of heading
                // drives banking, including on the tighter ends of an oval.
                const double vx=-x*sn*c.rate,vz=z*cs*c.rate;
                const double speed=std::hypot(vx,vz);
                const double climb=(1.33*std::cos(a+.52)+1.41*std::cos(3*a+i))*c.rate;
                const double bank=std::atan(x*z*c.rate*c.rate*c.rate/(9.81*speed));
                const auto body=mat4_placement(p,bank,-std::atan2(vz,vx),std::atan2(climb,speed));
                if(flap==0) {
                    draws.push_back({model.glide,body,opacity});
                    continue;
                }
                draws.push_back({model.body,body,opacity});
                const double shoulder=model.shoulder+.72*std::sin(beat)*flap;
                const double tip=model.tip-flap*(.36*std::cos(beat)+.15);
                for(int k=0;k<2;++k) {
                    const double side=k ? 1. : -1.;
                    const auto arm=mat4_multiply(body,mat4_placement({0,.018,side*.043},-side*shoulder));
                    draws.push_back({model.arm[k],arm,opacity});
                    const auto hand=mat4_multiply(arm,mat4_placement({0,0,side*model.wrist},-side*tip));
                    draws.push_back({model.hand[k],hand,opacity});
                }
            }
        }
    }
};
} // namespace forzero
