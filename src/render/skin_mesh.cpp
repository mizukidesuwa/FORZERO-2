#include "render/skin_mesh.hpp"
#include "race/arcade.hpp"
#include "render/skin_geometry.hpp"
#include "render/mesh_pack.hpp"
#include "render/bike_motion.hpp"
#include "render/trail_pose.hpp"

namespace forzero {
namespace {
using namespace skin;

struct Emit {
    RiderLimbsMesh& mesh;
    const Part& p;
    unsigned index() const {return unsigned(mesh.vertices.size()/11);}
    void vertex(V a,V n,V c) {
        auto& data=mesh.vertices;
        data.insert(data.end(),{float(a.x),float(a.y),float(a.z),float(n.x),float(n.y),float(n.z),
            float(c.x),float(c.y),float(c.z),float(p.finish),float(p.intensity)});
    }
    void tri(unsigned a,unsigned b,unsigned c){mesh.indices.insert(mesh.indices.end(),{a,b,c});}
    void surface(const auto& transform){
        for(auto& f:p.faces){
            V a=transform(p.points[f.a]),b=transform(p.points[f.b]),c=transform(p.points[f.c]);
            V n=unit(cross(b-a,c-a));
            auto i=index();
            vertex(a,n,p.tint.empty()?f.color:p.tint[f.a]);
            vertex(b,n,p.tint.empty()?f.color:p.tint[f.b]);
            vertex(c,n,p.tint.empty()?f.color:p.tint[f.c]);
            tri(i,i+1,i+2);
        }
    }
    void tube(V a,V b,double r,double r2,V color,int sides){
        V axis=unit(b-a),u=unit(cross(axis,std::abs(axis.y)>.85?V{0,0,1}:V{0,1,0})),v=cross(axis,u);
        double taper=(r-r2)/std::max(.001,len(b-a));
        auto start=index();
        for(int i=0;i<=sides;i++){
            double angle=kTau*i/sides;
            V x=u*std::cos(angle)+v*std::sin(angle),n=unit(x+axis*taper);
            vertex(a+x*r,n,color);vertex(b+x*r2,n,color);
            auto j=start+2*i;
            if(i){tri(j-2,j,j+1);tri(j-2,j+1,j-1);}
        }
        for(int end:{0,1}){
            V n=axis*(end?1:-1),c=end?b:a;
            auto base=index();
            vertex(c,n,color);
            for(int i=0;i<=sides;i++){
                double angle=kTau*i/sides;
                vertex(c+(u*std::cos(angle)+v*std::sin(angle))*(end?r2:r),n,color);
                if(i)tri(base,base+i+1-end,base+i+end);
            }
        }
    }
    void ball(V center,double yaw,double roll){
        int lon=p.sides,lat=int(std::ceil(lon*.6));
        auto base=index();
        for(int j=0;j<=lat;j++){
            double y=std::cos(kPi*j/lat),rad=std::sin(kPi*j/lat);
            for(int i=0;i<=lon;i++){
                double x=rad*std::cos(kTau*i/lon),z=rad*std::sin(kTau*i/lon);
                V n=unit({x/p.size.x,y/p.size.y,z/p.size.z});
                vertex(center+rotate({x*p.size.x,y*p.size.y,z*p.size.z},roll,yaw),rotate(n,roll,yaw),p.color);
                if(i&&j){
                    unsigned d=base+j*(lon+1)+i,a=d-lon-2;
                    if(j>1)tri(a,a+1,d);
                    if(j<lat)tri(a,d,d-1);
                }
            }
        }
    }
    void box(V center,V size,V color,bool beveled=false,double yaw=0,double roll=0){
        double bevel=beveled?.16*std::min({size.x,size.y,size.z}):0;
        auto corner=[&](std::array<int,3> sign,int face){
            return V{sign[0]*(size.x*.5-(face==0?0:bevel)),sign[1]*(size.y*.5-(face==1?0:bevel)),
                     sign[2]*(size.z*.5-(face==2?0:bevel))};
        };
        auto panel=[&](std::array<V,4> pts,int count=4){
            V n=unit(cross(pts[1]-pts[0],pts[2]-pts[0]));
            if(dot(pts[0],n)<0){std::reverse(pts.begin(),pts.begin()+count);n=n*(-1);}
            unsigned k=index();
            for(int j=0;j<count;j++)vertex(center+rotate(pts[j],roll,yaw),rotate(n,roll,yaw),color);
            tri(k,k+1,k+2);if(count==4)tri(k,k+2,k+3);
        };
        for(int axis=0;axis<3;axis++){
            int a=(axis+1)%3,b=(axis+2)%3;
            auto pt=[&](int sign,int u,int v,int f){
                std::array<int,3> d{};d[axis]=sign;d[a]=u;d[b]=v;return corner(d,f);
            };
            for(int s:{-1,1})panel({pt(s,-1,-1,axis),pt(s,1,-1,axis),pt(s,1,1,axis),pt(s,-1,1,axis)});
            if(beveled)for(int u:{-1,1})for(int v:{-1,1})panel({pt(-1,u,v,a),pt(1,u,v,a),pt(1,u,v,b),pt(-1,u,v,b)});
        }
        if(beveled)for(int x:{-1,1})for(int y:{-1,1})for(int z:{-1,1}){
            std::array<int,3> d{x,y,z};
            panel({corner(d,0),corner(d,1),corner(d,2)},3);
        }
    }
};

V knee(V hip,V ankle){
    V dir=unit({ankle.x-hip.x,ankle.y-hip.y,0});
    double d=clamp(std::hypot(ankle.x-hip.x,ankle.y-hip.y),.12,.803);
    double along=(.402*.402-.405*.405+d*d)/(2*d);
    double bend=std::sqrt(std::max(0.,.402*.402-along*along));
    return {hip.x+dir.x*along-dir.y*bend,hip.y+dir.y*along+dir.x*bend,
            (hip.z+ankle.z)*.5+signum(hip.z)*.018};
}
V elbow(V upper,V grip,double side){
    V d=grip-upper,pole{-.4,-.9,side*.35};
    double length=std::max(.001,len(d)),reach=std::min(length,.62);
    double mid=(.30*.30-.32*.32+reach*reach)/(2*reach);
    V axis=d*(1/length);
    return lerp(upper,grip,clamp(mid/reach,0,1))+unit(pole-axis*dot(axis,pole))*std::sqrt(std::max(0.,.09-mid*mid));
}

// Explicit bindings supersede conventional ids. Missing or disconnected chains
// retain the original span-based animation, with no added limbs.
struct Limb {
    const Part *upper=nullptr,*lower=nullptr,*end=nullptr;
    double lo=99,hi=-99,span=0,angle=0,yaw=0,roll=0;
    V a,b,c,start,joint,target,delta,shoe;
    bool arm=false,fit=false;
    void include(const Part& p){
        auto axis=[&](V v){return arm?v.x:v.y;};
        if(p.primitive=="tube"){
            lo=std::min({lo,axis(p.from),axis(p.to)});hi=std::max({hi,axis(p.from),axis(p.to)});
        } else {
            double half=axis(p.size)*(p.primitive=="ellipsoid"?1:.5);
            lo=std::min(lo,axis(p.center)-half);hi=std::max(hi,axis(p.center)+half);
        }
        auto match=[&](const Part*& slot,const char* bind,const char* suffix){
            if((p.bind==bind&&(!slot||slot->bind!=bind))||(!slot&&p.id.ends_with(suffix)))slot=&p;
        };
        match(upper,"upper",arm?"_sleeve":"_upper_leg");
        match(lower,"lower",arm?"_forearm":"_lower_leg");
        match(end,"end",arm?"_hand":"_shoe");
    }
    void solve(double side,V pos,const Mat4& pose,bool trail,double foot,bool reverse){
        span=std::max(arm?.12:.10,hi-lo);
        if(!upper||!lower||!end||upper->primitive!="tube"||lower->primitive!="tube"||
           end->primitive=="tube"||end->primitive=="ellipsoid"||end->center.z*side<=0||
           len(upper->to-lower->from)>=.003)return;
        a=upper->from;b=lower->from;c=lower->to;
        start=mat4_transform_point(pose,a);
        if(arm){
            if(!(a.x<b.x&&b.x<end->center.x&&len(c-end->center)<.003))return;
            c=end->center;target=pos;joint=elbow(start,target,side);
        } else {
            if(!(a.y>b.y&&b.y>c.y&&end->center.y<=c.y&&!end->yaw&&len(c-end->center)<.12))return;
            roll=trail?0:mix(end->roll+.12*std::sin(angle)-.07,0,reverse?foot:0);
            shoe=pos-rotate({trail?0:end->size.x*.18,-end->size.y*.5,0},roll,0);
            target=shoe+rotate(c-end->center,roll-end->roll,0);
            joint=knee(start,target);
        }
        fit=true;
    }
    double weight(V v) const{return clamp((arm?v.x-lo:hi-v.y)/span,0,1);}
    V project(V point,const Mat4& pose,bool trail) const{
        if(fit){
            if(!arm&&point.y<=c.y)return shoe+rotate(point-end->center,roll-end->roll,0);
            bool first=arm?point.x<b.x:point.y>=b.y;
            V u=first?a:b,v=first?b:c;
            double t=clamp(arm?(point.x-u.x)/(v.x-u.x):(point.y-u.y)/(v.y-u.y),0,1);
            return lerp(first?start:joint,first?joint:target,t)+(point-lerp(u,v,t));
        }
        if(!arm&&trail)return point;
        double w=weight(point);
        V anchor=mat4_transform_point(pose,point);
        if(arm)return lerp(anchor,point+delta,w);
        double orbit=clamp(span*.24,.045,.158*.88),bend=std::max(0.,std::sin(angle))*orbit*.55*4*w*(1-w);
        return lerp(anchor,point+V{orbit*std::cos(angle),orbit*std::sin(angle),0},w)+V{bend,bend*.25,0};
    }
};
}

void build_skin_mesh(RiderLimbsMesh& out,const RiderSkin& skin,const Rider& rider,
                     const Mat4& steer,bool trail,double pitch,const Vec3& grip) {
    out.indices.clear();out.vertices.clear();
    auto& parts=skin.geometry->parts;
    double spin=trail?-rider.travel/.317:rider.pedal_phase?rider.pedal_phase:-rider.travel/.347/2.6;
    bool reverse=rider.airtime==0&&rider.speed<-.05;
    double foot=trail?std::ceil(clamp(rider.foot_step,0.,1.)*5)/5:
        std::max(rider.foot_step,reverse?clamp(-rider.speed/.4,0.,1.):0.);
    double stride=-rider.travel*kTau/1.2;
    double bob=.009*std::cos(spin*2)+rider.stand*.012*std::sin(spin)+(reverse?foot*(.008*std::cos(2*stride)-.035):0);
    V shift={-.222+rider.tuck*.105+rider.stand*.07,.99+bob+rider.stand*.165,0};
    const auto pose=trail?Mat4{}:mat4_multiply(mat4_placement(shift,clamp(rider.lean*.28,-.22,.22),0,-.36*rider.tuck+.055*rider.stand),mat4_placement({.222,-.99,0}));
    out.body_pose=pose;
    const auto steering=trail?mat4_multiply(trail_support_pitch(pitch),steer):steer;
    const V mount=trail?V{float(-.048),float(-.147),0}:V{};
    Limb limbs[4];
    limbs[0].arm=limbs[1].arm=true;
    for(auto& p:parts)if(p.role>=0)limbs[p.role].include(p);
    for(int i=0;i<2;i++){
        double side=i?1:-1;
        auto& arm=limbs[i];auto& leg=limbs[i+2];
        V handle=trail?V{.429,1.052,side*.277}:V{grip.x,grip.y+.016,side*grip.z};
        V hand=mat4_transform_point(steering,handle);
        arm.delta=hand-handle;arm.yaw=std::atan2(-arm.delta.z,std::max(.08,handle.x+.222));
        arm.solve(side,hand-mount,pose,trail,foot,reverse);
        leg.angle=spin+(i?0:kPi);
        V target;
        if(trail)target=V{mix(-.183,-.09,foot),.412*(1-foot),mix(.158,.276,foot)*side}-mount;
        else {
            V pedal{-.062+.158*std::cos(leg.angle),.374+.158*std::sin(leg.angle),side*.146};
            Part crank;
            Emit e{out,crank};
            e.tube({-.062,.374,side*.076},{pedal.x,pedal.y,side*.103},.020,.017,V{180,186,171}*(1./255),8);
            e.tube({pedal.x,pedal.y,side*.095},{pedal.x,pedal.y,side*.189},.011,.011,V{107,124,112}*(1./255),9);
            e.box(pedal,{.108,.028,.106},V{53,71,66}*(1./255));
            e.box({pedal.x,pedal.y,side*.2},{.068,.018,.010},V{209,160,90}*(1./255));
            V ground=reverse?V{-.12+side*.19*std::sin(stride),.095*std::max(0.,-side*std::cos(stride))-.014,side*.25}:V{-.09,0,side*.23};
            target=lerp(pedal,ground,foot)+V{0,.014,0};
        }
        leg.solve(side,target,pose,trail,foot,reverse);
    }
    for(auto& p:parts){
        Emit emit{out,p};
        auto limb=p.role<0?nullptr:&limbs[p.role];
        auto project=[&](V v){
            if(limb)return mount+limb->project(v,pose,trail);
            for(auto& joint:p.chain){
                V d=v-joint.pivot;
                double a=joint.amount*std::sin(spin+joint.phase),s=std::sin(a),c=std::cos(a);
                if(joint.axis==0)v=joint.pivot+V{d.x,d.y*c-d.z*s,d.y*s+d.z*c};
                else if(joint.axis==1)v=joint.pivot+V{d.x*c+d.z*s,d.y,d.z*c-d.x*s};
                else v=joint.pivot+rotate(d,a,0);
            }
            return mount+mat4_transform_point(pose,v);
        };
        if(p.primitive=="tube"){emit.tube(project(p.from),project(p.to),p.radius,p.radius2,p.color,p.sides);continue;}
        V center=project(p.center);
        if(!p.faces.empty()){
            if(limb)emit.surface([&](V v){return center+(v-p.center);});
            else emit.surface(project);
            continue;
        }
        double yaw=p.yaw,roll=p.roll;
        if(limb){
            if(limb->arm&&limb->weight(p.center)>.65)yaw+=limb->yaw;
            if(!limb->arm){
                if(limb->fit&&limb->end==&p)roll=limb->roll;
                else if(!trail&&limb->weight(p.center)>.72)roll+=.12*std::sin(limb->angle)-.07;
            }
        }
        if(!limb&&!trail){
            // Static body pieces rotate about the same hip as the shoulders.
            auto start=out.vertices.size();
            if(p.primitive=="ellipsoid")emit.ball({},yaw,roll);
            else emit.box({},p.size,p.color,p.primitive=="bevel-box",yaw,roll);
            for(std::size_t i=start;i<out.vertices.size();i+=11)for(int k:{0,3}){
                auto* v=out.vertices.data()+i+k;
                auto& m=pose.m;
                V t=V{m[0],m[1],m[2]}*v[0]+V{m[4],m[5],m[6]}*v[1]+V{m[8],m[9],m[10]}*v[2];
                if(!k)t=t+center;
                v[0]=float(t.x);v[1]=float(t.y);v[2]=float(t.z);
            }
        } else if(p.primitive=="ellipsoid")emit.ball(center,yaw,roll);
        else emit.box(center,p.size,p.color,p.primitive=="bevel-box",yaw,roll);
    }
}
#include "skin_grips.inl"
#include "arcade_cast.inl"
#include "skin_views.inl"
} // namespace forzero
