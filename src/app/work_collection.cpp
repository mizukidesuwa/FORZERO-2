#include "app/work_collection.hpp"
#include "core/path_utf8.hpp"
#include "app/ride_setup.hpp"
#include "race/package_reader.hpp"
#include "race/route_store.hpp"
#include "race/skin.hpp"
#include "world/scenery.hpp"
#include <chrono>

namespace forzero {
namespace {
using W=WorkCollection;
using std::string;
namespace fs=std::filesystem;


void locate(W& out,W::Entry& item,const string& id,const string& rev) {
    bool other_revision=false;
    for(const auto& ref:out.maps) {
        if(id!=ref.id) continue;
        if(rev!=ref.rev) {other_revision=true;continue;}
        if(std::find(item.maps.begin(),item.maps.end(),ref.target)==item.maps.end()) item.maps.push_back(ref.target);
        if(item.type!=W::Story) item.detail=ref.label+"    "+item.detail;
        return;
    }
    item.problem=(other_revision?"地图修订不符，需 ":"缺少地图 ")+id+"@"+rev;
}

void dependencies(W& out,W::Entry& item,const JsonValue& node) {
    if(node.is_object()) {
        const auto* id=node.find("mapId");
        const auto* rev=node.find("mapRevision");
        if(id && rev && id->is_string() && rev->is_string()) locate(out,item,id->as_string(),rev->as_string());
        for(const auto& pair:node.as_object()) dependencies(out,item,pair.second);
    } else if(node.is_array()) for(const auto& child:node.as_array()) dependencies(out,item,child);
}

void collect(W& out, const fs::path& dir, W::Kind type, const char* extension) {
    std::error_code ec;
    if(!fs::is_directory(fs::symlink_status(dir,ec))) {
        if(ec && ec!=std::errc::no_such_file_or_directory) out.error="部分作品目录无法读取";
        return;
    }
    for(fs::directory_iterator it(dir,ec),end;!ec && it!=end;it.increment(ec)) {
        const auto& file=it->path();
        if(file.extension()!=extension || !fs::is_regular_file(it->symlink_status(ec))) continue;
        W::Entry row{type,path_utf8(file.stem()),"",path_utf8(file.filename())};
        try {
            if(type==W::Route) {
                auto route=RouteStore::load_route_file(file.string());
                if(!route || route->campus+"_"+route->id+".json"!=row.key) throw std::runtime_error("route");
                row.title=route->name;
                row.key=route->id;
                row.detail=std::to_string(route->gates.size())+" 道门";
                locate(out,row,route->campus,route->map_revision);
            } else if(type==W::Scene) {
                const auto scene=Scenery::read(file);
                row.title=scene.enabled?"已启用布置":"已隐藏布置";
                row.detail=std::to_string(scene.items.size())+" 件物件";
                locate(out,row,scene.campus,scene.revision);
                if(row.problem.empty() && map_stem(scene.campus,scene.revision)+".fzscene"!=row.key)
                    row.problem="文件名与场景不符，请从布置页导入";
            } else {
                const auto story=read_story(file);
                row.title=story.at("id").as_string();
                row.detail="版本 "+story.at("version").as_string();
                dependencies(out,row,story);
                if(!row.maps.empty()) row.detail+="    涉及 "+std::to_string(row.maps.size())+" 张地图";
            }
        } catch(const std::exception& e) {
            const std::string_view why=e.what();
            if(type==W::Story && (why.starts_with("请先安装地图") || why.starts_with("地图修订不匹配")))
                row.problem=why;
            else row.problem="无法读取，请检查原文件或版本";
        }
        out.items.push_back(std::move(row));
    }
    if(ec) out.error="部分作品目录无法读取";
}
}

void WorkShelf::scan(const fs::path& root,const LocalMaps& local,bool maps_enabled,
                     const SkinStudio& skins,const SoundSources& sources) {
    if(pending.valid()) return;
    W next;
    if(!maps_enabled) next.error="本机地图库暂不可用";
    if(!skins.readable()) next.items.push_back({W::Skin,"皮肤库","","",{},"无法读取，原文件已保留"});
    else for(const auto& skin:skins.collection())
        next.items.push_back({W::Skin,skin->label,skin==skins.active()?"已穿戴":"试穿并管理",skin->id});
    for(int scope=0;scope<scope_count;++scope) for(int i=0;i<SoundCount;++i) {
        const auto source=sources[scope][i];
        if(source==SoundSource::Player || source==SoundSource::Unreadable)
            next.items.push_back({W::Sound,sound_slots[i].name,
                std::string(scope_names[scope])+"    "+sound_slots[i].file,"",{},
                source==SoundSource::Unreadable?"副本不可读，请从声音页检查":"",i,scope});
    }
    view.loading=true;
    pending=std::async(std::launch::async,[root,local,out=std::move(next)]() mutable {
        MapValidationScope scope(local);
        for(const auto& d:build_map_catalog()) {
            const auto rev=MapWorldQuery::published_revision(d.world_path,d.id);
            if(!rev.empty()) out.maps.push_back({d.id,rev,short_map_label(d.id),d.id});
        }
        for(const auto& e:local) {
            const auto& id=e->desc.id;
            out.maps.push_back({id.substr(0,id.find('@')),e->revision,e->desc.title,id});
            out.items.push_back({W::Map,e->desc.title,"修订 "+e->revision,id,{id}});
        }
        collect(out,root/"routes",W::Route,".json");
        collect(out,root/"scenes",W::Scene,".fzscene");
        collect(out,root/"stories",W::Story,".json");
        std::stable_sort(out.items.begin(),out.items.end(),[](const auto& a,const auto& b){
            return a.type!=b.type ? a.type<b.type : a.title<b.title;
        });
        return std::move(out);
    });
}

bool WorkShelf::poll() {
    if(!pending.valid() || pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return false;
    try {
        auto next=pending.get();
        next.kind=view.kind;
        if(view.map) for(int i=0;i<int(next.maps.size());++i)
            if(next.maps[i].target==view.maps[view.map-1].target) next.map=i+1;
        next.page=view.page;
        next.filter();
        view=std::move(next);
    } catch(const std::exception&) {view.loading=false;view.error="作品列表载入失败，请刷新重试";}
    return true;
}
} // namespace forzero
