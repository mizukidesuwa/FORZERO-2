#include "world/scenery_models.hpp"
#include <cmath>
#include <stdexcept>

namespace forzero::scenery {
namespace {

// Low-poly street furniture uses the same 11-float vertex stream, shadow
// passes and PBR lighting as imported models. All dimensions are metres.
using Color=std::uint32_t;
constexpr Color iron=0x253443, ivory=0xf0ecd8, red=0xf14b27, blue=0x225ef4, gold=0xffc143;

struct Builder {
    Prop prop;
    ExternalSubmesh& mesh;
    Builder():mesh(prop.model.submeshes.emplace_back()) { mesh.name="street"; }
    void face(std::array<Vec3,4> corners, Vec3 n, Color color) {
        auto base=std::uint32_t(mesh.vertices.size()/11);
        for (const auto& p:corners) {
            mesh.vertices.insert(mesh.vertices.end(),{float(p.x),float(p.y),float(p.z),
                float(n.x),float(n.y),float(n.z),float((color>>16)&255)/255,
                float((color>>8)&255)/255,float(color&255)/255,0,0});
        }
        for(auto i:{0,1,2,0,2,3}) mesh.indices.push_back(base+i);
    }
    void box(double x,double y,double z,double width,double height,double depth,Color c) {
        const double l=x-width/2,r=x+width/2,b=y-height/2,t=y+height/2,f=z+depth/2,a=z-depth/2;
        face({{{l,b,f},{r,b,f},{r,t,f},{l,t,f}}},{0,0,1},c);
        face({{{r,b,a},{l,b,a},{l,t,a},{r,t,a}}},{0,0,-1},c);
        face({{{r,b,f},{r,b,a},{r,t,a},{r,t,f}}},{1,0,0},c);
        face({{{l,b,a},{l,b,f},{l,t,f},{l,t,a}}},{-1,0,0},c);
        face({{{l,t,f},{r,t,f},{r,t,a},{l,t,a}}},{0,1,0},c);
        face({{{l,b,a},{r,b,a},{r,b,f},{l,b,f}}},{0,-1,0},c);
    }
    void taper(double x,double y,double z,double low,double high,double height,Color c,int sides=10) {
        auto at=[&](double a,double r,double dy) {return Vec3{x+r*std::cos(a),y+dy,z+r*std::sin(a)};};
        const double tilt=(low-high)/height, inv=1./std::hypot(1.,tilt);
        for(int i=0;i<sides;++i) {
            const double a=i*kTau/sides,b=(i+1)*kTau/sides,h=(a+b)*.5;
            face({at(b,low,0),at(a,low,0),at(a,high,height),at(b,high,height)},
                 {std::cos(h)*inv,tilt*inv,std::sin(h)*inv},c);
            if(high>0) face({at(b,high,height),at(a,high,height),{x,y+height,z},{x,y+height,z}},{0,1,0},c);
        }
    }
    void block(double x,double z,double w,double d,double h) {
        prop.blocks.push_back({x,z,w,d,0,h});
    }
    void arch() {
        for(double side:{-1.,1.}) {
            const double x=side*3.65;
            box(x,.16,0,.82,.32,.94,iron);
            box(x,2.1,0,.39,3.92,.52,blue);
            box(x,2.16,0,.41,1.2,.56,ivory);
            for(int k=0;k<3;++k) box(x,.6+k*.25,0,.42,.12,.56,gold);
            block(x,0,.82,.94,4.5);
        }
        box(0,4.24,0,8,.72,.58,iron);
        box(0,4.61,0,8.12,.14,.67,blue);
        box(0,3.87,0,7.92,.08,.61,ivory);
        for(int j=0;j<3;++j) for(int i=0;i<32;++i)
            if((i+j)%2) box((i-15.5)*.24,4.01+j*.23,0,.24,.23,.59,ivory);
    }
    void cone() {
        box(0,.045,0,.5,.09,.5,iron);
        taper(0,.09,0,.193,.14,.22,red);
        taper(0,.31,0,.14,.109,.13,ivory);
        taper(0,.44,0,.109,.068,.17,red);
        taper(0,.61,0,.068,.045,.095,ivory);
        taper(0,.705,0,.045,.026,.08,red);
        block(0,0,.44,.44,.78);
    }
    void bench() {
        for(double x:{-.78,.78}) {
            box(x,.045,0,.15,.09,.65,iron);
            box(x,.24,0,.095,.38,.45,iron);
            box(x,.69,-.25,.09,.58,.06,iron);
            box(x,.61,.04,.06,.06,.51,iron);
            box(x,.52,.26,.06,.2,.055,iron);
        }
        for(int i=0;i<4;++i) box(0,.45,-.21+.14*i,2,.06,.125,i%2?0xb16938:0xd79750);
        for(int i=0;i<3;++i) box(0,.65+.143*i,-.205,2,.12,.07,i%2?0xae5e35:0xc68752);
        block(0,0,1.97,.62,1.);
    }
    void pine() {
        taper(0,-.08,0,.18,.11,2.55,0x6c4737,8);
        taper(0,1.05,0,1.36,.04,2.9,0x1a503e,9);
        taper(0,2.03,0,1.14,.03,2.8,0x236348,9);
        taper(0,3.01,0,.87,.02,2.45,0x37825b,9);
        block(0,0,.34,.34,4);
    }
    void planter() {
        box(0,.22,0,1.65,.44,.85,0x987963);
        box(0,.45,0,1.78,.13,.98,0xd5c2a5);
        box(0,.52,0,1.56,.04,.77,0x493125);
        for(int k=0;k<7;++k) {
            const double x=(k-3)*.212,z=k%2?.15:-.15;
            taper(x,.51,z,.18,.23,.16,k%2?0x40692d:0x54823c,7);
            taper(x,.67,z,.23,.08,.12,k%2?0x639548:0x749f44,7);
            taper(x,.77,z,.085,.11,.10,k%2?gold:0xe15b62,6);
        }
        block(0,0,1.7,.96,.85);
    }
};

Prop create(const std::string& name) {
    Builder b;
    if(name=="bench") b.bench();
    else if(name=="cone") b.cone();
    else if(name=="arch") b.arch();
    else if(name=="pine") b.pine();
    else if(name=="planter") b.planter();
    else if(name=="barrier") {
        b.prop.model=load_glb_model("assets/external/dam-roadblock.glb");
        const auto& model=b.prop.model;
        b.block(0,0,model.width(),model.depth(),model.height());
    } else throw std::runtime_error("未知场景模型");
    return std::move(b.prop);
}
} // namespace

const Prop& built_in(const std::string& name) {
    static const auto props=[] {
        std::map<std::string,Prop> result;
        for(const auto* id:Scenery::catalog) result.emplace(id,create(id));
        return result;
    }();
    return props.at(name);
}
} // namespace forzero::scenery
