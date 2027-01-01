#pragma once

#include "app/ride_setup.hpp"
#include "render/gpu_renderer.hpp"
#include <string_view>

namespace forzero {

enum class ClientCheck {
    None, Collision, Street, ThreeMaps, EightMaps, TimeTrial, Practice, Trail, Framing, Ride,
    Route, TrafficStop, TrafficRace, Hazard, GateRecovery, Controller, Pin, Courses, Designed, Story, Phone, Handset, Arcade, Storage, Library,
    Scenery, Environment, Assembly, TrailAssembly, BikeLab, TrailLab, Style, Skin, Playback, ReplayRoute, Host, Guest, Budget,
    Events, Explore, Chase, Team, Bus, Delivery, DeliveryRoad, RoadLinks, Workshop, Reopen, PerfRide, PerfMaps, Light, StoryEconomy,
    FirstRide, ReturnRide, Outdoor, Nearby, Building, BuildingScene,
};

// A launch has one driver. Some UI checks need a writable, isolated profile.
class CheckRequest {
public:
    bool parse(std::string_view arg);
    void validate(bool version, bool endurance, bool scripted) const;
    ClientCheck task() const { return task_; }
    bool standalone() const { return mode_==Mode::Standalone; }
    bool drives_ui() const { return mode_==Mode::Ui || mode_==Mode::ProfileUi; }
    bool uses_profile() const { return task_==ClientCheck::None || mode_==Mode::ProfileUi; }
    const std::string& source() const { return source_; }
    std::string scratch(const std::string& save_dir) const;
private:
    enum class Mode { Direct, Standalone, Ui, ProfileUi };
    ClientCheck task_=ClientCheck::None;
    Mode mode_=Mode::Direct;
    std::string source_;
};

struct CheckSession {
    const std::vector<MapDescriptor>& catalog;
    const SimParams& params;
    GpuRenderer& renderer;
    SDL_Window* window;
    std::unique_ptr<MapWorldQuery>& active_world;
    bool is_rain;
    const std::string& capture_dir;
    const std::string& save_dir;
    int init_w,init_h,ride_frames,loops;

    int run(ClientCheck check) const;
    void check_device_uploads() const;
private:
    int three_maps() const;
    int eight_maps() const;
    int time_trial() const;
    int practice() const;
    int trail() const;
    int framing() const;
};

void write_test_wav_pcm16(const std::string& path,double freq_hz,double duration_sec);
int run_external_collision_verify(const SimParams& params,MapWorldQuery& world,
                                  const std::string& glb_path,const ExternalPlacement& place);
} // namespace forzero
