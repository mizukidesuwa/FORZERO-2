#include "app/ride_frame.hpp"
#include "app/audio_scene.hpp"
#include "app/ride_events.hpp"

namespace forzero {

std::optional<GhostPose> RideFrame::ghost(const ActivitySession& event,const PracticeSession& practice,
        const TimeTrialSession& trial,MapWorldQuery& world,bool enabled) const {
    if (playback) return playback->data().peer.empty()?playback->ghost():std::nullopt;
    if (event.chase()) return event.visible_runner();
    if (!enabled) return {};
    if (practice.phase()==PracticePhase::Active) return practice.practice_ghost(world);
    if (practice.phase()==PracticePhase::Off) return trial.current_ghost(world);
    return {};
}

const CameraFrame& RideFrame::camera(RideCamera& camera,MapWorldQuery& world,double aspect,
                                     CameraView view,bool passenger,double dt,double frame_dt) const {
    if (playback) {
        if (playback->roadside())
            return camera.roadside(playback->anchor(),shown,playback->side(),world,aspect);
        return camera.update(shown,world,aspect,playback->playing()?frame_dt:0.,CameraView::Third);
    }
    return camera.update(shown,world,aspect,dt,passenger?CameraView::Third:view,false,passenger);
}

void RideFrame::listen(AudioScene& listener,MapWorldQuery& world,const CameraFrame& cam,
                       CameraView view,bool editing,const RideEvents& events,
                       const std::vector<RivalPose>& peers) const {
    listener.begin(world,cam,shown,audio_sky,playback?CameraView::Third:view,
                   editing || (playback && playback->roadside()),audio_traffic.generation());
    if (playback) listener.riders(playback->opponents());
    else if (!events.pack.poses().empty()) listener.riders(events.pack.poses());
    else listener.riders(peers);
}

std::vector<TrafficDraw> RideFrame::draw_traffic(MapWorldQuery& world,const CameraFrame& cam,bool hints,
        const Vec3* shuttle,double half_length,bool models,std::size_t barrier_base,std::size_t car_base,
        TrafficDrawWork* work,AudioScene* listener) const {
    if (vehicles.source)
        return prepare_traffic(*vehicles.source,vehicles.seconds,world,cam,shown,!playback && hints,
            playback?nullptr:shuttle,half_length,barrier_base,work,car_base,listener);

    std::vector<TrafficDraw> draws;
    if (!models) return draws;
    for (const auto& item:recorded_street()) {
        if (item.model>=0 && size_t(item.model)>=barrier_base) continue;
        const auto mesh=item.model<0 ? barrier_base+size_t(-item.model-1) : size_t(item.model);
        auto matrix=mat4_placement(item.position);
        int k=0;
        for (auto axis:{item.axes.x,item.axes.y,item.axes.z}) {
            matrix.m[k++]=float(axis.x);
            matrix.m[k++]=float(axis.y);
            matrix.m[k++]=float(axis.z);
            ++k;
        }
        draws.push_back({mesh,matrix,float(item.opacity)});
    }
    return draws;
}

void RideFrame::apply(RenderFrameInput& input,bool editing) const {
    input.rider=&shown;
    input.sky=sky;
    input.time_sec=display_time;
    if (playback) {
        input.weather=playback->weather();
        input.brake_pitch=playback->brake_pitch();
        input.rider_motion=nullptr;
        input.tire_effects=nullptr;
        input.wake=nullptr;
        input.gates=nullptr;
        const auto generation=playback->view_generation();
        input.view_key=0x80000000u | generation;
        input.rider_generation=input.ghost_generation=generation;
    }
    if (editing) input.view_key=9u;
}

} // namespace forzero
