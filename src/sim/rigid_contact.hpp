#pragma once

#include "sim/planar_contact.hpp"

namespace forzero::rigid {
inline Vec3 operator+(Vec3 a,Vec3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Vec3 operator-(Vec3 a,Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec3 operator*(Vec3 a,double s) { return {a.x*s,a.y*s,a.z*s}; }
inline double dot(Vec3 a,Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline Vec3 cross(Vec3 a,Vec3 b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline double norm2(Vec3 v) { return dot(v,v); }
inline Vec3 unit(Vec3 v) { return v*(1/std::sqrt(std::max(1e-30,norm2(v)))); }

struct Frame {
    Vec3 x{1,0,0}, y{0,1,0}, z{0,0,1};
    Vec3 world(Vec3 v) const { return x*v.x+y*v.y+z*v.z; }
    Vec3 local(Vec3 v) const { return {dot(x,v),dot(y,v),dot(z,v)}; }
};

struct Material {
    double mass, transverse, axial; // kg, principal moments (kg m^2) about X/Z and Y
    double friction, rolling;
    double iz=0; // Nonzero selects three principal moments (transverse=X, axial=Y).
};

struct Body {
    Vec3 center, velocity, momentum; // world angular momentum about COM
    Frame frame;
    double quiet=0;
    bool sleeping=false;

    Vec3 inverse(const Material& m, Vec3 v) const {
        if (m.iz) {
            auto q=frame.local(v);
            return frame.world({q.x/m.transverse,q.y/m.axial,q.z/m.iz});
        }
        return v*(1/m.transverse)+frame.y*(dot(frame.y,v)*(1/m.axial-1/m.transverse));
    }
    Vec3 omega(const Material& m) const { return inverse(m,momentum); }
    Vec3 speed(const Material& m, Vec3 r) const { return velocity+cross(omega(m),r); }
    double response(const Material& m, Vec3 r, Vec3 axis) const {
        const auto a=cross(r,axis);
        return 1/m.mass+dot(a,inverse(m,a));
    }
    void impulse(const Material& m, Vec3 r, Vec3 j) {
        velocity=velocity+j*(1/m.mass);
        momentum=momentum+cross(r,j);
        if (sleeping && norm2(j)>0) { sleeping=false; quiet=0; }
    }
    double energy(const Material& m) const {
        return .5*(m.mass*norm2(velocity)+dot(momentum,omega(m)));
    }
    void drift(const Material& m,double dt) {
        center=center+velocity*dt;
        if (m.iz) {
            // Implicit midpoint Euler equations in body axes. The Cayley
            // rotation maps L_new to L_old, preserving quadratic energy.
            const double bound=std::sqrt(norm2(momentum))/std::min({m.transverse,m.axial,m.iz});
            const int steps=std::clamp(int(std::ceil(bound*dt/.35)),1,64);
            for (int i=0;i<steps;++i) {
                const auto l=frame.local(momentum);
                auto mid=l;
                Vec3 a;
                for (int k=0;k<14;++k) {
                    a=Vec3{mid.x/m.transverse,mid.y/m.axial,mid.z/m.iz}*(dt*.5/steps);
                    auto next=l+cross(mid,a);
                    if (norm2(next-mid)<1e-26) break;
                    mid=next;
                }
                auto turn=[&](Vec3 v){
                    auto u=cross(a,v);
                    return frame.world(v+(u+cross(a,u))*(2/(1+norm2(a))));
                };
                auto x=turn({1,0,0}),y=turn({0,1,0});
                frame.x=unit(x);
                frame.z=unit(cross(x,y));
                frame.y=cross(frame.z,frame.x);
            }
            return;
        }
        // Exact free symmetric top: precession about L, then spin about local Y.
        const double l=std::sqrt(norm2(momentum));
        if (l<1e-12) return;
        const auto axis=momentum*(1/l);
        const double a=l*dt/m.transverse, c=std::cos(a),s=std::sin(a);
        const double b=dot(momentum,frame.y)*(1/m.axial-1/m.transverse)*dt;
        auto turn=[&](Vec3 v){return v*c+cross(axis,v)*s+axis*(dot(v,axis)*(1-c));};
        frame.x=turn(frame.x*std::cos(b)-frame.z*std::sin(b));
        frame.y=unit(turn(frame.y));
        frame.z=unit(cross(frame.x,frame.y));
        frame.x=cross(frame.y,frame.z);
    }
};

// The constrained body is free in XZ and yaw. Its support carries the other
// moments and vertical reaction. Rise = normal Y / horizontal normal length.
inline contact::Impulse strike(contact::Body& a,Body& b,const Material& m,Vec3 point,Vec2 n,double e,double mu,double rise=0) {
    const Vec3 r=point-b.center;
    auto arm=[&](Vec2 v){return (point.x-a.center.x)*v.z-(point.z-a.center.z)*v.x;};
    auto direction=[&](Vec2 v){return Vec3{v.x,rise*(v.x*n.x+v.z*n.z),v.z};};
    auto relative=[&](Vec2 v){
        auto u=b.speed(m,r);
        return (a.velocity.x-u.x)*v.x+(a.velocity.z-u.z)*v.z+a.spin*arm(v)-u.y*direction(v).y;
    };
    auto apply=[&](Vec2 v,double delta,double lo,double hi){
        const Vec3 d=direction(v);
        const double k=arm(v);
        const double j=clamp(delta/(1/a.mass+k*k/a.inertia+b.response(m,r,d)),lo,hi);
        a.velocity.x+=v.x*j/a.mass;
        a.velocity.z+=v.z*j/a.mass;
        a.spin+=k*j/a.inertia;
        b.impulse(m,r,d*(-j));
        return j;
    };
    return contact::solve_axes(n,e,mu,relative,apply);
}

inline contact::Impulse exchange(Body& a,const Material& ma,Body& b,const Material& mb,
                                 Vec3 point,Vec2 normal,double e,double mu) {
    const auto ra=point-a.center,rb=point-b.center;
    auto relative=[&](Vec2 v) {
        return dot(a.speed(ma,ra)-b.speed(mb,rb),{v.x,0,v.z});
    };
    auto apply=[&](Vec2 v,double delta,double lo,double hi) {
        const Vec3 d{v.x,0,v.z};
        double j=clamp(delta/(a.response(ma,ra,d)+b.response(mb,rb,d)),lo,hi);
        a.impulse(ma,ra,d*j);
        b.impulse(mb,rb,d*(-j));
        return j;
    };
    return contact::solve_axes(normal,e,mu,relative,apply);
}

struct Plane { Vec3 point, normal; };

// Support vertices are in COM coordinates. Projection never creates a
// velocity. Ground friction opposes the actual velocity at each support.
template<class Vertices>
double support(Body& b,const Material& m,const Vertices& vertices,Plane plane,double dt) {
    const Vec3 n=plane.normal;
    const auto local=b.frame.local(n);
    double low=INFINITY;
    for (auto v:vertices) low=std::min(low,dot(v,local));
    const double gap=dot(b.center-plane.point,n)+low;
    if (gap<0) b.center=b.center-n*gap;
    if (gap>.0005) { b.quiet=0; return gap; }
    double load=0;
    for (int pass=0;pass<4;++pass) {
        for (auto v:vertices) {
            if (dot(v,local)>low+.001) continue;
            const auto r=b.frame.world(v);
            const auto vn=dot(b.speed(m,r),n);
            if (vn>=0) continue;
            const double j=-vn/b.response(m,r,n);
            b.impulse(m,r,n*j);
            load+=j;
            const auto u=b.speed(m,r);
            const auto t=unit(u-n*dot(n,u));
            const double jt=std::min(m.friction*j,dot(t,u)/b.response(m,r,t));
            b.impulse(m,r,t*(-jt));
        }
    }
    // Rolling resistance, bounded by the support impulse times a length.
    const double l=std::sqrt(norm2(b.momentum));
    if (l>0) b.momentum=b.momentum*std::max(0.,1-load*m.rolling/l);
    if (norm2(b.velocity)<.04*.04 && norm2(b.omega(m))<.15*.15) {
        b.quiet+=dt;
        if (b.quiet>=.25) {
            b.velocity=b.momentum={};
            b.sleeping=true;
        }
    } else b.quiet=0;
    return gap;
}
} // namespace forzero::rigid
