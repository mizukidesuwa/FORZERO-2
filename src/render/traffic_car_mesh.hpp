#pragma once

#include "render/traffic_cars.hpp"
#include "render/mesh_pack.hpp"

namespace forzero::cars {
// Built once at traffic upload. No generated indices enter map or replay data.
// UV.x is the paint mask. UV.y selects glass (2), rubber (3), front/rear
// lights (4/5). The spoke disc uses wheel-local UVs centred on (0,8).
struct FinishColor { unsigned rgb; float surface=0; };
class Coachwork {
    static constexpr FinishColor paint{0xffffff,1}, shade{0xd1d1d1,1}, sill{0x969696,1};
    static constexpr FinishColor glass{0x304753,2}, tyre{0x28292c,3}, trim{0x182027,0}, alloy{0xc4cbcd,0}, iron{0x515d62,0};
    SubmeshData& mesh;
    Style style;
    const Body& b;
    double L,W,A,H,B,R;
    void face(Vec3 a,Vec3 c,Vec3 d,Vec3 e,Vec3 out,FinishColor color) {
        using namespace rigid;
        auto n=unit(cross(c-a,d-a));
        if (dot(n,out)<0) { std::swap(c,e); n=n*(-1); }
        const auto rgb=color.rgb;
        const auto i=mesh.vertex_count;
        for (auto p:{a,c,d,e})
            mesh.vertices.insert(mesh.vertices.end(),{float(p.x),float(p.y),float(p.z),float(n.x),float(n.y),float(n.z),
                float(rgb>>16)/255,float(rgb>>8&255)/255,float(rgb&255)/255,color.surface==1?1.f:0.f,color.surface});
        mesh.indices.insert(mesh.indices.end(),{i,i+1,i+2,i,i+2,i+3});
        mesh.vertex_count+=4;
        mesh.index_count+=6;
    }
    void box(Vec3 p,Vec3 half,FinishColor col) {
        using namespace rigid;
        Vec3 x{half.x,0,0},y{0,half.y,0},z{0,0,half.z};
        for (double s:{-1.,1.}) {
            auto wall=[&](Vec3 u,Vec3 v,Vec3 w) {
                Vec3 q=p+w*s;
                face(q-u-v,q+u-v,q+u+v,q-u+v,w*s,col);
            };
            wall(x,y,z); wall(y,z,x); wall(z,x,y);
        }
    }
    void wheel(double x,double s) {
        const Vec3 side{0,0,s};
        const double z=W+.017,inner=z-.192;
        auto point=[&](double t,double r,double depth) {
            return Vec3{x+R*r*std::cos(t),R+R*r*std::sin(t),depth*s};
        };
        // Twelve-sided tread with vertices at both tangencies. A recessed
        // rim and alternating cast spokes stay readable without textures.
        for(int i=0;i<12;++i) {
            const double u=i*kTau/12,v=(i+1)*kTau/12,mid=(u+v)*.5;
            const Vec3 radial{std::cos(mid),std::sin(mid),0};
            face(point(u,1,inner),point(v,1,inner),point(v,1,z-.017),point(u,1,z-.017),radial,tyre);
            auto ring=[&](double r,double depth,double r2,double depth2,FinishColor c) {
                face(point(u,r,depth),point(v,r,depth),point(v,r2,depth2),point(u,r2,depth2),side,c);
            };
            ring(1,z-.017,.90,z,tyre);
            const double rim=style==Utility || style==Van?.55:style==Coupe?.76:.66;
            ring(.90,z,rim,z,tyre);
            ring(rim,z,rim-.09,z+.004,style==Utility?iron:alloy);
            const auto first=mesh.vertices.size();
            ring(rim-.09,z+.004,.19,z+.009,style==Utility?iron:alloy);
            for(auto j=first;j<mesh.vertices.size();j+=11) {
                mesh.vertices[j+9]=float((mesh.vertices[j]-x)/R);
                mesh.vertices[j+10]=float(8+(mesh.vertices[j+1]-R)/R);
            }
            ring(.19,z+.009,.01,z+.01,trim);
            face(point(u,1,inner),point(v,1,inner),point(v,.01,inner),point(u,.01,inner),{0,0,-s},tyre);
        }
    }
    void flank(double s) {
        const Vec3 side{0,0,s};
        const double arch=R+.042, low=R*.59, shoulder=B-.075;
        const bool clad=style==Utility || style==Crossover || style==Pickup;
        auto strip=[&](double x1,double x2) {
            face({x1,low,W*s},{x2,low,W*s},{x2,shoulder,W*s},{x1,shoulder,W*s},side,paint);
            face({x1,low,W*s},{x2,low,W*s},{x2,low-.047,(W-.043)*s},{x1,low-.047,(W-.043)*s},side,clad?trim:sill);
        };
        strip(-L+.09,-A-arch); strip(-A+arch,A-arch); strip(A+arch,L-.09);
        for (double x:{-A,A}) {
            wheel(x,s);
            for(int i=0;i<8;++i) {
                auto p=[&](int j,double r,double z) {
                    return Vec3{x+r*std::cos(j*kPi/8),R+r*std::sin(j*kPi/8),s*z};
                };
                const auto a=p(i,arch,W),c=p(i+1,arch,W);
                face(a,c,{c.x,shoulder,W*s},{a.x,shoulder,W*s},side,paint);
                face(a,c,p(i+1,arch-.023,W+.014),p(i,arch-.023,W+.014),side,clad?trim:shade);
            }
        }
        const double edge=W-.069;
        face({-L+.09,shoulder,W*s},{L-.09,shoulder,W*s},{L-.09,B,edge*s},{-L+.09,B,edge*s},side,paint);
        const double rear=b.back*L,front=b.front*L;
        // Window cut lines lie on a single tapered plane. Fit each pane
        // between physical pillars, including the panel van's blind rear.
        auto pane=[&](double l,double r,double l2,double r2,FinishColor c) {
            face({l,B,edge*s},{r,B,edge*s},{r2,H-.055,edge*.865*s},{l2,H-.055,edge*.865*s},side,c);
        };
        const double rb=b.roof_back*L,rf=b.roof_front*L;
        const bool single=style==Coupe || style==Pickup;
        const double divider=style==Van?.15*L:style==People?.06*L:-.035*L;
        const double tail=style==Van?divider:rear+.135,top=style==Van?divider:rb+.117;
        pane(rear,tail,rb,top,paint);
        if (!single && style!=Van) {
            const bool third=style==Estate || style==People || style==Crossover || style==Utility;
            if (third) {
                pane(tail,-.52*L,top,-.49*L,glass);
                pane(-.52*L,-.47*L,-.49*L,-.44*L,trim);
            }
            pane(third?-.47*L:tail,divider-.041,third?-.44*L:top,divider-.041,glass);
            pane(divider-.041,divider+.041,divider-.041,divider+.041,trim);
        }
        const double start=single || style==Van?tail:divider+.041;
        pane(start,front-.10,single || style==Van?top:start,rf-.087,glass);
        pane(front-.10,front,rf-.087,rf,paint);
        face({rb,H-.055,edge*.865*s},{rf,H-.055,edge*.865*s},
             {rf-.02,H,edge*.79*s},{rb+.02,H,edge*.79*s},side,paint);
        box({front-.18,B+.052,(W+.007)*s},{.069,.043,.072},trim);
        if (!single) {
            // Lower door shut line and rocker crease.
            box({divider,B*.58,(W+.001)*s},{.005,B*.303,.002},sill);
            box({0,low+.04,(W+.003)*s},{A-arch,.022,.006},clad?trim:shade);
        }
        box({start+.13,B-.116,(W+.004)*s},{.072,.015,.010},alloy);
        if(!single && style!=Van) box({tail+.15,B-.116,(W+.004)*s},{.072,.015,.010},alloy);
        if(style==Van || style==People)
            box({-.56*L,B-.138,(W+.004)*s},{.312*L,.012,.008},iron);
        if(style==Estate || style==Crossover || style==Utility)
            box({(rb+rf)*.5,H+.018,edge*.69*s},{(rf-rb)*.40,.018,.023},iron);
    }
    void end(double s) {
        const bool nose=s>0;
        const Vec3 out{s,0,0};
        const double x=s*L,edge=W-.069,low=R*.59;
        const double foot=L*(nose?b.front:b.back),roof=L*(nose?b.roof_front:b.roof_back);
        const double corner=W-.098, lip=x-.09*s, deck=B-(nose?.05:.024);
        face({x,low,-corner},{x,low,corner},{x,B-.075,corner},{x,B-.075,-corner},out,paint);
        face({x,B-.075,-corner},{x,B-.075,corner},{x,deck,corner},{x,deck,-corner},out,shade);
        face({x,deck,-corner},{x,deck,corner},{lip,B,edge},{lip,B,-edge},{0,1,0},paint);
        face({lip,B,-edge},{lip,B,edge},{foot,B,edge},{foot,B,-edge},{0,1,0},paint);
        for(double z:{-1.,1.}) {
            face({x,low,corner*z},{lip,low,W*z},{lip,B-.075,W*z},{x,B-.075,corner*z},{s,0,z},shade);
            face({x,B-.075,corner*z},{lip,B-.075,W*z},{lip,B,edge*z},{x,deck,corner*z},{s,1,z},paint);
        }
        auto screen=[&](double left,double right,FinishColor c) {
            face({foot,B,left},{foot,B,right},{roof,H-.055,right*.865},{roof,H-.055,left*.865},out,c);
        };
        const double frame=edge-(nose?.058:.095);
        screen(-edge,-frame,paint);
        screen(-frame,frame,!nose && style==Van?paint:glass);
        screen(frame,edge,paint);
        if (!nose && style==Van)
            face({foot-.004,B,-.012},{foot-.004,B,.012},{roof-.004,H-.055,.012},{roof-.004,H-.055,-.012},out,iron);
        face({roof,H-.055,-edge*.865},{roof,H-.055,edge*.865},
             {roof-.02*s,H,edge*.79},{roof-.02*s,H,-edge*.79},out,paint);
        const double bumper=low+.066;
        box({x,bumper,0},{.033,.083,corner+.012},style==Utility?trim:shade);
        box({x+s*.036,bumper,0},{.009,.051,W*.54},trim);
        const double lamp=B-(style==Utility?.221:.171);
        const bool square=style==Utility || style==Van || style==Pickup || style==Saloon;
        const double lightH=square?.071:style==Coupe?.031:.049;
        if(nose && style!=Coupe) {
            const bool tall=style==Crossover || style==Utility || style==Pickup;
            const double drop=tall?.093:.032;
            box({x+.012,lamp-drop,0},{.014,tall?.16:square?.121:.072,W*.45},trim);
            if(style==Utility) {
                for(int j=-3;j<=3;++j) box({x+.03,lamp-drop,j*W*.116},{.006,.14,.017},iron);
            } else {
                box({x+.03,lamp,0},{.006,.012,W*.441},alloy);
                if(tall || style==Saloon) box({x+.03,lamp-.083,0},{.006,.012,W*.431},iron);
            }
        }
        for (double side:{-1.,1.}) {
            const auto lens=nose?FinishColor{0xfff2d1,4}:FinishColor{0xb11b23,5};
            if(nose && style==Utility) {
                const auto lensPoint=[&](int j,double r,double depth) {
                    return Vec3{x+depth,lamp+r*std::sin(j*kTau/8),W*.664*side+r*std::cos(j*kTau/8)};
                };
                for(int j=0;j<8;++j) {
                    face(lensPoint(j,.126,0),lensPoint(j+1,.126,0),lensPoint(j+1,.098,.026),lensPoint(j,.098,.026),out,trim);
                    face(lensPoint(j,.098,.026),lensPoint(j+1,.098,.026),lensPoint(j+1,.002,.031),lensPoint(j,.002,.031),out,lens);
                }
            } else {
                const bool vertical=!nose && (style==Van || style==Estate || style==Pickup);
                const double h=vertical?.138:lightH, w=vertical?.058:W*.177;
                const double z=W*(vertical?.756:.665)*side, y=lamp-(vertical?.085:0);
                box({x+s*.009,y,z},{.015,h+.017,w+.011},trim);
                box({x+s*.028,y,z},{.009,h,w},lens);
                box({x+s*.039,y+.013,z},{.003,.011,w*.82},nose?FinishColor{0xffffff,4}:FinishColor{0xff5a39,5});
            }
            if(nose && (style==Coupe || style==Crossover || style==People))
                box({x+.012,bumper+.125,W*.681*side},{.016,.045,W*.118},trim);
            const double y=lamp+.012;
            face({x+.004*s,y-.033,corner*side},{lip,y-.023,(W+.005)*side},
                 {lip,y+.026,(W+.005)*side},{x+.004*s,y+.042,corner*side},{s,0,side},lens);
            box({lip-.063*s,lamp,side*W},{.063,.031,.006},nose?FinishColor{0xffb34c}:FinishColor{0xbf2420});
        }
        if(!nose) box({x+s*.013,lamp+.026,0},{.009,.012,W*.45},iron);
        box({x+s*.047,nose?bumper+.03:lamp-.065,0},{.008,.05,.174},nose?alloy:FinishColor{0xf5e7bb});
    }
public:
    Coachwork(SubmeshData& m,Style type,bool large) : mesh(m),style(type),b(bodies[type]),
        L((large?2.184:1.938)*(type==Hatch?.924:type==Coupe?.962:1.)),W((large?.96:.84)-.080),
        A(L*b.axle),H(b.height),B(b.belt),R(b.wheel) {}
    void build() {
        mesh.name=std::string("road_")+b.name+(W>.8?"_long":"_short");
        mesh.vertices.reserve(3100*11);
        mesh.indices.reserve(4650);
        box({0,(R*.59+B-.09)*.5,0},{L-.018,(B-.09-R*.59)*.5,W-.19},trim);
        for(double s:{-1.,1.}) { flank(s); end(s); }
        const double roof=(W-.069)*.79;
        face({b.roof_back*L+.02,H,-roof},{b.roof_front*L-.02,H,-roof},
             {b.roof_front*L-.02,H,roof},{b.roof_back*L+.02,H,roof},{0,1,0},paint);
        if(style==Pickup) {
            box({-.623*L,B+.008,0},{.324*L,.009,W-.104},trim);
            for(double s:{-1.,1.}) box({-.628*L,B+.022,s*(W-.102)},{.35*L,.024,.029},iron);
        }
    }
};
} // namespace forzero::cars
