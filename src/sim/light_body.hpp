#pragma once
#include "sim/rigid_contact.hpp"

#include <vector>

namespace forzero::light {
using namespace rigid;

struct Triangle { int a,b,c; };
struct Ball { double height,radius; };
struct Shape {
    Material material;
    double height, radius; // COM above origin, enclosing sphere about COM
    std::vector<Vec3> vertices;
    std::vector<Triangle> faces;
    std::vector<Ball> hull; // coarse axial proxies for small object pairs
};

// Lower slab and a six-sided tapered shell. The raised reflective band is
// included in ground support and narrow phase, independent of the render mesh.
inline const Shape& marker() {
    static const Shape shape=[]{
        Shape s{{3.,.18,.12,.57,.018},.16,.71,{},{},{{.10,.28},{.34,.18},{.57,.125},{.77,.08}}};
        auto ring=[&](int n,double y,double radius,double offset){
            int start=int(s.vertices.size());
            for (int i=0;i<n;++i) {
                double a=offset+kTau*i/n;
                s.vertices.push_back({radius*std::cos(a),y-s.height,radius*std::sin(a)});
            }
            return start;
        };
        auto sides=[&](int a,int b,int n){
            for (int i=0;i<n;++i) {
                int j=(i+1)%n;
                s.faces.push_back({a+i,b+i,a+j});
                s.faces.push_back({b+i,b+j,a+j});
            }
        };
        auto cap=[&](int a,int n){
            for (int j=2;j<n;++j) s.faces.push_back({a,a+j-1,a+j});
        };
        int base=ring(4,0,.27*std::sqrt(2.),kPi/4);
        int top=ring(4,.1,.27*std::sqrt(2.),kPi/4);
        sides(base,top,4);
        cap(base,4);
        cap(top,4);
        int foot=ring(6,.1,.23,0),tip=ring(6,.86,.045,0);
        sides(foot,tip,6);
        cap(tip,6);
        int band=ring(6,.41,.161,0),rim=ring(6,.57,.122,0);
        sides(band,rim,6);
        return s;
    }();
    return shape;
}

inline Body place(const Shape& s,Plane ground,Vec3 forward) {
    Body b;
    auto& f=b.frame;
    f.y=ground.normal;
    f.z=unit(cross(forward,f.y));
    f.x=cross(f.y,f.z);
    b.center=ground.point+f.y*s.height;
    b.sleeping=true;
    return b;
}

inline Vec3 nearest(Vec3 p,Vec3 a,Vec3 b,Vec3 c) {
    const auto ab=b-a,ac=c-a,ap=p-a;
    const double u=dot(ab,ap),v=dot(ac,ap);
    if (u<=0 && v<=0) return a;
    const double w=dot(ab,p-b),x=dot(ac,p-b);
    if (w>=0 && x<=w) return b;
    const double k=u*x-w*v;
    if (k<=0 && u>=0 && w<=0) return a+ab*(u/(u-w));
    const double y=dot(ab,p-c),z=dot(ac,p-c);
    if (z>=0 && y<=z) return c;
    const double h=y*v-u*z;
    if (h<=0 && v>=0 && z<=0) return a+ac*(v/(v-z));
    const double g=w*z-y*x;
    if (g<=0 && x>=w && y>=z) return b+(c-b)*((x-w)/(x-w+y-z));
    return a+(ab*h+ac*k)*(1/(g+h+k));
}

struct Hit { Vec3 point; Vec2 normal; double fraction,rise; };

// Sweep a round contact volume against the actual oriented surface. Distance
// to the surface bounds the safe advance, even when both endpoints miss.
inline bool sweep(const Shape& s,const Body& b,Vec3 from,Vec3 to,double radius,Hit& hit) {
    const auto start=b.frame.local(from-b.center), delta=b.frame.local(to-from);
    const double travel=std::sqrt(norm2(delta));
    double t=0;
    for (int step=0;step<32 && t<=1;++step) {
        auto p=start+delta*t;
        Vec3 q;
        double best=INFINITY;
        for (auto [i,j,k]:s.faces) {
            auto a=nearest(p,s.vertices[i],s.vertices[j],s.vertices[k]);
            if (double d=norm2(p-a);d<best) {best=d;q=a;}
        }
        double gap=std::sqrt(best)-radius;
        if (gap<1e-6) {
            auto d=b.frame.world(p-q);
            const double dy=d.y;
            d.y=0;
            if (norm2(d)<1e-12) return false;
            const double rise=dy/std::sqrt(norm2(d));
            d=unit(d);
            hit={b.center+b.frame.world(q),{d.x,d.z},t,rise};
            return true;
        }
        if (gap>travel*(1-t)) return false;
        t+=gap/travel;
    }
    return false;
}

template<class Ground>
void integrate(Body& b,const Shape& s,double dt,double gravity,Ground ground) {
    for (int i=0;i<2 && !b.sleeping;++i) {
        auto previous=b;
        b.velocity.y-=gravity*dt*.5;
        b.drift(s.material,dt*.5);
        if constexpr (requires { ground.resolve(b,s,previous,dt); })
            ground.resolve(b,s,previous,dt*.5);
        else support(b,s.material,s.vertices,ground(b.center),dt*.5);
    }
}

template<class Ground>
void project(Body& b,const Shape& shape,Vec3 to,double radius,Ground ground,bool collide) {
    if (b.sleeping) return;
    auto previous=b;
    if (collide) for (int pass=0;pass<3;++pass) {
        bool clear=true;
        for (int i:{0,1}) {
            Hit hit;
            auto p=to+Vec3{0,-.4*i,0};
            double r=radius-.2*i;
            if (!sweep(shape,b,p,p,r,hit)) continue;
            auto d=p-hit.point;
            double gap=std::sqrt(std::max(0.,r*r-d.y*d.y))-std::hypot(d.x,d.z);
            if (gap<=1e-6) continue;
            b.center=b.center-Vec3{hit.normal.x,0,hit.normal.z}*gap;
            clear=false;
        }
        if (clear) break;
    }
    if constexpr (requires { ground.resolve(b,shape,previous,0.); }) {
        ground.resolve(b,shape,previous,0.);
    } else {
        auto plane=ground(b.center);
        double gap=0;
        for (auto v:shape.vertices) gap=std::min(gap,dot(b.center+b.frame.world(v)-plane.point,plane.normal));
        b.center=b.center-plane.normal*gap;
    }
}

// One contact per pair, at the deepest horizontal overlap. Slop is
// removed from positions, never converted to an extra velocity.
inline bool pair(Body& a,const Shape& sa,Body& b,const Shape& sb) {
    if ((a.sleeping && b.sleeping) || norm2(a.center-b.center)>std::pow(sa.radius+sb.radius,2)) return false;
    double depth=0;
    Vec3 point,n;
    for (auto u:sa.hull) for (auto v:sb.hull) {
        auto x=a.center+a.frame.y*(u.height-sa.height),y=b.center+b.frame.y*(v.height-sb.height);
        auto d=x-y;
        double r=u.radius+v.radius;
        if (norm2(d)>=r*r) continue;
        const double l=std::sqrt(d.x*d.x+d.z*d.z);
        const double gap=std::sqrt(r*r-d.y*d.y)-l;
        if (l<1e-8 || gap<=depth) continue;
        n={d.x/l,0,d.z/l};
        point=y+d*(v.radius/r);
        depth=gap;
    }
    if (depth<=1e-6) return false;
    auto j=exchange(a,sa.material,b,sb.material,point,{n.x,n.z},.025,.24);
    if (j.normal<=0 && (a.sleeping || b.sleeping)) return false;
    const double total=sa.material.mass+sb.material.mass;
    a.center=a.center+n*(depth*sb.material.mass/total);
    b.center=b.center-n*(depth*sa.material.mass/total);
    return true;
}

struct Instance {
    int id, cycle;
    Body body;
    double last=-INFINITY;
    bool hidden=false;
    contact::Impulse last_impulse{};
};
struct State {
    static constexpr int capacity=8;
    std::vector<Instance> slots;
    int peak=0, retired=0, rejected=0, strikes=0, wakes=0;
    int awake() const {
        return int(std::count_if(slots.begin(),slots.end(),[](auto& i){return !i.body.sleeping;}));
    }
    Instance* find(int id) {
        for (auto& i:slots) if (i.id==id) return &i;
        return nullptr;
    }
    Instance* add(int id,int cycle,Body body) {
        if (slots.size()>=capacity) { ++rejected; return nullptr; }
        slots.reserve(capacity);
        return &slots.emplace_back(Instance{id,cycle,body});
    }
    template<class Expired>
    void retire(Expired expired) { retired+=int(std::erase_if(slots,expired)); }
};
} // namespace forzero::light
