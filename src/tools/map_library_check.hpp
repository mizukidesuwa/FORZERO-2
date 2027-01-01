#pragma once
#include <iostream>
#include <fstream>
#include "world/map_library.hpp"
#include "world/map_limits.hpp"
#include "world/map_import.hpp"
#include "race/route_store.hpp"
#include "race/player_profile.hpp"
#include "race/profile_archive.hpp"
#include "race/activities.hpp"
#include "race/rivals.hpp"
#include "race/package_reader.hpp"
#include "race/story_workshop.hpp"

namespace forzero {
inline void check_library(const std::filesystem::path& fixtures) {
    namespace fs=std::filesystem;
    auto expect=[](bool ok,const char* reason){if(!ok) throw std::runtime_error(reason);};
    auto reject=[&](auto fn,const char* reason){
        try {fn();} catch(const std::exception& e){std::cout<<"[rejected] "<<e.what()<<"\n";return;}
        throw std::runtime_error(reason);
    };
    auto root=fixtures/"profile";
    expect(fs::create_directory(root),"use a fresh test profile");
    auto original=fixtures/"deck.json";
    auto story=fixtures/"story.json";
    MapLibrary library(root),stale(root);
    library.load();
    stale.load();
    auto base=library.prepare(original);
    expect(base->desc.music.empty() && base->desc.ambient.empty(),"unexpected legacy map audio");
    {
        auto source=[&](std::string_view field) {
            return base->canonical.substr(0,base->canonical.size()-1)+R"(,"lightingTransfer":")"+std::string(field)+"\"}";
        };
        auto copy=fixtures/"attached.json";
        auto write=[&](std::string_view text) {
            std::ofstream file(copy,std::ios::binary);
            file<<text;
            file.close();
            expect(bool(file),"lighting fixture");
        };
        expect(!fs::exists(copy),"use a fresh lighting fixture");
        for(auto invalid:{"","0","../cache","zz"}) {
            write(source(invalid));
            reject([&]{library.prepare(copy);},"bad cache encoding");
        }
        auto text=source("465a545200ff");
        write(text);
        reject([&]{library.receive(text);},"room accepted a noncanonical map");
        MapLibrary lit(fixtures/"lit-profile");
        auto entry=lit.prepare(copy);
        expect(entry->hash==base->hash && entry->canonical==base->canonical &&
            lit.install(entry) && !lit.install(base),"lighting changed map identity");
        lit.load(true);
        auto row=lit.maps().at(0);
        expect(lit.original(row)==text && lit.editor(row).find("465a545200ff")==std::string::npos,
            "lighting lost on export or retained in a new revision");
        auto opened=load_map_bundle(row->desc,{});
        std::ifstream file(opened->light.preview_transfer,std::ios::binary);
        std::string payload((std::istreambuf_iterator<char>(file)),{});
        expect(payload==std::string("FZTR\0\xff",6),"deferred lighting payload");
    }
    {
        auto with_audio=[&](std::string_view audio){
            return base->canonical.substr(0,base->canonical.size()-1)+",\"audio\":"+std::string(audio)+"}";
        };
        auto room=library.receive(with_audio(R"({"version":1,"music":"reservoir","ambient":"ripples"})"));
        expect(room->desc.music=="reservoir" && room->desc.ambient=="ripples","room lost map audio");
        reject([&]{library.receive(with_audio(R"({"version":1,"music":"../file.mp3"})"));},"map audio path");
        reject([&]{library.receive(with_audio(R"({"version":2,"ambient":"ripples"})"));},"unknown map audio version");
        reject([&]{library.receive(with_audio(R"({"version":1})"));},"missing map audio");
    }
    expect(library.install(base) && !library.install(library.prepare(original)),"duplicate registration");
    auto second=library.prepare(fixtures/"next.json");
    reject([&]{stale.install(second);},"stale write");
    for(auto name:{"conflict","reserved","oversize","invalid","utf8","retired"})
        reject([&]{library.install(library.prepare(fixtures/(std::string(name)+".json")));},name);
    expect(library.install(second),"second revision");
    expect(map_editor_html(R"({"name":"</script>"})").find(R"("name":"</script>)")==std::string::npos,
        "unsafe editor data");
    std::vector<MapDescriptor> catalog;
    library.publish(catalog);
    expect(catalog.size()==10 && library.maps().size()==2,"catalog isolation");
    const auto params=load_sim_params("assets/physics/ride.json");
    auto loaded=load_map_bundle(base->desc,params.flyover_clearance);
    auto& world=*loaded->world;
    expect(destination(world)=="fixture-deck@1" && base->sites.size()>=2,"identity and landmarks");
    auto rider=make_cyclist(world);
    for(auto& c:base->courses) {
        auto& r=c.route;
        expect(RouteStore::route_available(r.route_code,r.campus,r.map_revision) &&
               RouteStore::resolve_route_code(r.route_code,world,base->courses).has_value(),"route code");
        for(auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
            RivalRace rivals;
            const auto reference=workshop_gold_ms(r,world,vehicle);
            expect(reference && rivals.start(r,world,vehicle,2,1) &&
                   rivals.pace_basis()==rival_pace(*reference,1,0),"rival grid and package pace");
            rider.position=r.start_pos;
            for(int i=0;i<300;++i) rivals.step(rider,world,1./120,0);
            expect(!rivals.poses().empty() && rivals.poses()[0].progress>0,"rival movement");
            expect(c.targets(vehicle).splits_ms.size()==r.gates.size(),"splits");
        }
        TimeTrialSession trial;
        trial.set_save_root(root.string());
        trial.start_route(r,BudgetClass::Open,"day",{},1,false,true);
        trial.step(rider.position,rider,world,8);
        auto cross=[&](const RouteGate& gate,double height) {
            Vec3 before=gate.pos;
            before.x-=gate.forward.x*.2;before.z-=gate.forward.z*.2;before.y+=height;
            rider.position={before.x+gate.forward.x*.4,before.y,before.z+gate.forward.z*.4};
            return trial.step(before,rider,world,80).gate_crossed;
        };
        expect(!cross(r.gates.back(),r.gates.back().rise),"skipped gates");
        for(auto& gate:r.gates) {
            if(gate.rise>1) expect(!cross(gate,0),"wrong bridge layer");
            expect(cross(gate,gate.rise),"crossing correct layer");
            if(gate.rise>1 && trial.phase()==TrialPhase::Racing) {
                auto before=trial.elapsed_ms();
                rider.hazard="water";
                expect(trial.recover_hazard(rider,world,params) && trial.elapsed_ms()==before+2000 &&
                    rider.position.y>gate.pos.y+1,"deck recovery and penalty");
            }
        }
        expect(trial.phase()==TrialPhase::Finished,"finish");
    }
    RouteStore records(root.string());
    const auto& first=base->courses.front().route;
    const auto& other=second->courses.front().route;
    auto ref=package_benchmark(first,world,VehicleId::Bike);
    expect(ref && records.save_best(first,*ref,BudgetClass::Open,"day",VehicleId::Bike),"save ghost");
    expect(!records.load_best(other,BudgetClass::Open,"day",VehicleId::Bike) &&
        !ref->can_replay(other,VehicleId::Bike),"ghost revision leak");
    std::cout<<"[PASS] revisions, routes, AI, gate order, bridge levels and penalty\n";
    auto& stop=base->sites.front();
    ActivityProgress progress;
    ActivitySession courier;
    expect(courier.start_courier(world,rider,progress,nullptr,stop.id) && courier.target(),"courier");
    rider.position={stop.x,stop.y,stop.z};
    expect(courier.step(.1,rider,world,progress,nullptr).delivered,"delivery");
    reject([&]{read_story(fixtures/"absent.json");},"missing map");
    install_story(story,root);
    StoryWorkshop play;
    play.browse(root.string());
    for(auto id:{"file:0","play","next","choice:yes","start"}) play.choose(id);
    play.start();
    expect(play.task()=="travel" && play.map()==world.campus() && play.settle("completed"),"travel");
    play.choose("start");play.start();
    expect(play.task()=="visit" && play.target() && play.step(1,*play.target(),0),"visit");
    play.choose("start");play.start();
    expect(play.task()=="time-trial" && play.settle("completed",40000),"race branch");
    play.choose("start");play.start();
    expect(play.task()=="courier" && play.settle("completed",5000),"courier branch");
    play.choose("exit");
    play.browse(root.string());play.choose("file:0");play.choose("trial");
    expect(play.playing() && play.unread()>0,"trial progress leaked");
    std::cout<<"[PASS] courier, story travel, visit, time and delivery branches, rehearsal\n";
    expect(save_player_profile({},(root/"profile.json").string()),"profile");
    ProfileArchive profile(root);
    profile.backup(fixtures/"save.zip");
    profile.restore(fixtures/"save.zip");
    MapLibrary restored(ProfileArchive(root).active());
    restored.load(true);
    const auto& index=restored.maps().front();
    expect(index->deferred && index->source.empty() && index->courses.empty() &&
        local_preview(index) && local_preview(index)->gates.size()==base->courses.front().route.gates.size() &&
        local_site_count(index)==int(base->sites.size()),"lightweight catalog preview");
    expect(load_map_bundle(index->desc,params.flyover_clearance)->mesh.find("road"),
        "first trip after restore");
    expect(restored.maps().size()==2 && restored.original(index)==base->source &&
        resolve_local_map(index)->source==base->source,"restore original");
    auto riding=resolve_local_map(index);
    auto cache=riding->directory;
    restored.release_inactive("whut");
    expect(fs::exists(cache),"active reader lost its map");
    riding.reset();
    restored.release_inactive(index->desc.id);
    expect(fs::exists(cache),"current map released");
    restored.release_inactive("whut");
    expect(!fs::exists(cache) && resolve_local_map(index)->source==base->source,"deferred map eviction and reload");
    library.erase(base);
    library.publish(catalog);
    expect(!installed_map("fixture-deck","1"),"removed revision");
    reject([&]{read_story(story);},"deleted dependency");
    ProfileArchive(root).backup(fixtures/"restored.zip");
    // The original location still holds the story after its dependency was removed.
    profile.backup(fixtures/"without-map.zip");
    expect(library.install(library.prepare(original)),"reinstall");
    library.publish(catalog);
    auto pb=records.load_best(first,BudgetClass::Open,"day",VehicleId::Bike);
    expect(pb && pb->can_replay(first,VehicleId::Bike),"reinstalled ghost");
    std::cout<<"[PASS] backup, restore and reinstalled ghost\n";
    MapLibrary full(fixtures/"full");
    for(int i=0;i<16;++i) full.install(full.prepare(fixtures/(std::to_string(i)+".json")));
    expect(full.install(base) && full.maps().size()==17,"old revision cap");
    MapLibrary bytes(fixtures/"bytes");
    for(int i=0;i<6;++i) bytes.install(bytes.prepare(fixtures/("large"+std::to_string(i)+".json")));
    expect(bytes.install(bytes.prepare(fixtures/"large6.json")),"old byte quota");
    expect(bytes.install(bytes.prepare(fixtures/"at-limit.json")),"maximum byte budget");
    auto paths=MapLibrary::source_paths(bytes.snapshot());
    expect(paths.size()==8 && fs::file_size(fixtures/"bytes"/paths.back())==map_limits::source_bytes &&
        bytes.snapshot().size()<240000,"lightweight independent sources");
    using J=JsonValue;
    const auto current=fixtures/"current";
    MapLibrary installed(current);
    installed.load();
    expect(installed.install(installed.prepare(original)),"install independent source");
    const auto originals=MapLibrary::source_paths(installed.snapshot());
    expect(originals.size()==1,"one installed original");
    auto original_path=current/originals.front();
    auto timestamp=fs::last_write_time(original_path);
    MapLibrary reopened(current);
    reopened.load(true);
    expect(reopened.original(reopened.maps().front())==base->source &&
        reopened.install(reopened.prepare(fixtures/"next.json")) && fs::last_write_time(original_path)==timestamp,
        "unchanged map rewritten");
    std::fstream(original_path,std::ios::binary|std::ios::in|std::ios::out).put('!');
    reject([&]{reopened.verify_sources();},"same-size corruption");
    reject([&]{load_map_bundle(reopened.maps().front()->desc,{});},"corrupt trip");
    reject([&]{reopened.erase(reopened.maps().front());},"discarding edited source");
    auto capacity=[](size_t n,std::string size) {
        J::Array rows;
        for(size_t i=0;i<n;++i)
            rows.push_back(J::make_object({{"key",J::make_string(size+std::to_string(10000000+i))}}));
        return MapLibrary::source_paths(to_json_string(J::make_object({{"version",J::make_number(2)},
            {"maps",J::make_array(std::move(rows))}})));
    };
    expect(capacity(1000,"00000400").size()==1000 && capacity(64,"01000000").size()==64,
        "revision and byte boundaries");
    reject([&]{capacity(1001,"00000400");},"revision overflow");
    reject([&]{capacity(65,"01000000");},"library overflow");
    reject([&]{capacity(1,"01000001");},"single file overflow");
    reject([&]{capacity(1,"../abcde");},"unsafe source path");
    std::ofstream(root/"maps.json")<<"{";
    reject([&]{library.load();},"corrupt library");
    expect(library.maps().size()==2,"lost last good maps");
    reject([&]{library.erase(second);},"overwriting corrupt library");
    std::cout<<"[PASS] quotas and corruption rollback\n";
}
} // namespace forzero
