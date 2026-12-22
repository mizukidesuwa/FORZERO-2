#pragma once

#include "render/bike_motion.hpp"
#include "render/mesh_pack.hpp"
#include "sim/bike_assembly.hpp"
#include <stdexcept>

namespace forzero::bike_mesh {

inline int paint(const float* v) {
    return (int(v[6]*255+.5f)<<16) | (int(v[7]*255+.5f)<<8) | int(v[8]*255+.5f);
}

// tools/garage/export.mjs exports the complete 6.x shapes. Select whole
// primitives by their makeRider material and mount, independent of vertex
// ranges (which change with paint, frame, accessories and tyre choice).
template<class Keep>
void filter(SubmeshData& mesh,Keep keep) {
    std::vector<unsigned> remap(mesh.vertex_count);
    unsigned count=0;
    for (unsigned i=0;i<mesh.vertex_count;++i) {
        float* v=mesh.vertices.data()+11*i;
        if (!keep(v,paint(v))) continue;
        if (count!=i) std::copy_n(v,11,mesh.vertices.data()+11*count);
        remap[i]=++count;
    }
    unsigned n=0;
    for (size_t i=0;i<mesh.indices.size();i+=3) {
        const auto a=remap[mesh.indices[i]],b=remap[mesh.indices[i+1]],c=remap[mesh.indices[i+2]];
        if (!a && !b && !c) continue;
        if (!a || !b || !c) throw std::runtime_error("Garage component crosses mesh boundary");
        mesh.indices[n++]=a-1;
        mesh.indices[n++]=b-1;
        mesh.indices[n++]=c-1;
    }
    mesh.indices.resize(n);
    mesh.vertices.resize(11*count);
    mesh.vertex_count=count;
    mesh.index_count=n;
}

inline bool caliper(float* v,const std::string& brake) {
    if (brake.empty()) return false;
    if (brake!="stock") {
        const int color=brake=="power"?0xd95034:0x4599ba;
        for (int i=0;i<3;++i) v[6+i]=float((color>>(16-i*8))&255)/255;
    }
    return true;
}

inline void strip_frame(SubmeshData& frame,SubmeshData& fork,const AssemblyResult& m) {
    filter(frame,[&](float* v,int color) {
        switch (color) {
        case 0xb8c2ba: case 0x8f9a92: // Fixed four-cog cassette
        case 0x2e3734: case 0x47524e: // Its pulley cage
        case 0xd4a22b:                // Shared bike's fixed cassette cover
        case 0x656d61: return false;  // Straight chain runs
        case 0x2c3532: return caliper(v,m.rear_brake);
        case 0x90a69c: return v[1]>.5f; // Keep seat post and saddle rails
        case 0x242d2b: return v[1]>.5f || v[2]<.061f || v[2]>.068f; // Saddle and spindle
        default: return true;
        }
    });
    filter(fork,[&](float* v,int color){return color!=0x2c3532 || caliper(v,m.front_brake);});
}

inline void wheel(SubmeshData& mesh,bool tyre,const std::string& brake,bool cassette) {
    filter(mesh,[&](float* v,int color) {
        if (color==0xc0c9c1 || color==0x8d9890) {
            if (brake.empty()) return false;
            // Keep the original rotor, scaling within the caliper opening.
            const float scale=brake=="power"?1.12f:brake=="control"?.91f:1.f;
            v[0]*=scale; v[1]*=scale;
            return true;
        }
        // Leave room for the small sprockets on the right side of the hub.
        if (cassette && color==0x596b61 && v[2]>0) v[2]=.035f;
        return tyre;
    });
}

// Geometry is generated only when the installed parts change. Each strip has
// two side faces and an outer edge so it remains visible when viewed end-on.
struct Metal {
    SubmeshData& mesh;
    explicit Metal(SubmeshData& part):mesh(part) { mesh.flags=0; }
    explicit Metal(MeshPack& pack,const char* name):mesh(pack.submeshes.emplace_back()) {
        mesh.name=name;
        mesh.material_id=5;
    }
    void quad(Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 normal,int color) {
        auto i=mesh.vertex_count;
        for (auto p:{a,b,c,d}) mesh.vertices.insert(mesh.vertices.end(),{
            float(p.x),float(p.y),float(p.z),float(normal.x),float(normal.y),float(normal.z),
            float(color>>16)/255,float((color>>8)&255)/255,float(color&255)/255,0,0});
        mesh.indices.insert(mesh.indices.end(),{i,i+1,i+2,i,i+2,i+3});
        mesh.vertex_count+=4;
        mesh.index_count+=6;
    }
    void band(Vec3 a,Vec3 b,Vec3 c,Vec3 d,double half,int color) {
        auto shift=[&](Vec3 p,double s){p.z+=s*half;return p;};
        quad(shift(a,1),shift(b,1),shift(c,1),shift(d,1),{0,0,1},color);
        quad(shift(d,-1),shift(c,-1),shift(b,-1),shift(a,-1),{0,0,-1},color);
        const double len=std::hypot(c.x-b.x,c.y-b.y);
        quad(shift(b,1),shift(b,-1),shift(c,-1),shift(c,1),{(c.y-b.y)/len,(b.x-c.x)/len,0},color);
    }
};

inline double radius(int teeth) { return .0127/(2*std::sin(kPi/teeth)); }
inline Vec3 point(Vec3 center,double angle,double r) {
    return {center.x+r*std::cos(angle),center.y+r*std::sin(angle),center.z};
}
inline void sprocket(Metal& out,int teeth,double z,double half,int color) {
    const double r=radius(teeth);
    const Vec3 center{0,0,z};
    // Each pair of facets forms one tooth. Leave windows between the arms.
    const double inner=r*.76;
    for (int i=0;i<2*teeth;++i) {
        const double a=kPi*i/teeth,b=kPi*(i+1)/teeth;
        const double tip=i%2?.003:-.003;
        out.band(point(center,a,inner),point(center,a,r+tip),point(center,b,r-tip),
                 point(center,b,inner),half,color);
    }
    for (int i=0;i<5;++i) {
        const double a=kTau*i/5;
        out.band(point(center,a-.44,.010),point(center,a-.18,inner),point(center,a+.18,inner),
                 point(center,a+.44,.010),half,0x47524e);
    }
}

inline void chain(Metal& out,Vec3 rear,Vec3 front,double small,double large,double half) {
    // External tangents of the two pitch circles, including the lateral shift
    // between the selected cassette plane and the front chainring.
    const double dx=front.x-rear.x,dy=front.y-rear.y;
    const double axis=std::atan2(dy,dx);
    const double angle=std::acos((small-large)/std::hypot(dx,dy));
    const double top=axis+angle,bottom=axis-angle;
    int link=0;
    auto segment=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 d) {
        out.band(a,b,c,d,half,link++%2?0x555e59:0xd4bc83);
    };
    auto wrap=[&](Vec3 center,double r,double from,double to) {
        for (int i=0;i<16;++i) {
            double a=mix(from,to,i/16.),b=mix(from,to,(i+1)/16.);
            segment(point(center,a,r-.003),point(center,a,r+.007),
                    point(center,b,r+.007),point(center,b,r-.003));
        }
    };
    wrap(front,large,bottom,top);
    wrap(rear,small,top,bottom+kTau);
    for (double a:{top,bottom}) {
        auto line=[&](int i,double offset) {
            const double t=i/32.;
            return point({mix(rear.x,front.x,t),mix(rear.y,front.y,t),mix(rear.z,front.z,t)},
                         a,mix(small,large,t)+offset);
        };
        for (int i=0;i<32;++i) {
            const int j=a==top?32-i:i,k=a==top?j-1:j+1;
            segment(line(j,-.003),line(j,.007),line(k,.007),line(k,-.003));
        }
    }
}

inline void drive(MeshPack& model,const AssemblyResult& m) {
    constexpr double ring_z=.064;
    const double spacing=.022/std::max<size_t>(1,m.cogs.size());
    const double plate=std::min(.002,spacing*.36);
    if (m.ring) {
        Metal ring(model,"bike_ring");
        sprocket(ring,m.ring,ring_z,plate,0x90a69c);
    }
    if (m.cogs.empty()) return;
    Metal cassette(model,"bike_cassette");
    Vec3 rear=bike_mount(model.rear);
    // Freehub sleeve behind the sprockets, from the hub to the dropout.
    for (int i=0;i<12;++i) {
        const double a=kTau*i/12,b=kTau*(i+1)/12;
        const Vec3 center{0,0,.048};
        cassette.band(point(center,a,.004),point(center,a,.013),point(center,b,.013),
                      point(center,b,.004),.013,0x47524e);
    }
    for (size_t i=0;i<m.cogs.size();++i) {
        const double z=.058-(i+.5)*spacing;
        const bool engaged=m.cogs[i]==m.cog;
        if (engaged) rear.z=z;
        sprocket(cassette,m.cogs[i],z,plate,engaged?0xe1b365:i%2?0x8f9a92:0xb8c2ba);
    }
    if (m.chain) {
        Metal links(model,"bike_chain");
        chain(links,rear,{bike_crank.x,bike_crank.y,ring_z},radius(m.cog),radius(m.ring),
              std::min(.003,spacing*.49));
    }
}
} // namespace forzero::bike_mesh
