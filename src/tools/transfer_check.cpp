#include "engine/transfer.hpp"
#include <cmath>
#include <stdexcept>

int main() {
    using namespace forzero::transfer;
    auto require=[](bool ok){if(!ok) throw std::runtime_error("Transfer invariant failed");};
    auto scene=[](int x,int y,int z) {
        if(x==1 || y==4) return 255;
        if(z==-1) return 72;
        return 0;
    };
    auto v=visibility(0,0,0,scene);
    require(v[0]==0 && v[1]==.5 && v[2]==.5 && std::abs(v[3]-.5*(1-72/255.))<1e-9);
    require(visibility(0,0,0,scene)==v);
    require(visibility(2,8,2,scene)[1]==0);
    require(encode(0)==1 && encode(1)==255);
    for(int i=0;i<=10000;++i) {
        const double value=i/10000.;
        require(std::abs(value-(encode(value)-1)/254.)<=.5/254.+1e-10);
    }
}
