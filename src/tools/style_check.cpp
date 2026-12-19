#include "app/garage.hpp"
#include <chrono>
#include <iostream>
namespace fs=std::filesystem;
using namespace forzero;
int main(int argc,char** argv) try {
    auto check=[](bool condition,const char* label){ if (!condition) throw std::runtime_error(label); };
    StylePack pack;
    int count=0;
    for (const auto& finish:bike_paints()) {
        for (auto& item:default_loadouts().bike) {
            check(pack.select(item.look,item.parts,finish.id),"loadout");
            check(!pack.select(item.look,item.parts,finish.id),"cache");
            check(pack.model.submeshes.size()==4 && pack.grip.x>0,"model and grip");
            for (auto& mesh:pack.model.submeshes) {
                check(mesh.vertices.size()==size_t(mesh.vertex_count)*11 && !mesh.indices.empty(),"vertex layout");
                for (auto index:mesh.indices) check(index<mesh.vertex_count,"index");
            }
            ++count;
        }
    }
    pack.select({},{},"classic");
    const auto wheel=pack.model.find("bike_wheel")->vertices;
    const auto frame=pack.model.find("bike_frame")->vertices;
    BikeParts race;
    race.tyres="race"; race.frame="aero";
    pack.select({},race,"classic");
    check(pack.model.find("bike_wheel")->vertices!=wheel && pack.model.find("bike_frame")->vertices!=frame,
          "performance upgrades alter the model");
    check(pack.select({},race,"classic","stock") && pack.model.find("bike_rear_wheel") &&
          pack.model.find("bike_rear_wheel")->vertices==wheel &&
          pack.model.find("bike_wheel")->vertices!=wheel,"independent rear tyre mesh");
    check(pack.select({},race,"classic") && !pack.model.find("bike_rear_wheel"),"return to matched wheels");
    const auto root=fs::absolute(argv[0]).parent_path()/("award-check-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directories(root/"records"),"isolated medal save");
    const auto map=parse_json_file("assets/maps/bloomsbury/official.json");
    const auto& base=map.at("courses").as_array().front();
    RunRecord run;
    run.campus="bloomsbury";
    run.map_revision=map.at("mapRevision").as_string();
    run.route_id="official-bloomsbury-"+base.at("id").as_string()+"-forward-1";
    run.budget_class="open"; run.weather="day";
    const auto& targets=base.at("variants").as_array().front().at("bike");
    run.time_ms=targets.at("author").as_number();
    run.samples={{0,0,0,0,0,0,0,0},{run.time_ms,10,0,0,0,0,10,0}};
    PaintAwards awards;
    for (const char* key:{"_open_day","_open_rain"}) {
        run.weather=std::string_view(key)=="_open_day"?"day":"rain";
        auto path=root/"records"/(run.campus+"_"+run.route_id+key+".json");
        check(save_record_json(run,path.string()),"record");
    }
    const int copies=argc>1 && std::string_view(argv[1])=="--stress"?128:8;
    run.samples.clear();
    for (int i=0;i<=1000;++i) run.samples.push_back({run.time_ms*i/1000,0,0,0,0,0,0,0});
    const auto prefix=root/"records"/(run.campus+"_"+run.route_id+"_open_rain_traffic");
    const auto first=prefix.string()+"0.json";
    check(save_record_json(run,first),"long ghost");
    for (int i=1;i<copies;++i) fs::copy_file(first,prefix.string()+std::to_string(i)+".json");
    auto measure=[&]{
        const auto start=std::chrono::steady_clock::now();
        awards.refresh(root.string());
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    };
    const double cold=measure(), warm=measure();
    std::cout<<copies<<" x "<<run.samples.size()<<" samples, medal scan ms "<<cold<<", repeat "<<warm<<'\n';
    check(awards.gold==1 && awards.author==1 && awards.allowed("obsidian"),"deduplicated medals");
    // Drop the duplicate files, then overwrite the sole surviving result.
    for (auto& file:fs::directory_iterator(root/"records"))
        if (file.path()!=first) fs::remove(file.path());
    awards.refresh(root.string());
    check(awards.author==1,"remaining author time");
    const auto stamp=fs::last_write_time(first);
    run.time_ms=targets.at("gold").as_number();
    check(save_record_json(run,first),"overwrite best time");
    fs::last_write_time(first,stamp+std::chrono::seconds(2));
    awards.refresh(root.string());
    check(awards.gold==1 && !awards.author && !awards.allowed("obsidian") && !awards.allowed("amethyst"),
          "overwrite invalidates cached author time");
    run.samples.resize(1);
    check(save_record_json(run,first),"incomplete ghost");
    fs::last_write_time(first,stamp+std::chrono::seconds(2));
    awards.refresh(root.string());
    check(!awards.gold && !awards.author,"size change and incomplete record");
    run.samples.resize(2);
    run.time_ms=targets.at("author").as_number();
    run.parts.tyres="glue";
    check(save_record_json(run,first),"illegal record");
    awards.refresh(root.string());
    awards.refresh(root.string());
    check(!awards.gold && !awards.author,"illegal parts cannot unlock paint");
    run.parts.tyres="stock";
    check(save_record_json(run,first),"restore best time");
    awards.refresh(root.string());
    check(awards.author==1,"restored record");
    awards.refresh((root/"empty").string());
    check(!awards.gold && !awards.author,"save switch");
    awards.refresh(root.string());
    check(awards.author==1,"return to save");
    check(fs::remove(first),"remove last result");
    awards.refresh(root.string());
    check(!awards.gold && !awards.author,"removed record");
    fs::remove_all(root);
    std::cout<<"[PASS] "<<count<<" bike styles, grip, equipment geometry, cache, medal unlocks\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
