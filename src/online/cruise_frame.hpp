#pragma once

#include "core/math.hpp"
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>

namespace forzero {

// Each update is self-contained. A late join or reconnect needs no earlier
// packets. The initial pose and minute determine the map's procedural fleet.
struct CruiseFrame {
    static constexpr size_t limit=256*1024;
    std::uint32_t seed{};
    Vec3 origin{};
    double heading{},minute{},seconds{};
    int density=-1;
    size_t fleet{};
    std::string state;

    std::string encode(int version) const {
        std::ostringstream header;
        header<<std::setprecision(17)<<"FLOW "<<version<<' '<<density<<' '<<seed<<' '
              <<origin.x<<' '<<origin.y<<' '<<origin.z<<' '<<heading<<' '<<minute<<' '
              <<seconds<<' '<<fleet<<' ';
        auto wire=header.str();
        constexpr char digits[]="0123456789abcdef";
        wire.reserve(wire.size()+state.size()*2);
        for(unsigned char c:state) {
            wire.push_back(digits[c>>4]);
            wire.push_back(digits[c&15]);
        }
        return wire;
    }

    bool read(std::istream& in) {
        if(!(in>>density>>seed>>origin.x>>origin.y>>origin.z>>heading>>minute>>seconds>>fleet) ||
           in.get()!=' ' || density<0 || density>3 || !seed ||
           !(std::abs(origin.x)<100000 && std::abs(origin.y)<100000 && std::abs(origin.z)<100000 &&
             std::abs(heading)<1e6 && minute>=0 && minute<1440 && seconds>=0 && seconds<1e9)) return false;
        auto nibble=[](int c) { return c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:-1; };
        while(in.peek()!=std::char_traits<char>::eof()) {
            int high=nibble(in.get()),low=nibble(in.get());
            if(high<0 || low<0 || state.size()>=limit) return false;
            state.push_back(char(high*16+low));
        }
        return true;
    }
};
} // namespace forzero
