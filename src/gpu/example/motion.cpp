#include "gpu/motion.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

using namespace forzero::gpu;

int main() {
    const auto require=[](bool value) {
        if (!value) throw std::runtime_error("Motion input identity mismatch");
    };
    MotionMatrix a{}, b{}, next{};
    a[12]=1; b[12]=2; next[12]=3;
    const MotionPart wheel{{5,14,1,2}, 7};
    auto other=wheel;
    other.key.object=21;
    std::array last{motion_input(wheel,a),motion_input(other,b)};
    require(!last[0].previous && !motion_input(wheel,next,nullptr,true).previous);
    std::swap(last[0],last[1]);
    require(!motion_input(wheel,next,&last[0],true).previous);
    const auto prior=std::find_if(last.begin(),last.end(),[&](auto& row){return row.part.key==wheel.key;});
    require(prior!=last.end());
    const auto matched=motion_input(wheel,next,&*prior,true);
    require(matched.current==&next && matched.previous==&a);
    require(!motion_input(wheel,next,&*prior,false).previous);

    auto changed=wheel;
    ++changed.key.generation; // object number reused
    require(!motion_input(changed,next,&*prior,true).previous);
    changed=wheel;
    ++changed.key.part; // another part sharing the same geometry
    require(!motion_input(changed,next,&*prior,true).previous);
    changed=wheel;
    ++changed.source;
    require(!motion_input(changed,next,&*prior,true).previous);
    changed=wheel;
    changed.deformation=Deformation::Generated;
    changed.corresponding_vertices=false;
    const auto generated=motion_input(changed,a);
    require(!motion_input(changed,next,&generated,true).previous);
    const auto untracked=motion_input({},a);
    require(!motion_input({},next,&untracked,true).previous);
    std::cout<<"[PASS] Reordering, missing history, reused IDs, part and mesh changes, vertex correspondence\n";
}
