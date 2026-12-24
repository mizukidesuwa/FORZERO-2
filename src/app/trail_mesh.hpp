#pragma once

#include "app/bike_mesh.hpp"
#include "sim/bike_style.hpp"

namespace forzero {

// Only rebuild on a different selection. The original vehicle-trail/2 pack
// (including the six rider poses) remains untouched for ghosts and resets.
struct TrailStylePack {
    MeshPack model;
    BikeStyle look{};
    std::string paint;
    BikeParts parts;
    std::optional<BikeAssembly> assembly;
    bool dirty=false;

    static void tint(float* v,int rgb) {
        for(int i=0;i<3;++i) v[6+i]=float((rgb>>(16-8*i))&255)/255;
    }

    static double brake_radius(const std::string& brake) {
        return brake=="frontDisc"?.146:brake=="linked"?.128:.114;
    }
    // Keep the mechanical parts on their parent mesh. The case moves with
    // the chassis, the two calipers stay on the axle carriers, not the rims.
    static void drum(bike_mesh::Metal& metal,Vec3 center,double radius,double half,int face,int edge) {
        constexpr int segments=16;
        using bike_mesh::point;
        for(int i=0;i<segments;++i) {
            auto a=point(center,kTau*i/segments,radius),b=point(center,kTau*(i+1)/segments,radius);
            const Vec3 axis{(a.x+b.x)*.5-center.x,(a.y+b.y)*.5-center.y,0};
            const double len=std::hypot(axis.x,axis.y);
            auto offset=[](Vec3 p,double dz){p.z+=dz;return p;};
            metal.quad(offset(a,half),offset(a,-half),offset(b,-half),offset(b,half),
                       {axis.x/len,axis.y/len,0},edge);
        }
        // Quads across a convex polygon form both caps without extra triangles.
        for(int i=1;i<segments-1;i+=2) {
            auto at=[&](int j,double z){return point({center.x,center.y,center.z+z},kTau*j/segments,radius);};
            metal.quad(at(0,half),at(i,half),at(i+1,half),at(i+2,half),{0,0,1},face);
            metal.quad(at(i+2,-half),at(i+1,-half),at(i,-half),at(0,-half),{0,0,-1},face);
        }
    }
    static void powertrain(SubmeshData& mesh,const AssemblyResult& m) {
        bike_mesh::Metal out(mesh);
        const auto& motor=m.motor;
        if(!motor.engine.empty()) {
            const bool rev=motor.engine=="rev",low=motor.engine=="torque";
            const int coating=rev?0xbb4c33:low?0x416981:0x596962;
            drum(out,{.031,.427,0},.098,.114,0x33423f,0x273331);
            drum(out,{.031,.427,0},.081,.123,coating,0xa3afa8);
            drum(out,{.031,.427,0},.043,.128,0x3d4a47,0x84938f);
            // A slightly forward-canted cylinder with exposed cooling fins.
            const double width=low?.092:rev?.068:.08;
            auto fin=[&](double y,double h,double w,double depth,int color) {
                const double x=.07+(y-.48)*.48;
                out.band({x-w,y,0},{x+w,y,0},{x+w+.48*h,y+h,0},{x-w+.48*h,y+h,0},depth,color);
            };
            fin(.455,.16,width,.088,0x34403e);
            for(int i=0;i<6;++i) fin(.484+i*.021,.009,width+.012,.104,i%2?0x7b8985:0x9eada6);
            fin(.613,.022,width,.098,coating);
        }
        if(!motor.gearbox.empty()) {
            drum(out,{-.128,.417,0},.092,.113,0x293534,0x4f605e);
            const int cover=motor.gearbox=="climb"?0xb4975c:motor.gearbox=="speed"?0x597d8c:0x76837f;
            drum(out,{-.128,.417,0},.074,.118,cover,0x9aa69e);
            drum(out,{-.128,.417,0},.048,.122,0x47514e,0x394541);
        }
        if(m.sprint && !motor.engine.empty()) {
            const auto& boost=m.parts.slot(4);
            const int color=boost=="quickEngage"?0xdb8943:boost=="longDrive"?0x3c9196:boost=="rocket"?0xe4452c:0x73827c;
            drum(out,{-.18,.548,0},.053,.107,color,0x303a37);
            drum(out,{-.18,.548,0},.028,.111,0x303a37,0xc0c1a8);
        }
    }
    static void caliper(SubmeshData& mesh,Vec3 axle,const std::string& brake,bool front) {
        if(brake.empty()) return;
        bike_mesh::Metal out(mesh);
        const double radius=brake_radius(brake);
        const int color=brake=="frontDisc"?0xd04429:brake=="linked"?0x43829d:0x434e4a;
        axle.z=.067;
        const double a=front?2.48:.97;
        using bike_mesh::point;
        out.band(point(axle,a-.30,radius-.036),point(axle,a-.30,radius+.018),
                 point(axle,a+.30,radius+.018),point(axle,a+.30,radius-.036),.012,color);
    }

    static void wheel(SubmeshData& mesh,const BikeStyle& style,const std::string& tyre,
                      const std::string& brake,int sprocket) {
        using namespace bike_mesh;
        filter(mesh,[&](float* v,int color) {
            if(color==0xb2b9ad && style[1]) tint(v,style[1]==1?0x273136:0xd9ac61);
            if(color==0x303433 && style[2] && std::abs(v[2])>.032f) tint(v,0xb18452);
            if(color==0x464541 || color==0x393a36) {
                if(tyre=="road" || tyre=="usedSlick") return false;
                if(tyre=="mud") { v[2]*=1.24f; tint(v,0x292824); }
                if(tyre=="glue") tint(v,0x45b5ac);
            }
            if(color==0x303433 && tyre=="road") v[2]*=1.15f;
            return true;
        });
        Metal metal(mesh);
        if(sprocket) bike_mesh::sprocket(metal,sprocket,-.131,.003,0xb8a474);
        if(brake.empty()) return;
        const double r=brake_radius(brake);
        const Vec3 hub{0,0,.065};
        for(int j=0;j<32;++j) {
            const double a=j*kTau/32,b=(j+1)*kTau/32;
            const auto shade=brake=="linked"?0x7ca6b6:0xb9c4c4;
            metal.band(point(hub,a,r*.75),point(hub,a,r),point(hub,b,r),point(hub,b,r*.75),.002,shade);
            if(j%4==0) metal.band(point(hub,a,.05),point(hub,a,r*.75),point(hub,b,r*.75),point(hub,b,.05),.002,0x6f7978);
        }
    }

    bool select(const MeshPack& source,const BikeStyle& style,const BikePaint& color,
                const BikeParts& base,const std::optional<BikeAssembly>& kit) {
        if(style==look && color.id==paint && base==parts && kit==assembly) return false;
        const auto m=resolve_trail(kit?*kit:trail::split(base));
        const auto& hardware=m.motor;
        MeshPack next;
        std::copy_n(source.front,3,next.front);
        std::copy_n(source.rear,3,next.rear);
        std::copy_n(source.pivot,3,next.pivot);
        next.tyre_radius=source.tyre_radius;
        next.submeshes.reserve(6);
        auto add=[&](const char* name)->SubmeshData& {
            return next.submeshes.emplace_back(*source.find(name));
        };
        if(m.frame || !hardware.engine.empty() || !hardware.gearbox.empty()) add("trail_frame");
        if(m.frame) add("trail_steering");
        if(!hardware.fork.empty()) add("trail_fork_lower");
        if(!hardware.shock.empty()) add("trail_swing");
        for(auto& sub:next.submeshes) {
            // Select complete primitives by their exported material. The
            // frame also holds the case, exhaust, seat and upper shock.
            bike_mesh::filter(sub,[&](float* v,int rgb) {
                const bool engine=rgb==0x53635e || rgb==0x7a8883 || rgb==0x5b6861;
                if(engine && hardware.engine.empty()) return false;
                if(sub.name=="trail_frame" && !m.frame && !engine) return false;
                if(rgb==0xcf623a && color.id!="classic") {
                    v[6]=color.r;v[7]=color.g;v[8]=color.b;
                }
                if(rgb==0xe8e1cd && sub.name!="trail_swing" && style[0])
                    tint(v,style[0]==1?0x202829:style[0]==2?0xdbec53:0x97afc5);
                if(rgb==0x73817f && style[3]) tint(v,style[3]==1?0xd09a42:style[3]==2?0x316897:0x25302d);
                if((rgb==0x37433c || (rgb==0x39453f && sub.name=="trail_steering")) && style[4])
                    tint(v,trail_trim_color(style[4]));
                if(rgb==0x53635e && hardware.engine!="stock") tint(v,hardware.engine=="rev"?0xb64b33:0x426a83);
                if(rgb==0xc8d1c8 && hardware.shock.empty()) return false;
                if(rgb==0xc8d1c8 && hardware.shock!="stock") tint(v,hardware.shock=="soft"?0xd4b446:0xd65232);
                if(rgb==0x313b3d && hardware.fork!="stock") tint(v,hardware.fork=="soft"?0xd4b446:0xd65232);
                return true;
            });
            if(sub.name=="trail_frame") powertrain(sub,m);
            if(sub.name=="trail_steering" && hardware.fork.empty())
                bike_mesh::filter(sub,[](float*,int rgb){return rgb!=0xdce1d6;});
            if(sub.name=="trail_fork_lower") {
                const auto axle=bike_mount(source.front),pivot=bike_mount(source.pivot);
                caliper(sub,{axle.x-pivot.x,axle.y-pivot.y,0},m.front_brake,true);
            }
            if(sub.name=="trail_swing") caliper(sub,bike_mount(source.rear),m.rear_brake,false);
            if(sub.name=="trail_swing" && m.chain) {
                // The drive chain rotates with the swingarm around its pivot.
                bike_mesh::Metal metal(sub);
                auto rear=bike_mount(source.rear);
                rear.z=-.131;
                bike_mesh::chain(metal,rear,{-.07,.453,-.131},bike_mesh::radius(hardware.final_teeth),.035,.004);
            }
        }
        if(m.rear_wheel) {
            auto& sm=add("trail_wheel");
            sm.name="trail_rear_wheel";
            wheel(sm,style,m.rear_tyre,m.rear_brake,hardware.final_teeth);
        }
        if(m.front_wheel) {
            auto& sm=add("trail_wheel");
            sm.name="trail_front_wheel";
            wheel(sm,style,m.parts.tyres,m.front_brake,0);
        }
        model=std::move(next);
        paint=color.id;
        parts=base;
        look=style;
        assembly=kit;
        dirty=true;
        return true;
    }
};

} // namespace forzero
