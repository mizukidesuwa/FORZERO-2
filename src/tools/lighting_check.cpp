#include "engine/lighting.hpp"
#include <limits>
#include <stdexcept>

using namespace forzero::lighting;
int main() {
    auto require=[](bool ok){if (!ok) throw std::runtime_error("Lighting invariant failed");};
    require(evaluate(nullptr).status==Status::Missing);
    Sky s;
    s.format=version+1;
    require(evaluate(&s).status==Status::Unsupported);
    s.format=version;
    s.cloud=std::numeric_limits<float>::quiet_NaN();
    require(evaluate(&s).status==Status::Invalid);
    s={};
    auto prev=evaluate(&s);
    for(int i=1;i<=1000;++i) {
        s.cloud=s.precipitation=float(i)/1000;
        s.visibility_m=3000-2600*s.cloud;
        s.sun_height=1-s.cloud;
        s.seconds=i*.125;
        const auto a=evaluate(&s);
        require(a.status==Status::Ready && a.direct<=prev.direct && a.direct>.5f &&
                a.extinction>prev.extinction && a.projection[2]>prev.projection[2] &&
                std::abs(a.shadow-prev.shadow)<.002f);
        prev=a;
    }
    s.daylight=0;
    require(evaluate(&s).shadow==0 && evaluate(&s).direct==1);
    require(response(Material::None,1).coat==0);
    for(auto kind:{Material::Road,Material::Masonry,Material::Foliage,Material::Vehicle,Material::Water}) {
        auto dry=response(kind,0),wet=response(kind,1);
        require(dry.coat>0 && dry.roughness>0 && wet.diffuse<dry.diffuse && wet.roughness>0 &&
                (kind==Material::Water ? wet.roughness>dry.roughness : wet.roughness<dry.roughness));
    }
    require(wheel_shadow(true,0,0)==1 && wheel_shadow(false,0,0)==0 &&
            wheel_shadow(true,.2,0)==0 && wheel_shadow(true,0,.06)==.5f);
}
