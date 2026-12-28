#pragma once
#include "app/scene_studio.hpp"
#include "app/race_prep.hpp"
#include "app/verify_ride_ui.hpp"
#include <fstream>
#include <iostream>

namespace forzero {
struct SceneCheck : RideUiCheck {
    int step=0, riding=0;
    double x=0,z=0;
    std::string data_path;
    RacePrep::DraftKey origin;
    std::string junction;
    void advance(const RideNavigation& nav,const SceneStudio& studio,const Rider& rider,int w,int h,
                 const std::string& dir,const std::string& save,int ticks,double ms,const RacePrep& prep) {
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
            if(nav.section==SettingsPage::Root) {click(nav,A::Create,true,w,h);shot("workshop.bmp");return;}
            if(nav.section==SettingsPage::Create) {click(nav,A::RouteCreation,true,w,h);shot("route.bmp");step=40;return;}
            check(false);break;
        case 40: click(nav,A::MyRoutes,true,w,h);shot("mine.bmp");break;
        case 41: click(nav,A::Back,true,w,h);break;
        case 42: check(nav.section==SettingsPage::RouteCreation);click(nav,A::DrawRoute,true,w,h);shot("draw.bmp");step=50;return;
        case 50: if(prep.editing) {
                key(SDL_SCANCODE_SPACE);step=72;return;
            }
            check(nav.section==SettingsPage::RouteCreation);click(nav,A::Back,true,w,h);step=43;return;
        case 72:
            check(prep.dirty_draft() && prep.editor->waypoints.size()==1);
            origin=prep.draft_key;
            junction=prep.editor->waypoints.front();
            key(SDL_SCANCODE_ESCAPE);step=50;return;
        case 43: check(nav.section==SettingsPage::Create);click(nav,A::StoryStudio,true,w,h);shot("stories.bmp");break;
        case 44: click(nav,A::Back,true,w,h);break;
        case 45: check(nav.section==SettingsPage::Create);click(nav,A::Skins,true,w,h);break;
        case 46: click(nav,A::JourneyClose,true,w,h);break;
        case 47: check(nav.section==SettingsPage::Create);click(nav,A::Sounds,true,w,h);shot("sound.bmp");break;
        case 48: click(nav,A::Back,true,w,h);break;
        case 49: check(nav.section==SettingsPage::Create);click(nav,A::Library,true,w,h);shot("map-tools.bmp");step=51;return;
        case 51: check(nav.section==SettingsPage::Library);click(nav,A::Back,true,w,h);break;
        case 52: check(nav.section==SettingsPage::Create);click(nav,A::SceneStudio,true,w,h);step=2;return;
        case 2: check(studio.editing());tap(T::Add);break;
        case 3:
            check(studio.selection() && studio.selection()->kind=="arch");
            pad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
            pad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
            pad(SDL_GAMEPAD_BUTTON_WEST);
            step=86;return;
        case 86:
            check(studio.selection() && studio.selection()->kind=="bench");
            tap(T::Undo);
            step=87;return;
        case 87:
            check(studio.selection() && studio.selection()->kind=="arch");
            tap(T(int(T::Add)+2));
            step=4;return;
        case 4:
            check(studio.selection() && studio.selection()->kind=="bench");
            x=studio.selection()->x; z=studio.selection()->z;
            // Press the object information panel at the displayed viewport scale.
            if(w==414 && h==896) {
                const auto info=nav.hit(.19f,.12f);
                check(info.action==A::SceneGround && info.index<0);
                stick(SDL_EVENT_FINGER_DOWN,.19f,.12f);
                stick(SDL_EVENT_FINGER_UP,.19f,.12f);
            }
            step=88;return;
        case 88:
            check(studio.selection() && studio.selection()->x==x && studio.selection()->z==z);
            stick(SDL_EVENT_FINGER_DOWN,.28f,.51f);
            stick(SDL_EVENT_FINGER_UP,.28f,.51f);step=5;return;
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
            key(SDL_SCANCODE_C);shot("gate.bmp");riding=ticks;break;
        case 25: key(SDL_SCANCODE_W,true);break;
        case 26: if(ticks-riding<330)return;key(SDL_SCANCODE_C);key(SDL_SCANCODE_W);shot("finish-gate.bmp");break;
        case 27: key(SDL_SCANCODE_ESCAPE);break;
        case 28: if(!nav.root || nav.reveal<1)return;click(nav,A::Leave,true,w,h);shot("discard.bmp");break;
        case 29: check(nav.root);click(nav,A::SaveRoute,true,w,h);step=53;return;
        case 53: check(!nav.root);key(SDL_SCANCODE_ESCAPE);break;
        case 54: if(!nav.root || nav.reveal<1)return;click(nav,A::Create,true,w,h);break;
        case 55: click(nav,A::RouteCreation,true,w,h);break;
        case 56: click(nav,A::MyRoutes,true,w,h);shot("saved-route.bmp");break;
        case 57:
            check(std::any_of(nav.buttons.begin(),nav.buttons.end(),[](auto& b){return b.action==A::RoutePick;}));
            click(nav,A::Back,true,w,h);break;
        case 58: click(nav,A::Back,true,w,h);break;
        case 59:
            check(nav.section==SettingsPage::Create);
            fs::create_directories(fs::path(save)/"stories");
            fs::copy_file("tools/story/example.json",fs::path(save)/"stories"/"demo.json");
            std::ofstream(fs::path(save)/"routes"/"broken.json")<<"{";
            click(nav,A::Works,true,w,h);break;
        case 60:
            if(std::none_of(nav.buttons.begin(),nav.buttons.end(),[](auto& b){return b.action==A::WorkOpen;}))return;
            shot("works.bmp");break;
        case 61: click(nav,A::WorkMap,true,w,h);shot("map-filter.bmp");step=70;return;
        case 70: key(SDL_SCANCODE_LEFT);break;
        case 71: click(nav,A::WorkType,true,w,h);step=62;return;
        case 62: click(nav,A::WorkType,true,w,h);shot("routes-only.bmp");break;
        case 63: click(nav,A::WorkOpen,true,w,h,3);break;
        case 64: check(std::any_of(nav.buttons.begin(),nav.buttons.end(),[](auto& b){return b.action==A::RoutePick;}));
            click(nav,A::Back,true,w,h);break;
        case 65: check(nav.section==SettingsPage::Works);
            if(std::none_of(nav.buttons.begin(),nav.buttons.end(),[](auto& b){return b.action==A::WorkOpen;}))return;
            click(nav,A::WorkType,true,w,h);break;
        case 66: click(nav,A::WorkType,true,w,h);break;
        case 67: click(nav,A::WorkOpen,true,w,h,2);shot("story-modes.bmp");break;
        case 68: click(nav,A::JourneyClose,true,w,h);break;
        case 69: check(nav.section==SettingsPage::Works);
            check(fs::exists(fs::path(save)/"routes"/"broken.json"));
            if(!junction.empty()) {
                key(SDL_SCANCODE_ESCAPE);key(SDL_SCANCODE_ESCAPE);step=73;return;
            }
            step=81;return;
        case 73:
            check(nav.root && !nav.nested());
            if(std::any_of(nav.buttons.begin(),nav.buttons.end(),[](auto& b){return b.action==A::Quit;})) {
                click(nav,A::Quit,true,w,h);shot("draft-exit.bmp");
            } else {step=75;return;}
            break;
        case 74:
            check(nav.pending_confirmation==A::Quit);
            key(SDL_SCANCODE_RETURN);break;
        case 75:
            check(nav.pending_confirmation==A::None && prep.dirty_draft());
            key(SDL_SCANCODE_ESCAPE);
            key(SDL_SCANCODE_M);key(SDL_SCANCODE_T);key(SDL_SCANCODE_RIGHT);key(SDL_SCANCODE_RETURN);
            break;
        case 76:
            if(prep.draft_key==origin) return;
            check(!prep.has_draft() && prep.parked_drafts.contains(origin));
            key(SDL_SCANCODE_M);key(SDL_SCANCODE_T);key(SDL_SCANCODE_LEFT);key(SDL_SCANCODE_RETURN);
            break;
        case 77:
            if(prep.draft_key!=origin) return;
            check(prep.has_draft());
            key(SDL_SCANCODE_L);key(SDL_SCANCODE_N);shot("draft-return.bmp");break;
        case 78:
            check(prep.editing && prep.dirty_draft() && prep.editor->waypoints.size()==1 &&
                  prep.editor->waypoints.front()==junction);
            key(SDL_SCANCODE_DELETE);break;
        case 79:
            check(nav.pending_confirmation==A::EditorCommand);
            click(nav,A::ConfirmChoice,true,w,h,1);break;
        case 80: check(prep.editing && !prep.has_draft() && prep.parked_drafts.empty());break;
        case 81:
            std::cout<<"[PASS] Workshop, return paths, scene editing, GLB, trial, manual gates and save without race\n";
            if(!junction.empty()) std::cout<<"[PASS] Unsaved route retained across maps, quit cancelled, clear confirmed\n";
            passed=true;break;
        }
        ++step;
    }
};
} // namespace forzero
