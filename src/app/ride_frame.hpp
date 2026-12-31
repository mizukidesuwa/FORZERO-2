#pragma once

#include "race/playback.hpp"
#include "race/practice_session.hpp"
#include "render/traffic.hpp"

namespace forzero {

class AudioScene;
struct RenderFrameInput;
struct RideEvents;

// Borrowed for one display frame, after playback and the section cursor
// advance. No simulation, recording or persistent UI state lives here.
struct RideFrame {
    struct Clocks {
        double simulation,display,free_traffic,race_traffic;
    };
    struct Traffic {
        const TrafficSystem* source;
        double seconds;
    };

    const Playback* playback;
    const Rider& shown;
    const SkySample* sky;
    const SkySample& audio_sky;
    const TrafficSystem& audio_traffic;
    Traffic vehicles,places;
    double actors_time,display_time,birds_time;

    RideFrame(const Playback& player,const Rider& live,const Rider* preview,
              const SkySample& weather,const TrafficSystem& traffic,const TrafficSystem* before_section,
              const RecordedTick* cursor,Clocks time)
        : playback(player.active()?&player:nullptr),
          shown(preview?*preview:playback?player.rider():live),
          sky(playback?player.sky():&weather),audio_sky(sky?*sky:weather),
          audio_traffic(playback && player.traffic()?*player.traffic():traffic),
          vehicles{&traffic,time.race_traffic},places{&traffic,time.free_traffic},
          actors_time(time.simulation),display_time(time.display),birds_time(time.simulation) {
        if (playback) {
            // A recording without a traffic plan may have individual street
            // objects. Never fill the gap with vehicles from the live ride.
            vehicles=places={player.traffic(),player.traffic_time()};
            actors_time=display_time=birds_time=player.scene_time();
        } else if (cursor) {
            // The editor previews traffic from the saved section, while
            // roadside dressing still belongs to the currently loaded map.
            if (before_section) vehicles.source=before_section;
            places.seconds=vehicles.seconds=cursor->traffic_sec;
            birds_time=cursor->clock_sec;
        }
    }

    std::span<const PlaybackObject> recorded_street() const {
        if (!playback || vehicles.source) return {};
        return playback->street();
    }
    std::optional<GhostPose> ghost(const ActivitySession&,const PracticeSession&,const TimeTrialSession&,
                                   MapWorldQuery&,bool enabled) const;
    const CameraFrame& camera(RideCamera&,MapWorldQuery&,double aspect,CameraView,
                              bool passenger,double dt,double frame_dt) const;
    void listen(AudioScene&,MapWorldQuery&,const CameraFrame&,CameraView,bool editing,
                const RideEvents&,const std::vector<RivalPose>& peers) const;
    std::vector<TrafficDraw> draw_traffic(MapWorldQuery&,const CameraFrame&,bool hints,
        const Vec3* shuttle,double half_length,bool models,std::size_t barrier_base,std::size_t car_base,
        TrafficDrawWork*,AudioScene*) const;
    void apply(RenderFrameInput&,bool editing) const;
};

} // namespace forzero
