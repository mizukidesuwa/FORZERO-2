#include "race/skin.hpp"
#include "render/skin_mesh.hpp"
#include "core/json.hpp"
#include <iostream>
#include <fstream>

namespace fs=std::filesystem;
using namespace forzero;
namespace {
void check(bool ok,const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
void reject(const std::string& raw) {
    try { parse_skin(raw); }
    catch(const std::exception&) { return; }
    throw std::runtime_error("accepted unsafe model "+raw);
}
void pose_checks(const RiderSkin& skin) {
    for(bool trail:{false,true}){
        Rider r{};
        RiderLimbsMesh mesh;
        std::vector<float> previous;
        for(int i=0;i<8;i++){
            r.pedal_phase=.15+i*.4;r.travel=i*.3;r.tuck=i*.1;r.lean=i*.03;
            auto steer=mat4_placement({},0,i*.025);
            build_skin_mesh(mesh,skin,r,steer,trail,.06);
            check(int(mesh.indices.size())==3*(skin.triangles+(trail?0:184)),"draw count "+skin.id);
            for(auto k:mesh.indices)check(k<mesh.vertices.size()/11,"index");
            for(auto f:mesh.vertices)check(std::isfinite(f),"non-finite vertex");
            if(skin.id=="sunset"){
                check(mesh.vertices!=previous,"motion");
                previous=mesh.vertices;
            }
        }
    }
}
}
int main(int argc,char** argv) try {
    if(argc==2) {
        std::ifstream in(fs::path(reinterpret_cast<const char8_t*>(argv[1])),std::ios::binary);
        auto s=parse_skin(std::string(std::istreambuf_iterator<char>(in),{}));
        pose_checks(*s);
        std::cout<<s->hash<<" "<<s->triangles<<" triangles\n";return 0;
    }
    auto root=parse_json_file("tools/skin/reference.json");
    for(auto& test:root.as_array()){
        const auto input=to_json_string(test.at("input"));
        auto s=parse_skin(input);
        check(s->hash==test.at("hash").as_string(),s->id+" hash "+s->hash);
        check(s->triangles==test.at("triangles").as_int(),s->id+" triangle count");
        check(parse_skin(s->json)->hash==s->hash,"roundtrip");
        check(parse_skin("外部回复\n"+input+"\n结束")->hash==s->hash,"fenced");
        check(parse_skin("{\"confidence\":1,\"spec\":"+input+"}")->hash==s->hash,"proposal");
        pose_checks(*s);
    }
    const std::string prefix=R"({"schemaVersion":2,"id":"safe","base":{"kind":"robot"},)";
    for(auto raw:{R"("url":"abc")",R"("unknown":1)",R"("triangleBudget":2)",R"("paint":{"head":"missing"})",
        R"("parts":[{"id":"head","primitive":"mesh","vertices":[[0,0,0],[0,1,0],[0,2,0]],"faces":[[0,1,2]],"material":"ink"}])",
        R"("joints":[{"id":"x","parent":"x","axis":"x","pivot":[0,1,0],"amount":0.1}])",
        R"("parts":[{"id":"a","mirror":"a","primitive":"box","material":"ink","size":[0.1,0.1,0.1],"center":[0,1,0]}])",
        R"("parts":[{"id":"a","primitive":"box","material":"ink","size":[0.1,0.1,0.1],"center":[0,2.5,0]}])",
        R"("allowedVehicles":["bike","bike"])"})reject(prefix+raw+"}");
    reject(std::string(131073,' '));reject(R"({"schemaVersion":2,"id":"default","base":{}})");
    auto one=parse_skin(prefix+R"("allowedVehicles":["bike"],"parts":[{"id":"a","mirror":"b","primitive":"box","material":"ink","size":[0.1,0.1,0.1],"center":[0,1,0.17]}]})");
    check(one->bike&&!one->trail&&one->triangles==896,"vehicle or mirror");
    auto temp=fs::temp_directory_path()/("forzero-skin-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(temp),"test folder");
    SkinStudio ui;
    ui.load(temp);
    ui.inspect(to_json_string(root.arr_val.at(1).at("input")));
    ui.select("upgrade");
    check(ui.preview()&&ui.preview()->version==2&&ui.preview()->id=="leaf-v2","legacy upgrade "+ui.page().body);
    ui.cancel();
    ui.import_file("tools/skin/example.json");
    check(ui.preview()&&!ui.active(),"preview");
    auto original=ui.preview();
    ui.select("pin");ui.select("locks");ui.select("lock:body");ui.select("locks");
    auto draft=parse_json_file("tools/skin/example.json");
    draft.set("palette",JsonValue::make_object({{"coat",JsonValue::make_string("#101010")}}));
    ui.inspect(to_json_string(draft));
    check(ui.preview()==original&&ui.page().body.find("锁定")!=std::string::npos,"locked palette");
    ui.select("edit");
    check(fs::exists(temp/"skins"/"exports"/"edit-sunset-zh.txt"),"revision prompt");
    ui.select("locks");ui.select("clear");ui.select("locks");ui.inspect(to_json_string(draft));
    check(ui.preview()!=original,"unlocked revision");
    ui.select("compare");
    check(ui.preview()==original,"original comparison");
    ui.select("compare");ui.select("release");
    ui.select("apply");ui.rename("新名字");
    ui.load(temp);check(ui.active()&&ui.active()->label=="新名字","restore");
    ui.inspect("bad");check(ui.preview()==ui.active(),"atomic invalid import");
    ui.select("export");ui.select("template");
    auto folder=temp/"skins"/"exports";
    check(fs::exists(folder/("skin-sunset-"+ui.active()->hash+".json"))&&fs::exists(folder/"zh-high.txt"),"export");
    ui.select("delete");check(bool(ui.active()),"confirm");
    ui.select("delete");ui.load(temp);
    check(!ui.active(),"remove");
    fs::remove_all(temp);
    std::cout<<"[PASS] "<<root.arr_val.size()<<" legacy and QSS models, hashes, geometry, animation, invalid imports, library and exports\n";
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
