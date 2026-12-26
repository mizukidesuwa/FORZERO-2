#include "engine/view_history.hpp"
#include <stdexcept>
using namespace forzero::view_history;
int main() {
    auto require=[](bool ok){if(!ok) throw std::runtime_error("Temporal history invariant failed");};
    Frame a{1,2,1600,900,42.,{0,1,0},{0,0,1}};
    Frame b=a;
    b.seconds+=.016;
    b.eye[0]=.5;
    require(reusable(a,b) && !reusable(b,a) && !reusable({},a));
    auto reject=[&](Frame f){require(!reusable(a,f));};
    auto cut=b; cut.view++; reject(cut);
    cut=b; cut.scene++; reject(cut);
    cut=b; cut.width++; reject(cut);
    cut=b; cut.height++; reject(cut);
    cut=b; cut.reset=true; reject(cut);
    require(!reusable(cut,b));
    // Same direction, only half a metre of motion, no intervening draw.
    auto skipped=a;
    begin_frame(skipped,a.view,a.scene,false);
    require(reusable(skipped,b));
    begin_frame(skipped,a.view,a.scene,true);
    begin_frame(skipped,b.view,b.scene,false);
    require(!reusable(skipped,b));
    skipped=a;
    begin_frame(skipped,a.view+1,a.scene,false);
    begin_frame(skipped,b.view,b.scene,false);
    require(!reusable(skipped,b));
    cut=b; cut.eye[1]+=7; reject(cut);
    cut=b; cut.seconds+=.4; reject(cut);
    cut=b; cut.back[2]=-1; reject(cut);
    Mask mask;
    mask.cover(-.3f,0,.01f,.01f);
    mask.cover(.99f,0,2,.01f);
    require(mask.bits[0]==0x80000001u && !mask.bits[1]);
    mask.cover(0,.99f,1,1);
    require(mask.bits.back()==~0u && !mask.bits[18]);
    mask.cover(-3,.2f,-.1f,.8f);
    require(!mask.bits[10]);
    mask.cover(.5f,.5f,.6f,.6f);
    require(mask.bits[10]==0xf0000u);
}
