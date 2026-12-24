#include "world/scenery.hpp"
#include "sim/rider.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace forzero;
namespace fs=std::filesystem;

static void check(bool ok,const char* detail) {
    if(!ok) throw std::runtime_error(detail);
}
static void report(const Scenery& scene,MapWorldQuery& world) {
    auto built=scene.prepare(world);
    std::cout<<scene.campus<<" revision="<<scene.revision<<" objects="<<scene.items.size()
             <<" obstacles="<<built.obstacles.size()<<" triangles="<<built.triangles
             <<" material batches="<<built.model.submeshes.size()<<"\n";
}
int main(int argc,char** argv) try {
    auto params=load_sim_params("baselines/hk-dam-r5/params.json");
    if(argc>1) {
        if(argc!=3) throw std::runtime_error("Use: forzero_scenery_check <campus> <scene.fzscene>");
        auto scene=Scenery::read(argv[2]);
        const std::string id=argv[1];
        check(!id.empty() && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz-0123456789")==id.npos,"map id");
        MapWorldQuery world("assets/maps/"+id+"/world.fzwq",params.flyover_clearance);
        report(scene,world);
        return 0;
    }
    MapWorldQuery world("assets/maps/tai-tam-tuk/world.fzwq",params.flyover_clearance);
    auto rider=make_cyclist(params,world);
    Scenery scene(world);
    auto place=[&](const std::string& kind,double distance) {
        const double x=rider.position.x+distance*std::cos(rider.heading);
        const double z=rider.position.z+distance*std::sin(rider.heading);
        scene.items.push_back({scene.next_id(),kind,x,z,kPi*.5-rider.heading,1,true});
        return Vec3{x,world.ride_elevation(x,z)+.04,z};
    };
    const auto centre=place("arch",8);
    const auto glb=scene.import_model("assets/external/dam-roadblock.glb");
    const auto barrier=place(glb,15);
    for(const auto* kind:Scenery::catalog) place(kind,20.+2.*scene.items.size());
    check(scene.import_model("assets/external/dam-roadblock.glb")==glb,"model duplication");
    auto file=fs::path("build/scene-check")/(std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".fzscene");
    scene.save(file);
    auto restored=Scenery::read(file);
    check(restored.items==scene.items && restored.encode()==scene.encode(),"document round trip");
    auto baked=restored.prepare(world);
    check(!baked.blocks(centre) && baked.blocks(barrier),"arch and GLB footprints");
    check(world.safe_to_ride(barrier.x,barrier.z,false,true),"test area already blocked");
    baked.apply(world);
    check(world.safe_to_ride(centre.x,centre.z,false,true) && !world.safe_to_ride(barrier.x,barrier.z,false,true),
          "rendered and physical placements diverged");
    const auto& post=baked.obstacles.front();
    check(!world.safe_to_ride(post.x,post.z,false,true),"arch pillar has no collision");
    world.clear_dynamic_obstacles();
    check(world.safe_to_ride(barrier.x,barrier.z,false,true),"scene lingered in stock map");
    auto rejects=[&](Scenery invalid) {
        try {invalid.prepare(world);} catch(const std::exception&) { return; }
        throw std::runtime_error("invalid scene accepted");
    };
    auto invalid=scene;
    invalid.items[1].id=invalid.items[0].id;
    rejects(invalid);
    invalid=scene;
    invalid.items[1].x=1e7;
    rejects(invalid);
    invalid=scene;
    invalid.revision+="x";
    rejects(invalid);
    invalid=scene;
    invalid.models.clear();
    rejects(invalid);
    report(scene,world);
    std::cout<<"[PASS] portable scene, imported model, open gate, solid pillars, rollback\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
