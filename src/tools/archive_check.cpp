#include "race/activities.hpp"
#include "race/phone.hpp"
#include "race/player_profile.hpp"
#include "race/profile_archive.hpp"
#include "race/ride_journal.hpp"
#include "race/time_trial.hpp"
#include "sim/bike_build.hpp"
#include "world/map_world_query.hpp"
#include "world/map_library.hpp"
#include "world/scenery.hpp"

#include <miniz.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace forzero;
namespace fs=std::filesystem;

void check(bool ok,const char* why) {
    if(!ok) throw std::runtime_error(why);
}

std::string read(const fs::path& p) {
    std::ifstream in(p,std::ios::binary);
    check(bool(in),"missing file");
    return {std::istreambuf_iterator<char>(in),{}};
}

struct Scratch {
    fs::path path=fs::temp_directory_path()/("forzero-archive-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch(){check(fs::create_directory(path),"scratch directory");}
    ~Scratch(){std::error_code ec;fs::remove_all(path,ec);}
};

void bad_zip(const fs::path& path,const std::string& name,const std::string& profile) {
    mz_zip_archive z{};
    check(mz_zip_writer_init_file(&z,path.string().c_str(),0),"test ZIP");
    auto add=[&](const char* key,const std::string& data){
        check(mz_zip_writer_add_mem(&z,key,data.data(),data.size(),0),"test entry");
    };
    add("forzero-backup.json",R"({"schema":"forzero-backup-v1","entries":2})");
    add("profile.json",profile);
    add(name.c_str(),"{}");
    check(mz_zip_writer_finalize_archive(&z) && mz_zip_writer_end(&z),"test ZIP close");
}

void check_map_backup(const fs::path& root) {
    check(save_player_profile({},(root/"profile.json").string()),"map profile");
    const auto source="tools/map-kit/scripts/fixtures/cycle-crossing-ugc.json";
    const auto original=read(source);
    MapLibrary library(root);
    library.load();
    check(library.install(library.prepare(source)),"install player map");
    const auto index=read(root/"maps.json");
    const auto files=MapLibrary::source_paths(index);
    check(files.size()==1 && read(root/files.front())==original,"installed source changed");
    const auto orphan=fs::path("map-sources/0000000200000000.json");
    std::ofstream(root/orphan)<<"{}";
    ProfileArchive split(root);
    split.backup(root/"split.zip");
    split.restore(root/"split.zip");
    auto clone=ProfileArchive(root).active();
    check(clone!=root && read(clone/"maps.json")==index && read(clone/files.front())==original &&
          !fs::exists(clone/orphan),"backup must contain only indexed maps");
    std::ofstream(root/files.front(),std::ios::binary)<<std::string(original.size(),' ');
    bool refused=false;
    try { split.backup(root/"broken-map.zip"); } catch(...) { refused=true; }
    check(refused && !fs::exists(root/"broken-map.zip"),"corrupt map was backed up");
    std::cout<<"[PASS] Split-map restore, exact originals, orphan exclusion and corruption check\n";
}

int main() try {
    Scratch work;
    check_map_backup(work.path/"map-backup");
    const auto root=work.path/"game";
    ProfileArchive profiles(root);
    PlayerProfile p;
    p.last_map="bloomsbury";
    p.graphics={GraphicsMode::Clear,85,90};
    p.tuning.assembly=split_bike(p.parts,p.tuning);
    p.loadouts.trail.front().name="跑山";
    p.map_poses["bloomsbury"]={{1.2,-1.1,91.5},0.4};
    check(save_player_profile(p,(root/"profile.json").string()),"profile");
    Phone phone;
    ActivityProgress progress;
    progress.total_deliveries=9;
    check(phone.save((root/"phone.json").string()) && progress.save((root/"activities.json").string()),"journey");
    RideJournal journal;
    {
        RideJournal honors;
        ActivityProgress rides;
        auto& singles=rides.discovered["@explore:1:solo"];
        singles.insert("@/missing/f/1/bike");
        singles.insert("test@1/route/bike");
        singles.insert("test@1/course/r/0/trail");
        check(RideJournal::speed_count(rides,false)==0,"malformed combinations");
        for(int i=0;i<20;++i) {
            const auto key=std::string(i<16?"test@1":"rider@1#hash")+"/r"+std::to_string(i/8)+
                (i%2?"/f/":"/r/")+std::to_string(1+(i/2)%2)+(i%8<4?"/bike":"/trail");
            singles.insert(key);
            if(i%4==0) rides.discovered["@explore:1:friends"].insert(key);
        }
        rides.wins=rides.total_deliveries=1;
        honors.sync(rides,Exploration{},true,true);
        honors.finish(true,true,true);
        check(honors.latest.empty() && honors.earned.size()==RideJournal::Count &&
              RideJournal::speed_count(rides,false,0)==16 && RideJournal::speed_count(rides,false,1)==4 &&
              RideJournal::speed_count(rides,true,1)==1 && RideJournal::speed_count(rides,true)==5,
              "history, riders, routes, versions and categories");
    }
    {
        RideJournal marker;
        const auto blocked=work.path/"no-journal-here";
        check(marker.open(blocked),"open journal without a directory");
        marker.visit("port@1#a","Harbor",true);
        std::ofstream(blocked)<<"keep";
        check(!marker.remember_road("r/1") && marker.failed() && marker.next_road()=="" && read(blocked)=="keep",
              "failed write left a phantom bookmark");
        const auto local=work.path/"local-journal";
        check(marker.open(local),"local journal");
        marker.visit("port@1#a","Harbor",true);
        check(marker.remember_road("r/1"),"local marker");
        marker.visit("port@1#b","Harbor",true);
        check(marker.next_road()=="" && marker.remember_road("r/2"),"another package hash reused the marker");
        check(marker.open(local),"reload local markers");
        marker.visit("port@1#a","Harbor",true);
        check(marker.next_road()=="r/1","original local bookmark lost");
    }
    check(journal.open(root),"journal start");
    journal.visit("test@1","Test map",false);
    journal.ride(RideJournal::Ride,4,1,4,1);
    journal.ride(RideJournal::Ride,3,1,3,.5); // replayed interval
    journal.ride(RideJournal::Ride,1200,1,4,2); // teleport
    journal.ride(RideJournal::Practice,2,.5,4,0);
    journal.ride(RideJournal::Race,6,1,6,0);
    journal.sync(progress,Exploration{},false,true);
    journal.finish(true,false);
    journal.change_notices();
    check(journal.flush(),"save journal");
    {
        RideJournal original;
        check(original.open(root) && !original.next_road(),"unselected journal");
        original.visit("test@1","Test map",false);
        check(original.next_road() && original.next_road()->empty() &&
              read(root/RideJournal::filename).find("nextRoad")==std::string::npos,"legacy journal");
    }
    check(journal.remember_road("east/r/1") && journal.next_road()=="east/r/1" &&
          !journal.remember_road(std::string(2048,'x')) && journal.next_road()=="east/r/1","bookmark bounds");
    journal.visit("test@2","New revision",false);
    check(journal.next_road() && journal.next_road()->empty(),"bookmark from different revision");
    check(journal.flush(),"save again");
    check(RideJournal::stage(0,0)==0 && RideJournal::stage(1,8)==1 && RideJournal::stage(2,8)==2 &&
          RideJournal::stage(4,8)==3 && RideJournal::stage(9,10)==4,"exploration stages");
    auto params=load_sim_params("assets/physics/ride.json");
    MapWorldQuery world("assets/maps/tai-tam-tuk/world.fzwq",params.flyover_clearance);
    auto route=make_starter_route(world);
    route.id="test";
    TimeTrialSession tt;
    tt.set_save_root(root.string());
    check(save_route_json(route,tt.route_path_for(route)),"route");
    RunRecord record;
    record.campus=route.campus;record.route_id=route.id;record.samples.resize(2);
    record.time_ms=500;
    check(save_record_json(record,(root/"records"/"test.json").string()),"personal best");
    Scenery scene(world);
    scene.save(root/"scenes"/"tai-tam-tuk.fzscene");
    fs::create_directories(root/"stories"/"progress");
    fs::copy_file("tools/story/example.json",root/"stories"/"stage.json");
    std::ofstream(root/"stories"/"progress"/"book.json")<<"{}";
    fs::create_directories(root/"exports");
    std::ofstream(root/"exports"/"copy.json")<<"{}";
    std::ofstream(root/"invitation.txt")<<"private";
    fs::create_directories(root/"challenges");
    for(const auto* file:{"archive.json","archive-v2.json"})
        std::ofstream(root/"challenges"/file)<<"{\"format\":\"BudgetChallengeArchive\",\"schemaVersion\":"
            <<(std::string_view(file)=="archive-v2.json"?2:1)<<",\"entries\":[]}";
    std::ofstream(root/"profile.json.tmp")<<"partial";
    auto file=work.path/fs::path(u8"骑行.zip");
    profiles.backup(file);
    bool refused=false;
    try{ profiles.backup(file); }catch(...){refused=true;}
    check(refused,"backup was overwritten");
    profiles.restore(file);
    const auto clone=ProfileArchive(root).active();
    check(clone!=root && profiles.active()==root && profiles.next_label()==ProfileArchive(root).current_label(),"unsafe selection");
    for(const auto& item:fs::recursive_directory_iterator(root)) {
        const auto rel=item.path().lexically_relative(root);
        if(!item.is_regular_file() || *rel.begin()=="profiles" || rel=="next-profile.txt") continue;
        if(*rel.begin()=="exports" || rel=="invitation.txt" || rel=="profile.json.tmp")
            check(!fs::exists(clone/rel),"unrelated file in backup");
        else check(read(item.path())==read(clone/rel),"restored file changed");
    }
    PlayerProfile restored;
    RideJournal copy;
    check(copy.open(clone) && !copy.notices && copy.earned.size()==3 && !copy.earned.at("gold").empty() &&
          copy.earned.at("delivery").empty() && copy.maps.size()==2 && copy.maps.at("test@1").riding.meters==12 &&
          RideJournal::sum(copy.lifetime).seconds==2.5 && RideJournal::sum(copy.session).meters==0,"restored honors and totals");
    copy.visit("test@1","Test map",false);
    check(copy.next_road()=="east/r/1" && copy.remember_road("east/f/1"),"archive bookmark and change direction");
    check(copy.open(clone),"reopen bookmark");
    copy.visit("test@1","Test map",false);
    check(copy.next_road()=="east/f/1" && copy.remember_road({}) && copy.open(clone),"clear bookmark");
    copy.visit("test@1","Test map",false);
    check(copy.next_road() && copy.next_road()->empty(),"bookmark restored after clear");
    check(load_player_profile((clone/"profile.json").string(),restored) && restored.graphics==p.graphics &&
        restored.loadouts==p.loadouts && restored.tuning.assembly==p.tuning.assembly &&
        restored.map_poses.at("bloomsbury").position.z==91.5,"restored garage/settings");
    profiles.cycle(-1);
    check(ProfileArchive(root).active()==root,"original profile");
    profiles.cycle(1);
    check(ProfileArchive(root).active()==clone,"restored again");
    profiles.create();
    const auto fresh=ProfileArchive(root).active();
    check(fresh!=root && fresh!=clone && !fs::exists(fresh/"records"),"new profile");
    auto must_fail=[&](const fs::path& path) {
        bool failed=false;
        try { profiles.restore(path); } catch(...) { failed=true; }
        check(failed && ProfileArchive(root).active()==fresh && fs::is_regular_file(clone/"profile.json") &&
            !fs::exists(root/"outside.json"),"invalid backup selected");
        for(const auto& entry:fs::directory_iterator(root/"profiles"))
            check(entry.path()==clone || entry.path()==fresh,"partial profile left");
    };
    auto broken=work.path/"broken.zip";
    for(const char* key:{"../../outside.json","routes/..\\outside.json","profile.json","routes/con.json",
                         "stories/invalid.json","scenes/disguised.fzscene","exports/test.json",
                         "map-sources/0000000200000000.json","map-sources/bad.json"}) {
        bad_zip(broken,key,read(root/"profile.json"));
        must_fail(broken);
    }
    bad_zip(broken,"stories/progress/test.json","{}");
    must_fail(broken);
    fs::resize_file(file,fs::file_size(file)/2);
    must_fail(file);
    {
        const auto path=fresh/RideJournal::filename;
        std::string bad=read(root/RideJournal::filename);
        const std::string road=R"("east/r/1")";
        bad.replace(bad.find(road),road.size(),"42");
        std::ofstream(path,std::ios::binary)<<bad;
        check(read(path)==bad,"invalid bookmark fixture bytes");
        check(!copy.open(fresh) && copy.protected_file(),"accepted number as road id");
        check(!copy.remember_road("test") && !copy.flush(),"wrote a protected marker");
        check(read(path)==bad,"damaged bookmark changed");
    }
    for(const char* data:{"not json",R"({"schema":"forzero-ride-journal-v2"})"}) {
        auto path=fresh/RideJournal::filename;
        std::ofstream(path)<<data;
        check(!copy.open(fresh) && copy.protected_file(),"unreadable journal");
        copy.finish(true,true);
        check(!copy.flush() && read(path)==data,"damaged journal overwritten");
    }
    std::cout<<"[PASS] ZIP backup, original, restored and fresh slots, portable content, damaged and unsafe files rejected\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<"\n"; return 1; }
