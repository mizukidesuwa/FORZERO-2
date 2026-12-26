#pragma once
#include "app/storage.hpp"
#include "race/player_profile.hpp"
#include "app/verify_ride_ui.hpp"
#include <iostream>

namespace forzero {
class StorageCheck:public RideUiCheck {
    int step_=0;
    std::filesystem::path restored_,fresh_;
    int start_tick_=0;
public:
    void advance(const RideNavigation& nav,const DocumentTransfer& files,const ProfileArchive& profiles,
        int ticks,int w,int h,const std::string& dir,double ms) {
        namespace fs=std::filesystem;
        using A=UiAction;
        capture.clear();
        const auto root=profiles.active();
        auto expect=[&](bool ok) {
            if(!ok) throw std::runtime_error("Storage check failed at "+std::to_string(step_));
        };
        expect(ms<30000);
        if(files.busy() || (step_>1 && step_<19 && nav.buttons.empty())) return;
        auto tap=[&](A action){click(nav,action,true,w,h);};
        auto shot=[&](const char* leaf){if(!dir.empty()) capture=(fs::path(dir)/leaf).string();};
        switch(step_) {
        case 0:if(ms<250) return;
            key(SDL_SCANCODE_TAB);step_=30;return;
        case 30:click(nav,A::Tab,true,w,h,2);shot("sound-tab.bmp");break;
        case 31:click(nav,A::Adjust,true,w,h,4);shot("sound-select.bmp");break;
        case 32:shot("sounds.bmp");click(nav,A::Select,true,w,h,5);break;
        case 33:expect(fs::exists(root/"audio"/"gate.wav"));key(SDL_SCANCODE_ESCAPE);break;
        case 34:key(SDL_SCANCODE_ESCAPE);step_=1;return;
        case 1:if(!nav.root || nav.reveal<1)return;tap(A::Options);break;
        case 2:if(!nav.settings)return;shot("options.bmp");step_=40;return;
        case 40:tap(A::Sounds);shot("sound-settings.bmp");break;
        case 41:click(nav,A::SoundSlotPick,true,w,h,Gate);break;
        case 42:click(nav,A::Select,true,w,h,2);break;
        case 43:expect(fs::exists(root/"audio"/"gate.wav"));click(nav,A::Select,true,w,h,5);shot("replace.bmp");break;
        case 44:pad(SDL_GAMEPAD_BUTTON_EAST);break;
        case 45:click(nav,A::Select,true,w,h,6);shot("remove.bmp");break;
        case 46:pad(SDL_GAMEPAD_BUTTON_SOUTH);break;
        case 47:expect(fs::exists(root/"audio"/"gate.wav"));click(nav,A::Select,true,w,h,6);break;
        case 48:click(nav,A::SoundDecision,true,w,h,1);break;
        case 49:expect(!fs::exists(root/"audio"/"gate.wav") && !fs::is_empty(root/"audio"/"removed"));
            click(nav,A::Select,true,w,h,5);break;
        case 50:expect(fs::exists(root/"audio"/"gate.wav"));click(nav,A::Adjust,true,w,h,8);step_=60;return;
        case 60:click(nav,A::Select,true,w,h,5);break;
        case 61:expect(fs::exists(root/"audio"/"bike"/"gate.wav"));click(nav,A::Adjust,true,w,h,-10);break;
        case 62:shot("vehicle-sound.bmp");click(nav,A::SoundPanel,true,w,h,1);break;
        case 63:click(nav,A::Adjust,true,w,h,11);break;
        case 64:click(nav,A::Adjust,true,w,h,-13);shot("mix.bmp");break;
        case 65: {
            PlayerProfile saved;
            expect(load_player_profile((root/"profile.json").string(),saved) &&
                   saved.audio_mix.gains[int(AudioBus::Vehicle)]==95 &&
                   saved.audio_mix.slots[1][Gate].volume==90);
            tap(A::Reset);step_=51;return;
        }
        case 51:click(nav,A::SoundDecision,true,w,h,1);break;
        case 52:expect(fs::exists(root/"audio"/"gate.wav"));tap(A::Back);step_=3;return;
        case 3:tap(A::Storage);break;
        case 4:expect(nav.section==SettingsPage::Storage);
            fs::create_directories(root/"exchange");
            fs::copy_file("tools/story/example.json",root/"exchange"/"FORZERO-story.json");
            shot("storage.bmp");
#ifdef __ANDROID__
            tap(A::RepairContent);
#endif
            break;
        case 5:tap(A::StoryImport);break;
        case 6:expect(fs::is_regular_file(root/"stories"/"morning-ride!V2_1.json"));tap(A::StoryImport);break;
        case 7:expect(std::distance(fs::directory_iterator(root/"stories"),fs::directory_iterator{})==1);
            tap(A::Backup);break;
        case 8:expect(fs::file_size(root/"exchange"/"FORZERO-backup.zip")>0);tap(A::Restore);break;
        case 9:restored_=ProfileArchive(root).active();
            expect(restored_!=root && fs::exists(restored_/"stories"/"morning-ride!V2_1.json") &&
                fs::exists(restored_/"phone.json") && fs::exists(restored_/"audio"/"gate.wav") &&
                fs::exists(restored_/"audio"/"bike"/"gate.wav") &&
                !fs::exists(restored_/"exchange"));
            shot("restored.bmp");break;
        case 10:tap(A::ProfileNew);break;
        case 11:fresh_=ProfileArchive(root).active();
            expect(fresh_!=root && fresh_!=restored_ && !fs::exists(fresh_/"stories"));
            key(SDL_SCANCODE_LEFT);break;
        case 12:expect(ProfileArchive(root).active()==fresh_);key(SDL_SCANCODE_HOME);key(SDL_SCANCODE_LEFT);break;
        case 13:expect(ProfileArchive(root).active()==restored_);tap(A::ProfileCycle);break;
        case 14:expect(ProfileArchive(root).active()==fresh_);tap(A::ProfileCycle);break;
        case 15:expect(ProfileArchive(root).active()==root);tap(A::ProfileCycle);break;
        case 16:expect(ProfileArchive(root).active()==restored_);tap(A::Back);break;
        case 17:key(SDL_SCANCODE_ESCAPE);break;
        case 18:key(SDL_SCANCODE_ESCAPE);start_tick_=ticks;break;
        case 19:if(ticks-start_tick_<30)return;
            expect(!nav.root && fs::exists(root/"profile.json"));
            std::cout<<"[PASS] Backup, story, restore, restart choice and new profile, active root "<<root.string()<<'\n';
            passed=true;return;
        }
        ++step_;
    }
};
} // namespace forzero
