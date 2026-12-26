#include "sim/light_body.hpp"
#include <iostream>
#include <stdexcept>
using namespace forzero;
using namespace forzero::light;

static void check(bool ok,const char* what) { if (!ok) throw std::runtime_error(what); }

static void impact(double mass,double offset,double speed, double grade) {
    const auto& s=marker();
    const auto& m=s.material;
    Plane plane{{},unit({0,1,-grade})};
    auto b=place(s,plane,{1,0,0});
    const double h=mass>100?.52:.46;
    Hit hit;
    check(sweep(s,b,{-2,.42,offset},{2,.42,offset},h,hit),"swept miss");
    contact::Body a{{-2+4*hit.fraction,offset},{speed,0},0,mass,contact::Body::rectangle(mass,1.02,h)};
    auto energy=[&]{return b.energy(m)+.5*(mass*(a.velocity.x*a.velocity.x+a.velocity.z*a.velocity.z)+a.inertia*a.spin*a.spin);};
    auto angular=[&]{return a.inertia*a.spin+mass*(a.center.x*a.velocity.z-a.center.z*a.velocity.x)
                     -b.momentum.y-cross(b.center,b.velocity*m.mass).y;};
    double before=energy(),L=angular();
    auto j=strike(a,b,m,hit.point,hit.normal,.06,.21,hit.rise);
    check(j.normal>0 && !b.sleeping && energy()<=before,"impact energy");
    check(std::abs(angular()-L)<1e-9 && std::abs(mass*(speed-a.velocity.x)-m.mass*b.velocity.x)<1e-9 &&
          std::abs(mass*a.velocity.z+m.mass*b.velocity.z)<1e-9,"momentum");
    check(strike(a,b,m,hit.point,hit.normal,.06,.21,hit.rise).normal<1e-10,"separating");
    double after=energy();
    auto free=b;
    for (int i=0;i<1000;++i) free.drift(m,.003);
    check(std::abs(free.energy(m)-b.energy(m))<1e-8 && norm2(free.momentum-b.momentum)==0,"free motion");
    double max_y=b.center.y,ground_loss=0;
    const double dt=1./240;
    int k=0;
    while (!b.sleeping && k++<2400) {
        b.velocity.y-=9.81*dt;
        b.drift(m,dt);
        double in=b.energy(m);
        support(b,m,s.vertices,plane,dt);
        ground_loss+=in-b.energy(m);
        check(in+1e-9>=b.energy(m),"ground impulse adds energy");
        max_y=std::max(max_y,b.center.y);
        for (auto v:s.vertices) check(dot(b.center+b.frame.world(v),plane.normal)>-1e-9,"penetration");
    }
    double gap=INFINITY;
    for (auto v:s.vertices) gap=std::min(gap,dot(b.center+b.frame.world(v),plane.normal));
    std::cout<<"kg="<<mass<<" offset="<<offset<<" v="<<speed<<" grade="<<grade<<" hit_y="<<hit.point.y
             <<" J="<<j.normal<<" yaw="<<a.spin<<" loss="<<before-after<<" ground="<<ground_loss
             <<" maxY="<<max_y<<" up="<<b.frame.y.y<<" gap="<<gap<<" sleep_s="<<k*dt<<std::endl;
    check(b.sleeping && gap<.001 && max_y<2,"sleep or launch");
    check(sweep(s,b,b.center+Vec3{-2,.15,0},b.center+Vec3{2,.15,0},h,hit),"sleeping miss");
    a.center={b.center.x-2+4*hit.fraction,b.center.z};
    a.velocity={4,0}; a.spin=0;
    check(strike(a,b,m,hit.point,hit.normal,0,.21).normal>0 && !b.sleeping,"wake");
}

static void free_pair() {
    const Material a{2,.13,.08,.5,.01},b{75,8,10,.5,.01};
    Body x,y;
    x.center={0,.3,0}; x.velocity={10,0,1};
    y.center={1,.6,0};
    auto linear=[&]{return x.velocity*a.mass+y.velocity*b.mass;};
    auto angular=[&]{return x.momentum+y.momentum+cross(x.center,x.velocity*a.mass)+cross(y.center,y.velocity*b.mass);};
    auto p=linear(),l=angular();
    const auto energy=x.energy(a)+y.energy(b);
    const Vec3 point{.4,.4,.2};
    check(exchange(x,a,y,b,point,{-1,0},.05,.21).normal>0,"free impact");
    check(norm2(linear()-p)<1e-18 && norm2(angular()-l)<1e-18,"free conservation");
    check(x.energy(a)+y.energy(b)<=energy && norm2(x.momentum)>0 && norm2(y.momentum)>0,"free energy");
    check(exchange(x,a,y,b,point,{-1,0},.05,.21).normal<1e-10,"duplicate impulse");
    for (double slope:{0.,.12,-.12}) {
        const auto& shape=marker();
        Plane plane{{},unit({-slope,1,0})};
        Body body;
        body.center={0,1,0};
        body.momentum={.45,0,.25};
        for (int k=0;k<960 && !body.sleeping;++k)
            integrate(body,shape,1./120,9.81,[&](Vec3){return plane;});
        check(body.sleeping,"drop did not settle");
        double gap=INFINITY;
        for (auto v:shape.vertices) gap=std::min(gap,dot(body.center+body.frame.world(v),plane.normal));
        check(gap>=-1e-9 && gap<.001,"drop support");
    }
    std::cout<<"free pair and flat/slope drops passed\n";
}

static void variants() {
    auto& s=marker();
    const auto& m=s.material;
    int count=0;
    for (int i=0;i<24;++i) for (double kg:{87.,168.}) for (double v:{1.,11.,32.})
        for (double offset:{-.48,-.25,0.,.25,.48}) {
            const double angle=i*kTau/24;
            auto b=place(s,{{},{0,1,0}},{std::cos(angle),0,std::sin(angle)});
            const double radius=kg==87?.46:.52;
            Hit hit;
            check(sweep(s,b,{-2,radius+.2,offset},{2,radius+.2,offset},radius,hit),"high speed sweep");
            contact::Body a{{-2.5+4*hit.fraction,offset},{v,0},0,kg,contact::Body::rectangle(kg,1.02,radius)};
            auto j=strike(a,b,m,hit.point,hit.normal,.06,.21,hit.rise);
            const double e=.5*(kg*(a.velocity.x*a.velocity.x+a.velocity.z*a.velocity.z)+a.inertia*a.spin*a.spin);
            check(j.normal>0 && e+b.energy(m)<=.5*kg*v*v+1e-9,"sweep energy");
            check(std::abs(b.velocity.y*m.mass+j.normal*hit.rise)<1e-9,"vertical support budget");
            check(std::abs(kg*(v-a.velocity.x)-b.velocity.x*m.mass)<1e-9 &&
                  std::abs(kg*a.velocity.z+b.velocity.z*m.mass)<1e-9,"sweep momentum");
            ++count;
        }
    State state;
    for (int i=0;i<State::capacity;++i) check(state.add(i,1,{}),"pool add");
    check(!state.add(99,1,{}) && state.rejected==1 && state.find(0),"full pool");
    state.retire([](auto& i){return i.cycle==1;});
    check(state.retired==State::capacity && state.add(0,2,{}),"pool recycle");
    std::cout<<count<<" oblique sweeps and pool recycle passed\n";
}

int main() {
    variants();
    free_pair();
    impact(87,0,12,0);
    impact(87,.53,12,.08);
    impact(168,0,32,0);
    impact(168,.58,22,-.08);
    impact(87,0,1,0);
}
