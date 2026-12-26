#include "sim/breakable.hpp"
#include <iostream>
#include <stdexcept>
using namespace forzero;
using namespace forzero::rigid;

static void check(bool value) {
    if (!value) throw std::runtime_error("joint invariant");
}
// Equal external drive, geometry and initial speed. Sweep only the
// material properties. No game presets, scene or traffic dependencies.
static void material_check() {
    auto trial=[](double kg,double grip,double strength) {
        joint::Stack stack({{.25,.08,.6},kg,grip,.02,{0,.3}},
                           {{.07,.36,.6},3,.4,.02,{.05,.2}},
                           {strength,strength,strength*.3,strength*.4});
        // A support correction can force the lower part back up through
        // the upper part. Only the free side moves, without a second kick.
        Body a{},b2{};
        b2.center.y=.38;
        b2.velocity.x=2;
        joint::Projection obstacle{{0,.04,0},{}};
        check(joint::separate(stack,a,b2,&obstacle));
        check(a.center.y==0 && std::abs(b2.center.y-.44)<1e-9);
        check(b2.velocity.x==2 && norm2(a.velocity)+norm2(a.momentum)+norm2(b2.momentum)==0);
        check(!joint::separate(stack,a,b2,&obstacle));
        Plane flat{{},{0,1,0}};
        auto b=light::place(stack.whole,flat,{1,0,0});
        auto pre=b;
        contact::Body driver{{-.6,0},{9,0},0,90,30};
        auto surf=stack.sections[1].surface;
        strike(driver,b,stack.whole.material,{-.07,.48,0},{-1,0},surf.restitution,surf.friction);
        double ratio=stack.load(pre,b,1);
        std::cout<<"kg="<<kg<<" grip="<<grip<<" strength="<<strength<<" load="<<ratio
                 <<" dv="<<9-driver.velocity.x<<std::endl;
        // Isolate the sliding test from spin and joint strength.
        auto base=light::place(stack.part[0],flat,{1,0,0});
        base.sleeping=false;
        base.velocity.x=2;
        for (int k=0;k<360;k++) light::integrate(base,stack.part[0],1./120,9.81,[&](Vec3){return flat;});
        check(base.sleeping);
        std::cout<<"stop_m="<<base.center.x<<std::endl;
        struct Result { double speed,ratio,travel; };
        return Result{driver.velocity.x,ratio,base.center.x};
    };
    auto a=trial(4,.35,5),b=trial(14,.35,5),c=trial(14,.75,5),d=trial(14,.75,80);
    check(b.speed<a.speed && c.travel<b.travel && c.ratio>1 && d.ratio<1 && c.speed==d.speed);
}
int main() {
    material_check();
    joint::Stack s({{.21,.07,.64},5,.65,.03,{0,.3}},{{.06,.42,.7},2,.4,.02,{.07,.18}},{12,22,3,6});
    auto& m=s.whole.material;
    double worst=0;
    for (double z:{-.48,0.,.48}) for (double u:{.5,4.,12.,28.}) for (int id:{0,1}) {
        auto b=light::place(s.whole,{{4,1,3},unit({.02,1,.03})},{.8,0,.6});
        b.sleeping=false;
        b.velocity={.2,.4,.1};
        b.momentum={.03,.1,.02};
        auto old=b;
        auto p=s.child(b,id).center+b.frame.z*z-b.frame.x*s.sections[id].half.x;
        contact::Body a{{p.x-.4,p.z-.5},{u,.75*u},0,84,28};
        auto energy=[&]{return b.energy(m)+.5*(a.mass*(a.velocity.x*a.velocity.x+a.velocity.z*a.velocity.z)+a.inertia*a.spin*a.spin);};
        auto before=energy();
        auto surface=s.sections[id].surface;
        auto j=strike(a,b,m,p,{-.8,-.6},surface.restitution,surface.friction);
        check(j.normal>0 && energy()<=before+1e-9 && s.load(old,b,id)>0);
        check(std::abs(s.load(old,b,id)*2-joint::Stack(s.sections[0],s.sections[1],{6,11,1.5,3}).load(old,b,id))<1e-10);
        Vec3 com{},linear{},angular{};
        double e=0,mass=0;
        for (int k:{0,1}) {
            auto child=s.child(b,k);
            auto& mat=s.part[k].material;
            mass+=mat.mass;
            com=com+child.center*mat.mass;
            linear=linear+child.velocity*mat.mass;
            angular=angular+child.momentum+cross(child.center,child.velocity*mat.mass);
            e+=child.energy(mat);
            for (int i=0;i<120;++i) child.drift(mat,1./240);
            worst=std::max(worst,std::abs(child.energy(mat)-s.child(b,k).energy(mat)));
        }
        check(mass==m.mass && norm2(com-b.center*m.mass)<1e-20 && norm2(linear-b.velocity*m.mass)<1e-20);
        check(norm2(angular-b.momentum-cross(b.center,linear))<1e-20 && std::abs(e-b.energy(m))<1e-9);
    }
    std::cout<<"24 releases mass COM P L E pass, worst free energy drift J="<<worst<<std::endl;
    check(worst<1e-7);
}
