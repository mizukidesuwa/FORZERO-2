#pragma once
#include "app/scene_studio.hpp"
#include "app/verify_ride_ui.hpp"
#include <iostream>

namespace forzero {
struct SceneCheck : RideUiCheck {
    int step=0, riding=0;
    double x=0,z=0;
    std::string data_path;
    void advance(const RideNavigation& nav,const SceneStudio& studio,const Rider& rider,int w,int h,
                 const std::string& dir,const std::string& save,int ticks,double ms) {
        using T=SceneTool;
        using A=UiAction;
        namespace fs=std::filesystem;
        auto check=[&](bool ok) {
            if(!ok) throw std::runtime_error("Scene studio step "+std::to_string(step)+" "+studio.notice());
        };
        auto tap=[&](T t){click(nav,A::SceneTool,true,w,h,int(t));};
        auto shot=[&](const char* name){if(!dir.empty())capture=(fs::path(dir)/name).string();};
        auto drop=[&](std::string file) {
            data_path=std::move(file);
            SDL_Event e{};
            e.type=SDL_EVENT_DROP_FILE;
            e.drop.data=data_path.c_str();
            push(e);
        };
        auto export_path=fs::path(save)/"scenes"/"exports"/(studio.project().campus+".fzscene");
        capture.clear();
        check(ms<30000);
        switch(step) {
        case 0: key(SDL_SCANCODE_ESCAPE); break;
        case 1:
            if(!nav.root || nav.reveal<1) return;
            if(nav.section==SettingsPage::Root) {click(nav,A::Create,true,w,h);return;}
            click(nav,A::SceneStudio,true,w,h); break;
        case 2: check(studio.editing());tap(T::Add);break;
        case 3: check(studio.selection() && studio.selection()->kind=="arch");tap(T(int(T::Add)+2));break;
        case 4:
            check(studio.selection() && studio.selection()->kind=="bench");
            x=studio.selection()->x; z=studio.selection()->z;
            stick(SDL_EVENT_FINGER_DOWN,.28f,.51f);
            stick(SDL_EVENT_FINGER_UP,.28f,.51f); break;
        case 5:
            check(studio.selection() && std::hypot(x-studio.selection()->x,z-studio.selection()->z)>.01);
            tap(T::TurnRight);break;
        case 6: tap(T::Larger);break;
        case 7: check(studio.selection()->scale>1);tap(T::Duplicate);break;
        case 8: check(studio.project().items.size()==3);tap(T::Undo);break;
        case 9: check(studio.project().items.size()==2);tap(T::Redo);break;
        case 10: check(studio.project().items.size()==3);tap(T::Remove);break;
        case 11: drop("assets/external/dam-roadblock.glb");break;
        case 12: check(!studio.project().models.empty());key(SDL_SCANCODE_D);break;
        case 13: tap(T::Solid);break;
        case 14: check(!studio.selection()->solid);tap(T::Share);break;
        case 15: check(fs::exists(export_path));tap(T::Remove);break;
        case 16: check(studio.project().models.empty());drop(export_path.string());break;
        case 17:
            check(!studio.project().models.empty() && studio.project().items.size()==3);
            shot("editor.bmp");break;
        case 18: tap(T::Files);step=30;return;
        case 30: check(studio.file_menu);shot("files.bmp");break;
        case 31: tap(T::ExportScene);break;
        case 32: check(fs::exists(fs::path(save)/"exchange"/"FORZERO-scene.fzscene"));tap(T::Files);break;
        case 33: tap(T::ImportModel);break;
        case 34: check(studio.project().items.size()==4);tap(T::Files);break;
        case 35: tap(T::ImportScene);break;
        case 36: check(studio.project().items.size()==3 && !studio.project().models.empty());
            tap(T::Play);riding=ticks;step=19;return;
        case 19: check(!studio.editing() && studio.applied());key(SDL_SCANCODE_W,true);break;
        case 20:
            if(ticks-riding<80) return;
            check(rider.speed>0 && !studio.editing());
            shot("ride.bmp");break;
        case 21: key(SDL_SCANCODE_F12);break;
        case 22: check(studio.editing());tap(T::Toggle);break;
        case 23: tap(T::Play);break;
        case 24:
            check(!studio.editing() && !studio.shown() && !studio.applied());
            check(!Scenery::read(fs::path(save)/"scenes"/export_path.filename()).enabled);
            std::cout<<"[PASS] Scene edit, touch, GLB, undo, share, import, trial and hide\n";
            passed=true;break;
        }
        ++step;
    }
};
} // namespace forzero
