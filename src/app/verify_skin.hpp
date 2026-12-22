#pragma once

#include "race/skin.hpp"
#include "app/journey.hpp"
#include "app/verify_ride_ui.hpp"
#include <iostream>

namespace forzero {
struct SkinCheck : RideUiCheck {
    int step=0;
    double start=0;
    void advance(const RideNavigation& nav,const Journey& j,const TimeTrialSession& trial,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        auto check=[&](bool ok) {
            if (!ok) throw std::runtime_error("Skin UI failed at step "+std::to_string(step)+" "+j.view.page.body);
        };
        auto shot=[&](const std::string& name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/(name+".bmp")).string();
        };
        auto open=[] {
            SDL_Event e{};
            e.type=SDL_EVENT_KEY_DOWN;
            e.key.scancode=SDL_SCANCODE_K;
            e.key.mod=SDL_KMOD_SHIFT;
            push(e);
            e.type=SDL_EVENT_KEY_UP;
            push(e);
        };
        auto pick=[&](std::string_view name) {
            check(j.screen==Journey::Skins);
            const auto& rows=j.view.page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return r.id==name;});
            check(it!=rows.end()&&it->enabled);
            int i=int(it-rows.begin()),sheet=j.view.sheets.at(i);
            if (sheet!=j.view.sheet) {
                click(nav,A::JourneyTurn,true,w,h,sheet>j.view.sheet?1:-1);
                return false;
            }
            click(nav,A::JourneyPick,true,w,h,i);
            return true;
        };
        capture.clear();
        check(ms<45000 && trial.phase()==TrialPhase::FreeRide);
        auto skin=j.skins.active(),candidate=j.skins.preview();
        switch(step){
        case 0: check(!skin); open(); break;
        case 1: if(!pick("example"))return; shot("01-try"); break;
        case 2: check(!skin&&candidate&&candidate->id=="sunset"); if(!pick("freeze"))return;break;
        case 3: check(j.skins.frozen()&&j.skins.angle()==0); if(!pick("angle"))return;shot("01-side");break;
        case 4: check(j.skins.angle()==1); if(!pick("sheet"))return;break;
        case 5:
            check(j.view.page.body.find("六视图已保存")!=std::string::npos);
            if(!pick("cancel"))return;
            break;
        case 6: {
            check(!skin&&!candidate);
            SDL_Event e{};
            e.type=SDL_EVENT_DROP_FILE;
            e.drop.data="tools/skin/example.json";
            push(e);shot("02-drop");break;
        }
        case 7: check(!skin&&candidate&&candidate->hash=="fnv1a-0c149383"); if(!pick("apply"))return; break;
        case 8: check(skin&&skin->id=="sunset"); if(!pick("export"))return; break;
        case 9:
            check(j.view.page.body.find("已导出")!=std::string::npos);
            if(!pick("import"))return;
            step=30;return;
        case 30:
            check(candidate && candidate->hash=="fnv1a-0c149383");
            if(!pick("cancel"))return;
            break;
        case 31:
            check(skin && skin->hash=="fnv1a-0c149383");
            click(nav,A::JourneyClose,true,w,h);step=10;return;
        case 10: check(!j.open()&&skin);key(SDL_SCANCODE_W,true);start=ms;shot("03-ride");break;
        case 11: if(ms<start+900)return; shot("04-pedal");break;
        case 12: key(SDL_SCANCODE_W);key(SDL_SCANCODE_V);shot("04-grips");break;
        case 13: key(SDL_SCANCODE_S,true);start=ms;break;
        case 14:
            if(ms<start+180)return;
            shot("04-braking");key(SDL_SCANCODE_S);break;
        case 15: open();break;
        case 16: if(!pick("default"))return;break;
        case 17: check(!skin);if(!pick("wear:sunset"))return;break;
        case 18: check(!skin&&candidate);if(!pick("apply"))return;break;
        case 19: check(skin&&skin->id=="sunset");if(!pick("delete"))return;break;
        case 20: check(skin&&skin->id=="sunset");if(!pick("delete"))return;break;
        case 21: check(!skin&&!candidate);click(nav,A::JourneyClose,true,w,h);shot("05-default");break;
        case 22:
            check(!j.open()&&!skin);
            std::cout<<"[PASS] SDL QSS 2 angles, freeze, sheet, cancel, file drop, wear, export, first-person ride, switch and confirmed removal\n";
            passed=true;break;
        }
        ++step;
    }
};
} // namespace forzero
