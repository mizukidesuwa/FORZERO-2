#pragma once
#include "app/verify_ride_ui.hpp"
#include <fstream>
#include "race/player_profile.hpp"
#include "render/gpu_renderer.hpp"
#include "render/ride_font.hpp"
#include "world/traffic.hpp"

namespace forzero {

class EnvironmentCheck : public RideUiCheck {
    int stage = 0, graphics_step = 0, auto_motes_step = 0, fxaa_step = 0, fsr_step = 0, sharpness_step = 0;
    bool opened=false,adjusted=false,compared=false,home_seen=false,reset_seen=false,dependency_seen=false;
    bool bloom_seen=false,fsr31_ready=false;
    unsigned full_generation=0;
    int first_tick = 0;
    int timeline_step=0,traffic_mode=-1;
    int version_step=0,notice_step=0;
    std::uint64_t fleet=0;
    double start_minute=0;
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
                 bool obstacle,bool loading,const RenderChoice& active_render,const GpuRenderer& renderer,
                 const TrafficSystem& traffic,int traffic_setting,bool release_reminder) {
        const auto applied_render=renderer.choice();
        if (elapsed > 20000) throw std::runtime_error("Environment menu timed out");
        capture.clear();
        auto tap=[&](UiAction action){ click(nav,action,true,width,height); };
        auto save=[&](const char* name) {
            if (!dir.empty()) capture=(std::filesystem::path(dir)/name).string();
        };
        switch (stage) {
        case 0: key(SDL_SCANCODE_ESCAPE); break;
        case 1:
            if(version_step==1) {
                if(nav.section!=SettingsPage::About) throw std::runtime_error("Main version link");
                key(SDL_SCANCODE_END);save("version-effects.bmp"); ++version_step;return;
            }
            if(version_step==2) {
                tap(UiAction::GuideVisit);++version_step;return;
            }
            if(version_step==3) {
                if(nav.section!=SettingsPage::Graphics) throw std::runtime_error("Release note destination");
                key(SDL_SCANCODE_ESCAPE);++version_step;return;
            }
            if(version_step==4) {
                if(nav.section!=SettingsPage::About || nav.section_row!=guide_chapters-1)
                    throw std::runtime_error("Release note return");
                key(SDL_SCANCODE_ESCAPE);++version_step;return;
            }
            if (!nav.root || nav.reveal<1) return;
            if(!version_step) {
                if(!release_reminder) throw std::runtime_error("Missing first version reminder");
                tap(UiAction::VersionLink); save("version.bmp"); ++version_step; return;
            }
            if(nav.settings || nav.nested()) throw std::runtime_error("Version link should return home");
            if(release_reminder) throw std::runtime_error("Duplicate version reminder");
            tap(UiAction::Options); break;
        case 2:
            if (!nav.settings) return;
            if(!home_seen) { save("settings-home.bmp"); home_seen=true; return; }
            if(notice_step<4) {
                switch(notice_step++) {
                case 0:
                    fleet=traffic.generation();
                    traffic_mode=traffic_setting;
                    tap(UiAction::Interface);
                    break;
                case 1: tap(UiAction::RideNotices); save("notices.bmp"); break;
                default: {
                    PlayerProfile saved;
                    if(!load_player_profile(profile,saved) || saved.ride_notices!=(notice_step==4) ||
                        !saved.traffic_hints || traffic_mode!=traffic_setting || fleet!=traffic.generation())
                        throw std::runtime_error("Notice option changed traffic or was not saved");
                    if(notice_step==3) tap(UiAction::RideNotices);
                    else key(SDL_SCANCODE_ESCAPE);
                    break;
                }
                }
                return;
            }
            if(!opened) { tap(UiAction::Environment); opened=true;return; }
            if(timeline_step<9) {
                const auto b=std::find_if(nav.buttons.begin(),nav.buttons.end(),
                    [](const auto& b) { return b.action==UiAction::Timeline; });
                if(b==nav.buttons.end()) throw std::runtime_error("Missing time scrubber");
                auto drag=[&](Uint32 type,float t,float v=.5f){stick(type,b->x+t*b->w,b->y+v*b->h);};
                if(timeline_step && timeline_step<8 && traffic.generation()!=fleet)
                    throw std::runtime_error("Clock change restarted the fleet");
                if(timeline_step>=1 && timeline_step<=4 && sky.minute!=start_minute)
                    throw std::runtime_error("Clock committed a preview or cancellation");
                switch(timeline_step++) {
                case 0:
                    start_minute=sky.minute; fleet=traffic.generation(); traffic_mode=traffic_setting;
                    drag(SDL_EVENT_FINGER_DOWN,.11f);
                    break;
                case 1: drag(SDL_EVENT_FINGER_MOTION,.93f); save("time-preview.bmp"); break;
                case 2:
                    if(nav.preview_minute<1338) throw std::runtime_error("Clock preview did not follow drag");
                    drag(SDL_EVENT_FINGER_UP,.93f,2.25f);
                    break;
                case 3: drag(SDL_EVENT_FINGER_DOWN,.13f);break;
                case 4: drag(SDL_EVENT_FINGER_UP,.75035f);break;
                case 5:
                    if(sky.minute!=1080) throw std::runtime_error("Time not applied on release");
                    key(SDL_SCANCODE_TAB);break;
                case 6:
                    if(sky.minute!=1320) throw std::runtime_error("Time preset key failed");
                    click(nav,UiAction::TimePreset,true,width,height,390);break;
                case 7:
                    if(sky.minute!=390) throw std::runtime_error("Time preset tap failed");
                    key(SDL_SCANCODE_END);key(SDL_SCANCODE_UP);key(SDL_SCANCODE_LEFT);
                    save("traffic-adjusted.bmp");break;
                case 8:
                    if(traffic_setting!=(traffic_mode+4)%5 || traffic.generation()==fleet ||
                       (!traffic_setting && (traffic.density() || !traffic.site_events().empty() || !traffic.actors().empty())))
                        throw std::runtime_error("Traffic setting did not reach dynamic events");
                    tap(UiAction::Traffic);break;
                }
                return;
            }
            if(traffic_setting!=traffic_mode) throw std::runtime_error("Traffic density not restored");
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
            if(!load_player_profile(profile,saved) || saved.last_ui_version!=FZ_VERSION || !saved.sky.day_minutes ||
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
            if(nav.pending_confirmation==UiAction::ResetGraphics) {
                if(!reset_seen) { save("graphics-reset.bmp"); reset_seen=true; return; }
                click(nav,UiAction::ConfirmChoice,true,width,height,1);
                return;
            }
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
                if(saved.graphics.mode!=GraphicsMode::Auto || !saved.graphics.air_motes ||
                   !active_render.air_motes || active_render.quality!=auto_before.quality ||
                   active_render.scale!=auto_before.scale || active_render.custom!=auto_before.custom)
                    throw std::runtime_error("AirMotes on reset auto graphics state");
                tap(UiAction::AirMotes);
                auto_motes_step=2;
                return;
            }
            if(saved.graphics!=GraphicsSettings{} || active_render!=auto_before)
                throw std::runtime_error("AirMotes off did not preserve auto graphics state");
            tap(UiAction::Quality);
            break;
        }
        case 17: tap(UiAction::Quality); break;
        case 18: key(SDL_SCANCODE_HOME); key(SDL_SCANCODE_DOWN);key(SDL_SCANCODE_LEFT);break;
        case 19: tap(UiAction::FrameLimit); break;
        case 20: {
            PlayerProfile saved;
            using M=FsrMode;
            using A=UiAction;
            struct Step { M mode; A next; bool use31=false; int scale=95; const char* shot=nullptr; };
            constexpr Step cycle[]{
                {M::Off,A::None,false,95,"graphics.bmp"}, {M::Off,A::Fsr}, {M::UltraQuality,A::Fsr},
                {M::Quality,A::None,false,95,"graphics-fsr.bmp"}, {M::Quality,A::FsrAlgorithm},
                {M::Quality,A::None,true,95,"graphics-fsr31.bmp"}, {M::Quality,A::FsrAlgorithm,true},
                {M::Quality,A::Fsr}, {M::Balanced,A::Fsr}, {M::Performance,A::Fsr},
                {M::Custom,A::FsrAlgorithm}, {M::Custom,A::RenderScale,true},
                {M::Custom,A::None,true,100,"graphics-native-aa.bmp"}, {M::Custom,A::GraphicsDecrease,true,100},
                {M::Custom,A::FsrAlgorithm,true}, {M::Custom,A::Fsr}, {M::Off,A::None}};
            if(!fsr_step) fsr31_ready=renderer.fsr31_available();
            const auto step=cycle[fsr_step];
            GraphicsSettings prefs{GraphicsMode::Standard,step.scale,30};
            prefs.fsr=step.mode;
            if(step.use31) prefs.fsr_algorithm=FsrAlgorithm::Fsr31;
            const bool actual31=step.use31 && fsr31_ready;
            const bool active=actual31 || (step.mode!=M::Off && step.scale<100 && renderer.fsr_available());
            if(!load_player_profile(profile,saved) || saved.graphics!=prefs ||
               active_render!=AutoGraphics(prefs).choice() || applied_render!=active_render ||
               renderer.fsr31_active()!=actual31 || renderer.fsr_active()!=active)
                throw std::runtime_error("FSR menu, renderer or profile mismatch at "+std::to_string(fsr_step));
            if(fsr_step<int(std::size(cycle))-1) {
                if(step.shot) save(step.shot);
                else if(step.next==A::GraphicsDecrease) click(nav,step.next,true,width,height,1);
                else tap(step.next);
                ++fsr_step;
                return;
            }
            break;
        }
        case 21: {
            constexpr UiAction edits[]{UiAction::Fxaa,UiAction::Shadows,UiAction::Reflections,
                UiAction::Occlusion,UiAction::VolumeLight,UiAction::Bloom,UiAction::Scenery,
                UiAction::AirMotes,UiAction::SkyLighting,UiAction::SurfaceResponse,
                UiAction::MotionFilter,UiAction::Temporal,UiAction::PlaceDressing,UiAction::TransferLighting,
                UiAction::ShowFps,UiAction::Developer};
            if(graphics_step<int(std::size(edits))) {
                const int tab=graphics_step<7?1:graphics_step==7?0:graphics_step<14?2:0;
                if(nav.graphics_tab!=tab) {
                    if(graphics_step==14 && !dependency_seen) { save("graphics-dependency.bmp"); dependency_seen=true; return; }
                    if(graphics_step==0) {
                        // Reproduce a long session before the first visit to advanced graphics.
                        full_generation=ride_font_sheet().generation;
                        const auto missing=ride_glyph(0xfffd,Face::Body);
                        for(char32_t cp=0x7000;cp<0x8000;++cp) {
                            const auto g=ride_glyph(cp,Face::Body);
                            if(g.u0==missing.u0 && g.v0==missing.v0) break;
                        }
                        key(SDL_SCANCODE_TAB);
                    }
                    else {
                        if(tab==2) save("graphics-after.bmp");
                        click(nav,UiAction::GraphicsTab,true,width,height,tab);
                    }
                    return;
                }
                if(graphics_step==0 && ride_font_sheet().generation==full_generation)
                    throw std::runtime_error("Graphics menu did not recycle the full font atlas");
                if(graphics_step==0) {
                    using Q=FxaaQuality;
                    constexpr Q cycle[]{Q::Medium,Q::High,Q::Ultra,Q::Off,Q::Low,Q::Medium,
                                        Q::Low,Q::Off,Q::Ultra,Q::High,Q::Medium};
                    PlayerProfile saved;
                    if(!load_player_profile(profile,saved) || applied_render!=active_render ||
                       active_render.details().fxaa!=cycle[fxaa_step] ||
                       (fxaa_step && (saved.graphics.mode!=GraphicsMode::Custom ||
                                      saved.graphics.custom!=active_render.details())))
                        throw std::runtime_error("FXAA menu, renderer and saved level disagree");
                    if(fxaa_step==2) save("graphics-fxaa.bmp");
                    if(fxaa_step<10) {
                        if(fxaa_step<5) tap(UiAction::Fxaa);
                        else if(fxaa_step==5) click(nav,UiAction::GraphicsDecrease,true,width,height,0);
                        else key(SDL_SCANCODE_LEFT);
                        ++fxaa_step;
                        return;
                    }
                }
                if(graphics_step==0 && sharpness_step<2) {
                    if(sharpness_step++==0) tap(UiAction::FsrSharpness);
                    else {
                        PlayerProfile saved;
                        if(!load_player_profile(profile,saved) || saved.graphics.sharpness!=30 ||
                           active_render.sharpness!=30 || active_render!=applied_render)
                            throw std::runtime_error("FSR sharpness did not reach renderer and profile");
                        save("graphics-sharpness.bmp");
                        key(SDL_SCANCODE_LEFT);
                    }
                    return;
                }
                if(graphics_step==5 && !bloom_seen) {
                    click(nav,UiAction::GraphicsFocus,true,width,height,5);
                    save("graphics-bloom.bmp");
                    bloom_seen=true;
                    return;
                }
                if(graphics_step==8 && !compared) {
                    if(!nav.compare_after) {
                        save("graphics-before.bmp");
                        compared=true;
                        return;
                    }
                    tap(UiAction::CompareEffect);
                    return;
                }
                if(graphics_step==11) save("graphics-motion.bmp");
                tap(edits[graphics_step++]);
                return;
            }
            PlayerProfile saved;
            GraphicsSettings expected{GraphicsMode::Custom,95,30};
            expected.custom.fxaa=FxaaQuality::High;
            expected.custom.volume=false;
            expected.show_fps=expected.developer=true;
            expected.air_motes=true;
            expected.sky_lighting=expected.surface_response=true;
            expected.motion_filter=expected.place_dressing=true;
            expected.temporal=renderer.temporal_available();
            expected.transfer_lighting=true;
            if(!active_render.sky_lighting || !active_render.surface_response ||
               !active_render.motion_filter || !active_render.transfer_lighting ||
               active_render.temporal!=expected.temporal || applied_render!=active_render)
                throw std::runtime_error("Optional lighting preferences did not reach the renderer");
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
            key(SDL_SCANCODE_ESCAPE); break;
        case 31: tap(UiAction::Graphics); break;
        case 32: save("performance.bmp"); tap(UiAction::PerformanceExport); break;
        case 33: {
            const auto path=std::filesystem::path(profile).parent_path()/"exchange"/"FORZERO-performance.csv";
            std::ifstream report(path);
            std::string header, data;
            if(!std::getline(report,header) || !std::getline(report,data)) return;
            if(header.find("generated_submits")==std::string::npos ||
               header.find("display_fps")==std::string::npos ||
               header.find("first_acquire_ms,second_acquire_ms,fg_direct_submits,shadow_tier,reflection_tier")==std::string::npos ||
                header.find("fsr_sharpness")==std::string::npos ||
                header.find("acquire_samples,fence_wait_sum_ms,drawable_wait_sum_ms")==std::string::npos ||
               std::count(header.begin(),header.end(),',')!=std::count(data.begin(),data.end(),',') ||
               data.find(FZ_VERSION ",")!=0)
                throw std::runtime_error("Missing ride performance data");
            key(SDL_SCANCODE_ESCAPE); break;
        }
        case 34: key(SDL_SCANCODE_ESCAPE); break;
        case 35: if(nav.reveal<1) return; save("pause.bmp"); break;
        case 36: tap(UiAction::ReturnToTrack); save("return.bmp"); break;
        case 37:
            if(nav.root) throw std::runtime_error("Return to track left the pause menu open");
            passed=true;
            break;
        }
        ++stage;
    }
};
} // namespace forzero
