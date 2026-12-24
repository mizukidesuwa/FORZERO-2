#pragma once
#include "platform/document_transfer.hpp"
#include "race/package_reader.hpp"
#include "race/profile_archive.hpp"
#include "render/hud_overlay.hpp"

namespace forzero {

// The archive worker gets its own immutable choice of source directory.
// The main loop applies the new startup selection after a complete restore.
class Storage {
    ProfileArchive& profiles_;
    DocumentTransfer& files_;
    using Type=DocumentTransfer::Type;
public:
    Storage(ProfileArchive& profiles,DocumentTransfer& files):profiles_(profiles),files_(files){}
    void decorate(HudState& hud, bool read_only) const {
        if(hud.menu.section!=SettingsPage::Storage) return;
        hud.menu.current_profile=profiles_.current_label();
        if(read_only) hud.menu.current_profile+="（只读）";
        hud.menu.next_profile=profiles_.next_label();
        hud.menu.transfer_busy=files_.busy();
    }
    void backup() {
        files_.save(Type::Archive,[source=profiles_](const auto& path){source.backup(path);},"已导出当前档案");
    }
    void restore() {
        auto selected=std::make_shared<ProfileArchive>(profiles_);
        files_.open(Type::Archive,[selected](const auto& path){selected->restore(path);},
            [this,selected](const auto&){profiles_=std::move(*selected);},"已恢复为新档案，重启后使用");
    }
    void story() {
        files_.open(Type::Story,[dir=profiles_.active()](const auto& path){install_story(path,dir);},
            {},"已安装，打开手机的剧情工坊游玩");
    }
};
} // namespace forzero
