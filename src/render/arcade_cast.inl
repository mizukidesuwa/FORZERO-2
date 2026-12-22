// FORZERO-6 standingRider. Reuse the native skin primitives and two-joint
// solver. The original suit has extra sleeve and sock segments.
namespace {
const auto& arcade_kit() {
    static const auto standard=[] {
        std::vector<Part> parts;
        auto add=[&](const char* id,int role,V color,V from,V to,double r,double r2,V center,V size,double roll) {
            Part p;
            p.id=id; p.role=role; p.primitive=r?"tube":"bevel-box"; p.color=color;
            p.from=from; p.to=to; p.radius=r; p.radius2=r2; p.center=center; p.size=size; p.roll=roll;
            parts.push_back(p);
        };
#include "arcade_kit.inc"
        return parts;
    }();
    return standard;
}

// createTrailTubes joins both segments at the bisector, including the
// exposed cuff when consecutive radii differ. Independent caps leave holes.
void suit_chain(RiderLimbsMesh& out,const Limb& limb,int role,const Mat4& pose) {
    using Ring=std::array<V,7>;
    const Part blank;
    Emit e{out,blank};
    struct Link { V a,b,axis,color; double r1,r2; };
    std::array<Link,4> links{};
    int n=0;
    for(const auto& q:arcade_kit())if(q.role==role && q.primitive=="tube") {
        auto a=limb.project(q.from,pose,true),b=limb.project(q.to,pose,true);
        links[n++]={a,b,unit(b-a),q.color,q.radius,q.radius2};
    }
    auto ring=[](V p,V axis,double r) {
        V u=unit(cross(axis,std::abs(axis.z)>.9?V{0,1,0}:V{0,0,1})),v=cross(axis,u);
        Ring points;
        for(unsigned i=0;i<points.size();++i) {
            double a=i*kTau/points.size();
            points[i]=p+(u*std::cos(a)+v*std::sin(a))*r;
        }
        return points;
    };
    auto join=[&](const Ring& a,const Ring& b,V color) {
        for(unsigned i=0;i<a.size();++i) {
            unsigned j=(i+1)%a.size(),k=e.index();
            V normal=unit(cross(a[j]-a[i],b[i]-a[i]));
            for(auto point:{a[i],a[j],b[j],b[i]})e.vertex(point,normal,color);
            e.tri(k,k+1,k+2); e.tri(k,k+2,k+3);
        }
    };
    auto lid=[&](const Ring& a,V normal,V color) {
        unsigned k=e.index();
        for(auto point:a)e.vertex(point,normal,color);
        for(unsigned i=2;i<a.size();++i)e.tri(k,k+i-1,k+i);
    };
    auto start=ring(links[0].a,links[0].axis,links[0].r1);
    lid(start,links[0].axis*(-1),links[0].color);
    for(int i=0;i<n;i++) {
        const auto& l=links[i];
        const auto axis=i+1==n?l.axis:unit(l.axis+links[i+1].axis);
        auto end=ring(l.b,axis,l.r2);
        join(start,end,l.color);
        if(i+1==n)lid(end,axis,l.color);
        else if(l.r2==links[i+1].r1)start=end;
        else {
            start=ring(l.b,axis,links[i+1].r1);
            join(end,start,l.r2>links[i+1].r1?l.color:links[i+1].color);
        }
    }
}

void standing(RiderLimbsMesh& out,const RiderLimbsMesh& torso,const RiderLimbsMesh& head,
              const RiderSkin* skin,const arcade::Pose& p,const Mat4& floor,int tint) {
    const auto& parts=skin?skin->geometry->parts:arcade_kit();
    const auto first=out.vertices.size();
    const auto body=mat4_multiply(mat4_placement({.016,.855-p.dip,p.weight},-.07*p.weight,p.turn,
        (skin?.22:.53)-.65*p.dip),mat4_placement({.222,-.99,0}));
    V pivot{.184,1.477,0};
    Limb limbs[4];
    limbs[0].arm=limbs[1].arm=true;
    for(auto& part:parts) {
        if(part.id=="head")pivot=part.center;
        if(part.role>=0)limbs[part.role].include(part);
    }
    const auto face=mat4_multiply(body,mat4_multiply(mat4_placement(pivot,0,p.look,skin?-.24:-.49-p.dip),
                                                     mat4_placement(pivot*(-1))));
    if(!skin) {
        auto append=[&](const RiderLimbsMesh& mesh,const Mat4& transform) {
            const auto start=out.vertices.size();
            out.vertices.insert(out.vertices.end(),mesh.vertices.begin(),mesh.vertices.end());
            for(auto i:mesh.indices)out.indices.push_back(unsigned(start/11)+i);
            transform_grip(out,start,transform);
        };
        append(torso,body); append(head,face);
    }
    for(int i=0;i<4;++i) {
        auto& l=limbs[i];
        const int side=i%2?1:-1;
        const V target=l.arm?p.hands[i]:V{.06+side*.075,l.end?l.end->size.y/2:.05,side*.195};
        l.solve(side,target,body,true,0,false);
        if(l.fit)continue;
        if(l.upper && l.lower && l.end && l.upper->primitive=="tube" && l.lower->primitive=="tube") {
            auto c=l.lower->to;
            if(!l.arm)for(auto& q:parts)if(q.role==i && q.id.ends_with("_ankle"))c=q.to;
            l.a=l.upper->from; l.b=l.lower->from; l.c=l.arm?l.end->center:c;
            if(l.arm?(l.a.x<l.b.x && l.b.x<l.c.x):(l.a.y>l.b.y && l.b.y>l.c.y)) {
                l.start=mat4_transform_point(body,l.a);
                l.shoe=target;
                l.target=l.arm?target:target+rotate(c-l.end->center,-l.end->roll,0);
                l.joint=l.arm?elbow(l.start,target,side):knee(l.start,l.target);
                l.fit=true;
            }
        }
        auto anchor=l.end?l.end->center:l.arm?V{l.hi,1.05,side*.23}:V{.08,l.lo,side*.14};
        l.delta=target-anchor;
    }
    if(!skin)for(int i=0;i<4;i++)suit_chain(out,limbs[i],i,body);
    for(auto& q:parts) {
        if(!skin && q.primitive=="tube")continue;
        Emit e{out,q};
        auto* l=q.role<0?nullptr:&limbs[q.role];
        const auto& model=q.id=="head"||q.anchor=="head"?face:body;
        auto map=[&](V v) {
            if(!l)return mat4_transform_point(model,v);
            if(!l->fit)return lerp(mat4_transform_point(body,v),v+l->delta,l->weight(v));
            return l->project(v,body,true);
        };
        if(q.primitive=="tube") {
            e.tube(map(q.from),map(q.to),q.radius,q.radius2,q.color,q.sides);
        } else if(!q.faces.empty()) {
            e.surface(map);
        } else {
            const auto start=out.vertices.size();
            const auto center=l?map(q.center):q.center;
            const double roll=l && !l->arm && l->end==&q?0:q.roll;
            if(q.primitive=="ellipsoid")e.ball(center,q.yaw,roll);
            else e.box(center,q.size,q.color,q.primitive=="bevel-box",q.yaw,roll);
            if(!l)transform_grip(out,start,model);
        }
    }
    transform_grip(out,first,floor);
    if(tint)for(auto i=first+6;i<out.vertices.size();i+=11) {
        auto* c=out.vertices.data()+i;
        if(c[2]<=c[1] || c[2]<.38f)continue;
        c[0]=c[2]*1.13f; c[1]=c[2]*(tint==2?.78f:.44f); c[2]*=tint==2?.22f:.64f;
    }
}

void cabinet_lights(RiderLimbsMesh& out,const arcade::Pose& pose,double z,double t,bool partner) {
    const Part blank;
    Emit e{out,blank};
    const auto mint=rgb(0x56ffdc),gold=rgb(0xffbf57),pink=rgb(0xff688d),black=rgb(0x10152b);
    auto arc=[&](double x,double y,double dz,double r,double a,double span,double width,V color) {
        const int n=int(std::ceil(span*9));
        for(int i=0;i<=n;++i) {
            const double b=a+span*i/n;
            const auto j=e.index();
            for(double radius:{r,r-width})e.vertex({x,y+radius*std::sin(b),z+dz+radius*std::cos(b)},{-1,0,0},color);
            if(i) { e.tri(j-2,j,j+1); e.tri(j-2,j+1,j-1); }
        }
    };
    for(int s:{-1,1})for(int i=0;i<4;++i) {
        const double a=t*1.15*s+i*1.57,r=.06+.245*std::fmod(t*.84+i*.25,1.),b=kPi*(.25*i+.625)+(s<0?kPi:0.);
        const auto c=s<0?mint:pink;
        arc(.632,1.355,0,.08+i*.056,a,.95,.009,c);
        arc(.626,1.355+r*std::sin(b),r*std::cos(b),.025,0,kTau,.008,c);
        arc(.625,1.355,0,.56,a,.47,.009,i%2?c:gold);
    }
    for(int i=0;i<pose.count;++i) {
        const auto hit=pose.hits[i];
        const auto pad=arcade::pads[hit.pad];
        const double k=hit.age/.26;
        arc(.579,pad.y,pad.z,.104+k*.1,.07,6.14,.019*(1-k),hit.pad<4?mint:gold);
        if(k<.59)e.box({.602,pad.y,z+pad.z},{.009,.109,.123},rgb(0xfffced));
        for(int j=0;j<6;++j) {
            const double a=j*1.047,b=.122+.106*k;
            e.box({.543,pad.y+b*std::cos(a),z+pad.z+b*std::sin(a)},{.012,.032*(1-k),.01},gold);
        }
    }
    if(!partner && t>14.08 && t<14.72)for(double a:{-.785,.785})
        e.tube({.588,1.292,z+.086*std::sin(a)},{.588,1.424,z-.086*std::sin(a)},.014,.014,pink,5);
    if(pose.phone>.22) {
        const auto h=pose.hands[1]+V{0,0,z};
        e.box(h+V{.019,.065,0},{.026,.169,.087},black,true,-.38,.45);
        e.box(h+V{.002,.065,.008},{.006,.143,.077},mint,false,-.38,.45);
        for(int i=0;i<3;++i)e.box(h+V{-.015+i*.012,.041+i*.029,.014},{.009,.013,.054},black,false,-.38,.45);
    }
}
}

void build_arcade_cast(RiderLimbsMesh& out,const RiderLimbsMesh& torso,const RiderLimbsMesh& head,
                       const RiderSkin* skin,double t,bool replay) {
    out.indices.clear(); out.vertices.clear();
    arcade::Pose guest;
    guest.hands={V{.08,.79,-.22},V{.12,.79,.22}};
    guest.weight=.03; guest.dip=.015; guest.turn=-.32; guest.look=-.04;
    standing(out,torso,head,nullptr,guest,mat4_placement({-.61,.012,-1.99},0,-.68),2);
    for(bool partner:{false,true}) {
        const double z=partner?-.635:.635;
        auto p=arcade::pose(t,replay,partner);
        cabinet_lights(out,p,z,t,partner);
        for(auto& h:p.hands)h.y-=.075;
        standing(out,torso,head,partner?nullptr:skin,p,mat4_placement({0,.075,z}),partner);
    }
}
