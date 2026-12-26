#include "app/garage_style.hpp"
#include "core/read_only_file.hpp"
#include "render/baked_scene.hpp"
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
    if(argc!=2 && argc!=3) throw std::runtime_error("Choose font, garage, signs, map id, or --mapped/--buffered <scene.fzmb>");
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
    if(argc==3) {
        const bool direct=name=="--mapped";
        if(!direct && name!="--buffered") throw std::runtime_error("Unknown resource mode");
        auto source=std::make_shared<ReadOnlyFile>();
        if(!(direct?source->open(argv[2]):source->open_buffered(argv[2])))
            throw std::runtime_error("Cannot open scene");
        if(source->mapped()!=direct) throw std::runtime_error("Mapping not available");
        RadianceGrid grid;
        SignPack signs;
        baked::Pairing pair{};
        double decode=0,grid_ms=0;
        const auto mesh=baked::decode(std::move(source),argv[2],grid,signs,pair,nullptr,decode,grid_ms);
        sample(name);
        std::cout<<"[SCENE] id="<<mesh.map_id<<" revision="<<mesh.map_revision
                 <<" bytes="<<mesh.file_bytes<<" source_crc="<<mesh.crc32<<" world_crc="<<pair.world
                 <<" props_crc="<<pair.props<<" signs_crc="<<pair.signs
                 <<" parts="<<mesh.submeshes.size()<<" groups="<<signs.groups.size()<<'\n';
    } else if(name=="font") {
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
