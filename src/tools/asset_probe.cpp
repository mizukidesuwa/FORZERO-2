#include "app/garage_style.hpp"
#include "platform/memory_stats.hpp"
#include "render/ride_font.hpp"
#include "render/map_extras.hpp"
#include "world/map_world_query.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>

using namespace forzero;

// One resource per process, so peak counters cannot inherit a previous load.
int main(int argc,char** argv) try {
    if(argc!=2) throw std::runtime_error("Choose font, garage, signs, or a map id");
    using Clock=std::chrono::steady_clock;
    const auto before=query_process_memory();
    const auto started=Clock::now();
    auto sample=[&](std::string_view label) {
        const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-started).count();
        const auto m=query_process_memory();
        std::cout<<std::fixed<<std::setprecision(3)<<"[RESOURCE] "<<label<<" elapsed="<<ms
            <<" priv="<<m.private_mb<<" ws="<<m.working_set_mb<<" peak_ws="<<m.peak_working_set_mb
            <<" peak_commit="<<m.peak_commit_mb<<" delta_priv="<<m.private_mb-before.private_mb
            <<" delta_ws="<<m.working_set_mb-before.working_set_mb<<'\n';
    };
    const std::string name=argv[1];
    if(name=="font") {
        for(char32_t c:std::u32string_view(U"武汉理工大学 消息 12.3 km/h")) {
            ride_glyph(c,Face::Body);
            ride_glyph(c,Face::Bold);
        }
        sample("font");
    } else if(name=="garage") {
        StylePack pack;
        pack.select({},{},"classic");
        sample("classic");
        for(const auto& paint:bike_paints()) pack.select({}, {},paint.id);
        sample("paints");
    } else if(name=="signs") {
        const auto pack=load_sign_pack("assets/maps/yuehai/signs.fzsg");
        if(pack.empty()) throw std::runtime_error("Missing signs");
        sample("signs");
    } else {
        const MapWorldQuery world("assets/maps/"+name+"/world.fzwq");
        if(world.campus()!=name) throw std::runtime_error("Unexpected map");
        sample(name);
    }
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
