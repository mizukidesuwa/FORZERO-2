#include "race/activities.hpp"
#include "race/phone.hpp"
#include "race/player_profile.hpp"
#include "race/profile_archive.hpp"
#include "race/time_trial.hpp"
#include "sim/bike_assembly.hpp"
#include "world/map_world_query.hpp"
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

int main() try {
    Scratch work;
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
    auto params=load_sim_params("baselines/hk-dam-r5/params.json");
    MapWorldQuery world("assets/maps/tai-tam-tuk/world.fzwq",params.flyover_clearance);
    auto route=make_starter_route(world,params);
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
                         "stories/invalid.json","scenes/disguised.fzscene","exports/test.json"}) {
        bad_zip(broken,key,read(root/"profile.json"));
        must_fail(broken);
    }
    bad_zip(broken,"stories/progress/test.json","{}");
    must_fail(broken);
    fs::resize_file(file,fs::file_size(file)/2);
    must_fail(file);
    std::cout<<"[PASS] ZIP backup, original, restored and fresh slots, portable content, damaged and unsafe files rejected\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<"\n"; return 1; }
