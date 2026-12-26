#include "app/race_prep.hpp"
#include "race/profile_archive.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace forzero;
namespace fs=std::filesystem;
namespace {
void check(bool ok,const std::string& why) { if (!ok) throw std::runtime_error(why); }

void ride(Exploration& map,ActivityProgress& p) {
    const auto& sections=map.sections();
    check(map.status()==segments::Status::Ready && !sections.empty(),"no reachable sections");
    const auto& s=sections.front();
    auto trace=[&](bool reverse,bool reset,double height) {
        std::vector<Vec3> points;
        auto offset=[](const RouteGate& g,double d) {
            return Vec3{g.pos.x+d*g.forward.x,g.pos.y,g.pos.z+d*g.forward.z};
        };
        points.push_back(offset(s.gates.front(),-.5));
        for (const auto& g:s.gates) points.push_back(g.pos);
        points.push_back(offset(s.gates.back(),.5));
        if (reverse) std::reverse(points.begin(),points.end());
        map.reset();
        std::uint64_t tick=0;
        for (std::size_t i=1;i<points.size();++i) {
            if (reset && i==points.size()/2) map.reset();
            const Vec3 a=points[i-1],b=points[i];
            auto at=[&](double t) { return Vec3{mix(a.x,b.x,t),height+mix(a.y,b.y,t),mix(a.z,b.z,t)}; };
            for (int j=0;j<80;++j) map.step(at(j/80.),at((j+1)/80.),tick++,p);
        }
    };
    const auto initial=p;
    trace(false,true,0);
    trace(false,false,6);
    check(p==initial,"reset or upper deck counted");
    auto seen=[&] {
        for (const auto& [key,items]:p.discovered)
            if (key.starts_with("@explore:1:roads:") && items.contains(s.id)) return true;
        return false;
    };
    trace(true,false,0);
    check(!seen(),"reverse credited the forward edge");
    trace(false,false,0);
    check(seen(),"forward not credited");
    const auto recorded=p;
    trace(false,false,0);
    check(p==recorded,"duplicate discovery");
}

void off_road(Exploration& map,MapWorldQuery& world) {
    const auto& sections=map.sections();
    const auto section=std::find_if(sections.begin(),sections.end(),[](const auto& s){return s.id=="e0/1";});
    check(section!=sections.end() && section->gates.size()>3,"missing road departure fixture");
    const auto& gates=section->gates;
    const auto& a=gates[1].pos;
    const auto& b=gates[2].pos;
    const double dx=b.x-a.x,dz=b.z-a.z,length=std::hypot(dx,dz);
    const auto along=[&](const RouteGate& g,double offset) {
        return Vec3{g.pos.x+offset*g.forward.x,g.pos.y,g.pos.z+offset*g.forward.z};
    };
    auto trace=[&](double side,double rise) {
        std::vector<Vec3> points{along(gates.front(),-.5)};
        for (std::size_t j=0;j<gates.size();++j) {
            points.push_back(gates[j].pos);
            if (j==1) for(double t:{.22,.78})
                points.push_back({a.x+t*dx+side*dz/length,a.y+rise,a.z+t*dz-side*dx/length});
        }
        points.push_back(along(gates.back(),.5));
        ActivityProgress progress;
        map.reset();
        double grass=0;
        std::uint64_t tick=0;
        auto prev=points.front();
        for (std::size_t j=1;j<points.size();++j) {
            const auto u=points[j-1],v=points[j];
            for (int k=1;k<=100;++k) {
                const double t=k/100.;
                const Vec3 q{mix(u.x,v.x,t),mix(u.y,v.y,t),mix(u.z,v.z,t)};
                if (world.surface_kind_at(q.x,q.z,true,false)=="grass")
                    grass+=std::hypot(q.x-prev.x,q.z-prev.z);
                map.step(prev,q,tick++,progress);
                prev=q;
            }
        }
        if (side==7) check(grass>6,"fixture did not leave the road");
        for (const auto& [_,ids]:progress.discovered) if (ids.contains(section->id)) return true;
        return false;
    };
    check(!trace(7,0) && !trace(0,3) && trace(2,0),"span departure, layer change or valid offset");
}

void challenge(MapWorldQuery& world,const CustomRoute& route,ActivityProgress& p,
               const fs::path& blocked_pb = {}) {
    TimeTrialSession trial;
    if (!blocked_pb.empty()) trial.set_save_root(blocked_pb.string());
    trial.start_route(route,BudgetClass::Open,"day",{},1,false,blocked_pb.empty());
    if (!blocked_pb.empty()) {
        auto temporary = fs::path(trial.record_path_for(route,BudgetClass::Open,"day"));
        temporary += ".tmp";
        check(fs::create_directories(temporary),"blocked PB fixture");
    }
    trial.start_speed_challenge();
    Rider rider;
    auto cross=[&](const auto& g,double v) {
        const auto start=rider.position;
        const Vec3 before{g.pos.x-.05*g.forward.x,g.pos.y+g.rise,g.pos.z-.05*g.forward.z};
        if (trial.next_gate()>0) {
            // Feed every intermediate step. Skipping the ride to a gate is
            // a teleport and must not qualify as a continuous speed interval.
            const int steps=std::max(1,int(std::ceil(std::hypot(before.x-start.x,before.z-start.z)*6)));
            for (int i=1;i<=steps;++i) {
                const double t=double(i)/steps;
                const auto prev=rider.position;
                rider.position={mix(start.x,before.x,t),mix(start.y,before.y,t),mix(start.z,before.z,t)};
                trial.step(prev,rider,world,1000./120);
            }
        }
        rider.position={g.pos.x+.05*g.forward.x,g.pos.y+g.rise,g.pos.z+.05*g.forward.z};
        rider.speed=v;
        return trial.step(before,rider,world,1000./120).gate_crossed;
    };
    trial.step({},rider,world,1000./120);
    check(!cross(route.gates[1],10),"skipped gates accepted");
    for (const auto& g:route.gates) check(cross(g,1),"slow gate");
    check(trial.speed_result()->verdict==SpeedVerdict::Slow && trial.phase()==TrialPhase::Finished,
          "slow ride lost its time");
    if (!blocked_pb.empty())
        check(trial.last_was_new_pb() && trial.last_pb_save_failed() &&
              trial.last_record() && trial.pb_record() && trial.best_ghost(world),
              "failed PB save lost the real result or its ghost");
    const auto first=trial.speed_result()->attempt;
    trial.retry(BudgetClass::Open,"day",{},1);
    check(trial.speed_result()->attempt!=first && trial.speed_result()->metrics.gates==0,"stale attempt");
    trial.step({},rider,world,1000./120);
    for (const auto& g:route.gates) check(cross(g,10),"fast gate");
    auto result=*trial.speed_result();
    check(result.verdict==SpeedVerdict::Passed && collect_speed(p,result,false) &&
          !collect_speed(p,result,false),"duplicate credit");
    ++result.rules;
    check(!collect_speed(p,result,true),"unsupported rule");
    trial.enter_free_ride();
    check(!trial.speed_result(),"abandoned run");
}

void archive(const fs::path& root,ActivityProgress progress) {
    ProfileArchive profiles(root);
    const auto active=profiles.active();
    const auto file=active/"activities.json";
    check(save_player_profile({},(active/"profile.json").string()),"archive profile");
    ActivityProgress empty,restored;
    ActivitySaveSession session;
    check(session.open(file.string(),empty) && !fs::exists(file),"first activity profile");
    session.changed();
    check(session.flush(empty) && restored.load(file.string()) && restored==empty,"empty activity profile");
    progress.discovered["whut"].insert("unknown-marker");
    ++progress.attempts;
    ++progress.wins;
    ++progress.total_deliveries;
    progress.best_streak=std::max(1,progress.best_streak);
    const auto temp = fs::path(file.string()+".tmp");
    check(fs::create_directory(temp),"blocked activity temp fixture");
    session.changed();
    check(!session.flush(progress) && session.pending() && restored.load(file.string()) && restored==empty,
          "transient write failure preserved old activity data");
    check(fs::remove(temp) && session.flush(progress) && !session.pending() &&
          restored.load(file.string()) && restored==progress,"retry activity before backup");

    ActivitySaveSession unreadable;
    ActivityProgress during_failure;
#ifdef _WIN32
    const auto lock=CreateFileW(file.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(lock!=INVALID_HANDLE_VALUE,"lock activity profile");
    const bool refused=!unreadable.open(file.string(),during_failure);
    CloseHandle(lock);
    check(refused,"locked profile refused");
#else
    const auto held=active/"held-activities.json";
    fs::rename(file,held);
    check(fs::create_directory(file),"temporarily unreadable activity file");
    check(!unreadable.open(file.string(),during_failure),"unreadable profile refused");
    check(fs::remove(file),"release unreadable fixture");
    fs::rename(held,file);
#endif
    during_failure.discovered["whut"].insert("new-session-marker");
    unreadable.changed();
    check(unreadable.protected_file() && !unreadable.flush(during_failure) &&
          restored.load(file.string()) && restored==progress,"read failure must protect entire session");

    const auto invalid_path = root / std::string(33000,'x');
    std::error_code status_error;
    const bool invalid_exists=fs::exists(invalid_path,status_error);
    check(!invalid_exists,"invalid status fixture");
    if (status_error) {
        ActivitySaveSession inaccessible;
        check(!inaccessible.open(invalid_path.string(),during_failure) && inaccessible.protected_file(),
              "initial status error must protect session");
    }
    const auto backup=root/"progress.zip";
    profiles.backup(backup);
    profiles.restore(backup);
    check(restored.load((ProfileArchive(root).active()/"activities.json").string()) && restored==progress,
          "archive round trip");
    progress.discovered["@explore:2:roads:any"].insert("unknown");
    check(progress.save(file.string()),"future fixture");
    const auto snapshot=to_json_string(parse_json_file(file.string()));
    ActivitySaveSession unknown;
    check(!unknown.open(file.string(),empty),"unknown activity rules protected");
    unknown.changed();
    check(!restored.load(file.string()) && !empty.save(file.string()) &&
          !unknown.flush(empty) &&
          snapshot==to_json_string(parse_json_file(file.string())),"future rule protection");
    std::ofstream(file)<<"{";
    ActivitySaveSession corrupt;
    check(!corrupt.open(file.string(),empty),"corrupt activity file protected");
    corrupt.changed();
    check(!restored.load(file.string()) && !empty.save(file.string()) &&
          !corrupt.flush(empty) && fs::file_size(file)==1,"corrupt save");
}
}
int main() try {
    const auto stamp=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root=fs::path("build/scratch/explore-check")/stamp;
    check(fs::create_directories(root),"scratch isolation");
    const auto params=load_sim_params("baselines/hk-dam-r5/params.json");
    ActivityProgress awards;
    for (const std::string id:{"whut","bloomsbury","tai-tam-tuk","shunde2","gdut","shunde","zzu","yuehai"}) {
        MapWorldQuery world("assets/maps/"+id+"/world.fzwq",params.flyover_clearance);
        RacePrep prep;
        prep.set_map(world);
        std::cout<<id<<" sections="<<prep.exploration.sections().size()<<std::endl;
        ActivityProgress p;
        ride(prep.exploration,p);
        if (id=="whut") {
            off_road(prep.exploration,world);
            awards=p;
            challenge(world,prep.courses.front().route,awards,root/"blocked-pb");
            for (const auto& course:prep.courses) if (course.laps>1) {
                challenge(world,course.route,awards);
                std::cout<<"multi-lap gates="<<course.route.gates.size()<<'\n';
                break;
            }
            prep.exploration.prepare(world,nullptr,{});
            check(prep.exploration.status()==segments::Status::Missing && prep.exploration.sections().empty(),
                  "missing data");
        }
    }
    {
        MapLibrary library(root/"library");
        library.load();
        auto local=library.prepare("tools/map-kit/scripts/fixtures/harbor-ugc.json");
        check(library.install(local),"local map");
        std::vector<MapDescriptor> catalog;
        library.publish(catalog);
        MapWorldQuery world(local->desc.world_path,params.flyover_clearance);
        RacePrep prep;
        prep.set_map(world);
        std::cout<<world.campus()<<" sections="<<prep.exploration.sections().size()<<std::endl;
        ActivityProgress p;
        ride(prep.exploration,p);
        const auto& route=prep.courses.front().route;
        check(speed_section(route,VehicleId::Bike).find(local->hash)!=std::string::npos &&
              p.discovered.begin()->first.find(local->hash)!=std::string::npos,"local revision content identity");
        challenge(world,prep.courses.front().route,awards);
    }
    archive(root/"profile",awards);
    std::cout<<"exploration and archive passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
