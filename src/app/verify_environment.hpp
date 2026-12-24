#pragma once
#include "app/verify_ride_ui.hpp"
#include "race/player_profile.hpp"

namespace forzero {

class EnvironmentCheck : public RideUiCheck {
    int stage = 0, graphics_step = 0, auto_motes_step = 0;
    bool opened=false,adjusted=false;
    int first_tick = 0;
    double selected = 0;
    SkyMode preset = SkyMode::Clear;
    Vec3 before{};
    BikeParts parts{};
    DrivingTuning tuning{};
    RenderChoice auto_before{};
public:
    void advance(const RideNavigation& nav, const RideSky& sky, int ticks,
                 int width, int height, const std::string& dir, const std::string& profile,
                 double elapsed,const Rider& rider,const BikeParts& equipped,const DrivingTuning& tune,
                 bool obstacle,bool loading,const RenderChoice& active_render,const RenderChoice& applied_render) {
        if (elapsed > 20000) throw std::runtime_error("Environment menu timed out");
        capture.clear();
        auto tap=[&](UiAction action){ click(nav,action,true,width,height); };
        auto save=[&](const char* name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/name).string();
        };
        switch (stage) {
        case 0: key(SDL_SCANCODE_ESCAPE); break;
        case 1:
            if (!nav.root || nav.reveal<1) return;
            tap(UiAction::Options); break;
        case 2:
            if (!nav.settings) return;
            if(!opened) { tap(UiAction::Environment); opened=true;return; }
            selected=sky.minute;
            preset=sky.mode;
            tap(UiAction::Hour); break;
        case 3:
            if(int(sky.minute)==int(selected)) throw std::runtime_error("Hour did not change");
            selected=sky.minute;
            tap(UiAction::Minute); break;
        case 4:
            if(int(sky.minute)==int(selected)) throw std::runtime_error("Minute did not change");
            tap(UiAction::Weather); break;
        case 5:
            if(sky.mode==preset) throw std::runtime_error("Weather did not change");
            if(!sky.day_minutes) tap(UiAction::DayLength);
            break;
        case 6: {
            if(!adjusted) {
                tap(UiAction::WindSpeed);
                tap(UiAction::Gusts);
                adjusted=true;
                return;
            }
            PlayerProfile saved;
            if(!load_player_profile(profile,saved) || !saved.sky.day_minutes ||
               saved.sky.mode!=sky.mode || int(saved.sky.minute)!=int(sky.minute) ||
               !saved.sky.wind.speed || !saved.sky.wind.gusts ||
               saved.sky.day_minutes!=sky.day_minutes)
                throw std::runtime_error("Environment settings lost on disk");
            save("settings.bmp");
            selected=sky.minute;
            break;
        }
        case 7: key(SDL_SCANCODE_ESCAPE); break;
        case 8: tap(UiAction::Sizes); break;
        case 9: tap(UiAction::ButtonSize); break;
        case 10: tap(UiAction::InstrumentSize); break;
        case 11: tap(UiAction::StickSize); break;
        case 12: {
            PlayerProfile saved;
            if(!load_player_profile(profile,saved) || saved.sizes!=RideSizes{105,105,105})
                throw std::runtime_error("Control sizes lost on disk");
            save("sizes.bmp");
            break;
        }
        case 13: key(SDL_SCANCODE_ESCAPE); break;
        case 14: tap(UiAction::Graphics); break;
        case 15: tap(UiAction::ResetGraphics); break;
        case 16: {
            PlayerProfile saved;
            if(!load_player_profile(profile,saved) || active_render!=applied_render)
                throw std::runtime_error("Auto graphics state out of sync after reset");
            if(auto_motes_step==0) {
                if(saved.graphics!=GraphicsSettings{})
                    throw std::runtime_error("Reset graphics did not restore defaults");
                auto_before=active_render;
                tap(UiAction::AirMotes);
                auto_motes_step=1;
                return;
            }
            if(auto_motes_step==1) {
                if(saved.graphics.mode!=GraphicsMode::Auto || saved.graphics.air_motes ||
                   active_render.air_motes || active_render.quality!=auto_before.quality ||
                   active_render.scale!=auto_before.scale || active_render.custom!=auto_before.custom)
                    throw std::runtime_error("AirMotes off reset auto graphics state");
                tap(UiAction::AirMotes);
                auto_motes_step=2;
                return;
            }
            if(saved.graphics!=GraphicsSettings{} || active_render!=auto_before)
                throw std::runtime_error("AirMotes on did not preserve auto graphics state");
            tap(UiAction::Quality);
            break;
        }
        case 17: tap(UiAction::Quality); break;
        case 18: key(SDL_SCANCODE_DOWN);key(SDL_SCANCODE_LEFT);break;
        case 19: tap(UiAction::FrameLimit); break;
        case 20: {
            PlayerProfile saved;
            if(!load_player_profile(profile,saved) || saved.graphics!=GraphicsSettings{GraphicsMode::Standard,95,30})
                throw std::runtime_error("Graphics preferences lost on disk");
            save("graphics.bmp");
            break;
        }
        case 21: {
            constexpr UiAction edits[]{UiAction::Fxaa,UiAction::Shadows,UiAction::Reflections,
                UiAction::Occlusion,UiAction::VolumeLight,UiAction::Bloom,UiAction::Scenery,
                UiAction::AirMotes,UiAction::ShowFps,UiAction::Developer};
            if(graphics_step<int(std::size(edits))) { tap(edits[graphics_step++]); return; }
            PlayerProfile saved;
            GraphicsSettings expected{GraphicsMode::Custom,95,30};
            expected.custom.fxaa=false;
            expected.custom.volume=false;
            expected.show_fps=expected.developer=true;
            expected.air_motes=false;
            if(!load_player_profile(profile,saved) || saved.graphics!=expected)
                throw std::runtime_error("Custom graphics or performance HUD lost on disk");
            if(graphics_step++==int(std::size(edits))) { save("graphics-custom.bmp"); return; }
            key(SDL_SCANCODE_ESCAPE); break;
        }
        case 22: key(SDL_SCANCODE_ESCAPE); break;
        case 23: key(SDL_SCANCODE_ESCAPE); first_tick=ticks; break;
        case 24:
            if(ticks-first_tick<30) return;
            if(sky.minute==selected) throw std::runtime_error("Time did not resume");
            save("ride.bmp"); break;
        case 25:
            preset=sky.mode; before=rider.position; parts=equipped; tuning=tune;
            for(auto sc:{SDL_SCANCODE_X,SDL_SCANCODE_G,SDL_SCANCODE_B,SDL_SCANCODE_1,SDL_SCANCODE_8,
                         SDL_SCANCODE_F5,SDL_SCANCODE_F9,SDL_SCANCODE_T}) key(sc);
            break;
        case 26:
            if(sky.mode!=preset || obstacle || loading || equipped!=parts || tune!=tuning ||
               std::hypot(rider.position.x-before.x,rider.position.z-before.z)>1)
                throw std::runtime_error("Retired shortcut changed the ride");
            key(SDL_SCANCODE_ESCAPE); break;
        case 27: if(!nav.root || nav.reveal<1) return; tap(UiAction::Options); break;
        case 28: tap(UiAction::Environment); break;
        case 29: tap(UiAction::Weather); break;
        case 30:
            if(sky.mode==preset) throw std::runtime_error("Weather control ignored");
            passed=true;
            break;
        }
        ++stage;
    }
};
} // namespace forzero
