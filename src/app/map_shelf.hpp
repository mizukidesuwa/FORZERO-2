#pragma once
#include "platform/document_transfer.hpp"
#include "render/hud_overlay.hpp"
#include "world/map_library.hpp"
#include <fstream>

namespace forzero {

class MapShelf {
    using Clock=std::chrono::steady_clock;
    using Type=DocumentTransfer::Type;
    MapLibrary& library;
    DocumentTransfer& files;
    size_t cursor=0;
    Clock::time_point deadline{};
    LocalEntry selected() const {
        const auto& entries=library.maps();
        return cursor<entries.size()?entries[cursor]:nullptr;
    }
public:
    MapShelf(MapLibrary& source,DocumentTransfer& transfer):library(source),files(transfer){}
    void cancel(){deadline={};}
    void focus(const std::string& id) {
        for(size_t i=0;i<library.maps().size();++i)
            if(library.maps()[i]->desc.id==id) {cursor=i;return;}
    }
    void decorate(HudState& state,bool enabled) const {
        auto& menu=state.menu;
        menu.local_enabled=enabled;
        menu.local_count=std::to_string(library.maps().size())+" 个修订";
        if(menu.section!=SettingsPage::Library) return;
        menu.transfer_busy=files.busy();
        if(auto e=selected()) {
            menu.local_count="第 "+std::to_string(cursor+1)+" 项，共 "+std::to_string(library.maps().size())+" 项";
            menu.local_name=e->desc.title;
            menu.local_sites=local_site_count(e);
            menu.local_preview=local_preview(e);
            menu.local_version=e->desc.id;
            menu.local_delete=Clock::now()<deadline;
        }
    }
    std::string target() const {auto e=selected();return e?e->desc.id:"";}
    std::string command(UiAction action,int step,std::function<void()> refresh) {
        auto row=selected();
        if(action!=UiAction::MapDelete) cancel();
        if(action==UiAction::MapImport) {
            auto incoming=std::make_shared<LocalEntry>();
            files.open(Type::Map,[incoming,dir=library](const auto& path){
                *incoming=dir.prepare(path);
            },[this,incoming,refresh](const auto&){
                cancel();
                library.install(*incoming);
                cursor=0;
                while(library.maps().at(cursor)->desc.id!=(*incoming)->desc.id) ++cursor;
                refresh();
            },"地图已在本机，选“前往”开始骑行");
        } else if(action==UiAction::MapEdit || action==UiAction::MapNew || action==UiAction::MapExport) {
            const bool editor=action!=UiAction::MapExport;
            if(!row && action!=UiAction::MapNew) return {};
            auto data=editor?library.editor(action==UiAction::MapNew?nullptr:row):library.original(row);
            files.save(editor?Type::Editor:Type::Map,[data=std::move(data)](const auto& path){
                std::ofstream out(path,std::ios::binary);
                out.write(data.data(),data.size());
                out.close();
                if(!out) throw std::runtime_error("无法导出地图");
            },editor?"打开 HTML 编辑，导出 JSON 后安装":"已导出地图原稿");
        } else if(row && action==UiAction::MapCycle) {
            auto n=library.maps().size();
            cursor=(cursor+(step<0?n-1:1))%n;
        } else if(row && action==UiAction::MapDelete) {
            if(Clock::now()>=deadline) {
                deadline=Clock::now()+std::chrono::seconds(5);
                return "5 秒内再次确认删除 "+row->desc.id;
            }
            cancel();
            library.erase(row);
            if(cursor && cursor==library.maps().size()) --cursor;
            refresh();
            return "已删除此修订，当前骑行可继续到离开";
        }
        return {};
    }
};
} // namespace forzero
