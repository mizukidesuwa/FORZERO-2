#include "app/garage.hpp"
#include "render/skin_mesh.hpp"
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
namespace fs=std::filesystem;
using namespace forzero;
int main(int argc,char** argv) try {
    auto check=[](bool condition,const char* label){ if (!condition) throw std::runtime_error(label); };
    StylePack pack;
    int count=0;
    GarageParts catalog;
    std::size_t checked=0;
    for (const auto& finish:bike_paints()) {
        const auto original=load_mesh_pack("assets/garage/"+finish.id+".fzms");
        catalog.select(finish.id,original.crc32);
        for(std::size_t i=0;i<original.submeshes.size();++i) {
            const auto& a=original.submeshes[i];
            const auto b=catalog.part(i);
            check(a.name==b.name && a.flags==b.flags && a.material_id==b.material_id &&
                  a.vertex_count==b.vertex_count && a.index_count==b.index_count &&
                  a.indices==b.indices && a.vertices.size()==b.vertices.size() &&
                  !std::memcmp(a.vertices.data(),b.vertices.data(),a.vertices.size()*sizeof(float)),
                  "part reconstruction differs from full FZMS");
            ++checked;
        }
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
    // Independently check the four 6.x handlebar contacts, not just the
    // presence of a nonzero grip in the exported category table.
    constexpr Vec3 bars[]{{.43,1.052,.238},{.545,.945,.171},{.510,.986,.171},{.529,.975,.220}};
    pack.model.rear[0]=-.62f;
    pack.model.front[0]=.65f;
    pack.model.front[1]=pack.model.rear[1]=.347f;
    pack.model.pivot[0]=.483f; pack.model.pivot[1]=.756f;
    auto kit=split_vehicle_assembly(VehicleId::Bike,{},{});
    GarageModels projection;
    auto select=[&](BikeStyle look={}) {
        check(pack.select(look,{},"classic",{},&kit),"assembly changed");
        check(!pack.select(look,{},"classic",{},&kit),"assembly cache");
        size_t indices=0;
        for (const auto& sm:pack.model.submeshes) {
            check(sm.vertex_count*11==sm.vertices.size() && sm.index_count==sm.indices.size() &&
                  sm.index_count && sm.index_count%3==0,"assembly layout");
            for (auto v:sm.vertices) check(std::isfinite(v),"finite assembly");
            for (auto i:sm.indices) check(i<sm.vertex_count,"assembly index");
            indices+=sm.index_count;
        }
        projection.assemble(VehicleId::Bike,pack.model,true);
        check(projection.bike.triangle_count()*3==indices,"each assembly part submitted exactly once");
        return indices;
    };
    auto mesh=[&](const char* name)->const SubmeshData& {
        auto p=pack.model.find(name); check(p,name); return *p;
    };
    for (int k=0;k<4;++k) {
        select({k,0,0,k,k%3});
        check(pack.grip.x==bars[k].x && pack.grip.y==bars[k].y && pack.grip.z==bars[k].z,"6.x grip");
        const auto& v=mesh("bike_steering").vertices;
        for (double side:{-1.,1.}) {
            bool contact=false;
            for (size_t i=0;i<v.size();i+=11)
                contact|=std::hypot(v[i]+pack.model.pivot[0]-bars[k].x,v[i+1]+pack.model.pivot[1]-bars[k].y,
                                    v[i+2]-side*bars[k].z)<.021;
            check(contact,"both grips meet steering mesh");
        }
    }
    const auto single=select();
    const auto rotor=mesh("bike_front_wheel").vertices;
    const auto chain=mesh("bike_chain").vertices;
    const auto ring=mesh("bike_ring").vertices;
    const auto cassette=mesh("bike_cassette").vertices;
    auto remove=[&](std::string_view mount) {
        std::erase_if(kit.items,[&](const auto& p){return p.mount==mount;});
    };
    kit.items.push_back({"cog","stock",max_cog});
    check(select()>single && mesh("bike_cassette").vertex_count*11>cassette.size(),"second cog");
    const auto shifted=mesh("bike_chain").vertices;
    kit.engaged=max_cog;
    const auto paired=select();
    check(mesh("bike_chain").vertices!=shifted && mesh("bike_chain").vertices!=chain,"engaged sprocket drives chain path");
    auto skin=parse_skin(to_json_string(parse_json_file("tools/skin/example.json")));
    const auto view=project_skin(*skin,false,skin_angles[2],.7,false,330,220,&pack.model,pack.grip);
    check(view.size()==paired+3*(skin->triangles+184),"skin export includes all mechanical parts exactly once");
    for (int i=0;i<max_sprockets-2;++i) kit.items.push_back({"cog","stock",max_cog-1-i});
    for (auto& part:kit.items) if (part.mount=="ring") part.teeth=min_ring;
    check(select()>paired && mesh("bike_ring").vertices!=ring,"full cassette and smaller chainring");
    remove("chain"); select();
    check(!pack.model.find("bike_chain"),"chain removed");
    remove("ring"); remove("cog"); kit.engaged=0; select();
    check(!pack.model.find("bike_ring") && !pack.model.find("bike_cassette"),"bare drivetrain");
    for (auto& part:kit.items) if (part.mount=="rearBrake") part.key="power";
    select();
    check(mesh("bike_rear_wheel").vertices!=rotor && mesh("bike_front_wheel").vertices==rotor,"independent rotor");
    remove("frontBrake"); select();
    check(mesh("bike_front_wheel").vertices.size()<rotor.size() &&
          mesh("bike_rear_wheel").vertices.size()==rotor.size(),"front rotor removed");
    remove("rearTyre"); select();
    check(!projection.rear_tyre && projection.front_tyre && projection.frame &&
          pack.model.find("bike_rear_rotor") && !pack.model.find("bike_rear_wheel"),"rotor without tyre contact");
    remove("rearBrake"); remove("frame"); select();
    check(pack.model.submeshes.size()==1 && pack.model.find("bike_front_wheel"),"front only");
    remove("frontTyre"); kit.items.push_back({"rearTyre","stock"}); select();
    check(pack.model.submeshes.size()==1 && pack.model.find("bike_rear_wheel"),"rear only");
    kit={};
    check(select()==0 && projection.bike.empty(),"empty workbench");
    for (const auto& finish:bike_paints()) {
        for (const auto& item:default_loadouts().bike) {
            const auto pieces=split_vehicle_assembly(VehicleId::Bike,item.parts,{});
            pack.select(item.look,item.parts,finish.id,{},&pieces);
            const auto& v=mesh("bike_frame").vertices;
            for (size_t j=0;j<v.size();j+=11) {
                const int material=bike_mesh::paint(v.data()+j);
                check(material!=0x656d61 && material!=0xb8c2ba && material!=0x8f9a92 && material!=0xd4a22b,
                      "remove old chain, cassette and cassette cover");
            }
        }
    }
    check(pack.select({},{},"classic") && mesh("bike_frame").vertices==frame &&
          mesh("bike_wheel").vertices==wheel,"restore untouched legacy mesh");
    const auto root=fs::absolute(argv[0]).parent_path()/("award-check-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directories(root/"records"),"isolated medal save");
    if(fs::is_regular_file("assets/garage/red.fzpt")) {
        const auto crc=parse_json_file("assets/garage/red.json").at("crc").as_number();
        fs::copy_file("assets/garage/classic.fzms",root/"classic.fzms");
        fs::copy_file("assets/garage/red.fzpt",root/"red.fzpt");
        GarageParts staged;
        staged.select("red",crc,root);
        check(!staged.part(0).vertices.empty(),"standalone palette");
        auto reject=[&](double expected) {
            try { staged.select("red",expected,root); }
            catch(const std::runtime_error&) { return; }
            throw std::runtime_error("Bad paint table accepted");
        };
        reject(crc+1);
        fs::resize_file(root/"red.fzpt",52);
        reject(crc);
        fs::remove(root/"red.fzpt");
        fs::copy_file("assets/garage/red.fzms",root/"red.fzms");
        GarageParts legacy;
        legacy.select("red",crc,root);
        check(staged.part(0).vertices==legacy.part(0).vertices,"legacy full paint library");
    }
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

    // Both catalogs belong to the same campus. Change only isolated copies of the tables.
    const auto tables=fs::path("assets/maps")/run.campus;
    fs::create_directories(root/tables);
    fs::copy_file(tables/"official.json",root/tables/"official.json");
    fs::copy_file(tables/"official.json",root/tables/"designed.json");
    const auto design=parse_json_file((tables/"designed.json").string());
    const auto& course=design.at("courses").as_array().front();
    const auto& marks=course.at("variants").as_array().front().at("bike");
    const auto author_ms=marks.at("author").as_number();
    run.time_ms=targets.at("gold").as_number();
    run.samples.back().t_ms=run.time_ms;
    check(save_record_json(run,first),"official gold on shared campus");
    auto designed_best=[&](const char* variant,const char* weather,double ms) {
        run.route_id="designed-"+run.campus+"-"+course.at("id").as_string()+"-"+variant;
        run.weather=weather;
        run.time_ms=run.samples.back().t_ms=ms;
        const auto path=root/"records"/(run.campus+"_"+run.route_id+"_open_"+weather+".json");
        check(save_record_json(run,path.string()),"save designed best");
        return path;
    };
    auto totals=[&](int gold,int author,const char* label) {
        awards.refresh(root.string());
        check(awards.gold==gold && awards.author==author &&
              awards.allowed("obsidian")==bool(author) && awards.allowed("amethyst")==bool(author || gold>=6),label);
    };
    designed_best("reverse-1","day",author_ms);
    designed_best("forward-2","day",author_ms);
    designed_best("forward-1","day",4000);
    run.map_revision="other-revision";
    const auto rain=designed_best("forward-1","rain",author_ms);
    totals(1,0,"designed medals require a valid forward single lap and matching revision");
    run.map_revision=design.at("mapRevision").as_string();
    const auto day=designed_best("forward-1","day",marks.at("gold").as_number());
    totals(2,0,"official and designed golds are distinct");
    run.map_revision.clear();
    designed_best("forward-1","rain",author_ms);
    totals(2,1,"legacy designed author upgrades the same route");
    totals(2,1,"repeat scan retains both catalogs");
    const auto cwd=fs::current_path();
    fs::current_path(root);
    totals(1,0,"changed designed table invalidates only its cached medals");
    check(fs::remove(root/tables/"designed.json"),"remove isolated designed table");
    totals(1,0,"missing designed table preserves official medals");
    fs::current_path(cwd);
    totals(2,1,"restored designed table");
    check(fs::remove(rain),"remove designed author");
    totals(2,0,"designed gold survives removal of author best");
    check(fs::remove(day),"remove designed gold");
    totals(1,0,"only official gold remains");
    fs::remove_all(root);
    std::cout<<"[PASS] "<<checked<<" bit-exact parts, "<<count
             <<" bike styles, grips, independent wheels and brakes, chain, cassette, skin export, cache, medal unlocks\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
