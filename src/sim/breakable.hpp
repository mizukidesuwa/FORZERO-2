#pragma once
#include "sim/light_body.hpp"

namespace forzero::joint {
using namespace rigid;

// Two coaxial box sections, stacked on local Y. All offsets from the
// combined centre. No stored spring energy or externally prescribed kick.
struct Surface { double restitution, friction; };
struct Section { Vec3 half; double kg, slide, rolling; Surface surface; };
struct Limits { double shear, tension, bending, twist; }; // Ns and Nms

inline void append_box(light::Shape& s,Vec3 half,double y) {
    int base=int(s.vertices.size());
    for (int i=0;i<8;i++) {
        Vec3 v{(i&1)?half.x:-half.x,y+((i&2)?half.y:-half.y),(i&4)?half.z:-half.z};
        s.vertices.push_back(v);
        s.radius=std::max(s.radius,std::sqrt(norm2(v)));
    }
    for (int bit:{1,2,4}) for (int side:{0,bit}) {
        int u=bit==4?1:bit*2,v=7-bit-u,a=base+side;
        s.faces.push_back({a,a+u,a+v});
        s.faces.push_back({a+u,a+v,a+u+v});
    }
}

struct Stack {
    Section sections[2];
    Limits limits;
    light::Shape part[2]{},whole{};
    double offset[2], seam;
    Stack(Section lower,Section upper,Limits l):sections{lower,upper},limits(l) {
        double h=lower.half.y+upper.half.y,total=lower.kg+upper.kg;
        offset[0]=-upper.kg*h/total;
        offset[1]=lower.kg*h/total;
        seam=lower.half.y+offset[0];
        whole.height=lower.half.y-offset[0];
        auto& m=whole.material;
        m={total,0,0,lower.slide,lower.rolling};
        for (int i:{0,1}) {
            auto& s=part[i];
            auto [x,y,z]=sections[i].half;
            auto k=sections[i].kg;
            s.material={k,k*(y*y+z*z)/3,k*(x*x+z*z)/3,sections[i].slide,sections[i].rolling,k*(x*x+y*y)/3};
            s.height=y;
            append_box(s,{x,y,z},0);
            append_box(whole,{x,y,z},offset[i]);
            m.transverse+=s.material.transverse+k*offset[i]*offset[i];
            m.axial+=s.material.axial;
            m.iz+=s.material.iz+k*offset[i]*offset[i];
        }
    }
    Body child(const Body& parent,int i) const {
        auto b=parent;
        auto r=b.frame.y*offset[i];
        b.center=b.center+r;
        auto w=parent.omega(whole.material);
        b.velocity=b.velocity+cross(w,r);
        auto v=b.frame.local(w);
        auto& m=part[i].material;
        b.momentum=b.frame.world({v.x*m.transverse,v.y*m.axial,v.z*m.iz});
        return b;
    }
    // The passive section receives ONLY the weld impulse during strike.
    // Transport its change in angular momentum back to the interface.
    double load(const Body& before,const Body& after,int hit) const {
        int i=1-hit;
        auto a=child(before,i),b=child(after,i);
        auto j=(b.velocity-a.velocity)*part[i].material.mass;
        auto torque=b.momentum-a.momentum+cross(a.frame.y*(offset[i]-seam),j);
        auto u=a.frame.local(j),v=a.frame.local(torque);
        auto sq=[](double x){return x*x;};
        return std::sqrt((sq(u.x)+sq(u.z))/sq(limits.shear)+sq(u.y/limits.tension)
                        +(sq(v.x)+sq(v.z))/sq(limits.bending)+sq(v.y/limits.twist));
    }
};

// Separating axes of the two released boxes. Resolve one normal at the
// midpoint of opposing supports, then remove overlap without velocity bias.
struct Projection { Vec3 first,second; };
inline bool separate(const Stack& s,Body& a,Body& b,const Projection* correction=nullptr) {
    if (a.sleeping && b.sleeping) return false;
    auto d=b.center-a.center;
    if (norm2(d)>std::pow(s.part[0].radius+s.part[1].radius,2)) return false;
    double depth=INFINITY;
    Vec3 n;
    auto support_point=[](const Body& body,Vec3 half,Vec3 axis){
        auto v=body.frame.local(axis);
        auto side=[](double u){return std::abs(u)<1e-7?0.:std::copysign(1.,u);};
        return body.frame.world({side(v.x)*half.x,side(v.y)*half.y,side(v.z)*half.z});
    };
    auto test=[&](Vec3 axis) {
        if (norm2(axis)<1e-12) return;
        axis=unit(axis);
        double gap=dot(support_point(a,s.sections[0].half,axis)+support_point(b,s.sections[1].half,axis),axis)
                   -std::abs(dot(d,axis));
        if (gap<depth) {depth=gap;n=dot(d,axis)<0?axis*(-1):axis;}
    };
    for (auto x:{a.frame.x,a.frame.y,a.frame.z}) {
        test(x);
        for (auto y:{b.frame.x,b.frame.y,b.frame.z}) test(cross(x,y));
    }
    for (auto y:{b.frame.x,b.frame.y,b.frame.z}) test(y);
    if (depth<=(correction?.0001:1e-6)) return false;
    if (correction) {
        // Position-only pass. The previous external projection tells us
        // which side was already blocked along the separating direction.
        const bool blockedA=dot(correction->first,n)>1e-7;
        const bool blockedB=dot(correction->second,n)<-1e-7;
        double fraction=s.part[1].material.mass/s.whole.material.mass;
        if (a.sleeping || b.sleeping) fraction=b.sleeping?1.:0.;
        else if (blockedA!=blockedB) fraction=blockedB?1.:0.;
        a.center=a.center-n*(depth*fraction);
        b.center=b.center+n*(depth*(1-fraction));
        return true;
    }
    auto p=(a.center+support_point(a,s.sections[0].half,n)+b.center+support_point(b,s.sections[1].half,n*(-1)))*.5;
    auto ra=p-a.center,rb=p-b.center;
    auto& ma=s.part[0].material;
    auto& mb=s.part[1].material;
    double closing=dot(a.speed(ma,ra)-b.speed(mb,rb),n);
    if (closing>0) {
        auto j=n*(closing/(a.response(ma,ra,n)+b.response(mb,rb,n)));
        a.impulse(ma,ra,j*(-1));
        b.impulse(mb,rb,j);
    }
    a.center=a.center-n*(depth*mb.mass/(ma.mass+mb.mass));
    b.center=b.center+n*(depth*ma.mass/(ma.mass+mb.mass));
    return true;
}
} // namespace forzero::joint
